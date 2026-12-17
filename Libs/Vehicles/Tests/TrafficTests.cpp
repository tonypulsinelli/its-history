// Libs/Vehicles traffic tests: roads, routes, trip planning and a whole day of
// traffic on Town's real roads. Plain asserts, no framework (like the other libs).
#include "ItsHistoryVehicles/Traffic.h"

#include "../Private/VehJson.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

using namespace ihveh;

static int failures = 0, checks = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    ++checks;                                                           \
    if (!(cond)) {                                                      \
      ++failures;                                                       \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);       \
    }                                                                   \
  } while (0)

static std::string readFile(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}
static const std::string& roadsJson() { static std::string s = readFile(std::string(IHV_DATA_DIR) + "/Town/roads.json"); return s; }
static const std::string& lotsJson() { static std::string s = readFile(std::string(IHV_DATA_DIR) + "/Town/lots.json"); return s; }

static const Roads& town_roads() {
  static Roads r;
  static bool loaded = false;
  if (!loaded) {
    std::string err;
    const Config c = defaultConfig();
    RoadsOptions o;
    o.kerbSpotM = c.traffic.kerbSpotM;
    o.kerbSpotJunctionGapM = c.traffic.kerbSpotJunctionGapM;
    o.drivewayOffsetM = c.traffic.drivewayOffsetM;
    if (!loadRoads(roadsJson(), lotsJson(), o, r, err)) std::printf("loadRoads: %s\n", err.c_str());
    loaded = true;
  }
  return r;
}

// Houses occupied by hashed households, every other lot a workplace.
static Town syntheticTown(uint64_t seed) {
  Town t;
  t.worldSeed = seed;
  t.year = 40;
  json::Value root;
  std::string err;
  if (!json::parse(lotsJson(), root, err) || !root.get("lots")) return t;
  const json::Value& lots = *root.get("lots");
  for (size_t i = 0; i < lots.items.size(); ++i) {
    const json::Value& l = lots.items[i];
    const uint64_t h = hash(seed, 0x10f5, uint64_t(i));
    const std::string kind = l.get("kind")->s;
    if (kind == "House") {
      Home home;
      home.address = l.get("address")->s;
      home.building = i + 1;
      home.district = l.get("district") ? l.get("district")->s : "";
      home.wear = unit(hash(h, 1)) * 70.0;
      if (unit(hash(h, 2)) < 0.85) {
        home.household = i + 1;
        home.drivers = 1 + int(unit(hash(h, 3)) * 2.6);
        home.children = unit(hash(h, 4)) < 0.4 ? 1 + int(unit(hash(h, 5)) * 3.0) : 0;
        home.wealth01 = unit(hash(h, 6));
        t.population += home.drivers + home.children;
        t.pupils += home.children;
      }
      t.homes.push_back(home);
    } else {
      Workplace w;
      w.address = l.get("address")->s;
      w.building = i + 1;
      w.kind = kind;
      w.open = true;
      w.workers = kind == "Shop" ? 3 : kind == "Workplace" ? 10 : kind == "School" ? 12 : 2;
      t.workplaces.push_back(w);
    }
  }
  return t;
}

