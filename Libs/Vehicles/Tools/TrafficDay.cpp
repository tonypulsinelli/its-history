// IT'S HISTORY (a game by Apoth/TP) - Vehicles and traffic library.
//   ihv_traffic_day [--day D] [--rain R] [--snow S] [--demand X] [--quiet]
// Plans and drives one played day (season = day % 4) on Town's real roads and
// lots with a synthetic town (houses occupied by hashed households, every
// other lot a workplace), from 5:00 to 5:00 the next morning, and prints the
// moving vehicles per hour, trips by purpose, arrivals, the longest wait and
// the state digest (same on every compiler).
#include "ItsHistoryVehicles/Traffic.h"

#include "../Private/VehJson.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

using namespace ihveh;

static bool readFile(const std::string& path, std::string& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

// A plausible town over lots.json: 85% of houses lived in.
static Town syntheticTown(const std::string& lotsJson, uint64_t seed) {
  Town t;
  t.worldSeed = seed;
  t.year = 40;
  json::Value root;
  std::string err;
  if (!json::parse(lotsJson, root, err)) return t;
  const json::Value* lots = root.get("lots");
  if (!lots) return t;
  double wear = 0;
  int n = 0;
  for (size_t i = 0; i < lots->items.size(); ++i) {
    const json::Value& l = lots->items[i];
    const json::Value* a = l.get("address");
    const json::Value* k = l.get("kind");
    const json::Value* d = l.get("district");
    if (!a || !k) continue;
    const uint64_t h = hash(seed, 0x10f5, uint64_t(i));
    if (k->s == "House") {
      Home home;
      home.address = a->s;
      home.building = i + 1;
      home.generation = 0;
      home.district = d ? d->s : "";
      home.wear = unit(hash(h, 1)) * 70.0;
      if (unit(hash(h, 2)) < 0.85) {
        home.household = i + 1;
        home.drivers = 1 + int(unit(hash(h, 3)) * 2.6);
        home.children = unit(hash(h, 4)) < 0.4 ? 1 + int(unit(hash(h, 5)) * 3.0) : 0;
        home.wealth01 = unit(hash(h, 6));
        t.population += home.drivers + home.children;
        t.pupils += home.children;
      }
      wear += home.wear;
      ++n;
      t.homes.push_back(home);
    } else {
      Workplace w;
      w.address = a->s;
      w.building = i + 1;
      w.kind = k->s;
      w.open = unit(hash(h, 7)) < 0.9 || w.kind != "Shop";
      w.workers = w.kind == "Shop" ? 1 + int(unit(hash(h, 8)) * 5.0)
                  : w.kind == "Workplace" ? 5 + int(unit(hash(h, 8)) * 15.0)
                  : w.kind == "School" ? 12 : w.kind == "TownHall" ? 6 : 1;
      t.workplaces.push_back(w);
    }
  }
  t.meanWear = n ? wear / n : 0.0;
  return t;
}

int main(int argc, char** argv) {
  int64_t day = 0;
  bool quiet = false;
  double demand = 1.0; // stress: multiplies the hourly demand and visitors
  Conditions cond;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--day" && i + 1 < argc) day = std::atoll(argv[++i]);
    else if (a == "--rain" && i + 1 < argc) cond.rain = std::atof(argv[++i]);
    else if (a == "--snow" && i + 1 < argc) cond.snow = std::atof(argv[++i]);
    else if (a == "--demand" && i + 1 < argc) demand = std::atof(argv[++i]);
    else if (a == "--quiet") quiet = true;
    else { std::fprintf(stderr, "usage: ihv_traffic_day [--day D] [--rain R] [--snow S] [--demand X] [--quiet]\n"); return 2; }
  }
  cond.season = int(((day % 4) + 4) % 4);

  const std::string data = IHV_DATA_DIR;
  Config c = defaultConfig();
  std::string text, err;
  if (readFile(data + "/Vehicles/vehicles.json", text) && !loadConfig(text, c, err)) {
    std::fprintf(stderr, "vehicles.json: %s\n", err.c_str());
    return 1;
  }
  for (double& h : c.traffic.hourly) h *= demand;
  c.traffic.visitorsPerHour *= demand;
  std::string roadsJson, lotsJson;
  if (!readFile(data + "/Town/roads.json", roadsJson) || !readFile(data + "/Town/lots.json", lotsJson)) {
    std::fprintf(stderr, "can't read Data/Town roads.json / lots.json\n");
    return 1;
  }
  RoadsOptions opt;
  opt.kerbSpotM = c.traffic.kerbSpotM;
  opt.kerbSpotJunctionGapM = c.traffic.kerbSpotJunctionGapM;
  opt.drivewayOffsetM = c.traffic.drivewayOffsetM;
  Roads roads;
  if (!loadRoads(roadsJson, lotsJson, opt, roads, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }

  const Town town = syntheticTown(lotsJson, 1);
  const Fleet fleet = buildFleet(c, town);
  const std::vector<Trip> trips = planTrips(c, roads, town, fleet, day, cond);

  int byPurpose[int(Purpose::Count)] = {};
  for (const Trip& t : trips) byPurpose[int(t.purpose)] += 1;

  Traffic tr;
  const double start = 5.0;
  tr.reset(c, roads, fleet, trips, start, cond);
  double movingSum[24] = {};
  int movingMax[24] = {};
  uint64_t dg = 0; // digests every 10 minutes, folded: covers the moving traffic, not just the night
  for (int sec = 0; sec < 24 * 3600; ++sec) {
    const double hour = start + sec / 3600.0;
    const double clock = hour >= 24.0 ? hour - 24.0 : hour;
    if (sec % 600 == 0) {
      cond.night = (clock < 6.5 || clock > 19.5) ? 1.0 : 0.0;
      tr.setConditions(cond);
    }
    tr.step(1.0, clock);
    if (sec % 600 == 599) dg = hash(dg, tr.digest());
    const int hr = int(clock);
    movingSum[hr] += tr.movingCount();
    if (tr.movingCount() > movingMax[hr]) movingMax[hr] = tr.movingCount();
  }
  const TrafficStats& st = tr.stats();

  if (!quiet) {
    std::printf("day %lld season %d: %d homes, %d workplaces, pop %d; %zu lanes, %zu kerb spots, %zu driveways\n",
                (long long)day, cond.season, int(town.homes.size()), int(town.workplaces.size()), town.population,
                roads.lanes.size(), roads.kerb.size(), roads.driveways.size());
    std::printf("fleet %zu: household %d, abandoned %d, bus %d, school bus %d, police %d, delivery %d, visitors %d\n",
                fleet.vehicles.size(), fleet.count(Role::Household), fleet.count(Role::Abandoned), fleet.count(Role::TownBus),
                fleet.count(Role::SchoolBus), fleet.count(Role::Police), fleet.count(Role::Delivery), fleet.count(Role::Visitor));
    std::printf("trips %zu:", trips.size());
    for (int p = 0; p < int(Purpose::Count); ++p) std::printf(" %s %d", toString(Purpose(p)), byPurpose[p]);
    std::printf("\nmoving by hour (mean/max):\n");
    for (int i = 0; i < 24; ++i) {
      const int h = (int(start) + i) % 24;
      std::printf("  %02d:00 %5.1f %3d\n", h, movingSum[h] / 3600.0, movingMax[h]);
    }
  }
  std::printf("departed %d, arrived %d, skipped %d, rescued %d, still moving %d, max active %d, max wait %.1f s\n",
              st.departed, st.arrived, st.skipped, st.rescued, tr.movingCount(), st.maxActive, st.maxWaitS);
  std::printf("State digest %016llx\n", (unsigned long long)dg);
  if (st.departed == 0 || st.rescued > 0) return 1;
  return 0;
}
