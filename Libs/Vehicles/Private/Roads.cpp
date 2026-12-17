// IT'S HISTORY (a game by Apoth/TP) - Vehicles and traffic library.
// Town's street graph as driving lanes, junction controls and parking spots.
// Right-hand traffic: each direction's lane is offset to the right of the
// centre line; a one-lane edge (the Iron Bridge, the tracks) gives two lanes
// on the centre line that share the road. Files are cm, everything here is m.
#include "ItsHistoryVehicles/Roads.h"

#include "VehJson.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <utility>

namespace ihveh {

namespace {

const char* const kControlNames[] = {"none", "signal", "signal_blinking_yellow", "stop_all_way", "stop_minor"};

const double kCm = 0.01;
const double kParkingStripM = 2.2;  // width a row of parked cars takes from the carriageway
const double kKerbInsetM = 1.1;     // parked car centre this far in from the kerb
const double kLaneWidthMin = 2.6, kLaneWidthMax = 3.5;
const double kSpotBackFromWalkM = 1.5; // driveway spot centre this far back from the sidewalk

struct RoadClass {
  double width = 700, sidewalk = 0, speedKph = 30;
  int lanes = 2;
  int parkingSides = 0;   // 0 none, 1 one (right of the edge's direction), 2 both
  bool pedestrian = false;
};

double num(const json::Value* v, double def) {
  return v && v->type == json::Value::Type::Number ? v->n : def;
}
std::string str(const json::Value* v) {
  return v && v->type == json::Value::Type::String ? v->s : std::string();
}
bool readPt(const json::Value* v, Pt& p) {
  if (!v || v->type != json::Value::Type::Array || v->items.size() < 2) return false;
  p.x = num(&v->items[0], 0) * kCm;
  p.y = num(&v->items[1], 0) * kCm;
  p.z = v->items.size() > 2 ? num(&v->items[2], 0) * kCm : 0.0;
  return true;
}

// Offsets a polyline to the right of its direction by `d` (mitred joints).
std::vector<Pt> offsetRight(const std::vector<Pt>& in, double d) {
  std::vector<Pt> out = in;
  if (d == 0.0 || in.size() < 2) return out;
  const size_t n = in.size();
  std::vector<double> nx(n - 1), ny(n - 1);
  for (size_t i = 0; i + 1 < n; ++i) {
    double dx = in[i + 1].x - in[i].x, dy = in[i + 1].y - in[i].y;
    double len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-9) len = 1e-9;
    nx[i] = dy / len;  // right of (dx, dy) with +X east, +Y north
    ny[i] = -dx / len;
  }
  for (size_t i = 0; i < n; ++i) {
    double ax, ay, scale = 1.0;
    if (i == 0) { ax = nx[0]; ay = ny[0]; }
    else if (i == n - 1) { ax = nx[n - 2]; ay = ny[n - 2]; }
    else {
      ax = nx[i - 1] + nx[i];
      ay = ny[i - 1] + ny[i];
      double len = std::sqrt(ax * ax + ay * ay);
      if (len < 1e-6) { ax = nx[i]; ay = ny[i]; }
      else {
        ax /= len; ay /= len;
        double c = ax * nx[i] + ay * ny[i];
        scale = 1.0 / (c < 0.5 ? 0.5 : c);
      }
    }
    out[i].x += ax * d * scale;
    out[i].y += ay * d * scale;
  }
  return out;
}

void finishLane(Lane& l) {
  l.cum.assign(l.pts.size(), 0.0);
  for (size_t i = 1; i < l.pts.size(); ++i) {
    double dx = l.pts[i].x - l.pts[i - 1].x, dy = l.pts[i].y - l.pts[i - 1].y, dz = l.pts[i].z - l.pts[i - 1].z;
    l.cum[i] = l.cum[i - 1] + std::sqrt(dx * dx + dy * dy + dz * dz);
  }
  l.length = l.cum.empty() ? 0.0 : l.cum.back();
}

// Nearest point of one lane to (x, y): along and horizontal distance.
void nearestOnLane(const Lane& l, double x, double y, double& along, double& dist) {
  double best = 1e300, bestAlong = 0;
  for (size_t i = 0; i + 1 < l.pts.size(); ++i) {
    const Pt& a = l.pts[i];
    const Pt& b = l.pts[i + 1];
    double dx = b.x - a.x, dy = b.y - a.y;
    double len2 = dx * dx + dy * dy;
    double t = len2 > 1e-12 ? ((x - a.x) * dx + (y - a.y) * dy) / len2 : 0.0;
    t = t < 0 ? 0 : (t > 1 ? 1 : t);
    double qx = a.x + dx * t - x, qy = a.y + dy * t - y;
    double d2 = qx * qx + qy * qy;
    if (d2 < best) {
      best = d2;
      bestAlong = l.cum[i] + (l.cum[i + 1] - l.cum[i]) * t;
    }
  }
  along = bestAlong;
  dist = std::sqrt(best);
}

} // namespace