static void testLanes() {
  const Roads& r = town_roads();
  CHECK(!r.empty());
  json::Value root;
  std::string err;
  CHECK(json::parse(roadsJson(), root, err));
  std::set<int> drivable, paths;
  for (const auto& e : root.get("edges")->items) {
    const bool ped = e.get("pedestrianOnly")->b || e.get("class")->s == "path";
    (ped ? paths : drivable).insert(int(e.get("id")->n));
  }
  CHECK(!paths.empty());
  for (int e : drivable) {
    int n = 0;
    for (const Lane& l : r.lanes) n += l.edge == e ? 1 : 0;
    CHECK(n == 2);
  }
  for (const Lane& l : r.lanes) {
    CHECK(paths.count(l.edge) == 0);
    CHECK(l.twin >= 0 && r.lanes[size_t(l.twin)].twin == int(&l - &r.lanes[0]));
    CHECK(l.length > 10.0 && l.speedMps > 1.0);
    CHECK(l.pts.size() >= 2 && l.cum.size() == l.pts.size());
  }
  // The Iron Bridge (single_lane_yield) is one shared lane each way on the centre line.
  int bridge = 0;
  for (const Lane& l : r.lanes)
    if (l.roadClass == "bridge") {
      ++bridge;
      CHECK(l.shared);
      const Lane& t = r.lanes[size_t(l.twin)];
      CHECK(std::fabs(l.pts.front().x - t.pts.back().x) < 1e-6 && std::fabs(l.pts.front().y - t.pts.back().y) < 1e-6);
    }
  CHECK(bridge == 2);
  // Two-lane roads: right-hand traffic, the lane is right of the centre line.
  for (const Lane& l : r.lanes) {
    if (l.shared) continue;
    const Lane& t = r.lanes[size_t(l.twin)];
    double dx, dy;
    const Pt p = laneAt(l, l.length / 2, &dx, &dy);
    const Pt q = laneAt(t, t.length / 2);
    CHECK((q.x - p.x) * dy - (q.y - p.y) * dx < 0); // the twin is on our left
  }
  // Controls.
  int signals = 0, allWay = 0, minor = 0, blink = 0;
  for (const Node& n : r.nodes) {
    signals += n.control == Control::Signal;
    allWay += n.control == Control::StopAllWay;
    minor += n.control == Control::StopMinor;
    blink += n.control == Control::BlinkingYellow;
  }
  CHECK(signals >= 1 && allWay >= 1 && minor >= 1 && blink >= 1);
  // Parking: kerb spots only on classes with parking, away from nodes; a spot per lot.
  CHECK(!r.kerb.empty());
  for (const ParkingSpot& s : r.kerb) {
    const Lane& l = r.lanes[size_t(s.lane)];
    CHECK(l.roadClass == "arterial" || l.roadClass == "downtown" || l.roadClass == "residential" || l.roadClass == "flats");
    CHECK(s.along >= 12.0 && s.along <= l.length - 12.0);
  }
  CHECK(r.driveways.size() == 277);
  for (const ParkingSpot& s : r.driveways) {
    CHECK(!s.address.empty() && s.lane >= 0 && s.driveway);
    LaneSnap snap = snapToLane(r, s.pos.x, s.pos.y);
    CHECK(snap.lane >= 0 && snap.dist < 25.0);
  }
}

static void testRoutes() {
  const Roads& r = town_roads();
  // Every lot's spot reaches every other (the drivable network is connected).
  int unreachable = 0;
  for (size_t i = 0; i < r.driveways.size(); ++i)
    for (size_t j = 0; j < r.driveways.size(); ++j) {
      if (i == j) continue;
      const ParkingSpot& a = r.driveways[i];
      const ParkingSpot& b = r.driveways[j];
      std::vector<int> path = route(r, a.lane, a.along, b.lane, b.along);
      if (path.empty()) { ++unreachable; continue; }
      if (i % 17 == 0 && j % 13 == 0) {
        CHECK(path.front() == a.lane && path.back() == b.lane);
        for (size_t k = 0; k + 1 < path.size(); ++k) {
          const Lane& x = r.lanes[size_t(path[k])];
          CHECK(x.to == r.lanes[size_t(path[k + 1])].from);
          // No U-turn onto the twin except at a dead end.
          if (path[k + 1] == x.twin) CHECK(r.nodes[size_t(x.to)].lanesOut.size() == 1);
        }
      }
    }
  CHECK(unreachable == 0);
  // Same lane, ahead: just that lane. Behind: a loop that comes back to it.
  const Lane& l0 = r.lanes[0];
  CHECK(route(r, 0, 10.0, 0, l0.length - 10.0).size() == 1);
  std::vector<int> back = route(r, 0, l0.length - 10.0, 0, 10.0);
  CHECK(back.size() >= 2 && back.front() == 0 && back.back() == 0);
}

static int countIn(const std::vector<Trip>& t, double from, double to, bool bikes, const Config& c, const Fleet& f) {
  int n = 0;
  for (const Trip& x : t) {
    if (x.departHour < from || x.departHour >= to || x.purpose == Purpose::Return) continue;
    const bool bike = c.models[size_t(f.vehicles[x.vehicle].model)].kind == Kind::Bike;
    if (bike == bikes) ++n;
  }
  return n;
}

