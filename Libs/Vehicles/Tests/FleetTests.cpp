// Libs/Vehicles fleet and config tests. Plain checks, no framework (like the other libs).
#include "ItsHistoryVehicles/Vehicles.h"

#include "../Private/VehJson.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

using namespace ihveh;

static int failures = 0, checks = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    ++checks;                                                     \
    if (!(cond)) {                                                \
      ++failures;                                                 \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
    }                                                             \
  } while (0)

static std::string readFile(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

// A town of `n` occupied homes (household ids 1..n) plus `empty` empty worn ones.
static Town makeTown(uint64_t seed, int year, int n, double wealth = -1.0, int empty = 0) {
  Town t;
  t.worldSeed = seed;
  t.year = year;
  for (int i = 0; i < n; ++i) {
    Home h;
    h.address = std::to_string(2 * i + 2) + " Test Street";
    h.building = uint64_t(i);
    h.household = uint64_t(i) + 1;
    h.drivers = 1 + i % 3;
    h.children = i % 4;
    h.wealth01 = wealth >= 0.0 ? wealth : double(i % 10) / 9.0;
    h.wear = double(i % 5) * 6.0;
    h.district = i % 4 == 0 ? "outskirts" : "downtown";
    t.population += h.drivers + h.children;
    t.pupils += h.children;
    t.homes.push_back(h);
  }
  for (int i = 0; i < empty; ++i) {
    Home h;
    h.address = std::to_string(2 * i + 1) + " Empty Row";
    h.building = uint64_t(1000 + i);
    h.wear = 50.0 + double(i % 4) * 5.0;
    t.homes.push_back(h);
  }
  const char* kinds[] = {"School", "Shop", "Shop", "Shop", "Workplace", "Workplace", "TownHall", "Cemetery"};
  for (int i = 0; i < 8; ++i) {
    Workplace w;
    w.address = std::string(kinds[i]) + " " + std::to_string(i);
    w.building = uint64_t(500 + i);
    w.kind = kinds[i];
    w.workers = 4;
    t.workplaces.push_back(w);
  }
  t.meanWear = 20.0;
  return t;
}

static bool sameVehicle(const Vehicle& a, const Vehicle& b) {
  return a.id == b.id && a.key == b.key && a.role == b.role && a.model == b.model && a.paint == b.paint &&
         a.home == b.home && a.household == b.household && a.boughtYear == b.boughtYear && a.ageYears == b.ageYears &&
         a.wear == b.wear && a.stage == b.stage && a.dirt == b.dirt && a.onBlocks == b.onBlocks && a.seed == b.seed;
}

static void testConfigRoundTrip() {
  const Config c = defaultConfig();
  const std::string dumped = dumpConfig(c);
  Config back = defaultConfig();
  back.models.clear();
  back.paints.pop_back();
  back.fleet.carsPerDriver = 9;
  back.fleet.styleWeights[1][2] = 7;
  back.traffic.hourly[5] = 3;
  std::string err;
  CHECK(loadConfig(dumped, back, err));
  CHECK(dumpConfig(back) == dumped);
  CHECK(dumped.find("\"schema\": \"its-history/vehicles@1\"") != std::string::npos);
  CHECK(dumped.find("\"credit\": \"Apoth/TP\"") != std::string::npos);

  // Unknown keys are ignored; a missing section keeps the defaults.
  Config u = defaultConfig();
  CHECK(loadConfig("{\"future\": 1, \"fleet\": {\"newThing\": [1, 2]}}", u, err));
  CHECK(dumpConfig(u) == dumped);
  // A partial override changes only that field.
  CHECK(loadConfig("{\"fleet\": {\"maxCarsPerHome\": 2}}", u, err));
  CHECK(u.fleet.maxCarsPerHome == 2 && u.fleet.carsPerDriver == c.fleet.carsPerDriver);

  // Malformed files fail with a message and leave the config alone.
  const char* bad[] = {
      "{",
      "[]",
      "{\"models\": {}}",
      "{\"models\": [{\"name\": \"no id\"}]}",
      "{\"models\": [{\"id\": \"x\", \"kind\": \"hovercraft\"}]}",
      "{\"models\": [{\"id\": \"x\"}, {\"id\": \"x\"}]}",
      "{\"paints\": [{\"id\": \"p\", \"color\": [1, 2]}]}",
      "{\"paints\": [{\"id\": \"p\", \"style\": \"70s\"}]}",
      "{\"fleet\": {\"maxCarsPerHome\": 1.5}}",
      "{\"fleet\": {\"carsPerDriver\": \"lots\"}}",
      "{\"fleet\": {\"styleWeights\": [[1, 2, 3], [1, 2, 3]]}}",
      "{\"traffic\": {\"hourly\": [1, 2, 3]}}",
      "{\"traffic\": []}",
  };
  for (const char* b : bad) {
    Config x = defaultConfig();
    err.clear();
    const bool ok = loadConfig(b, x, err);
    CHECK(!ok);
    CHECK(!err.empty());
    CHECK(dumpConfig(x) == dumped);
    if (ok) std::printf("  accepted malformed: %s\n", b);
  }

  // The checked-in data file is the C++ defaults.
  const std::string file = readFile(std::string(IHV_DATA_DIR) + "/Vehicles/vehicles.json");
  if (file != dumped)
    std::printf("Data/Vehicles/vehicles.json is out of date. Regenerate with: ihv_tool --dump-config\n");
  CHECK(file == dumped);
  Config fromFile = defaultConfig();
  CHECK(loadConfig(file, fromFile, err));
}

static void testWearStages() {
  json::Value root;
  std::string err;
  CHECK(json::parse(readFile(std::string(IHV_DATA_DIR) + "/World/wear_stages.json"), root, err));
  const json::Value* stages = root.get("stages");
  CHECK(stages && stages->type == json::Value::Type::Array && stages->items.size() == size_t(WearStage::Gone) + 1);
  if (!stages || stages->items.size() != size_t(WearStage::Gone) + 1) return;
  for (size_t i = 0; i < stages->items.size(); ++i) {
    const json::Value& s = stages->items[i];
    const double lo = s.get("wear_min")->n, hi = s.get("wear_max")->n;
    const std::string id = s.get("id")->s;
    CHECK(id == (i + 1 == stages->items.size() ? std::string("empty_lot") : std::string(toString(WearStage(i)))));
    CHECK(wearStage(lo) == WearStage(i));
    CHECK(wearStage(hi - 1e-9) == WearStage(i));
    if (i + 1 < stages->items.size()) CHECK(wearStage(hi) == WearStage(i + 1));
    else CHECK(wearStage(100.0) == WearStage(i));
  }
}

static void testDeterminism() {
  const Config c = defaultConfig();
  const Town t = makeTown(7, 33, 80, -1.0, 10);
  const Fleet a = buildFleet(c, t), b = buildFleet(c, t);
  CHECK(a.vehicles.size() == b.vehicles.size());
  CHECK(!a.vehicles.empty());
  bool same = a.vehicles.size() == b.vehicles.size();
  for (size_t i = 0; same && i < a.vehicles.size(); ++i) same = sameVehicle(a.vehicles[i], b.vehicles[i]);
  CHECK(same);
  for (size_t i = 0; i < a.vehicles.size(); ++i) CHECK(a.vehicles[i].id == uint32_t(i));
  // Keys are unique within a fleet.
  std::set<uint64_t> keys;
  for (const Vehicle& v : a.vehicles) keys.insert(v.key);
  CHECK(keys.size() == a.vehicles.size());
  // A different world seed is a different town's cars.
  const Fleet d = buildFleet(c, makeTown(8, 33, 80, -1.0, 10));
  int shared = 0;
  for (const Vehicle& v : d.vehicles) shared += keys.count(v.key) ? 1 : 0;
  CHECK(shared == 0);
}

static void testContinuity() {
  const Config c = defaultConfig();
  const int n = 300;
  int same3 = 0, same40 = 0, older = 0;
  for (int y0 = 10; y0 < 200; y0 += 37) {
    const Town a = makeTown(3, y0, n), b = makeTown(3, y0 + 3, n), d = makeTown(3, y0 + 40, n);
    for (int i = 0; i < n; ++i) {
      const Vehicle va = householdCar(c, a, a.homes[size_t(i)], 0);
      const Vehicle vb = householdCar(c, b, b.homes[size_t(i)], 0);
      const Vehicle vd = householdCar(c, d, d.homes[size_t(i)], 0);
      if (va.key == vb.key) {
        ++same3;
        older += (vb.ageYears > va.ageYears + 2.999 && vb.wear >= va.wear && vb.model == va.model &&
                  vb.paint == va.paint && vb.boughtYear == va.boughtYear) ? 1 : 0;
      }
      same40 += va.key == vd.key ? 1 : 0;
    }
  }
  const int total = n * 6;
  std::printf("  continuity: same car after 3y %d/%d, after 40y %d/%d\n", same3, total, same40, total);
  CHECK(same3 > total / 2);
  CHECK(older == same3);
  CHECK(same40 < total / 10);
}

static double meanAge(const Fleet& f) {
  double s = 0;
  int k = 0;
  for (const Vehicle& v : f.vehicles)
    if (v.role == Role::Household) { s += v.ageYears; ++k; }
  return k ? s / k : 0.0;
}

static void testWealth() {
  const Config c = defaultConfig();
  double rich = 0, poor = 0;
  int richCount = 0, poorCount = 0;
  for (int y = 5; y < 120; y += 7) {
    const Fleet r = buildFleet(c, makeTown(11, y, 120, 0.95));
    const Fleet p = buildFleet(c, makeTown(11, y, 120, 0.05));
    rich += meanAge(r);
    poor += meanAge(p);
    richCount += int(r.vehicles.size());
    poorCount += int(p.vehicles.size());
  }
  std::printf("  mean household vehicle age: rich %.2f, poor %.2f; vehicles rich %d, poor %d\n", rich / 17, poor / 17,
              richCount, poorCount);
  CHECK(rich < poor);
  CHECK(richCount > poorCount);
  // The poorest never drive a model above their means.
  const Fleet p = buildFleet(c, makeTown(12, 50, 200, 0.0));
  for (const Vehicle& v : p.vehicles)
    if (v.role == Role::Household) CHECK(c.models[size_t(v.model)].wealthMin <= 0.0);
}

static void testStyleByAge() {
  const Config c = defaultConfig();
  int oldN = 0, old80 = 0, newN = 0, new80 = 0;
  for (int y = 0; y < 300; y += 11) {
    const Fleet f = buildFleet(c, makeTown(5, y, 150));
    for (const Vehicle& v : f.vehicles) {
      if (v.role != Role::Household || c.models[size_t(v.model)].kind == Kind::Bike) continue;
      const bool e = c.models[size_t(v.model)].style == Style::Eighties;
      if (v.ageYears > 20.0) { ++oldN; old80 += e; }
      if (v.ageYears < 8.0) { ++newN; new80 += e; }
    }
  }
  std::printf("  80s share: cars over 20y %d/%d, under 8y %d/%d\n", old80, oldN, new80, newN);
  CHECK(oldN > 0 && newN > 0);
  CHECK(oldN > 0 && newN > 0 && double(old80) / oldN > double(new80) / newN + 0.15);
}

static void testAbandoned() {
  const Config c = defaultConfig();
  Town t = makeTown(21, 30, 10, -1.0, 200);
  const Fleet a = buildFleet(c, t);
  int found = 0, persisted = 0, vanished = 0;
  t.year = 45;
  const Fleet b = buildFleet(c, t);
  CHECK(a.count(Role::Abandoned) > 20);
  for (const Vehicle& v : a.vehicles) {
    if (v.role != Role::Abandoned) continue;
    ++found;
    CHECK(v.onBlocks);
    CHECK(v.household == 0);
    for (const Vehicle& w : b.vehicles) persisted += (w.key == v.key && w.home == v.home && w.model == v.model) ? 1 : 0;
  }
  CHECK(persisted == found);
  // Rebuilt lots: new generation, a new house (not worn), and no old car.
  Town r = t;
  for (Home& h : r.homes)
    if (h.household == 0) { h.generation += 1; }
  const Fleet rb = buildFleet(c, r);
  std::set<uint64_t> oldKeys;
  for (const Vehicle& v : a.vehicles) if (v.role == Role::Abandoned) oldKeys.insert(v.key);
  for (const Vehicle& v : rb.vehicles) if (v.role == Role::Abandoned && oldKeys.count(v.key)) ++vanished;
  CHECK(vanished == 0);
  for (Home& h : r.homes) if (h.household == 0) h.wear = 0.0;
  CHECK(buildFleet(c, r).count(Role::Abandoned) == 0);
  // A house not run down enough has no car.
  Town fresh = makeTown(21, 30, 0, -1.0, 0);
  Home h;
  h.address = "1 Clean Lane";
  h.building = 9;
  h.wear = c.fleet.abandonedMinHouseWear - 1.0;
  for (int i = 0; i < 50; ++i) { h.building = uint64_t(9 + i); fresh.homes.push_back(h); }
  fresh.population = 50;
  CHECK(buildFleet(c, fresh).count(Role::Abandoned) == 0);
}

// VEH-04: run-down lots keep old cars, and some have a dead car on blocks in the yard.
static void testRundown() {
  const Config c = defaultConfig();
  double kept = 0, rundown = 0, keptWear = 0, rundownWear = 0;
  int wrecks = 0, homes = 0;
  for (int y = 5; y < 120; y += 7) {
    Town a = makeTown(31, y, 150, 0.3);
    Town b = a;
    for (Home& h : a.homes) h.wear = 10.0;
    for (Home& h : b.homes) h.wear = 65.0;
    const Fleet fa = buildFleet(c, a);
    const Fleet fb = buildFleet(c, b);
    kept += meanAge(fa);
    rundown += meanAge(fb);
    for (const Vehicle& v : fa.vehicles) if (v.role == Role::Household) keptWear += v.wear;
    for (const Vehicle& v : fb.vehicles) if (v.role == Role::Household) rundownWear += v.wear;
    CHECK(fa.count(Role::Abandoned) == 0);
    wrecks += fb.count(Role::Abandoned);
    homes += int(b.homes.size());
  }
  std::printf("  mean car age: kept lots %.2f, run-down lots %.2f; yard wrecks %d of %d homes\n", kept / 17, rundown / 17,
              wrecks, homes);
  CHECK(rundown > kept * 1.15);
  CHECK(rundownWear > keptWear);
  const double share = double(wrecks) / double(homes);
  CHECK(share > c.fleet.yardWreckChance * 0.6 && share < c.fleet.yardWreckChance * 1.4);
  // The family leaves: their yard wreck is still there (same car), now abandoned.
  Town lived = makeTown(32, 40, 120, 0.3);
  for (Home& h : lived.homes) h.wear = 65.0;
  Town left = lived;
  for (Home& h : left.homes) h.household = 0;
  left.population = 1; // somebody still lives in town
  const Fleet fl = buildFleet(c, lived);
  const Fleet fe = buildFleet(c, left);
  std::set<uint64_t> after;
  for (const Vehicle& v : fe.vehicles) if (v.role == Role::Abandoned) after.insert(v.key);
  int yard = 0, stayed = 0;
  for (const Vehicle& v : fl.vehicles) {
    if (v.role != Role::Abandoned) continue;
    ++yard;
    CHECK(v.onBlocks);
    stayed += after.count(v.key) ? 1 : 0;
  }
  CHECK(yard > 0);
  CHECK(stayed == yard);
  // Run-down owners still never drive past rundownScrapWear.
  for (const Vehicle& v : fl.vehicles)
    if (v.role == Role::Household) CHECK(v.wear < c.fleet.rundownScrapWear);
}

static void testTownFleet() {
  const Config c = defaultConfig();
  Town t = makeTown(4, 60, 60);
  CHECK(t.population >= c.fleet.busMinPopulation);
  const Fleet f = buildFleet(c, t);
  CHECK(f.count(Role::TownBus) == 1);
  CHECK(f.count(Role::SchoolBus) == 1);
  CHECK(f.count(Role::Police) == 1);
  CHECK(f.count(Role::Delivery) >= 1 && f.count(Role::Delivery) <= c.fleet.maxDeliveryVans);
  CHECK(f.count(Role::Visitor) == c.fleet.visitorCars);
  for (const Vehicle& v : f.vehicles) {
    const std::string paint = c.paints[size_t(v.paint)].id;
    if (v.role == Role::SchoolBus) CHECK(paint == "school_yellow");
    if (v.role == Role::TownBus) CHECK(paint == "bus_green");
    if (v.role == Role::Police) CHECK(paint == "patrol_white");
    if (v.role == Role::Household || v.role == Role::Visitor || v.role == Role::Abandoned)
      CHECK(c.paints[size_t(v.paint)].weight > 0.0);
  }
  // The town bus keeps its key for a while, and is eventually replaced.
  uint64_t busKey = 0;
  int changes = 0;
  for (int y = 0; y < 100; ++y) {
    t.year = y;
    const Fleet g = buildFleet(c, t);
    for (const Vehicle& v : g.vehicles)
      if (v.role == Role::TownBus) { changes += (busKey != 0 && v.key != busKey); busKey = v.key; }
  }
  CHECK(changes >= 4 && changes <= 100 / int(c.fleet.townFleetKeepYears) + 1);
  // A decayed town's bus is older and more worn on average.
  double ageNice = 0, ageDecay = 0, wearNice = 0, wearDecay = 0;
  for (int y = 0; y < 200; ++y) {
    t.year = y;
    t.meanWear = 10.0;
    for (const Vehicle& v : buildFleet(c, t).vehicles)
      if (v.role == Role::TownBus) { ageNice += v.ageYears; wearNice += v.wear; }
    t.meanWear = 70.0;
    for (const Vehicle& v : buildFleet(c, t).vehicles)
      if (v.role == Role::TownBus) { ageDecay += v.ageYears; wearDecay += v.wear; }
  }
  CHECK(ageDecay > ageNice);
  CHECK(wearDecay > wearNice);
  // Small town: no bus, no police; school closed: no school bus.
  Town s = makeTown(4, 60, 8);
  CHECK(s.population < c.fleet.policeMinPopulation);
  for (Workplace& w : s.workplaces) if (w.kind == "School") w.open = false;
  const Fleet sf = buildFleet(c, s);
  CHECK(sf.count(Role::TownBus) == 0 && sf.count(Role::Police) == 0 && sf.count(Role::SchoolBus) == 0);
}

static void testExtinct() {
  const Config c = defaultConfig();
  Town t = makeTown(9, 80, 40, -1.0, 40);
  t.population = 0;
  t.pupils = 0;
  for (Home& h : t.homes) { h.drivers = 0; h.children = 0; }
  const Fleet f = buildFleet(c, t);
  CHECK(f.count(Role::Abandoned) > 0);
  CHECK(int(f.vehicles.size()) == f.count(Role::Abandoned));
  // Even if the homes still list a household, a town of nobody has no moving cars.
  Town u = makeTown(9, 80, 40, -1.0, 40);
  u.population = 0;
  const Fleet g = buildFleet(c, u);
  CHECK(int(g.vehicles.size()) == g.count(Role::Abandoned));
}

static void testRoster() {
  const Config c = defaultConfig();
  const char* brands[] = {"ford", "chevy", "chevrolet", "toyota", "honda", "nissan", "datsun", "dodge", "jeep",
                          "volkswagen", "vw ", "bmw", "mercedes", "benz", "audi", "volvo", "saab", "subaru", "mazda",
                          "mitsubishi", "hyundai", "tesla", "cadillac", "buick", "pontiac", "oldsmobile", "plymouth",
                          "chrysler", "gmc", "lincoln", "mercury", "fiat", "renault", "peugeot", "citroen", "opel",
                          "porsche", "ferrari", "lada", "skoda", "amc", "winnebago", "schwinn", "huffy", "raleigh",
                          "peterbilt", "kenworth", "bluebird", "blue bird", "crown vic", "camaro", "mustang",
                          "corvette", "beetle", "bronco", "corolla", "civic", "f-150", "f150", "silverado", "prius"};
  std::set<std::string> ids;
  for (const Model& m : c.models) {
    CHECK(ids.insert(m.id).second);
    std::string s = m.id + " " + m.name + " " + m.mesh + " ";
    for (char& ch : s) if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
    for (const char* b : brands)
      if (s.find(b) != std::string::npos) { std::printf("  model %s names a real make (%s)\n", m.id.c_str(), b); CHECK(false); }
  }
  std::set<std::string> pids;
  for (const Paint& p : c.paints) CHECK(pids.insert(p.id).second);
  CHECK(findModel(c, "town_bus") >= 0 && findModel(c, "nope") == -1);
  // Each role drives the right kind of vehicle.
  for (int y = 0; y < 100; y += 9) {
    const Fleet f = buildFleet(c, makeTown(13, y, 90, -1.0, 30));
    for (const Vehicle& v : f.vehicles) {
      CHECK(v.model >= 0 && v.paint >= 0);
      const Kind k = c.models[size_t(v.model)].kind;
      const bool road = k == Kind::Car || k == Kind::Wagon || k == Kind::Pickup || k == Kind::Van;
      switch (v.role) {
        case Role::Household: CHECK(road || k == Kind::Bike); CHECK(c.models[size_t(v.model)].household); break;
        case Role::Abandoned: CHECK(road); break;
        case Role::TownBus: CHECK(k == Kind::Bus); break;
        case Role::SchoolBus: CHECK(k == Kind::SchoolBus); break;
        case Role::Police: CHECK(k == Kind::Police); break;
        case Role::Delivery: CHECK(k == Kind::Van || k == Kind::Truck); CHECK(!c.models[size_t(v.model)].household); break;
        case Role::Visitor: CHECK(road); break;
        default: CHECK(false);
      }
      CHECK(v.wear >= 0.0 && v.wear <= 100.0 && v.stage == wearStage(v.wear) && v.stage != WearStage::Gone);
      CHECK(v.dirt >= 0.0 && v.dirt <= 1.0);
      CHECK(v.ageYears >= 0.0);
      if (v.role == Role::Household) CHECK(v.wear < c.fleet.scrapWear);
    }
  }
  // Pickups are likelier in the outskirts.
  int outP = 0, outN = 0, inP = 0, inN = 0;
  for (int y = 0; y < 200; y += 13) {
    const Town t = makeTown(14, y, 200);
    const Fleet f = buildFleet(c, t);
    for (const Vehicle& v : f.vehicles) {
      if (v.role != Role::Household) continue;
      const Kind k = c.models[size_t(v.model)].kind;
      if (k == Kind::Bike) continue;
      const bool out = v.home.empty() ? false : t.homes[size_t(v.household - 1)].district == "outskirts";
      (out ? outN : inN) += 1;
      (out ? outP : inP) += k == Kind::Pickup;
    }
  }
  CHECK(outN > 0 && inN > 0 && double(outP) / outN > double(inP) / inN);
  // Cars per home are capped; homes without drivers have no car.
  const Town t = makeTown(15, 40, 100);
  const Fleet f = buildFleet(c, t);
  for (const Home& h : t.homes) {
    int cars = 0;
    for (const Vehicle& v : f.vehicles)
      if (v.household == h.household && v.role == Role::Household && c.models[size_t(v.model)].kind != Kind::Bike) ++cars;
    CHECK(cars <= c.fleet.maxCarsPerHome);
  }
}

int main(int argc, char** argv) {
  const char* filter = argc > 1 ? argv[1] : "";
  struct T { const char* name; void (*fn)(); } tests[] = {
      {"config", testConfigRoundTrip}, {"wear_stages", testWearStages}, {"determinism", testDeterminism},
      {"continuity", testContinuity},  {"wealth", testWealth},          {"style", testStyleByAge},
      {"abandoned", testAbandoned},    {"town_fleet", testTownFleet}, {"rundown", testRundown},   {"extinct", testExtinct},
      {"roster", testRoster},
  };
  for (const T& t : tests) {
    if (*filter && !std::strstr(t.name, filter)) continue;
    std::printf("%s\n", t.name);
    t.fn();
  }
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