const char* toString(Control c) { return size_t(c) < size_t(Control::Count) ? kControlNames[size_t(c)] : "?"; }

Pt laneAt(const Lane& l, double along, double* dirX, double* dirY) {
  Pt p;
  if (l.pts.empty()) return p;
  if (l.pts.size() == 1) { if (dirX) *dirX = 1; if (dirY) *dirY = 0; return l.pts[0]; }
  if (along < 0) along = 0;
  if (along > l.length) along = l.length;
  // Segment containing `along` (binary search on cum).
  size_t lo = 0, hi = l.cum.size() - 1;
  while (hi - lo > 1) {
    size_t mid = (lo + hi) / 2;
    if (l.cum[mid] <= along) lo = mid; else hi = mid;
  }
  const Pt& a = l.pts[lo];
  const Pt& b = l.pts[hi];
  double seg = l.cum[hi] - l.cum[lo];
  double t = seg > 1e-9 ? (along - l.cum[lo]) / seg : 0.0;
  p.x = a.x + (b.x - a.x) * t;
  p.y = a.y + (b.y - a.y) * t;
  p.z = a.z + (b.z - a.z) * t;
  if (dirX || dirY) {
    double dx = b.x - a.x, dy = b.y - a.y;
    double len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-9) { dx = 1; dy = 0; len = 1; }
    if (dirX) *dirX = dx / len;
    if (dirY) *dirY = dy / len;
  }
  return p;
}

LaneSnap snapToLane(const Roads& r, double x, double y) {
  LaneSnap s;
  double best = 1e300;
  for (size_t i = 0; i < r.lanes.size(); ++i) {
    double along, dist;
    nearestOnLane(r.lanes[i], x, y, along, dist);
    if (dist < best) { best = dist; s.lane = int(i); s.along = along; s.dist = dist; }
  }
  return s;
}