static void testTrips() {
  const Config c = defaultConfig();
  const Roads& r = town_roads();
  const Town town = syntheticTown(1);
  const Fleet fleet = buildFleet(c, town);
  CHECK(!fleet.vehicles.empty());
  Conditions spring;
  const std::vector<Trip> a = planTrips(c, r, town, fleet, 0, spring);
  const std::vector<Trip> b = planTrips(c, r, town, fleet, 0, spring);
  CHECK(!a.empty());
  CHECK(a.size() == b.size());
  bool same = a.size() == b.size();
  for (size_t i = 0; same && i < a.size(); ++i)
    same = a[i].vehicle == b[i].vehicle && a[i].departHour == b[i].departHour && a[i].purpose == b[i].purpose &&
           a[i].to.address == b[i].to.address && a[i].stops == b[i].stops;
  CHECK(same);
  for (size_t i = 1; i < a.size(); ++i)
    CHECK(a[i - 1].departHour < a[i].departHour || (a[i - 1].departHour == a[i].departHour && a[i - 1].vehicle <= a[i].vehicle));
  // Another day plans differently.
  const std::vector<Trip> other = planTrips(c, r, town, fleet, 1, spring);
  bool differs = other.size() != a.size();
  for (size_t i = 0; !differs && i < a.size(); ++i) differs = other[i].departHour != a[i].departHour;
  CHECK(differs);
  // Rush hour beats the small hours.
  CHECK(countIn(a, 3, 4, false, c, fleet) < countIn(a, 8, 9, false, c, fleet));
  CHECK(countIn(a, 8, 9, false, c, fleet) > 5);
  // Abandoned cars never move; every trip's vehicle and places exist.
  for (const Trip& t : a) {
    CHECK(t.vehicle < fleet.vehicles.size());
    CHECK(fleet.vehicles[t.vehicle].role != Role::Abandoned);
    CHECK(t.from.edgeOfTown || !t.from.address.empty());
  }
  // Each purpose that the town has shows up.
  int purposes[int(Purpose::Count)] = {};
  for (const Trip& t : a) purposes[int(t.purpose)] += 1;
  CHECK(purposes[int(Purpose::Commute)] > 0);
  CHECK(purposes[int(Purpose::Errand)] + purposes[int(Purpose::Leisure)] > 0);
  CHECK(purposes[int(Purpose::Return)] > 0);
  if (fleet.count(Role::TownBus)) CHECK(purposes[int(Purpose::Bus)] > 0);
  if (fleet.count(Role::Visitor)) CHECK(purposes[int(Purpose::Visitor)] > 0);
  if (fleet.count(Role::Delivery)) CHECK(purposes[int(Purpose::Delivery)] > 0);
  // Bikes: summer yes, winter hardly.
  Conditions summer, winter;
  summer.season = 1;
  winter.season = 3;
  int bikesSummer = 0, bikesWinter = 0;
  for (int day = 0; day < 4; ++day) {
    const std::vector<Trip> s = planTrips(c, r, town, fleet, day, summer);
    const std::vector<Trip> w = planTrips(c, r, town, fleet, day, winter);
    bikesSummer += countIn(s, 0, 24, true, c, fleet);
    bikesWinter += countIn(w, 0, 24, true, c, fleet);
  }
  CHECK(bikesSummer > 0);
  CHECK(bikesWinter < bikesSummer / 4 + 1);
  // Snow cuts trips.
  Conditions snow = winter;
  snow.snow = 1.0;
  CHECK(countIn(planTrips(c, r, town, fleet, 0, snow), 0, 24, false, c, fleet) <
        countIn(planTrips(c, r, town, fleet, 0, winter), 0, 24, false, c, fleet));
  // The bus loop: several stops, all real addresses.
  const std::vector<std::string> loop = busLoop(r);
  CHECK(loop.size() >= 6 && loop.size() <= 10);
}

struct DayResult {
  uint64_t digest = 0;
  TrafficStats stats;
  int moving = 0;
  int overlaps = 0;
  int bridgeBoth = 0;
  int drivingSeen = 0;
  int bridgeUsed = 0;    // samples with someone on the bridge
  int closeCalls = 0;    // two moving vehicles on different lanes overlapping in 2D
};

