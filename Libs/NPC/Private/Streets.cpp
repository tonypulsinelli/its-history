// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
#include "ItsHistoryNPC/Streets.h"

#include "ItsHistoryNPC/Json.h"
#include "ItsHistoryNPC/Tuning.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace ihnpc {

namespace {

double dist2(double ax, double ay, double bx, double by) {
  const double dx = ax - bx, dy = ay - by;
  return dx * dx + dy * dy;
}
double len(double x, double y) { return std::sqrt(x * x + y * y); }

bool readPt(const JsonValue& v, Pt& p) {
  if (v.type != JsonValue::Type::Array || v.array.size() < 2) return false;
  for (size_t k = 0; k < v.array.size() && k < 3; ++k)
    if (v.array[k].type != JsonValue::Type::Number) return false;
  p.x = v.array[0].number / 100.0;
  p.y = v.array[1].number / 100.0;
  p.z = v.array.size() > 2 ? v.array[2].number / 100.0 : 0.0;
  return true;
}
double num(const JsonValue& o, const char* k, double fallback) {
  const JsonValue* v = o.get(k);
  return v && v->type == JsonValue::Type::Number ? v->number : fallback;
}

// The walking lane's distance from an edge's centre line.
double laneOffset(const StreetGraph::Edge& e, const Tuning& t) {
  if (e.pedestrianOnly) return 0.0;
  if (e.sidewalk <= 0.0) return e.halfWidth + t.streetVergeMetres;
  return e.halfWidth + e.sidewalk * t.streetLaneInset;
}

// Point at `along` metres on an edge's shape, and the unit direction there.
Pt pointOnEdge(const StreetGraph::Edge& e, double along, double* dx = nullptr, double* dy = nullptr) {
  double run = 0;
  for (size_t k = 0; k + 1 < e.shape.size(); ++k) {
    const Pt& a = e.shape[k];
    const Pt& b = e.shape[k + 1];
    const double l = len(b.x - a.x, b.y - a.y);
    if (l <= 0) continue;
    if (along <= run + l || k + 2 == e.shape.size()) {
      double u = (along - run) / l;
      if (u < 0) u = 0;
      if (u > 1) u = 1;
      if (dx) *dx = (b.x - a.x) / l;
      if (dy) *dy = (b.y - a.y) / l;
      Pt p;
      p.x = a.x + (b.x - a.x) * u;
      p.y = a.y + (b.y - a.y) * u;
      p.z = a.z + (b.z - a.z) * u;
      return p;
    }
    run += l;
  }
  if (dx) *dx = 1;
  if (dy) *dy = 0;
  return e.shape.empty() ? Pt() : e.shape.back();
}

// Offsets a centre-line path by per-segment distances (positive = left of
// travel), joining segments where their offset lines meet (mitred corners,
// limited so a hairpin doesn't shoot off).
std::vector<Pt> offsetPath(const std::vector<Pt>& c, const std::vector<double>& off, double miterLimit) {
  std::vector<Pt> out;
  const size_t n = c.size();
  if (n < 2) return c;
  struct Seg { double ax, ay, bx, by, dx, dy; double az, bz; double o, len; };
  std::vector<Seg> segs;
  for (size_t k = 0; k + 1 < n; ++k) {
    const double l = len(c[k + 1].x - c[k].x, c[k + 1].y - c[k].y);
    if (l <= 1e-6) continue;
    Seg s;
    s.dx = (c[k + 1].x - c[k].x) / l;
    s.dy = (c[k + 1].y - c[k].y) / l;
    const double o = off[k];
    // Left normal of (dx, dy) is (-dy, dx).
    s.ax = c[k].x - s.dy * o;
    s.ay = c[k].y + s.dx * o;
    s.bx = c[k + 1].x - s.dy * o;
    s.by = c[k + 1].y + s.dx * o;
    s.az = c[k].z;
    s.bz = c[k + 1].z;
    s.o = o < 0 ? -o : o;
    s.len = l;
    segs.push_back(s);
  }
  if (segs.empty()) return {c.front(), c.back()};
  Pt first;
  first.x = segs[0].ax; first.y = segs[0].ay; first.z = segs[0].az;
  out.push_back(first);
  for (size_t k = 0; k + 1 < segs.size(); ++k) {
    const Seg& s = segs[k];
    const Seg& t = segs[k + 1];
    // s.b + s.d * u == t.a + t.d * v
    const double den = s.dx * t.dy - s.dy * t.dx;
    const double gap = len(s.bx - t.ax, s.by - t.ay);
    Pt j;
    j.z = s.bz;
    bool joined = false;
    if (den > 1e-9 || den < -1e-9) {
      const double u = ((t.ax - s.bx) * t.dy - (t.ay - s.by) * t.dx) / den;
      j.x = s.bx + s.dx * u;
      j.y = s.by + s.dy * u;
      const double v = (j.x - t.ax) * t.dx + (j.y - t.ay) * t.dy; // along t from its start
      const double reach = len(j.x - s.bx, j.y - s.by);
      // The corner may reach only a few lane offsets past the end (not a few gaps:
      // a sharp turn has a big gap and would shoot down the street), and must land
      // within both segments so a short one never makes the walk step backwards.
      double scale = s.o > t.o ? s.o : t.o;
      if (scale < 1.0) scale = 1.0;
      if (reach <= miterLimit * scale && u > -s.len && v < t.len) joined = true;
    }
    if (joined) {
      out.push_back(j);
    } else {
      Pt a, b;
      a.x = s.bx; a.y = s.by; a.z = s.bz;
      b.x = t.ax; b.y = t.ay; b.z = t.az;
      out.push_back(a);
      if (gap > 1e-6) out.push_back(b);
    }
  }
  Pt last;
  last.x = segs.back().bx; last.y = segs.back().by; last.z = segs.back().bz;
  out.push_back(last);
  return out;
}

// Which side of the travel direction (dx, dy) at `on` the point p is: +1 left, -1 right.
double sideOf(const Pt& on, double dx, double dy, double px, double py) {
  const double cr = dx * (py - on.y) - dy * (px - on.x);
  return cr >= 0 ? 1.0 : -1.0;
}

void pushPt(std::vector<Pt>& v, const Pt& p) {
  if (!v.empty() && dist2(v.back().x, v.back().y, p.x, p.y) < 1e-6) return;
  v.push_back(p);
}

} // namespace