bool loadRoads(const std::string& roadsJson, const std::string& lotsJson, const RoadsOptions& opt,
               Roads& out, std::string& error) {
  out = Roads();
  json::Value root;
  if (!json::parse(roadsJson, root, error)) { error = "roads.json: " + error; return false; }
  const json::Value* jClasses = root.get("classes");
  const json::Value* jNodes = root.get("nodes");
  const json::Value* jEdges = root.get("edges");
  if (!jNodes || jNodes->type != json::Value::Type::Array || !jEdges || jEdges->type != json::Value::Type::Array) {
    error = "roads.json: missing nodes or edges";
    return false;
  }

  std::map<std::string, RoadClass> classes;
  if (jClasses && jClasses->type == json::Value::Type::Object) {
    for (const auto& f : jClasses->fields) {
      RoadClass rc;
      rc.width = num(f.second.get("width"), rc.width);
      rc.sidewalk = num(f.second.get("sidewalk"), 0);
      rc.speedKph = num(f.second.get("speedKph"), rc.speedKph);
      rc.lanes = int(num(f.second.get("lanes"), 2));
      std::string park = str(f.second.get("parking"));
      rc.parkingSides = park == "both" ? 2 : park == "one" ? 1 : 0;
      const json::Value* ped = f.second.get("pedestrianOnly");
      rc.pedestrian = (ped && ped->type == json::Value::Type::Bool && ped->b) || f.first == "path" || rc.lanes <= 0;
      classes[f.first] = rc;
    }
  }

  // Nodes, indexed in file order; edges refer to them by id.
  std::map<int, int> nodeIndex;
  for (const auto& jn : jNodes->items) {
    Node n;
    n.id = int(num(jn.get("id"), -1));
    if (!readPt(jn.get("location"), n.pos)) { error = "roads.json: node without location"; return false; }
    std::string ctl = str(jn.get("control"));
    if (ctl == "signal") n.control = Control::Signal;
    else if (ctl == "signal_blinking_yellow") n.control = Control::BlinkingYellow;
    else if (ctl == "stop_all_way") n.control = Control::StopAllWay;
    else if (ctl == "stop_minor") n.control = Control::StopMinor;
    const json::Value* sf = jn.get("stopFor");
    if (sf && sf->type == json::Value::Type::Array)
      for (const auto& s : sf->items) n.stopFor.push_back(str(&s));
    nodeIndex[n.id] = int(out.nodes.size());
    out.nodes.push_back(n);
  }

  // Lanes, two per drivable edge (forward first, then reverse).
  struct EdgeInfo { int edge; int fwd; int rev; double width, sidewalk, laneOffset; int parkingSides; };
  std::vector<EdgeInfo> edges;
  for (const auto& je : jEdges->items) {
    const std::string cls = str(je.get("class"));
    RoadClass rc = classes.count(cls) ? classes[cls] : RoadClass();
    const json::Value* ped = je.get("pedestrianOnly");
    if (rc.pedestrian || (ped && ped->type == json::Value::Type::Bool && ped->b) || cls == "path") continue;
    const int lanes = int(num(je.get("lanes"), rc.lanes));
    if (lanes <= 0) continue;
    const int edgeId = int(num(je.get("id"), -1));
    const int fromId = int(num(je.get("from"), -1)), toId = int(num(je.get("to"), -1));
    if (!nodeIndex.count(fromId) || !nodeIndex.count(toId)) { error = "roads.json: edge with unknown node"; return false; }
    std::vector<Pt> shape;
    const json::Value* js = je.get("shape");
    if (js && js->type == json::Value::Type::Array)
      for (const auto& p : js->items) { Pt q; if (readPt(&p, q)) shape.push_back(q); }
    if (shape.size() < 2) {
      shape.clear();
      shape.push_back(out.nodes[size_t(nodeIndex[fromId])].pos);
      shape.push_back(out.nodes[size_t(nodeIndex[toId])].pos);
    }
    const double width = num(je.get("width"), rc.width) * kCm;
    const double sidewalk = num(je.get("sidewalk"), rc.sidewalk) * kCm;
    const double speedKph = num(je.get("speedKph"), rc.speedKph);
    const bool shared = lanes == 1 || str(je.get("control")) == "single_lane_yield";
    double laneW = (width - rc.parkingSides * kParkingStripM) / 2.0;
    laneW = laneW < kLaneWidthMin ? kLaneWidthMin : (laneW > kLaneWidthMax ? kLaneWidthMax : laneW);
    const double off = shared ? 0.0 : laneW / 2.0;

    EdgeInfo ei;
    ei.edge = edgeId;
    ei.width = width;
    ei.sidewalk = sidewalk;
    ei.laneOffset = off;
    ei.parkingSides = shared ? 0 : rc.parkingSides;
    for (int dir = 0; dir < 2; ++dir) {
      Lane l;
      l.edge = edgeId;
      l.street = str(je.get("street"));
      l.from = nodeIndex[dir == 0 ? fromId : toId];
      l.to = nodeIndex[dir == 0 ? toId : fromId];
      l.shared = shared;
      std::vector<Pt> s = shape;
      if (dir == 1) std::reverse(s.begin(), s.end());
      l.pts = offsetRight(s, off);
      finishLane(l);
      l.speedMps = speedKph / 3.6;
      l.roadClass = cls;
      (dir == 0 ? ei.fwd : ei.rev) = int(out.lanes.size());
      out.nodes[size_t(l.from)].lanesOut.push_back(int(out.lanes.size()));
      out.nodes[size_t(l.to)].lanesIn.push_back(int(out.lanes.size()));
      out.lanes.push_back(l);
    }
    out.lanes[size_t(ei.fwd)].twin = ei.rev;
    out.lanes[size_t(ei.rev)].twin = ei.fwd;
    edges.push_back(ei);
  }

  // Kerbside spots: right of the forward lane ("one"), both kerbs ("both").
  for (const EdgeInfo& ei : edges) {
    for (int side = 0; side < ei.parkingSides; ++side) {
      const int li = side == 0 ? ei.fwd : ei.rev;
      const Lane& l = out.lanes[size_t(li)];
      const double extra = ei.width / 2.0 - kKerbInsetM - ei.laneOffset;
      const double start = opt.kerbSpotJunctionGapM, end = l.length - opt.kerbSpotJunctionGapM;
      if (opt.kerbSpotM <= 0) break;
      for (double a = start + opt.kerbSpotM / 2.0; a + opt.kerbSpotM / 2.0 <= end; a += opt.kerbSpotM) {
        ParkingSpot ps;
        ps.edge = ei.edge;
        ps.lane = li;
        ps.along = a;
        double dx, dy;
        Pt p = laneAt(l, a, &dx, &dy);
        p.x += dy * extra;
        p.y += -dx * extra;
        ps.pos = p;
        ps.dirX = dx;
        ps.dirY = dy;
        out.kerb.push_back(ps);
      }
    }
  }

  // One driveway / front spot per lot, beside the building toward the street.
  if (!lotsJson.empty()) {
    json::Value lroot;
    if (!json::parse(lotsJson, lroot, error)) { error = "lots.json: " + error; return false; }
    const json::Value* jLots = lroot.type == json::Value::Type::Array ? &lroot : lroot.get("lots");
    if (!jLots || jLots->type != json::Value::Type::Array) { error = "lots.json: missing lots"; return false; }
    std::map<int, const EdgeInfo*> edgeById;
    for (const EdgeInfo& ei : edges) edgeById[ei.edge] = &ei;
    for (const auto& jl : jLots->items) {
      const json::Value* tr = jl.get("transform");
      Pt loc;
      if (!tr || !readPt(tr->get("location"), loc)) continue;
      const std::string street = str(jl.get("street"));
      // Nearest lane of the lot's street (any lane if the street has none).
      int best = -1;
      double bestAlong = 0, bestDist = 1e300;
      for (int pass = 0; pass < 2 && best < 0; ++pass)
        for (size_t i = 0; i < out.lanes.size(); ++i) {
          if (pass == 0 && out.lanes[i].street != street) continue;
          double a, d;
          nearestOnLane(out.lanes[i], loc.x, loc.y, a, d);
          if (d < bestDist) { bestDist = d; best = int(i); bestAlong = a; }
        }
      if (best < 0) continue;
      const Lane& l = out.lanes[size_t(best)];
      const EdgeInfo* ei = edgeById[l.edge];
      double tx, ty;
      Pt q = laneAt(l, bestAlong, &tx, &ty);
      // The door faces local -Y, (sin yaw, -cos yaw), toward the street. With
      // no trig in the library we take that direction from the lot to the
      // nearest point of its lane instead (the same for every lot in Town).
      double fx = q.x - loc.x, fy = q.y - loc.y;
      double fl = std::sqrt(fx * fx + fy * fy);
      if (fl < 1e-6) { fx = ty; fy = -tx; fl = 1; }
      fx /= fl; fy /= fl;
      const double toCentre = fl + ei->laneOffset;
      double fwd = toCentre - ei->width / 2.0 - ei->sidewalk - kSpotBackFromWalkM;
      if (fwd < 0) fwd = 0;
      ParkingSpot ps;
      ps.edge = l.edge;
      ps.lane = best;
      ps.pos.x = loc.x + fx * fwd + tx * opt.drivewayOffsetM;
      ps.pos.y = loc.y + fy * fwd + ty * opt.drivewayOffsetM;
      ps.pos.z = loc.z;
      ps.dirX = tx;
      ps.dirY = ty;
      double a, d;
      nearestOnLane(l, ps.pos.x, ps.pos.y, a, d);
      ps.along = a;
      ps.address = str(jl.get("address"));
      ps.driveway = true;
      out.driveways.push_back(ps);
    }
  }
  return true;
}