static DayResult runDay(int64_t day, const Conditions& base, double demand = 1.0) {
  DayResult res;
  Config c = defaultConfig();
  for (double& h : c.traffic.hourly) h *= demand;
  c.traffic.visitorsPerHour *= demand;
  const Roads& r = town_roads();
  const Town town = syntheticTown(1);
  const Fleet fleet = buildFleet(c, town);
  Conditions cond = base;
  const std::vector<Trip> trips = planTrips(c, r, town, fleet, day, cond);
  Traffic tr;
  tr.reset(c, r, fleet, trips, 5.0, cond);
  int bridgeLane = -1;
  for (size_t i = 0; i < r.lanes.size(); ++i)
    if (r.lanes[i].roadClass == "bridge") { bridgeLane = int(i); break; }
  std::vector<std::vector<std::pair<double, uint32_t>>> onLane(r.lanes.size());
  for (int sec = 0; sec < 24 * 3600; ++sec) {
    const double hour = 5.0 + sec / 3600.0;
    const double clock = hour >= 24.0 ? hour - 24.0 : hour;
    cond.night = (clock < 6.5 || clock > 19.5) ? 1.0 : 0.0;
    tr.setConditions(cond);
    tr.step(1.0, clock);
    if (sec % 600 == 599) res.digest = hash(res.digest, tr.digest());
    if (sec % 5) continue;
    // No two vehicles on one lane closer than their half-lengths.
    for (auto& v : onLane) v.clear();
    for (const VehicleState& s : tr.states()) {
      if (s.mode == VehicleState::Mode::Parked) { CHECK(s.lane == -1); continue; }
      if (s.mode == VehicleState::Mode::Driving) ++res.drivingSeen;
      if (s.lane >= 0) onLane[size_t(s.lane)].push_back(std::make_pair(s.along, s.vehicle));
    }
    for (auto& v : onLane) {
      std::sort(v.begin(), v.end());
      for (size_t k = 1; k < v.size(); ++k) {
        const double la = c.models[size_t(fleet.vehicles[v[k - 1].second].model)].lengthM;
        const double lb = c.models[size_t(fleet.vehicles[v[k].second].model)].lengthM;
        if (v[k].first - v[k - 1].first < (la + lb) / 2.0 - 0.01) ++res.overlaps;
      }
    }
    if (bridgeLane >= 0 && !onLane[size_t(bridgeLane)].empty() && !onLane[size_t(r.lanes[size_t(bridgeLane)].twin)].empty())
      ++res.bridgeBoth;
    if (bridgeLane >= 0 && (!onLane[size_t(bridgeLane)].empty() || !onLane[size_t(r.lanes[size_t(bridgeLane)].twin)].empty()))
      ++res.bridgeUsed;
    // Footprints of vehicles on different lanes (junctions, U-turns): an
    // oriented-box overlap test, shrunk a little for the rounded corners.
    const std::vector<VehicleState>& st = tr.states();
    for (size_t i = 0; i < st.size(); ++i) {
      const VehicleState& a = st[i];
      if (a.mode == VehicleState::Mode::Parked || a.mode == VehicleState::Mode::Pulling) continue;
      for (size_t j = i + 1; j < st.size(); ++j) {
        const VehicleState& b = st[j];
        if (b.mode == VehicleState::Mode::Parked || b.mode == VehicleState::Mode::Pulling || a.lane == b.lane) continue;
        const Model& ma = c.models[size_t(fleet.vehicles[i].model)];
        const Model& mb = c.models[size_t(fleet.vehicles[j].model)];
        const double dx = b.pos.x - a.pos.x, dy = b.pos.y - a.pos.y;
        if (dx * dx + dy * dy > 100.0) continue;
        // Separating axis test on the four box axes.
        const double ax[4][2] = {{a.dirX, a.dirY}, {-a.dirY, a.dirX}, {b.dirX, b.dirY}, {-b.dirY, b.dirX}};
        bool apart = false;
        for (int k = 0; k < 4 && !apart; ++k) {
          const double nx = ax[k][0], ny = ax[k][1];
          const double nl = std::sqrt(nx * nx + ny * ny);
          const double ux = nx / nl, uy = ny / nl;
          auto extent = [&](const VehicleState& s, const Model& m) {
            const double fx = s.dirX, fy = s.dirY, fl = std::sqrt(fx * fx + fy * fy);
            const double along = std::fabs((fx * ux + fy * uy) / fl), side = std::fabs((-fy * ux + fx * uy) / fl);
            return 0.45 * m.lengthM * along + 0.45 * m.widthM * side;
          };
          if (std::fabs(dx * ux + dy * uy) > extent(a, ma) + extent(b, mb)) apart = true;
        }
        if (!apart) ++res.closeCalls;
      }
    }
  }
  res.stats = tr.stats();
  res.moving = tr.movingCount();
  return res;
}