bool loadStreets(const std::string& text, StreetGraph& out, std::string& error) {
  out = StreetGraph();
  JsonValue root;
  if (!parseJson(text, root, error)) { error = "roads.json: " + error; return false; }
  const JsonValue* nodes = root.get("nodes");
  const JsonValue* edges = root.get("edges");
  if (!nodes || nodes->type != JsonValue::Type::Array || !edges || edges->type != JsonValue::Type::Array) {
    error = "roads.json: needs nodes and edges";
    return false;
  }
  // Node ids may be sparse: map them to indices in file order.
  std::vector<std::pair<double, int>> ids;
  for (const JsonValue& n : nodes->array) {
    const JsonValue* loc = n.get("location");
    Pt p;
    if (!loc || !readPt(*loc, p)) { error = "roads.json: a node without a location"; return false; }
    ids.push_back(std::make_pair(num(n, "id", double(out.nodes.size())), int(out.nodes.size())));
    out.nodes.push_back(p);
  }
  auto nodeIndex = [&](double id) {
    for (const auto& i : ids) if (i.first == id) return i.second;
    return -1;
  };
  const JsonValue* classes = root.get("classes");
  for (const JsonValue& e : edges->array) {
    StreetGraph::Edge ed;
    ed.a = nodeIndex(num(e, "from", -1));
    ed.b = nodeIndex(num(e, "to", -1));
    if (ed.a < 0 || ed.b < 0) { error = "roads.json: an edge between unknown nodes"; return false; }
    const JsonValue* cls = e.get("class");
    const JsonValue* c = cls && cls->type == JsonValue::Type::String && classes ? classes->get(cls->string) : nullptr;
    const double width = num(e, "width", c ? num(*c, "width", 700.0) : 700.0) / 100.0;
    ed.halfWidth = width * 0.5;
    ed.sidewalk = num(e, "sidewalk", c ? num(*c, "sidewalk", 180.0) : 180.0) / 100.0;
    const JsonValue* ped = e.get("pedestrianOnly");
    if (!(ped && ped->type == JsonValue::Type::Bool) && c) ped = c->get("pedestrianOnly"); // the class's, like width
    ed.pedestrianOnly = ped && ped->type == JsonValue::Type::Bool && ped->boolean;
    if (const JsonValue* shape = e.get("shape")) {
      for (const JsonValue& p : shape->array) {
        Pt q;
        if (readPt(p, q)) ed.shape.push_back(q);
      }
    }
    if (ed.shape.size() < 2) ed.shape = {out.nodes[size_t(ed.a)], out.nodes[size_t(ed.b)]};
    ed.length = 0;
    for (size_t k = 0; k + 1 < ed.shape.size(); ++k)
      ed.length += len(ed.shape[k + 1].x - ed.shape[k].x, ed.shape[k + 1].y - ed.shape[k].y);
    out.edges.push_back(ed);
  }
  out.nodeEdges.assign(out.nodes.size(), std::vector<int>());
  for (size_t k = 0; k < out.edges.size(); ++k) {
    out.nodeEdges[size_t(out.edges[k].a)].push_back(int(k));
    if (out.edges[k].b != out.edges[k].a) out.nodeEdges[size_t(out.edges[k].b)].push_back(int(k));
  }
  return true;
}