std::vector<int> route(const Roads& r, int fromLane, double fromAlong, int toLane, double toAlong) {
  std::vector<int> path;
  const int n = int(r.lanes.size());
  if (fromLane < 0 || toLane < 0 || fromLane >= n || toLane >= n) return path;
  if (fromLane == toLane && toAlong >= fromAlong) { path.push_back(fromLane); return path; }

  // Drivable degree of each node (distinct edges): U-turns only at dead ends.
  std::vector<int> degree(r.nodes.size(), 0);
  for (size_t ni = 0; ni < r.nodes.size(); ++ni) {
    std::set<int> es;
    for (int li : r.nodes[ni].lanesOut) es.insert(r.lanes[size_t(li)].edge);
    degree[ni] = int(es.size());
  }
  auto speed = [&](int li) { double v = r.lanes[size_t(li)].speedMps; return v > 0.5 ? v : 0.5; };
  auto successors = [&](int li, std::vector<int>& outv) {
    outv.clear();
    const Lane& l = r.lanes[size_t(li)];
    for (int nx : r.nodes[size_t(l.to)].lanesOut) {
      if (nx == l.twin && degree[size_t(l.to)] > 1) continue;
      outv.push_back(nx);
    }
  };

  // Dijkstra on "time to reach the start of lane i"; ties break by lane index.
  const double inf = 1e300;
  std::vector<double> dist(size_t(n), inf);
  std::vector<int> prev(size_t(n), -2);  // -1 = reached straight from fromLane
  std::vector<char> done(size_t(n), 0);
  std::set<std::pair<double, int>> open;
  std::vector<int> succ;
  const Lane& f = r.lanes[size_t(fromLane)];
  const double first = (f.length - fromAlong) / speed(fromLane);
  successors(fromLane, succ);
  for (int s : succ)
    if (first < dist[size_t(s)]) { dist[size_t(s)] = first; prev[size_t(s)] = -1; open.insert(std::make_pair(first, s)); }
  while (!open.empty()) {
    const int li = open.begin()->second;
    open.erase(open.begin());
    if (done[size_t(li)]) continue;
    done[size_t(li)] = 1;
    if (li == toLane) break;
    const double through = dist[size_t(li)] + r.lanes[size_t(li)].length / speed(li);
    successors(li, succ);
    for (int s : succ) {
      if (done[size_t(s)] || through >= dist[size_t(s)]) continue;
      if (dist[size_t(s)] < inf) open.erase(std::make_pair(dist[size_t(s)], s));
      dist[size_t(s)] = through;
      prev[size_t(s)] = li;
      open.insert(std::make_pair(through, s));
    }
  }
  if (!done[size_t(toLane)]) return path;
  for (int li = toLane; li >= 0; li = prev[size_t(li)]) {
    path.push_back(li);
    if (prev[size_t(li)] == -1) break;
  }
  path.push_back(fromLane);
  std::reverse(path.begin(), path.end());
  return path;
}

} // namespace ihveh