static void testDay() {
  Conditions spring;
  const DayResult a = runDay(0, spring);
  std::printf("day: departed %d arrived %d skipped %d rescued %d moving %d maxActive %d maxWait %.1fs digest %016llx\n",
              a.stats.departed, a.stats.arrived, a.stats.skipped, a.stats.rescued, a.moving, a.stats.maxActive,
              a.stats.maxWaitS, (unsigned long long)a.digest);
  CHECK(a.stats.departed > 100);
  CHECK(a.drivingSeen > 0);
  CHECK(a.overlaps == 0);
  CHECK(a.bridgeBoth == 0);
  CHECK(a.bridgeUsed > 0);
  std::printf("day: bridge busy %d samples, close calls %d\n", a.bridgeUsed, a.closeCalls);
  CHECK(a.closeCalls == 0);
  CHECK(a.stats.rescued == 0);
  CHECK(a.stats.maxWaitS < 180.0);
  CHECK(a.stats.departed == a.stats.arrived + a.stats.rescued + a.moving);
  CHECK(a.stats.maxActive <= int(defaultConfig().traffic.maxActive));
  CHECK(a.stats.skipped * 10 < a.stats.departed); // nearly every trip runs
  const DayResult b = runDay(0, spring);
  CHECK(a.digest == b.digest);
  // A snowy winter day: still sane.
  Conditions snow;
  snow.season = 3;
  snow.snow = 0.8;
  const DayResult w = runDay(3, snow);
  CHECK(w.overlaps == 0 && w.bridgeBoth == 0 && w.stats.rescued == 0);
  CHECK(w.stats.departed < a.stats.departed);
  // Rush hour every hour: crowded, but nobody gridlocks or overlaps.
  const DayResult busy = runDay(1, spring, 4.0);
  std::printf("busy day: departed %d rescued %d maxActive %d maxWait %.1fs close calls %d\n", busy.stats.departed,
              busy.stats.rescued, busy.stats.maxActive, busy.stats.maxWaitS, busy.closeCalls);
  CHECK(busy.stats.departed > 2 * a.stats.departed);
  CHECK(busy.overlaps == 0 && busy.bridgeBoth == 0 && busy.closeCalls == 0);
  CHECK(busy.stats.rescued == 0);
}

static void testObstacle() {
  // A pedestrian standing on a lane: the first car to come along stops short of them.
  const Config c = defaultConfig();
  const Roads& r = town_roads();
  const Town town = syntheticTown(1);
  const Fleet fleet = buildFleet(c, town);
  Conditions cond;
  const std::vector<Trip> trips = planTrips(c, r, town, fleet, 0, cond);
  Traffic tr;
  tr.reset(c, r, fleet, trips, 7.5, cond);
  // Run until something is driving, then drop a person 15 m in front of it.
  int target = -1;
  for (int i = 0; i < 3600 && target < 0; ++i) {
    tr.step(1.0, 7.5 + i / 3600.0);
    for (const VehicleState& s : tr.states())
      if (s.mode == VehicleState::Mode::Driving && s.speed > 3.0 && s.lane >= 0 &&
          s.along + 25.0 < r.lanes[size_t(s.lane)].length) { target = int(s.vehicle); break; }
  }
  CHECK(target >= 0);
  if (target < 0) return;
  const VehicleState s0 = tr.states()[size_t(target)];
  Obstacle o;
  o.pos = laneAt(r.lanes[size_t(s0.lane)], s0.along + 20.0);
  tr.setObstacles({o});
  double minDist = 1e9;
  for (int i = 0; i < 200; ++i) {
    tr.step(0.1, 8.0);
    const VehicleState& s = tr.states()[size_t(target)];
    const double dx = s.pos.x - o.pos.x, dy = s.pos.y - o.pos.y;
    minDist = std::min(minDist, std::sqrt(dx * dx + dy * dy));
  }
  CHECK(minDist > 1.5);
  CHECK(tr.states()[size_t(target)].speed < 0.2);
  // 20 s held up: one honk after hornAfterS; then wait hornRepeatS for another.
  const uint32_t h0 = tr.states()[size_t(target)].horns;
  CHECK(h0 >= 1);
  for (int i = 0; i < 300; ++i) tr.step(0.1, 8.0);
  const uint32_t h1 = tr.states()[size_t(target)].horns;
  CHECK(h1 >= h0 && h1 <= h0 + 2);
}