StreetSnap snapToStreet(const StreetGraph& g, double x, double y) {
  StreetSnap best;
  double bestD2 = 0;
  for (size_t ei = 0; ei < g.edges.size(); ++ei) {
    const StreetGraph::Edge& e = g.edges[ei];
    double run = 0;
    for (size_t k = 0; k + 1 < e.shape.size(); ++k) {
      const Pt& a = e.shape[k];
      const Pt& b = e.shape[k + 1];
      const double vx = b.x - a.x, vy = b.y - a.y;
      const double l2 = vx * vx + vy * vy;
      const double l = std::sqrt(l2);
      double u = l2 > 0 ? ((x - a.x) * vx + (y - a.y) * vy) / l2 : 0.0;
      if (u < 0) u = 0;
      if (u > 1) u = 1;
      const double px = a.x + vx * u, py = a.y + vy * u;
      const double d2 = dist2(x, y, px, py);
      if (best.edge < 0 || d2 < bestD2) {
        bestD2 = d2;
        best.edge = int(ei);
        best.along = run + l * u;
        best.point.x = px;
        best.point.y = py;
        best.point.z = a.z + (b.z - a.z) * u;
        best.dist = std::sqrt(d2);
        const double cr = vx * (y - a.y) - vy * (x - a.x);
        best.side = cr >= 0 ? 1.0 : -1.0;
      }
      run += l;
    }
  }
  return best;
}

double routeLength(const std::vector<Pt>& r) {
  double s = 0;
  for (size_t k = 0; k + 1 < r.size(); ++k) s += len(r[k + 1].x - r[k].x, r[k + 1].y - r[k].y);
  return s;
}

Pt pointAlong(const std::vector<Pt>& r, double alpha) {
  if (r.empty()) return Pt();
  if (alpha <= 0 || r.size() == 1) return r.front();
  if (alpha >= 1) return r.back();
  const double want = routeLength(r) * alpha;
  double run = 0;
  for (size_t k = 0; k + 1 < r.size(); ++k) {
    const double l = len(r[k + 1].x - r[k].x, r[k + 1].y - r[k].y);
    if (run + l >= want && l > 0) {
      const double u = (want - run) / l;
      Pt p;
      p.x = r[k].x + (r[k + 1].x - r[k].x) * u;
      p.y = r[k].y + (r[k + 1].y - r[k].y) * u;
      p.z = r[k].z + (r[k + 1].z - r[k].z) * u;
      return p;
    }
    run += l;
  }
  return r.back();
}

bool pavementNear(const StreetGraph& g, const Tuning& t, const Pt& p, double shift, Pt& out) {
  const StreetSnap s = snapToStreet(g, p.x, p.y);
  out = p;
  if (s.edge < 0 || s.dist > t.streetSnapMetres) return false;
  const StreetGraph::Edge& e = g.edges[size_t(s.edge)];
  double along = s.along + shift;
  if (along < 0) along = 0;
  if (along > e.length) along = e.length;
  double dx = 1, dy = 0;
  Pt c = pointOnEdge(e, along, &dx, &dy);
  const double o = laneOffset(e, t) * s.side;
  c.x -= dy * o;
  c.y += dx * o;
  out = c;
  return true;
}

