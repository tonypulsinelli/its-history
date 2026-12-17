// IT'S HISTORY (a game by Apoth/TP) - Vehicles and traffic library.
// Who owns which vehicle this year. Everything is a hash of ids and the sim
// year (no state, no save data):
//
// - A household's car slot runs through ownership cycles of L years (L hashed
//   per worldSeed/household/slot in [keepYearsMin, keepYearsMax], shorter for
//   richer homes) with a hashed offset. The car in a cycle is hashed from
//   (household, slot, cycle), so it is the same car - same key, older, more
//   worn - whenever a life lands inside that cycle, and a different one after
//   a long gap.
// - A car whose wear reaches scrapWear is replaced early: a replacement (also
//   hashed, from the scrapped car) is bought the year the old one hit
//   scrapWear and runs to the end of the cycle.
// - Wealth is quantised into wealthBands so a small rank shift doesn't change
//   which car a family has.
// - Abandoned cars: an empty house worn past abandonedMinHouseWear rolls once
//   per (building, generation); the car stays until the lot is rebuilt.
// - Town fleet (bus, school bus, patrol car, delivery) cycles every
//   townFleetKeepYears, longer in a decayed town.
#include "ItsHistoryVehicles/Vehicles.h"

#include <cmath>

namespace ihveh {

namespace {

// Salts (FNV of a tag), so each draw from one car's hash is independent.
const uint64_t kSlot = hashStr("slot");
const uint64_t kLen = hashStr("cycle_len");
const uint64_t kOff = hashStr("cycle_off");
const uint64_t kCount = hashStr("car_count");
const uint64_t kUsed = hashStr("used_age");
const uint64_t kStyle = hashStr("style");
const uint64_t kPickup = hashStr("pickup");
const uint64_t kModel = hashStr("model");
const uint64_t kPaint = hashStr("paint");
const uint64_t kCare = hashStr("care");
const uint64_t kScrap = hashStr("scrapped");
const uint64_t kKey = hashStr("key");
const uint64_t kSeed = hashStr("seed");
const uint64_t kDirt = hashStr("dirt");
const uint64_t kBike = hashStr("bike");
const uint64_t kAbandoned = hashStr("abandoned");
const uint64_t kTown = hashStr("town_fleet");
const uint64_t kDelivery = hashStr("delivery");
const uint64_t kVisitor = hashStr("visitor");

double clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
double lerp(double a, double b, double t) { return a + (b - a) * t; }

// Lower edge of the wear stage `w` is in (stable town-level input).
double stageFloor(double w) {
  static const double edges[] = {0.0, 5.0, 20.0, 40.0, 60.0, 80.0, 95.0};
  return edges[int(wearStage(w))];
}

bool isRoadKind(Kind k) { return k == Kind::Car || k == Kind::Wagon || k == Kind::Pickup || k == Kind::Van; }

// Weighted pick among candidates; -1 if none has weight.
int pickWeighted(const std::vector<int>& idx, const std::vector<double>& w, double u) {
  double total = 0.0;
  for (double x : w) total += x;
  if (idx.empty() || total <= 0.0) return -1;
  double t = u * total;
  for (size_t i = 0; i < idx.size(); ++i) {
    if (w[i] <= 0.0) continue;
    if (t < w[i]) return idx[i];
    t -= w[i];
  }
  for (size_t i = idx.size(); i-- > 0;)
    if (w[i] > 0.0) return idx[i];
  return -1;
}

// A household-or-generic model of a road kind. `style` -1 = any; `pickup`
// restricts to pickups (falls back to any kind if there is none).
int pickModel(const Config& c, int style, double wealth, bool pickupOnly, bool bike, uint64_t h) {
  for (int pass = 0; pass < 3; ++pass) {
    std::vector<int> idx;
    std::vector<double> w;
    for (size_t i = 0; i < c.models.size(); ++i) {
      const Model& m = c.models[i];
      if (!m.household) continue;
      if (bike ? m.kind != Kind::Bike : !isRoadKind(m.kind)) continue;
      if (pass < 2 && style >= 0 && int(m.style) != style) continue;
      if (pass < 1 && pickupOnly && m.kind != Kind::Pickup) continue;
      if (m.wealthMin > wealth && pass < 2) continue;
      idx.push_back(int(i));
      w.push_back(m.weight);
    }
    const int pick = pickWeighted(idx, w, unit(hash(h, kModel)));
    if (pick >= 0) return pick;
  }
  return -1;
}

// Town-fleet model: not a household model, of one of the given kinds.
int pickFleetModel(const Config& c, Kind a, Kind b, uint64_t h) {
  std::vector<int> idx;
  std::vector<double> w;
  for (size_t i = 0; i < c.models.size(); ++i) {
    const Model& m = c.models[i];
    if (m.kind != a && m.kind != b) continue;
    idx.push_back(int(i));
    w.push_back(m.household ? 0.0 : m.weight);
  }
  int pick = pickWeighted(idx, w, unit(hash(h, kModel)));
  if (pick < 0 && !idx.empty()) pick = idx[0];
  return pick;
}

int pickPaint(const Config& c, int style, uint64_t h) {
  std::vector<int> idx;
  std::vector<double> w;
  for (size_t i = 0; i < c.paints.size(); ++i) {
    const Paint& p = c.paints[i];
    if (p.style >= 0 && p.style != style) continue;
    idx.push_back(int(i));
    w.push_back(p.weight);
  }
  return pickWeighted(idx, w, unit(hash(h, kPaint)));
}

int findPaint(const Config& c, const char* id) {
  for (size_t i = 0; i < c.paints.size(); ++i)
    if (c.paints[i].id == id) return int(i);
  return -1;
}

// Style by how old the car looks over its ownership.
int pickStyle(const FleetConfig& f, double ageYears, uint64_t h) {
  const int row = ageYears < f.styleAgeEdges[0] ? 0 : ageYears < f.styleAgeEdges[1] ? 1 : 2;
  std::vector<int> idx;
  std::vector<double> w;
  for (int s = 0; s < int(Style::Count); ++s) {
    idx.push_back(s);
    w.push_back(f.styleWeights[row][s]);
  }
  const int s = pickWeighted(idx, w, unit(hash(h, kStyle)));
  return s < 0 ? int(Style::Modern) : s;
}

double careOf(const FleetConfig& f, double wealth, uint64_t h) {
  const double care = 1.0 - f.careSpread + 2.0 * f.careSpread * unit(hash(h, kCare));
  return care * lerp(f.poorCareMul, 1.0, wealth);
}

void finish(const Config& c, Vehicle& v) {
  v.wear = clamp(v.wear, 0.0, 100.0);
  v.stage = wearStage(v.wear);
  const double spread = c.fleet.dirtSpread;
  const double u = unit(hash(v.key, kDirt));
  v.dirt = clamp(v.wear / 100.0 * (1.0 - spread + 2.0 * spread * u), 0.0, 1.0);
  v.seed = hash(v.key, kSeed);
}

bool outskirts(const std::string& district) {
  return district == "outskirts" || district.find("flats") != std::string::npos;
}

double bandWealth(const FleetConfig& f, double wealth01) {
  const int bands = f.wealthBands < 1 ? 1 : f.wealthBands;
  int b = int(clamp(wealth01, 0.0, 1.0) * double(bands));
  if (b >= bands) b = bands - 1;
  return bands == 1 ? 0.5 : double(b) / double(bands - 1);
}

// One owned vehicle (car slot, or a bike when `bike`).
Vehicle ownedVehicle(const Config& c, const Town& town, const Home& home, int slot, bool bike) {
  const FleetConfig& f = c.fleet;
  const double wealth = bandWealth(f, home.wealth01);
  const uint64_t base = hash(town.worldSeed, home.household, bike ? kBike : kSlot, uint64_t(slot));
  // Run-down homes (Shabby or worse) hang on to old cars: longer cycles, older
  // used cars, driven until they nearly fall apart. By the house's stage, so a
  // car only changes when the house crosses a stage edge.
  const double rundown = home.wear >= f.rundownMinHouseWear ? stageFloor(home.wear) / 100.0 : 0.0;
  const double scrapAt = rundown > 0.0 ? f.rundownScrapWear : f.scrapWear;
  // Ownership cycle: richer homes trade in sooner.
  const double L = lerp(f.keepYearsMin, f.keepYearsMax, unit(hash(base, kLen)) * (1.0 - 0.5 * wealth)) *
                   (1.0 + f.rundownKeepMul * rundown);
  const double offset = unit(hash(base, kOff)) * L;
  const double year = double(town.year);
  const double cycle = std::floor((year - offset) / L);
  double start = cycle * L + offset;
  uint64_t h = hash(base, uint64_t(int64_t(cycle)));

  Vehicle v;
  v.role = Role::Household;
  v.home = home.address;
  v.household = home.household;
  const double homeTerm = f.homeWearShare * home.wear;
  const double townTerm = f.townWearShare * town.meanWear;
  for (int k = 0;; ++k) {
    const double used = unit(hash(h, kUsed)) * lerp(f.usedAgeMaxPoor, f.usedAgeMaxRich, wealth) *
                        (1.0 + f.rundownUsedMul * rundown);
    const int style = pickStyle(f, used + L * 0.5, h);
    const bool pickup = !bike && outskirts(home.district) && unit(hash(h, kPickup)) < f.pickupChanceOutskirts;
    v.model = pickModel(c, style, wealth, pickup, bike, h);
    const int modelStyle = v.model >= 0 ? int(c.models[size_t(v.model)].style) : style;
    v.paint = pickPaint(c, modelStyle, h);
    const double care = careOf(f, wealth, h);
    v.key = hash(h, kKey);
    v.boughtYear = int(std::floor(start));
    v.ageYears = used + (year - start);
    v.wear = vehicleWear(c, v.ageYears, care, home.wear, town.meanWear);
    if (v.wear < scrapAt || k >= 4) {
      if (v.wear >= scrapAt) v.wear = scrapAt * 0.999;
      break;
    }
    // Scrapped early: the replacement was bought the year this one hit scrapWear.
    const double rate = f.wearPerYear * care;
    double scrapAge = rate > 0.0 ? (scrapAt - homeTerm - townTerm) / rate : used;
    if (scrapAge < used) scrapAge = used;
    start += scrapAge - used;
    if (start > year) start = year;
    h = hash(h, kScrap, uint64_t(k));
  }
  finish(c, v);
  return v;
}

int carsFor(const Config& c, const Town& town, const Home& home) {
  const FleetConfig& f = c.fleet;
  if (home.household == 0 || home.drivers <= 0) return 0;
  const double x = double(home.drivers) * f.carsPerDriver + f.wealthCarBonus * clamp(home.wealth01, 0.0, 1.0);
  int n = int(std::floor(x + unit(hash(town.worldSeed, home.household, kCount))));
  if (n > f.maxCarsPerHome) n = f.maxCarsPerHome;
  return n < 0 ? 0 : n;
}

// Town fleet vehicle `what` number `i`: replaced every keep years (longer in a decayed town).
Vehicle townVehicle(const Config& c, const Town& town, Role role, int i, Kind a, Kind b, const char* livery) {
  const FleetConfig& f = c.fleet;
  const double decay = stageFloor(town.meanWear) / 100.0;
  const double L = f.townFleetKeepYears * (1.0 + f.townFleetKeepWearMul * decay);
  const uint64_t base = hash(town.worldSeed, kTown, uint64_t(role), uint64_t(i));
  const double offset = unit(hash(base, kOff)) * L;
  const double year = double(town.year);
  const double cycle = std::floor((year - offset) / L);
  const double start = cycle * L + offset;
  const uint64_t h = hash(base, uint64_t(int64_t(cycle)));
  Vehicle v;
  v.role = role;
  v.model = pickFleetModel(c, a, b, h);
  v.paint = livery ? findPaint(c, livery) : -1;
  if (v.paint < 0) v.paint = pickPaint(c, v.model >= 0 ? int(c.models[size_t(v.model)].style) : -1, h);
  v.key = hash(h, kKey);
  v.boughtYear = int(std::floor(start));
  v.ageYears = year - start;
  v.wear = vehicleWear(c, v.ageYears, careOf(f, 1.0 - decay, h), 0.0, town.meanWear);
  if (v.wear >= f.scrapWear) v.wear = f.scrapWear * 0.999; // the town patches it up
  finish(c, v);
  return v;
}

} // namespace

double vehicleWear(const Config& c, double ageYears, double care, double homeWear, double townWear) {
  const FleetConfig& f = c.fleet;
  const double a = ageYears < 0.0 ? 0.0 : ageYears;
  return clamp(a * f.wearPerYear * care + f.homeWearShare * homeWear + f.townWearShare * townWear, 0.0, 100.0);
}

Vehicle householdCar(const Config& c, const Town& town, const Home& home, int slot) {
  return ownedVehicle(c, town, home, slot, false);
}

int Fleet::count(Role r) const {
  int n = 0;
  for (const Vehicle& v : vehicles) n += v.role == r ? 1 : 0;
  return n;
}

Fleet buildFleet(const Config& c, const Town& town) {
  const FleetConfig& f = c.fleet;
  Fleet out;
  auto add = [&](Vehicle v) {
    if (v.model < 0 || v.stage == WearStage::Gone) return;
    v.id = uint32_t(out.vehicles.size());
    out.vehicles.push_back(v);
  };
  const bool alive = town.population > 0;
  for (const Home& home : town.homes) {
    if (alive && home.household != 0) {
      const int cars = carsFor(c, town, home);
      for (int s = 0; s < cars; ++s) add(ownedVehicle(c, town, home, s, false));
      for (int k = 0; k < home.children; ++k)
        if (unit(hash(town.worldSeed, home.household, kBike, uint64_t(k))) < f.bikePerChild)
          add(ownedVehicle(c, town, home, k, true));
    }
    // A dead car on blocks: at an empty run-down house (left behind), or in the
    // yard of a run-down house people still live in. One roll per building and
    // generation, with the yard's chance below the empty house's, so a yard wreck
    // is still there after the family leaves, until the lot is rebuilt.
    const bool occupied = alive && home.household != 0;
    const double wreckChance = occupied ? f.yardWreckChance : f.abandonedChance;
    if (home.wear >= f.abandonedMinHouseWear) {
      const uint64_t h = hash(town.worldSeed, kAbandoned, home.building, uint64_t(int64_t(home.generation)));
      if (unit(h) < wreckChance) {
        Vehicle v;
        v.role = Role::Abandoned;
        v.home = home.address;
        v.onBlocks = true;
        // Left when the house emptied: an old car whose wear follows the house's.
        const double used = unit(hash(h, kUsed)) * f.usedAgeMaxPoor;
        v.ageYears = used + (f.wearPerYear > 0.0 ? home.wear / f.wearPerYear : 0.0);
        const int style = pickStyle(f, v.ageYears, h);
        v.model = pickModel(c, style, 0.0, false, false, h);
        v.paint = pickPaint(c, v.model >= 0 ? int(c.models[size_t(v.model)].style) : style, h);
        v.key = hash(h, kKey);
        v.boughtYear = town.year - int(std::floor(v.ageYears));
        v.wear = home.wear;
        finish(c, v);
        add(v);
      }
    }
  }
  if (!alive) return out;
  if (town.population >= f.busMinPopulation) add(townVehicle(c, town, Role::TownBus, 0, Kind::Bus, Kind::Bus, "bus_green"));
  bool schoolOpen = false;
  int openShops = 0;
  for (const Workplace& w : town.workplaces) {
    if (!w.open) continue;
    if (w.kind == "School") schoolOpen = true;
    if (w.kind == "Shop" || w.kind == "Workplace") ++openShops;
  }
  if (schoolOpen && town.pupils >= f.schoolBusMinPupils)
    add(townVehicle(c, town, Role::SchoolBus, 0, Kind::SchoolBus, Kind::SchoolBus, "school_yellow"));
  if (town.population >= f.policeMinPopulation)
    add(townVehicle(c, town, Role::Police, 0, Kind::Police, Kind::Police, "patrol_white"));
  int vans = int(std::floor(double(openShops) * f.deliveryPerOpenShop + unit(hash(town.worldSeed, kDelivery))));
  if (vans > f.maxDeliveryVans) vans = f.maxDeliveryVans;
  for (int i = 0; i < vans; ++i) add(townVehicle(c, town, Role::Delivery, i, Kind::Van, Kind::Truck, nullptr));
  // Out-of-towners on the county road: different cars every year.
  for (int i = 0; i < f.visitorCars; ++i) {
    const uint64_t h = hash(town.worldSeed, kVisitor, uint64_t(int64_t(town.year)), uint64_t(i));
    Vehicle v;
    v.role = Role::Visitor;
    v.ageYears = unit(hash(h, kUsed)) * (f.usedAgeMaxPoor + f.keepYearsMin);
    const int style = pickStyle(f, v.ageYears, h);
    v.model = pickModel(c, style, unit(hash(h, kCount)), false, false, h);
    v.paint = pickPaint(c, v.model >= 0 ? int(c.models[size_t(v.model)].style) : style, h);
    v.key = hash(h, kKey);
    v.boughtYear = town.year - int(std::floor(v.ageYears));
    v.wear = vehicleWear(c, v.ageYears, careOf(f, 0.5, h), 0.0, 0.0);
    finish(c, v);
    add(v);
  }
  return out;
}

} // namespace ihveh