// NPC life's drives replace the guessed trips of the homes it speaks for.
static void testNpcDrives() {
  const Config c = defaultConfig();
  const Roads& r = town_roads();
  const Town town = syntheticTown(1);
  const Fleet fleet = buildFleet(c, town);
  Conditions spring;
  const std::vector<Trip> planned = planTrips(c, r, town, fleet, 0, spring);
  // A home with a car and a bike.
  std::string home;
  for (const Home& h : town.homes) {
    int cars = 0, bikes = 0;
    for (const Vehicle& v : fleet.vehicles)
      if (v.role == Role::Household && v.home == h.address) (c.models[size_t(v.model)].kind == Kind::Bike ? bikes : cars)++;
    if (cars >= 1 && bikes >= 1) { home = h.address; break; }
  }
  CHECK(!home.empty());
  std::string work, shop, school;
  for (const Workplace& w : town.workplaces) {
    if (w.kind == "Workplace" && work.empty()) work = w.address;
    if (w.kind == "Shop" && shop.empty()) shop = w.address;
    if (w.kind == "School" && school.empty()) school = w.address;
  }
  CHECK(!work.empty() && !shop.empty() && !school.empty());
  std::vector<NpcDrive> drives;
  auto add = [&](uint64_t person, const std::string& f, const std::string& t, double hour, bool bike) {
    NpcDrive d;
    d.person = person;
    d.from = f;
    d.to = t;
    d.departHour = hour;
    d.bike = bike;
    d.purpose = bike ? Purpose::School : Purpose::Commute;
    drives.push_back(d);
  };
  add(7, home, work, 8.5, false);
  add(7, shop, home, 17.25, false);              // walked work -> shop: the car is still at work
  add(7, home, "Nowhere In Particular", 19.0, false); // no such lot: dropped
  add(9, home, school, 7.5, true);
  add(9, school, home, 15.25, true);
  const std::vector<Trip> merged = mergeNpcDrives(c, r, fleet, planned, drives);
  int npc = 0, guessedHere = 0;
  for (const Trip& t : merged) {
    const Vehicle& v = fleet.vehicles[t.vehicle];
    if (t.person) {
      ++npc;
      CHECK(v.home == home);
      CHECK((c.models[size_t(v.model)].kind == Kind::Bike) == (t.person == 9));
    } else if (v.role == Role::Household && v.home == home) {
      ++guessedHere;
    }
  }
  CHECK(npc == 4);
  CHECK(guessedHere == 0);
  for (const Trip& t : merged)
    if (t.person == 7 && t.departHour == 17.25) CHECK(t.from.address == work && t.to.address == home);
  size_t others = 0;
  for (const Trip& t : planned)
    if (!(fleet.vehicles[t.vehicle].role == Role::Household && fleet.vehicles[t.vehicle].home == home)) ++others;
  CHECK(merged.size() == others + 4);
  for (size_t i = 1; i < merged.size(); ++i)
    CHECK(merged[i - 1].departHour < merged[i].departHour ||
          (merged[i - 1].departHour == merged[i].departHour && merged[i - 1].vehicle <= merged[i].vehicle));
  // They really drive: the day runs and the NPC trips all arrive.
  Traffic tr;
  tr.reset(c, r, fleet, merged, 5.0, spring);
  for (int sec = 0; sec < 24 * 3600; ++sec) {
    const double hour = 5.0 + sec / 3600.0;
    tr.step(1.0, hour >= 24.0 ? hour - 24.0 : hour);
  }
  CHECK(tr.stats().rescued == 0);
  CHECK(tr.stats().skipped * 10 < tr.stats().departed);
  CHECK(tr.stats().departed == tr.stats().arrived + tr.movingCount());
}

int main(int argc, char** argv) {
  const char* filter = argc > 1 ? argv[1] : "";
  struct { const char* name; void (*fn)(); } tests[] = {
      {"lanes", testLanes}, {"routes", testRoutes}, {"trips", testTrips}, {"day", testDay}, {"obstacle", testObstacle}, {"npc", testNpcDrives},
  };
  for (auto& t : tests) {
    if (*filter && !std::strstr(t.name, filter)) continue;
    t.fn();
  }
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