std::vector<Pt> walkRoute(const StreetGraph& g, const Tuning& t, const Pt& from, const Pt& to) {
  std::vector<Pt> straight = {from, to};
  if (g.empty()) return straight;
  const StreetSnap a = snapToStreet(g, from.x, from.y);
  const StreetSnap b = snapToStreet(g, to.x, to.y);
  if (a.edge < 0 || b.edge < 0 || a.dist > t.streetSnapMetres || b.dist > t.streetSnapMetres) return straight;
  if (dist2(from.x, from.y, to.x, to.y) <= t.streetDirectMetres * t.streetDirectMetres) return straight; // next door

  // The centre-line path as (point, edge of the segment that ends there).
  std::vector<Pt> centre;
  std::vector<int> segEdge; // edge of segment k (centre[k] -> centre[k+1])
  auto addEdgeRun = [&](int ei, double fromAlong, double toAlong) {
    const StreetGraph::Edge& e = g.edges[size_t(ei)];
    // Shape vertices strictly between the two alongs, in travel order.
    std::vector<std::pair<double, Pt>> mids;
    double run = 0;
    for (size_t k = 0; k < e.shape.size(); ++k) {
      if (k > 0) run += len(e.shape[k].x - e.shape[k - 1].x, e.shape[k].y - e.shape[k - 1].y);
      const bool inside = fromAlong < toAlong ? (run > fromAlong && run < toAlong) : (run < fromAlong && run > toAlong);
      if (inside) mids.push_back(std::make_pair(run, e.shape[k]));
    }
    if (fromAlong > toAlong) {
      for (size_t i = 0, j = mids.size(); i < j / 2; ++i) std::swap(mids[i], mids[j - 1 - i]);
    }
    if (centre.empty()) centre.push_back(pointOnEdge(e, fromAlong));
    for (const auto& m : mids) {
      segEdge.push_back(ei);
      pushPt(centre, m.second);
      if (segEdge.size() >= centre.size()) segEdge.pop_back();
    }
    const Pt end = pointOnEdge(e, toAlong);
    if (dist2(centre.back().x, centre.back().y, end.x, end.y) >= 1e-6) {
      segEdge.push_back(ei);
      centre.push_back(end);
    }
  };

  if (a.edge == b.edge) {
    addEdgeRun(a.edge, a.along, b.along);
  } else {
    // Shortest way between the two edges over the nodes (Dijkstra; ties by index).
    const size_t n = g.nodes.size();
    const double inf = 1e300;
    std::vector<double> d(n, inf);
    std::vector<int> viaEdge(n, -1), prev(n, -1);
    std::set<std::pair<double, int>> open;
    const StreetGraph::Edge& ea = g.edges[size_t(a.edge)];
    auto relax = [&](int node, double cost, int via, int fromNode) {
      if (cost < d[size_t(node)]) {
        open.erase(std::make_pair(d[size_t(node)], node));
        d[size_t(node)] = cost;
        viaEdge[size_t(node)] = via;
        prev[size_t(node)] = fromNode;
        open.insert(std::make_pair(cost, node));
      }
    };
    relax(ea.a, a.along, a.edge, -1);
    relax(ea.b, ea.length - a.along, a.edge, -1);
    while (!open.empty()) {
      const std::pair<double, int> top = *open.begin();
      open.erase(open.begin());
      const int u = top.second;
      for (int ei : g.nodeEdges[size_t(u)]) {
        if (ei == b.edge) continue; // the last edge is entered from its ends below
        const StreetGraph::Edge& e = g.edges[size_t(ei)];
        const int v = e.a == u ? e.b : e.a;
        relax(v, top.first + e.length, ei, u);
      }
    }
    const StreetGraph::Edge& eb = g.edges[size_t(b.edge)];
    const double viaA = d[size_t(eb.a)] + b.along, viaB = d[size_t(eb.b)] + (eb.length - b.along);
    if (viaA >= inf && viaB >= inf) return straight; // not connected
    const int last = viaA <= viaB ? eb.a : eb.b;
    // Walk back the chain of nodes.
    std::vector<int> chain;
    for (int v = last; v >= 0; v = prev[size_t(v)]) chain.push_back(v);
    for (size_t i = 0, j = chain.size(); i < j / 2; ++i) std::swap(chain[i], chain[j - 1 - i]);
    // First edge: from A to the first node.
    const int first = chain.front();
    addEdgeRun(a.edge, a.along, first == ea.a ? 0.0 : ea.length);
    for (size_t k = 1; k < chain.size(); ++k) {
      const int ei = viaEdge[size_t(chain[k])];
      const StreetGraph::Edge& e = g.edges[size_t(ei)];
      const bool forward = e.a == chain[k - 1];
      addEdgeRun(ei, forward ? 0.0 : e.length, forward ? e.length : 0.0);
    }
    addEdgeRun(b.edge, last == eb.a ? 0.0 : eb.length, b.along);
  }
  if (centre.size() < 2) {
    // Both on the same spot of the same street: across, if need be.
    std::vector<Pt> r = {from};
    pushPt(r, to);
    return r;
  }

  // Walk on the side of the street the start is on (relative to the way we go),
  // keep that hand, and cross near the end if the goal is on the other side.
  const double d0x = centre[1].x - centre[0].x, d0y = centre[1].y - centre[0].y;
  const double hand = sideOf(centre[0], d0x, d0y, from.x, from.y);
  std::vector<double> off(centre.size() - 1);
  for (size_t k = 0; k + 1 < centre.size(); ++k) off[k] = hand * laneOffset(g.edges[size_t(segEdge[k])], t);
  std::vector<Pt> lane = offsetPath(centre, off, t.streetMiterLimit);

  std::vector<Pt> route = {from};
  for (const Pt& p : lane) pushPt(route, p);
  const size_t m = centre.size();
  const double dnx = centre[m - 1].x - centre[m - 2].x, dny = centre[m - 1].y - centre[m - 2].y;
  const double goalSide = sideOf(centre[m - 1], dnx, dny, to.x, to.y);
  if (goalSide != hand && off.back() != 0.0) {
    // Across the street, straight over from where the lane ends.
    const double l = len(dnx, dny);
    if (l > 0) {
      const double o = -off.back();
      Pt c = centre[m - 1];
      c.x -= dny / l * o;
      c.y += dnx / l * o;
      pushPt(route, c);
    }
  }
  pushPt(route, to);
  return route;
}

