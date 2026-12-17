// IT'S HISTORY (a game by Apoth/TP) - Vehicles and traffic library.
// Fixed-step lane traffic. Each vehicle follows the one ahead with the
// Intelligent Driver Model (looking ahead into the next lanes of its route),
// stops at stop lines, takes turns at stop signs in arrival order, obeys
// two-phase signals and waits for the one-lane bridge to clear. A junction
// "box" is held by one movement at a time (a platoon in the same movement, or
// non-crossing movements of the same green phase), so vehicles never overlap.
// Every sub-step works on a snapshot of positions and visits vehicles in id
// order: same inputs, same day, on every compiler.
#include "ItsHistoryVehicles/Traffic.h"

#include <algorithm>
#include <cmath>

namespace ihveh {

namespace {

// Structural constants (behaviour, not tuning).
const double kPullS = 4.0;          // pulling out of / into a spot
const double kRescueS = 300.0;      // standing still this long: put it where it was going
const double kForceGoS = 60.0;      // waiting at a stop line this long: ignore turn order and right of way
const double kPendingMaxS = 1800.0; // a due trip that can't start in this long is dropped
const double kLookAheadM = 120.0;   // car-following horizon along the route
const double kEmergencyDecel = 9.0;
const double kBikeCruise = 0.6;     // a bike rides at this share of its top speed
const double kSlotGapM = 6.0;       // second car on a driveway parks this far behind the first
const double kKerbSearchM = 80.0;   // nearest free kerb spot this close to a full front spot
const double kPatrolMul = 0.75;     // police patrol drives slower
const double kDeliveryDwellMul = 4.0; // a delivery stop lasts this many bus stops
const double kBlendM = 6.0;         // corner smoothing either side of a node (visual only)

double clamp01(double v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
double lerp(double a, double b, double t) { return a + (b - a) * t; }
double powi(double x, int n) {
  double r = 1.0;
  for (int i = 0; i < n; ++i) r *= x;
  return r;
}
int64_t roundi(double x) { return int64_t(std::floor(x + 0.5)); }

// Unit direction at the end / start of a lane (horizontal).
void endDir(const Lane& l, double& dx, double& dy) { laneAt(l, l.length, &dx, &dy); }
void startDir(const Lane& l, double& dx, double& dy) { laneAt(l, 0.0, &dx, &dy); }

// Turn from lane a into lane b: 0 straight, -1 left, +1 right.
int turnOf(const Lane& a, const Lane& b) {
  double ax, ay, bx, by;
  endDir(a, ax, ay);
  startDir(b, bx, by);
  const double dot = ax * bx + ay * by, cross = ax * by - ay * bx;
  if (dot > 0.85) return 0;
  return cross > 0 ? -1 : 1; // counter-clockwise (+X east, +Y north) is a left turn
}

} // namespace

// ---------------------------------------------------------------- helpers

int Traffic::drivewayOf(const std::string& address) const {
  auto it = std::lower_bound(spotOf_.begin(), spotOf_.end(), std::make_pair(address, -1));
  return it != spotOf_.end() && it->first == address ? it->second : -1;
}

bool Traffic::needsBox(int node) const {
  const int deg = degree_[size_t(node)];
  return deg >= 3 || (deg >= 2 && roads_->nodes[size_t(node)].control != Control::None);
}

bool Traffic::stopsAt(int node, const std::string& street) const {
  const Node& n = roads_->nodes[size_t(node)];
  if (n.control == Control::StopAllWay) return true;
  if (n.control != Control::StopMinor) return false;
  if (n.stopFor.empty()) return street != mainStreet_[size_t(node)];
  return std::find(n.stopFor.begin(), n.stopFor.end(), street) != n.stopFor.end();
}

int Traffic::lightFor(int node, const std::string& street) const {
  const TrafficConfig& tc = cfg_->traffic;
  const double cyc = tc.signalCycleS > 1 ? tc.signalCycleS : 1;
  const double t = signalClockS_ + double(node) * 7.3; // signals out of step with each other
  const double local = t - std::floor(t / cyc) * cyc;
  const double half = cyc / 2.0, amber = tc.amberS;
  if (street == mainStreet_[size_t(node)]) return local < half - amber ? 0 : (local < half ? 1 : 2);
  if (local < half) return 2;
  return local < cyc - amber ? 0 : 1;
}

double Traffic::routeTime(const std::vector<int>& lanes, double fromAlong, double toAlong) const {
  double t = 0;
  for (size_t i = 0; i < lanes.size(); ++i) {
    const Lane& l = roads_->lanes[size_t(lanes[i])];
    double a = i == 0 ? fromAlong : 0.0, b = i + 1 == lanes.size() ? toAlong : l.length;
    t += (b - a) / (l.speedMps > 0.5 ? l.speedMps : 0.5);
  }
  return t;
}

// Clamp a stop position on a lane away from the junction boxes at its ends.
static double clampAlong(const Lane& l, double along, double halfLen, double clear) {
  const double lo = clear + halfLen + 1.0, hi = l.length - clear - halfLen - 1.0;
  if (lo > hi) return l.length / 2.0;
  return along < lo ? lo : (along > hi ? hi : along);
}

bool Traffic::planLeg(int fromLane, double fromAlong, int spotDriveway, int spotKerb, double halfLen, Leg& out) const {
  const double jc = cfg_->traffic.junctionClearM;
  int cand[2] = {-1, -1};
  double candAlong[2] = {0, 0};
  if (spotKerb >= 0) {
    const ParkingSpot& s = roads_->kerb[size_t(spotKerb)];
    cand[0] = s.lane;
    candAlong[0] = s.along;
  } else if (spotDriveway >= 0) {
    const ParkingSpot& s = roads_->driveways[size_t(spotDriveway)];
    cand[0] = s.lane;
    candAlong[0] = s.along;
    if (s.lane >= 0 && roads_->lanes[size_t(s.lane)].twin >= 0) {
      cand[1] = roads_->lanes[size_t(s.lane)].twin;
      candAlong[1] = roads_->lanes[size_t(cand[1])].length - s.along;
    }
  }
  double best = 1e300;
  bool ok = false;
  for (int k = 0; k < 2; ++k) {
    if (cand[k] < 0) continue;
    const double a = clampAlong(roads_->lanes[size_t(cand[k])], candAlong[k], halfLen, jc);
    std::vector<int> r = route(*roads_, fromLane, fromAlong, cand[k], a);
    if (r.empty()) continue;
    const double t = routeTime(r, fromAlong, a);
    if (t < best) {
      best = t;
      out.lanes = r;
      out.target = a;
      ok = true;
    }
  }
  return ok;
}

bool Traffic::entryClear(int lane, double along, double halfLen, uint32_t self) const {
  const double back = 30.0, front = 4.0;
  for (uint32_t u : active_) {
    if (u == self) continue;
    const VehicleState& s = states_[u];
    const Drive& d = drive_[u];
    double ua;
    if (s.lane == lane) ua = s.along;
    else if (s.lane >= 0 && !d.legs.empty() && d.leg < d.legs.size() && d.routeIdx + 1 < d.legs[d.leg].lanes.size() &&
             d.legs[d.leg].lanes[d.routeIdx + 1] == lane)
      ua = s.along - roads_->lanes[size_t(s.lane)].length; // about to come onto it
    else continue;
    if (ua + d.halfLen > along - halfLen - back && ua - d.halfLen < along + halfLen + front) return false;
  }
  return true;
}

void Traffic::setActive(uint32_t v, bool on) {
  auto it = std::lower_bound(active_.begin(), active_.end(), v);
  const bool has = it != active_.end() && *it == v;
  if (on && !has) active_.insert(it, v);
  if (!on && has) active_.erase(it);
}

// A parked car's ground point and heading: a kerb spot, or a driveway slot
// (later cars stand behind the first).
static void spotPose(const Roads& R, int driveway, int slot, int kerb, Pt& pos, double& dx, double& dy) {
  if (kerb >= 0) {
    const ParkingSpot& p = R.kerb[size_t(kerb)];
    pos = p.pos;
    dx = p.dirX;
    dy = p.dirY;
  } else if (driveway >= 0) {
    const ParkingSpot& p = R.driveways[size_t(driveway)];
    pos = p.pos;
    pos.x -= p.dirX * kSlotGapM * slot;
    pos.y -= p.dirY * kSlotGapM * slot;
    dx = p.dirX;
    dy = p.dirY;
  }
}

void Traffic::parkedPose(uint32_t v) {
  VehicleState& s = states_[v];
  const Drive& d = drive_[v];
  s.mode = VehicleState::Mode::Parked;
  s.speed = 0;
  s.lane = -1;
  s.along = 0;
  s.braking = false;
  s.headlights = false;
  s.indicator = 0;
  s.wipers = false;
  s.dirZ = 0;
  if (d.offMap) {
    if (edgeNode_ >= 0) s.pos = roads_->nodes[size_t(edgeNode_)].pos;
    return;
  }
  spotPose(*roads_, d.driveway, d.slot, d.kerb, s.pos, s.dirX, s.dirY);
}

// Picks where a vehicle will park at `address`: its own driveway (any slot)
// or the front spot of someone else's lot (two slots), else the nearest free
// kerb spot, else a further slot.
static void chooseParking(const Roads& roads, const std::vector<uint32_t>& slots, const std::vector<int>& kerbTaken,
                          int dw, bool home, int& outDriveway, int& outSlot, int& outKerb) {
  outDriveway = -1;
  outSlot = 0;
  outKerb = -1;
  if (dw < 0) return;
  int free = 0;
  while (free < 31 && (slots[size_t(dw)] >> free) & 1u) ++free;
  if (home || free < 2) { outDriveway = dw; outSlot = free; return; }
  const ParkingSpot& p = roads.driveways[size_t(dw)];
  double best = kKerbSearchM * kKerbSearchM;
  for (size_t i = 0; i < roads.kerb.size(); ++i) {
    if (kerbTaken[i]) continue;
    const double dx = roads.kerb[i].pos.x - p.pos.x, dy = roads.kerb[i].pos.y - p.pos.y;
    const double d2 = dx * dx + dy * dy;
    if (d2 < best) { best = d2; outKerb = int(i); }
  }
  if (outKerb < 0) { outDriveway = dw; outSlot = free; }
}

// ---------------------------------------------------------------- reset

void Traffic::reset(const Config& c, const Roads& roads, const Fleet& fleet, std::vector<Trip> trips,
                    double startHour, const Conditions& cond) {
  cfg_ = &c;
  roads_ = &roads;
  fleet_ = &fleet;
  cond_ = cond;
  trips_ = std::move(trips);
  std::stable_sort(trips_.begin(), trips_.end(), [](const Trip& a, const Trip& b) {
    if (a.departHour != b.departHour) return a.departHour < b.departHour;
    return a.vehicle < b.vehicle;
  });
  nextTrip_ = 0;
  while (nextTrip_ < trips_.size() && trips_[nextTrip_].departHour < startHour) ++nextTrip_;
  pending_.clear();
  accum_ = 0;
  timeS_ = 0;
  startHour_ = startHour;
  lastClock_ = startHour;
  dayOffsetH_ = 0;
  signalClockS_ = 0;
  stats_ = TrafficStats();
  active_.clear();
  const size_t nv = fleet.vehicles.size();
  states_.assign(nv, VehicleState());
  drive_.assign(nv, Drive());
  spotTaken_.assign(roads.kerb.size(), 0);
  drivewaySlots_.assign(roads.driveways.size(), 0u);
  boxHolders_.assign(roads.nodes.size(), std::vector<int>());
  stopQueue_.assign(roads.nodes.size(), std::vector<int>());
  sharedCount_.assign(roads.lanes.size(), 0);
  occ_.assign(roads.lanes.size(), std::vector<Occ>());

  // Node degree (distinct drivable edges) and each node's main street.
  degree_.assign(roads.nodes.size(), 0);
  mainStreet_.assign(roads.nodes.size(), std::string());
  for (size_t n = 0; n < roads.nodes.size(); ++n) {
    std::vector<int> edges;
    std::vector<std::pair<std::string, std::pair<int, double>>> streets; // street -> (edges, speed sum)
    for (int li : roads.nodes[n].lanesIn) {
      const Lane& l = roads.lanes[size_t(li)];
      if (std::find(edges.begin(), edges.end(), l.edge) == edges.end()) edges.push_back(l.edge);
      bool found = false;
      for (auto& s : streets)
        if (s.first == l.street) { s.second.first += 1; s.second.second += l.speedMps; found = true; }
      if (!found) streets.push_back(std::make_pair(l.street, std::make_pair(1, l.speedMps)));
    }
    degree_[n] = int(edges.size());
    for (size_t i = 0; i < streets.size(); ++i) {
      const auto& s = streets[i];
      bool better = mainStreet_[n].empty();
      if (!better) {
        for (const auto& m : streets) {
          if (m.first != mainStreet_[n]) continue;
          better = s.second.first > m.second.first ||
                   (s.second.first == m.second.first && (s.second.second > m.second.second ||
                                                         (s.second.second == m.second.second && s.first < m.first)));
        }
      }
      if (better) mainStreet_[n] = s.first;
    }
  }

  spotOf_.clear();
  for (size_t i = 0; i < roads.driveways.size(); ++i) spotOf_.push_back(std::make_pair(roads.driveways[i].address, int(i)));
  std::stable_sort(spotOf_.begin(), spotOf_.end(),
                   [](const std::pair<std::string, int>& a, const std::pair<std::string, int>& b) { return a.first < b.first; });
  spotOf_.erase(std::unique(spotOf_.begin(), spotOf_.end(),
                            [](const std::pair<std::string, int>& a, const std::pair<std::string, int>& b) { return a.first == b.first; }),
                spotOf_.end());

  // Edge of town: the dead end of the county road (else the farthest dead end).
  edgeNode_ = -1;
  double far = -1;
  for (size_t n = 0; n < roads.nodes.size(); ++n) {
    if (degree_[n] != 1) continue;
    bool county = false;
    for (int li : roads.nodes[n].lanesOut) county = county || roads.lanes[size_t(li)].roadClass == "county";
    const double d = roads.nodes[n].pos.x * roads.nodes[n].pos.x + roads.nodes[n].pos.y * roads.nodes[n].pos.y +
                     (county ? 1e12 : 0.0);
    if (d > far) { far = d; edgeNode_ = int(n); }
  }

  // Everyone starts where its first remaining trip leaves from (else at home).
  std::vector<int> firstTrip(nv, -1);
  for (size_t i = trips_.size(); i-- > nextTrip_;)
    if (trips_[i].vehicle < nv) firstTrip[trips_[i].vehicle] = int(i);
  for (size_t v = 0; v < nv; ++v) {
    const Vehicle& veh = fleet.vehicles[v];
    VehicleState& s = states_[v];
    Drive& d = drive_[v];
    s.vehicle = uint32_t(v);
    const Model* m = veh.model >= 0 && size_t(veh.model) < c.models.size() ? &c.models[size_t(veh.model)] : nullptr;
    d.halfLen = m ? m->lengthM / 2.0 : 2.3;
    d.speedFactor = c.traffic.speedFactorMin + unit(hash(veh.key, 0x5f3du)) * (c.traffic.speedFactorMax - c.traffic.speedFactorMin);
    std::string where;
    int kerb = -1;
    bool off = false;
    if (firstTrip[v] >= 0 && veh.role != Role::Abandoned) {
      const Place& p = trips_[size_t(firstTrip[v])].from;
      if (p.edgeOfTown) off = true;
      else if (!p.address.empty()) where = p.address;
      else if (p.kerb >= 0 && size_t(p.kerb) < roads.kerb.size()) kerb = p.kerb;
    } else if (drivewayOf(veh.home) >= 0) {
      where = veh.home;
    } else {
      off = true;
    }
    if (kerb >= 0 && !spotTaken_[size_t(kerb)]) {
      d.kerb = kerb;
      spotTaken_[size_t(kerb)] = int(v) + 1;
    } else if (!where.empty() && drivewayOf(where) >= 0) {
      chooseParking(roads, drivewaySlots_, spotTaken_, drivewayOf(where), where == veh.home, d.driveway, d.slot, d.kerb);
      if (d.kerb >= 0) spotTaken_[size_t(d.kerb)] = int(v) + 1;
      else if (d.slot < 32) drivewaySlots_[size_t(d.driveway)] |= 1u << d.slot;
      d.address = where;
    } else {
      off = true;
    }
    d.offMap = off;
    parkedPose(uint32_t(v));
  }
}

void Traffic::setConditions(const Conditions& cond) { cond_ = cond; }
void Traffic::setObstacles(std::vector<Obstacle> obs) { obstacles_ = std::move(obs); }
int Traffic::movingCount() const { return int(active_.size()); }

uint64_t Traffic::digest() const {
  uint64_t h = 0x1234567ull;
  for (const VehicleState& s : states_) {
    h = hash(h, s.vehicle, uint64_t(s.mode), uint64_t(int64_t(s.lane)));
    h = hash(h, uint64_t(roundi(s.pos.x * 100)), uint64_t(roundi(s.pos.y * 100)), uint64_t(roundi(s.pos.z * 100)));
    h = hash(h, uint64_t(roundi(s.dirX * 1000)), uint64_t(roundi(s.dirY * 1000)), uint64_t(roundi(s.speed * 100)));
    h = hash(h, uint64_t(roundi(s.along * 100)),
             uint64_t(s.braking) | uint64_t(s.headlights) << 1 | uint64_t(s.wipers) << 2 | uint64_t(s.indicator + 1) << 3);
  }
  return h;
}

// ---------------------------------------------------------------- stepping

void Traffic::step(double dtSeconds, double clockHour) {
  if (!cfg_ || !roads_ || !fleet_) return;
  if (clockHour + 12.0 < lastClock_) dayOffsetH_ += 24.0; // past midnight
  lastClock_ = clockHour;
  const double dayHour = clockHour + dayOffsetH_;
  const double h = cfg_->traffic.fixedStepS > 1e-4 ? cfg_->traffic.fixedStepS : 0.1;
  accum_ += dtSeconds;
  while (accum_ >= h - 1e-9) {
    accum_ -= h;
    subStep(h, dayHour);
  }
}

void Traffic::subStep(double dt, double dayHour) {
  timeS_ += dt;
  signalClockS_ += dt;
  buildOcc();
  startDue(dayHour, dt);
  buildOcc();
  const std::vector<uint32_t> act = active_;
  for (uint32_t v : act) driveOne(v, dt);
  for (uint32_t v : act) moveOne(v, dt);
  for (uint32_t v : active_) updatePose(v);
  if (int(active_.size()) > stats_.maxActive) stats_.maxActive = int(active_.size());
}

void Traffic::buildOcc() {
  for (auto& o : occ_) o.clear();
  for (uint32_t v : active_) {
    const VehicleState& s = states_[v];
    if (s.lane >= 0) occ_[size_t(s.lane)].push_back(Occ{s.along, v});
  }
  for (auto& o : occ_)
    if (o.size() > 1)
      std::sort(o.begin(), o.end(), [](const Occ& a, const Occ& b) { return a.along != b.along ? a.along < b.along : a.v < b.v; });
}

static bool placeMatches(const std::string& address, int kerb, bool offMap, const Place& p) {
  if (p.edgeOfTown) return offMap;
  if (offMap) return false;
  if (!p.address.empty()) return address == p.address;
  if (p.kerb >= 0) return kerb == p.kerb;
  return true;
}

void Traffic::startDue(double dayHour, double dt) {
  (void)dt;
  while (nextTrip_ < trips_.size() && trips_[nextTrip_].departHour <= dayHour)
    pending_.push_back(std::make_pair(int(nextTrip_++), timeS_));
  if (pending_.empty()) return;
  std::vector<uint32_t> tried; // one attempt per vehicle per sub-step: its earliest due trip
  std::vector<std::pair<int, double>> keep;
  for (const auto& p : pending_) {
    const Trip& t = trips_[size_t(p.first)];
    const uint32_t v = t.vehicle;
    if (v >= states_.size() || fleet_->vehicles[v].role == Role::Abandoned || fleet_->vehicles[v].onBlocks ||
        fleet_->vehicles[v].model < 0 || size_t(fleet_->vehicles[v].model) >= cfg_->models.size()) {
      ++stats_.skipped;
      continue;
    }
    if (std::find(tried.begin(), tried.end(), v) != tried.end()) { keep.push_back(p); continue; }
    const Drive& d = drive_[v];
    if (states_[v].mode != VehicleState::Mode::Parked) { // still on its last trip
      tried.push_back(v);
      if (timeS_ - p.second > kPendingMaxS) ++stats_.skipped;
      else keep.push_back(p);
      continue;
    }
    if (!placeMatches(d.address, d.kerb, d.offMap, t.from)) { ++stats_.skipped; continue; } // it never got there
    tried.push_back(v);
    int r = -1;
    if (double(active_.size()) < cfg_->traffic.maxActive) r = tryStart(p.first);
    else r = 0;
    if (r == 1) continue;
    if (r < 0 || timeS_ - p.second > kPendingMaxS) { ++stats_.skipped; continue; }
    keep.push_back(p);
  }
  pending_.swap(keep);
}

int Traffic::tryStart(int tripIdx) {
  const Trip& t = trips_[size_t(tripIdx)];
  const uint32_t v = t.vehicle;
  Drive& d = drive_[v];
  VehicleState& s = states_[v];
  const Roads& R = *roads_;
  const double jc = cfg_->traffic.junctionClearM;
  const double half = d.halfLen;

  // Where it joins the road: from its spot onto the spot's lane (or, from a
  // driveway, the lane opposite), or in at the edge of town.
  int startLane[2] = {-1, -1};
  double startAlong[2] = {0, 0};
  if (d.offMap) {
    if (edgeNode_ < 0) return -1;
    for (int li : R.nodes[size_t(edgeNode_)].lanesOut) { startLane[0] = li; break; }
    startAlong[0] = half + 1.0;
  } else if (d.kerb >= 0) {
    startLane[0] = R.kerb[size_t(d.kerb)].lane;
    startAlong[0] = R.kerb[size_t(d.kerb)].along;
  } else if (d.driveway >= 0) {
    const ParkingSpot& p = R.driveways[size_t(d.driveway)];
    startLane[0] = p.lane;
    startAlong[0] = p.along;
    if (p.lane >= 0 && R.lanes[size_t(p.lane)].twin >= 0) {
      startLane[1] = R.lanes[size_t(p.lane)].twin;
      startAlong[1] = R.lanes[size_t(startLane[1])].length - p.along;
    }
  }
  if (startLane[0] < 0) return -1;
  if (!d.offMap)
    for (int k = 0; k < 2; ++k)
      if (startLane[k] >= 0) startAlong[k] = clampAlong(R.lanes[size_t(startLane[k])], startAlong[k], half, jc);

  // Where it will park (reserved only once it really leaves).
  int destDw = -1, destSlot = 0, destKerb = -1;
  if (!t.to.edgeOfTown) {
    if (!t.to.address.empty()) {
      const int dw = drivewayOf(t.to.address);
      if (dw < 0) return -1;
      // Its own spot is free again once it leaves.
      std::vector<uint32_t> slots = drivewaySlots_;
      std::vector<int> kerbs = spotTaken_;
      if (d.driveway >= 0 && d.slot < 32) slots[size_t(d.driveway)] &= ~(1u << d.slot);
      if (d.kerb >= 0) kerbs[size_t(d.kerb)] = 0;
      chooseParking(R, slots, kerbs, dw, t.to.address == fleet_->vehicles[v].home, destDw, destSlot, destKerb);
    } else if (t.to.kerb >= 0 && size_t(t.to.kerb) < R.kerb.size()) {
      destKerb = t.to.kerb;
      if (spotTaken_[size_t(destKerb)] && spotTaken_[size_t(destKerb)] != int(v) + 1) return 0;
    } else {
      return -1;
    }
  }

  // Legs: each stop in order (the bus skips the stop it starts at), then the destination.
  const double dwell = t.purpose == Purpose::Delivery ? cfg_->traffic.busStopDwellS * kDeliveryDwellMul
                       : (t.purpose == Purpose::Bus || t.purpose == Purpose::SchoolBus) ? cfg_->traffic.busStopDwellS
                                                                                          : 0.0;
  std::vector<Leg> bestLegs;
  double bestTime = 1e300;
  int bestK = -1;
  for (int k = 0; k < 2; ++k) {
    if (startLane[k] < 0) continue;
    std::vector<Leg> legs;
    int curLane = startLane[k];
    double curAlong = startAlong[k];
    bool ok = true;
    for (size_t i = 0; i < t.stops.size() && ok; ++i) {
      if (i == 0 && t.stops[i] == t.from.address) continue;
      const int dw = drivewayOf(t.stops[i]);
      if (dw < 0) continue;
      Leg leg;
      if (!planLeg(curLane, curAlong, dw, -1, half, leg)) { ok = false; break; }
      leg.dwellS = dwell;
      curLane = leg.lanes.back();
      curAlong = leg.target;
      legs.push_back(leg);
    }
    if (!ok) continue;
    Leg last;
    if (t.to.edgeOfTown) {
      if (edgeNode_ < 0 || R.nodes[size_t(edgeNode_)].lanesIn.empty()) continue;
      const int li = R.nodes[size_t(edgeNode_)].lanesIn[0];
      last.target = R.lanes[size_t(li)].length - half - 1.0;
      if (last.target < 0) last.target = 0;
      last.lanes = route(R, curLane, curAlong, li, last.target);
      if (last.lanes.empty()) continue;
    } else if (!planLeg(curLane, curAlong, destKerb >= 0 ? -1 : destDw, destKerb, half, last)) {
      continue;
    }
    legs.push_back(last);
    double time = 0;
    double a = startAlong[k];
    for (const Leg& l : legs) { time += routeTime(l.lanes, a, l.target) + l.dwellS; a = l.target; }
    if (time < bestTime) { bestTime = time; bestLegs.swap(legs); bestK = k; }
  }
  if (bestK < 0) return -1;

  const int lane = startLane[bestK];
  const double along = startAlong[bestK];
  if (!entryClear(lane, along, half, v)) return 0;
  const int twin = R.lanes[size_t(lane)].twin;
  if (R.lanes[size_t(lane)].shared && twin >= 0 && sharedCount_[size_t(twin)] > 0) return 0;

  // Leave the spot, reserve the destination.
  if (d.driveway >= 0 && d.slot < 32) drivewaySlots_[size_t(d.driveway)] &= ~(1u << d.slot);
  if (d.kerb >= 0) spotTaken_[size_t(d.kerb)] = 0;
  if (destKerb >= 0) spotTaken_[size_t(destKerb)] = int(v) + 1;
  else if (destDw >= 0 && destSlot < 32) drivewaySlots_[size_t(destDw)] |= 1u << destSlot;
  d.destDriveway = destKerb >= 0 ? -1 : destDw;
  d.destSlot = destSlot;
  d.destKerb = destKerb;
  d.despawnAtEnd = t.to.edgeOfTown;
  d.trip = tripIdx;
  d.legs.swap(bestLegs);
  d.leg = 0;
  d.routeIdx = 0;
  d.waitS = d.stuckS = d.lineWaitS = 0;
  d.dwelling = d.stopDone = d.atLine = false;
  d.stopNode = -1;
  d.accel = 0;
  d.maxAdv = 0;
  if (R.lanes[size_t(lane)].shared) { sharedCount_[size_t(lane)] += 1; d.sharedLane = lane; }
  d.spotPos = s.pos;
  d.spotDirX = s.dirX;
  d.spotDirY = s.dirY;
  const bool fromOff = d.offMap;
  d.offMap = false;
  d.address.clear();
  d.driveway = d.kerb = -1;
  s.lane = lane;
  s.along = along;
  s.speed = 0;
  if (fromOff) {
    s.mode = VehicleState::Mode::Driving;
  } else {
    s.mode = VehicleState::Mode::Pulling;
    d.pullingIn = false;
    d.pullT = 0;
  }
  setActive(v, true);
  occ_[size_t(lane)].push_back(Occ{along, v}); // later starts this sub-step see it
  ++stats_.departed;
  updatePose(v);
  return 1;
}

bool Traffic::canEnter(uint32_t v, int node, int inLane, int outLane) {
  const Roads& R = *roads_;
  const TrafficConfig& tc = cfg_->traffic;
  Drive& d = drive_[v];
  const Lane& in = R.lanes[size_t(inLane)];
  const Lane& out = R.lanes[size_t(outLane)];
  const bool force = d.lineWaitS > kForceGoS;
  const bool box = needsBox(node);
  const bool claimShared = out.shared && d.sharedLane != outLane && d.sharedLane2 != outLane;
  // Turning round at the far end of a one-lane road needs the whole road.
  const std::vector<int>& lanes = d.legs[d.leg].lanes;
  const bool uturn = claimShared && out.twin >= 0 && d.routeIdx + 2 < lanes.size() && lanes[d.routeIdx + 2] == out.twin;

  // The one-lane bridge: nobody coming the other way.
  if (claimShared && out.twin >= 0 && sharedCount_[size_t(out.twin)] - (d.sharedLane == out.twin ? 1 : 0) > 0) return false;
  if (uturn && sharedCount_[size_t(outLane)] > 0) return false;

  // Only the first in line asks (a car that pulled out ahead of us goes first).
  for (const Occ& o : occ_[size_t(inLane)]) {
    if (o.v == v || o.along < states_[v].along || (o.along == states_[v].along && o.v < v)) continue;
    if (drive_[o.v].boxNode != node && (box || drive_[o.v].sharedLane != outLane)) return false;
  }
  if (box) {
    const Node& n = R.nodes[size_t(node)];
    const int myTurn = turnOf(in, out);
    for (int h : boxHolders_[size_t(node)]) {
      const Drive& o = drive_[size_t(h)];
      if (o.boxIn == inLane && o.boxOut == outLane) continue; // same movement: follow on
      if (o.boxOut == outLane) return false;
      if (n.control == Control::Signal) {
        const Lane& oin = R.lanes[size_t(o.boxIn)];
        const bool samePhase = (oin.street == mainStreet_[size_t(node)]) == (in.street == mainStreet_[size_t(node)]);
        if (samePhase && myTurn >= 0 && turnOf(oin, R.lanes[size_t(o.boxOut)]) >= 0) continue; // no crossing
      }
      return false;
    }
    if (stopsAt(node, in.street) && !force) {
      // Stop signs: first to stop goes first (then lower id).
      for (int u : stopQueue_[size_t(node)]) {
        if (uint32_t(u) == v) continue;
        const Drive& o = drive_[size_t(u)];
        if (o.arrivedAtS < d.arrivedAtS || (o.arrivedAtS == d.arrivedAtS && uint32_t(u) < v)) return false;
      }
      // A minor road gives way to the main road's traffic coming up to the junction.
      if (n.control == Control::StopMinor) {
        for (int li : n.lanesIn) {
          const Lane& ml = R.lanes[size_t(li)];
          if (li == inLane || stopsAt(node, ml.street)) continue;
          for (const Occ& o : occ_[size_t(li)]) {
            const Drive& od = drive_[o.v];
            if (od.boxNode == node) continue;
            const double toLine = ml.length - o.along - tc.junctionClearM - od.halfLen;
            const double spd = states_[o.v].speed;
            if (toLine > -od.halfLen && toLine < (spd * 5.0 > 20.0 ? spd * 5.0 : 20.0)) return false;
          }
        }
      }
    }
  }
  // Room past the junction to clear it.
  double need = tc.junctionClearM + 2.0 * d.halfLen + tc.minGapM;
  for (int h : boxHolders_[size_t(node)]) {
    const Drive& o = drive_[size_t(h)];
    if (o.boxOut == outLane && states_[size_t(h)].lane != outLane) need += 2.0 * o.halfLen + tc.minGapM;
  }
  if (!occ_[size_t(outLane)].empty()) {
    const Occ& first = occ_[size_t(outLane)].front();
    if (first.along - drive_[first.v].halfLen < need && !force) return false;
    if (first.along - drive_[first.v].halfLen < 2.0 * d.halfLen + tc.minGapM) return false; // never into a car
  }

  // Granted.
  if (box) {
    boxHolders_[size_t(node)].push_back(int(v));
    d.boxNode = node;
    d.boxIn = inLane;
    d.boxOut = outLane;
  }
  if (claimShared) {
    if (d.sharedLane >= 0) sharedCount_[size_t(d.sharedLane)] -= 1;
    sharedCount_[size_t(outLane)] += 1;
    d.sharedLane = outLane;
    if (uturn) {
      sharedCount_[size_t(out.twin)] += 1;
      d.sharedLane2 = out.twin;
    }
  }
  if (d.stopNode >= 0) {
    auto& q = stopQueue_[size_t(d.stopNode)];
    q.erase(std::remove(q.begin(), q.end(), int(v)), q.end());
  }
  d.stopNode = -1;
  d.stopDone = false;
  d.lineWaitS = 0;
  return true;
}

void Traffic::driveOne(uint32_t v, double dt) {
  VehicleState& s = states_[v];
  Drive& d = drive_[v];
  d.accel = 0;
  d.maxAdv = 0;
  if (s.mode == VehicleState::Mode::Pulling || d.dwelling || d.legs.empty()) return;
  const Roads& R = *roads_;
  const TrafficConfig& tc = cfg_->traffic;
  const Vehicle& veh = fleet_->vehicles[v];
  const Model& m = cfg_->models[size_t(veh.model)];
  const Leg& leg = d.legs[d.leg];
  const int L = leg.lanes[d.routeIdx];
  const Lane& lane = R.lanes[size_t(L)];
  const double a = s.along, vel = s.speed, half = d.halfLen;

  // Desired speed: the limit x driver x weather, capped by the vehicle.
  const double speedMul = lerp(1.0, tc.rainSpeedMul, clamp01(cond_.rain)) * lerp(1.0, tc.snowSpeedMul, clamp01(cond_.snow)) *
                          lerp(1.0, tc.fogSpeedMul, clamp01(cond_.fog));
  const double headMul = lerp(1.0, tc.rainHeadwayMul, clamp01(cond_.rain)) * lerp(1.0, tc.snowHeadwayMul, clamp01(cond_.snow));
  const bool patrol = d.trip >= 0 && trips_[size_t(d.trip)].purpose == Purpose::Patrol;
  double v0 = lane.speedMps * d.speedFactor * speedMul * (patrol ? kPatrolMul : 1.0);
  const double vmax = m.maxSpeedKph / 3.6 * (m.kind == Kind::Bike ? kBikeCruise : 1.0);
  if (v0 > vmax) v0 = vmax;
  if (v0 < 1.0) v0 = 1.0;
  const double T = tc.headwayS * headMul, s0 = tc.minGapM;
  const double amax = m.accel > 0.1 ? m.accel : 0.1, b = m.decel > 0.1 ? m.decel : 0.1;
  const double sqab = 2.0 * std::sqrt(amax * b);

  double inter = 0, maxAdv = 1e9;
  auto follow = [&](double gap, double vl) { // gap: my front to its rear
    double dyn = vel * T + vel * (vel - vl) / sqab;
    const double sstar = s0 + (dyn > 0 ? dyn : 0);
    const double g = gap > 0.05 ? gap : 0.05;
    const double r = sstar / g;
    if (r * r > inter) inter = r * r;
    const double adv = gap - 0.3;
    if (adv < maxAdv) maxAdv = adv > 0 ? adv : 0;
  };
  auto stopAt = [&](double dist) { // my front stops `dist` ahead
    follow(dist + s0, 0.0);
    if (dist < maxAdv) maxAdv = dist > 0 ? dist : 0;
  };

  bool atLine = false, dwellStop = false;
  int indicator = 0;
  const bool isLast = d.routeIdx + 1 >= leg.lanes.size();
  if (isLast) {
    stopAt(leg.target - a);
    if (leg.target - a < 25.0 && !d.despawnAtEnd && d.leg + 1 == d.legs.size()) indicator = 1;
  } else {
    const int N = lane.to;
    const int M = leg.lanes[d.routeIdx + 1];
    const Lane& next = R.lanes[size_t(M)];
    const Node& node = R.nodes[size_t(N)];
    const double remaining = lane.length - a;
    const double toLine = remaining - tc.junctionClearM - half;
    const int turn = turnOf(lane, next);
    // Slow for the turn, and through a blinking yellow.
    if (turn != 0 || node.control == Control::BlinkingYellow) {
      const double vt = tc.turnSpeedKph / 3.6;
      double room = remaining - half - 2.0;
      if (room < 0) room = 0;
      const double cap = std::sqrt(vt * vt + 2.0 * b * room);
      if (cap < v0) v0 = cap > 1.0 ? cap : 1.0;
    }
    if (turn != 0 && remaining < 40.0) indicator = turn;
    const bool box = needsBox(N);
    // Holding the box with someone not allowed through ahead of us (they
    // pulled out in front): hand it back and queue behind them.
    if (box && d.boxNode == N && d.boxIn == L) {
      for (const Occ& o : occ_[size_t(L)]) {
        if (o.v == v || o.along < a || (o.along == a && o.v < v)) continue;
        if (drive_[o.v].boxNode != N) {
          auto& hs = boxHolders_[size_t(N)];
          hs.erase(std::remove(hs.begin(), hs.end(), int(v)), hs.end());
          d.boxNode = d.boxIn = d.boxOut = -1;
        }
        break;
      }
    }
    const bool shared = next.shared && d.sharedLane != M && d.sharedLane2 != M;
    const bool held = (!box || d.boxNode == N) && !shared;
    if (!held) {
      bool mayAsk = true;
      if (box && node.control == Control::Signal) {
        const int light = lightFor(N, lane.street);
        if (light == 2 || (light == 1 && toLine > vel * vel / (2.0 * b))) mayAsk = false;
      } else if (box && stopsAt(N, lane.street) && !d.stopDone) {
        mayAsk = false;
        if (toLine < 1.0 && vel < 0.2) { // at the line: full stop, then dwell
          if (d.stopNode != N) {
            d.stopNode = N;
            d.arrivedAtS = timeS_;
            d.waitS = 0;
            stopQueue_[size_t(N)].push_back(int(v));
          }
          d.waitS += dt;
          dwellStop = true;
          if (d.waitS >= tc.stopDwellS) d.stopDone = true;
        }
      }
      const double askAt = vel * vel / b + vel * T + 10.0; // before it would start braking for the line
      bool granted = false;
      if (mayAsk && toLine < askAt) granted = canEnter(v, N, L, M);
      if (!granted) {
        stopAt(toLine > 0 ? toLine : 0);
        atLine = toLine < 2.0 && vel < 0.5;
      }
    }
  }
  if (atLine) d.lineWaitS += dt;

  // The vehicle ahead: on this lane, else the first one on the lanes ahead.
  {
    const std::vector<Occ>& here = occ_[size_t(L)];
    bool found = false;
    for (const Occ& o : here) {
      if (o.v == v || o.along < a || (o.along == a && o.v < v)) continue;
      follow(o.along - a - drive_[o.v].halfLen - half, states_[o.v].speed);
      found = true;
      break;
    }
    double dist = lane.length - a;
    for (size_t k = d.routeIdx + 1; !found && k < leg.lanes.size() && dist < kLookAheadM; ++k) {
      const int K = leg.lanes[k];
      for (const Occ& o : occ_[size_t(K)]) {
        if (o.v == v) continue;
        follow(dist + o.along - drive_[o.v].halfLen - half, states_[o.v].speed);
        found = true;
        break;
      }
      dist += R.lanes[size_t(K)].length;
    }
  }

  // People and the player on the road ahead.
  if (!obstacles_.empty()) {
    size_t k = d.routeIdx;
    double along = a;
    bool hit = false;
    for (double ahead = 0; ahead <= 30.0 && !hit; ahead += 2.0) {
      double at = a + ahead;
      size_t kk = d.routeIdx;
      while (kk < leg.lanes.size() && at > R.lanes[size_t(leg.lanes[kk])].length) {
        at -= R.lanes[size_t(leg.lanes[kk])].length;
        ++kk;
      }
      if (kk >= leg.lanes.size()) break;
      k = kk;
      along = at;
      const Pt p = laneAt(R.lanes[size_t(leg.lanes[k])], along);
      for (const Obstacle& o : obstacles_) {
        const double dx = o.pos.x - p.x, dy = o.pos.y - p.y;
        const double r = o.radius + m.widthM / 2.0 + 0.3;
        if (dx * dx + dy * dy < r * r) {
          follow(ahead - half - o.radius, 0.0);
          hit = true;
          break;
        }
      }
    }
    // Held up by someone standing in the road: a short honk, now and then.
    if (hit && vel < 0.5) {
      d.blockedS += dt;
      if (d.blockedS >= tc.hornAfterS && timeS_ - d.lastHornS >= tc.hornRepeatS) {
        ++s.horns;
        d.lastHornS = timeS_;
      }
    } else {
      d.blockedS = 0;
    }
  } else {
    d.blockedS = 0;
  }

  const double acc = amax * (1.0 - powi(vel / v0, int(tc.accelExponent + 0.5)) - inter);
  d.accel = acc < -kEmergencyDecel ? -kEmergencyDecel : acc;
  d.maxAdv = maxAdv;
  d.atLine = atLine;
  s.indicator = indicator;
  s.mode = dwellStop ? VehicleState::Mode::Stopped : (atLine ? VehicleState::Mode::Waiting : VehicleState::Mode::Driving);
}

void Traffic::moveOne(uint32_t v, double dt) {
  VehicleState& s = states_[v];
  Drive& d = drive_[v];
  const Roads& R = *roads_;
  if (s.mode == VehicleState::Mode::Pulling) {
    d.pullT += dt;
    if (d.pullT >= kPullS) {
      if (d.pullingIn) park(v, true);
      else s.mode = VehicleState::Mode::Driving;
    }
    return;
  }
  if (d.dwelling) {
    d.waitS -= dt;
    if (d.waitS <= 0) {
      d.dwelling = false;
      d.leg += 1;
      d.routeIdx = 0;
      s.mode = VehicleState::Mode::Driving;
    }
    return;
  }
  if (d.legs.empty()) return;

  double vNew = s.speed + d.accel * dt;
  if (vNew < 0) vNew = 0;
  double adv = vNew * dt;
  if (adv > d.maxAdv) {
    adv = d.maxAdv;
    if (vNew > adv / dt) vNew = adv / dt;
  }
  s.speed = vNew;
  s.along += adv;
  s.braking = d.accel < -0.5 || (vNew < 0.1 && s.mode != VehicleState::Mode::Driving);

  const Leg& leg = d.legs[d.leg];
  while (d.routeIdx + 1 < leg.lanes.size() && s.along > R.lanes[size_t(leg.lanes[d.routeIdx])].length) {
    const int old = leg.lanes[d.routeIdx];
    s.along -= R.lanes[size_t(old)].length;
    d.routeIdx += 1;
    if (d.sharedLane == old) {
      sharedCount_[size_t(old)] -= 1;
      d.sharedLane = d.sharedLane2;
      d.sharedLane2 = -1;
    }
  }
  s.lane = leg.lanes[d.routeIdx];
  const double len = R.lanes[size_t(s.lane)].length;
  if (s.along > len) s.along = len;

  // Out of the junction box once clear of it on the far side.
  if (d.boxNode >= 0 && s.lane != d.boxIn &&
      (s.lane != d.boxOut || s.along > cfg_->traffic.junctionClearM + d.halfLen)) {
    auto& hs = boxHolders_[size_t(d.boxNode)];
    hs.erase(std::remove(hs.begin(), hs.end(), int(v)), hs.end());
    d.boxNode = d.boxIn = d.boxOut = -1;
  }

  // Deadlock guard.
  if (s.speed < 0.1) d.stuckS += dt;
  else d.stuckS = 0;
  if (d.stuckS > stats_.maxWaitS) stats_.maxWaitS = d.stuckS;
  if (d.stuckS > kRescueS) { rescue(v); return; }

  if (d.routeIdx + 1 >= leg.lanes.size() && leg.target - s.along < 0.5 && s.speed < 0.3) finishLeg(v);
}

void Traffic::finishLeg(uint32_t v) {
  VehicleState& s = states_[v];
  Drive& d = drive_[v];
  s.speed = 0;
  d.stuckS = 0;
  if (d.leg + 1 < d.legs.size()) {
    if (d.legs[d.leg].dwellS > 0) {
      d.dwelling = true;
      d.waitS = d.legs[d.leg].dwellS;
      s.mode = VehicleState::Mode::Stopped;
    } else {
      d.leg += 1;
      d.routeIdx = 0;
    }
    return;
  }
  if (d.despawnAtEnd) { park(v, true); return; }
  // Pull into the reserved spot.
  d.spotPos = s.pos;
  d.spotDirX = s.dirX;
  d.spotDirY = s.dirY;
  spotPose(*roads_, d.destDriveway, d.destSlot, d.destKerb, d.spotPos, d.spotDirX, d.spotDirY);
  s.mode = VehicleState::Mode::Pulling;
  d.pullingIn = true;
  d.pullT = 0;
  updatePose(v);
}

void Traffic::releaseRights(uint32_t v) {
  Drive& d = drive_[v];
  if (d.boxNode >= 0) {
    auto& hs = boxHolders_[size_t(d.boxNode)];
    hs.erase(std::remove(hs.begin(), hs.end(), int(v)), hs.end());
  }
  if (d.stopNode >= 0) {
    auto& q = stopQueue_[size_t(d.stopNode)];
    q.erase(std::remove(q.begin(), q.end(), int(v)), q.end());
  }
  if (d.sharedLane >= 0) sharedCount_[size_t(d.sharedLane)] -= 1;
  if (d.sharedLane2 >= 0) sharedCount_[size_t(d.sharedLane2)] -= 1;
  d.boxNode = d.boxIn = d.boxOut = d.stopNode = d.sharedLane = d.sharedLane2 = -1;
  d.stopDone = false;
}

void Traffic::park(uint32_t v, bool arrived) {
  Drive& d = drive_[v];
  releaseRights(v);
  if (d.despawnAtEnd) {
    d.offMap = true;
    d.address.clear();
    d.driveway = d.kerb = -1;
  } else {
    d.offMap = false;
    d.address = d.trip >= 0 ? trips_[size_t(d.trip)].to.address : std::string();
    d.driveway = d.destDriveway;
    d.slot = d.destSlot;
    d.kerb = d.destKerb;
  }
  d.legs.clear();
  d.leg = d.routeIdx = 0;
  d.trip = -1;
  d.dwelling = d.pullingIn = false;
  d.stuckS = d.lineWaitS = 0;
  setActive(v, false);
  parkedPose(v);
  if (arrived) ++stats_.arrived;
}

void Traffic::rescue(uint32_t v) {
  ++stats_.rescued;
  park(v, false);
}

// ---------------------------------------------------------------- what the game draws

void Traffic::updatePose(uint32_t v) {
  VehicleState& s = states_[v];
  const Drive& d = drive_[v];
  const Roads& R = *roads_;
  const TrafficConfig& tc = cfg_->traffic;
  if (s.mode == VehicleState::Mode::Parked || s.lane < 0) return;
  const Lane& lane = R.lanes[size_t(s.lane)];

  // On the lane, with corners rounded through the junction (quadratic Bezier
  // from kBlendM before the node to kBlendM after it).
  double dx, dy;
  Pt p = laneAt(lane, s.along, &dx, &dy);
  if (!d.legs.empty() && s.mode != VehicleState::Mode::Pulling) {
    const Leg& leg = d.legs[d.leg];
    int in = -1, out = -1;
    double t = 0;
    if (d.routeIdx + 1 < leg.lanes.size()) {
      const Lane& nl = R.lanes[size_t(leg.lanes[d.routeIdx + 1])];
      const double r = std::min(kBlendM, std::min(lane.length, nl.length) / 4.0);
      if (s.along > lane.length - r) { in = s.lane; out = leg.lanes[d.routeIdx + 1]; t = (s.along - (lane.length - r)) / (2.0 * r); }
    }
    if (in < 0 && d.routeIdx > 0) {
      const Lane& pl = R.lanes[size_t(leg.lanes[d.routeIdx - 1])];
      const double r = std::min(kBlendM, std::min(lane.length, pl.length) / 4.0);
      if (s.along < r) { in = leg.lanes[d.routeIdx - 1]; out = s.lane; t = 0.5 + s.along / (2.0 * r); }
    }
    if (in >= 0) {
      const Lane& li = R.lanes[size_t(in)];
      const Lane& lo = R.lanes[size_t(out)];
      const double r = std::min(kBlendM, std::min(li.length, lo.length) / 4.0);
      double d1x, d1y, d2x, d2y;
      const Pt p0 = laneAt(li, li.length - r);
      const Pt e = laneAt(li, li.length, &d1x, &d1y);
      const Pt st = laneAt(lo, 0.0, &d2x, &d2y);
      const Pt p2 = laneAt(lo, r);
      Pt p1;
      const double cr = d1x * d2y - d1y * d2x;
      if (cr > 0.15 || cr < -0.15) {
        double w = ((st.x - e.x) * d2y - (st.y - e.y) * d2x) / cr;
        if (w > r) w = r;
        if (w < -r) w = -r;
        p1.x = e.x + d1x * w;
        p1.y = e.y + d1y * w;
      } else {
        p1.x = (e.x + st.x) / 2.0;
        p1.y = (e.y + st.y) / 2.0;
      }
      p1.z = (e.z + st.z) / 2.0;
      const double u = 1.0 - t;
      p.x = u * u * p0.x + 2.0 * u * t * p1.x + t * t * p2.x;
      p.y = u * u * p0.y + 2.0 * u * t * p1.y + t * t * p2.y;
      p.z = u * u * p0.z + 2.0 * u * t * p1.z + t * t * p2.z;
      double tx = 2.0 * u * (p1.x - p0.x) + 2.0 * t * (p2.x - p1.x);
      double ty = 2.0 * u * (p1.y - p0.y) + 2.0 * t * (p2.y - p1.y);
      const double tl = std::sqrt(tx * tx + ty * ty);
      if (tl > 1e-6) { dx = tx / tl; dy = ty / tl; }
    }
  }
  // Slope.
  const double a0 = s.along > 0.5 ? s.along - 0.5 : 0.0, a1 = s.along + 0.5 < lane.length ? s.along + 0.5 : lane.length;
  double slope = a1 > a0 ? (laneAt(lane, a1).z - laneAt(lane, a0).z) / (a1 - a0) : 0.0;
  double hx = dx, hy = dy;

  if (s.mode == VehicleState::Mode::Pulling) {
    double t = d.pullT / kPullS;
    t = clamp01(t);
    t = t * t * (3.0 - 2.0 * t);
    if (d.pullingIn) t = 1.0 - t; // lane -> spot
    // t = 0 at the spot, 1 on the lane.
    p.x = lerp(d.spotPos.x, p.x, t);
    p.y = lerp(d.spotPos.y, p.y, t);
    p.z = lerp(d.spotPos.z, p.z, t);
    hx = lerp(d.spotDirX, dx, t);
    hy = lerp(d.spotDirY, dy, t);
    const double hl = std::sqrt(hx * hx + hy * hy);
    if (hl > 1e-6) { hx /= hl; hy /= hl; } else { hx = dx; hy = dy; }
    slope *= t;
    s.indicator = d.pullingIn ? 1 : -1;
    s.braking = d.pullingIn;
  }
  const double n = std::sqrt(1.0 + slope * slope);
  s.pos = p;
  s.dirX = hx / n;
  s.dirY = hy / n;
  s.dirZ = slope / n;
  s.headlights = cond_.night > tc.headlightsNight;
  s.wipers = cond_.rain > 0.1 || cond_.snow > 0.1;
}

} // namespace ihveh