namespace {
bool samePt(const Pt& p, const Pt& q) { return p.x == q.x && p.y == q.y && p.z == q.z; }
} // namespace

int fillWalkDistances(Town& town, const StreetGraph& g, const Tuning& t, WalkCache* cache) {
  town.walks.clear();
  if (g.empty()) return 0;
  // The places anyone may walk between, by id (a std::set: sorted, deterministic).
  std::set<Id> used;
  for (const Place& p : town.places)
    if (p.standing && p.role != Role::Home) used.insert(p.id);
  for (const Person& p : town.people) {
    if (p.home != kNone) used.insert(p.home);
    if (p.work != kNone) used.insert(p.work);
  }
  std::vector<const Place*> at; // sorted by id; first place wins a repeated id
  for (Id id : used) {
    for (const Place& p : town.places) {
      if (p.id == id) { at.push_back(&p); break; }
    }
  }
  uint32_t fill = 0;
  if (cache) fill = ++cache->fills;
  town.walks.reserve(at.size() * (at.size() > 0 ? at.size() - 1 : 0) / 2);
  for (size_t i = 0; i < at.size(); ++i) {
    const Pt from{at[i]->x, at[i]->y, at[i]->z};
    for (size_t j = i + 1; j < at.size(); ++j) {
      const Pt to{at[j]->x, at[j]->y, at[j]->z};
      WalkDistance w;
      w.a = at[i]->id;
      w.b = at[j]->id;
      if (cache) {
        // Pairs come in (a, b) order, the map's own: lower_bound is also the insert hint.
        const std::pair<Id, Id> key(w.a, w.b);
        auto it = cache->pairs.lower_bound(key);
        if (it == cache->pairs.end() || it->first != key) {
          it = cache->pairs.emplace_hint(it, key, WalkCache::Entry());
          it->second.a = from;
          it->second.b = to;
          it->second.metres = routeLength(walkRoute(g, t, from, to));
        } else if (!samePt(it->second.a, from) || !samePt(it->second.b, to)) {
          it->second.a = from; // a door moved: route it again
          it->second.b = to;
          it->second.metres = routeLength(walkRoute(g, t, from, to));
        }
        it->second.seen = fill;
        w.metres = it->second.metres;
      } else {
        w.metres = routeLength(walkRoute(g, t, from, to));
      }
      town.walks.push_back(w);
    }
  }
  if (cache) {
    // Forget pairs nobody can walk any more (the dead's homes, pulled-down shops).
    for (auto it = cache->pairs.begin(); it != cache->pairs.end();) {
      if (it->second.seen != fill) it = cache->pairs.erase(it);
      else ++it;
    }
  }
  return int(town.walks.size());
}

} // namespace ihnpc
