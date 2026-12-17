// IT'S HISTORY (a game by Apoth/TP) - Vehicles and traffic library (VEH-xx).
//
// The town's cars, pickups, vans, buses and bikes: who owns which vehicle,
// how old and worn it is, and where it parks. Traffic.h moves them along
// Town's roads (Roads.h) by the hour and the season.
//
// Rules (the sim core's, see the repo CLAUDE.md):
// - Plain C++17, no engine headers, no exceptions, no RTTI, no third-party deps.
// - Deterministic: everything is a pure function of its inputs (world seed,
//   sim year, the town's households and buildings). Randomness is a hash of
//   those ids (ihveh::hash), never <random> and never World::rng: vehicles are
//   visual only and never change a life's outcome. Any crash or death with an
//   outcome is rolled by the sim, never here (STUDIOS.md).
// - No std::exp/pow/log/trig: only + - * / sqrt floor.
// - Every tunable number is in Config, which round-trips through
//   Data/Vehicles/vehicles.json (regenerate with ihv_tool --dump-config; a
//   test byte-compares the file with the C++ defaults).
// - Generic vehicles only: no real makes, logos or licence plates.
//
// The same car stays with a household across lives and gets older and rustier
// (ownership cycles are hashed from the household and slot, anchored to the
// sim year, so no save data is needed); a car left at a house that falls
// empty stays there, on blocks, until the lot is rebuilt.
//
// Units: metres, seconds, +X east, +Y north, +Z up (Town contract; roads.json
// and lots.json are in cm and converted on load). Colours sRGB 0..1.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ihveh {

// ---------------------------------------------------------------- hashing
// splitmix64 finaliser. hash(a, b, ...) folds ids into one stable value.
inline uint64_t mix(uint64_t x) {
  x += 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}
inline uint64_t hash(uint64_t a, uint64_t b) { return mix(a ^ mix(b)); }
inline uint64_t hash(uint64_t a, uint64_t b, uint64_t c) { return hash(hash(a, b), c); }
inline uint64_t hash(uint64_t a, uint64_t b, uint64_t c, uint64_t d) { return hash(hash(a, b, c), d); }
// FNV-1a of a string (addresses, ids) for use as a hash input.
inline uint64_t hashStr(const std::string& s) {
  uint64_t h = 1469598103934665603ull;
  for (unsigned char ch : s) { h ^= ch; h *= 1099511628211ull; }
  return h;
}
// Uniform double in [0,1) from a hash (53 bits).
inline double unit(uint64_t h) { return double(h >> 11) * (1.0 / 9007199254740992.0); }

// ---------------------------------------------------------------- enums
enum class Kind : uint8_t { Car, Wagon, Pickup, Van, Truck, Bus, SchoolBus, Police, Bike, Count };
const char* toString(Kind k);
bool kindFromString(const std::string& s, Kind& out);

// Look family. No calendar: the town is one blended era ("Year N"), so these
// are just shapes the roster mixes: boxy 80s, rounded 90s, modern.
enum class Style : uint8_t { Eighties, Nineties, Modern, Count };
const char* toString(Style s);
bool styleFromString(const std::string& s, Style& out);

// Same ids and edges as Data/World/wear_stages.json (buildings): a vehicle's
// Wear 0..100 maps to the same seven looks. Gone = no vehicle (scrapped).
enum class WearStage : uint8_t { New, Kept, Worn, Shabby, Derelict, Ruin, Gone, Count };
const char* toString(WearStage s);
// Edges 5/20/40/60/80/95; a value exactly on an edge belongs to the higher stage.
WearStage wearStage(double wear);

// Who a vehicle belongs to and what it is doing in town.
enum class Role : uint8_t {
  Household,  // a family's car, parked at home
  Abandoned,  // left at an empty or derelict house (on blocks), never moves
  TownBus,    // runs the bus loop on a timetable
  SchoolBus,  // morning and afternoon school runs
  Police,     // slow patrol
  Delivery,   // vans and trucks serving shops and workplaces
  Visitor,    // out-of-towners on the county road (not parked in town)
  Count
};
const char* toString(Role r);

struct Rgb { double r = 0.5, g = 0.5, b = 0.5; };

// ---------------------------------------------------------------- config
// One vehicle model in the roster. Generic shapes only.
struct Model {
  std::string id;            // e.g. "sedan_80s"
  std::string name;          // shown in debug / tools only, e.g. "Boxy sedan"
  Kind kind = Kind::Car;
  Style style = Style::Eighties;
  std::string mesh;          // UE asset path (Game/Content/ItsHistory/Vehicles/...), "" = placeholder box
  double lengthM = 4.6, widthM = 1.8, heightM = 1.45;
  double weight = 1.0;       // pick chance among models of its kind (any scale)
  double wealthMin = 0.0;    // owners poorer than this (0 poorest..1 richest) never pick it
  double maxSpeedKph = 110.0;
  double accel = 2.2;        // m/s^2, comfortable
  double decel = 3.5;        // m/s^2, comfortable braking
  int seats = 5;
  bool household = true;     // families may own it (false: town fleet / delivery only)
  std::string engineSound;   // Audio's sound id ("" = by kind), see Data/Audio
};

struct Paint {
  std::string id;            // e.g. "seafoam"
  Rgb color;
  double weight = 1.0;
  int style = -1;            // -1 any, else Style value it belongs to (two-tone browns are 80s)
};

struct FleetConfig {
  // Households
  double carsPerDriver = 0.75;     // expected cars per driving adult, before wealth
  double wealthCarBonus = 0.6;     // + this x wealth (0..1) cars per household
  int maxCarsPerHome = 3;
  double driverMinAge = 16.0, driverMaxAge = 88.0;
  double bikePerChild = 0.6;       // chance a child 7..17 has a bike
  double pickupChanceOutskirts = 0.35; // extra pickup share in outskirts/flats lots
  // Ownership cycles (years): how long a household keeps a car before it buys
  // another; richer households replace sooner.
  double keepYearsMin = 5.0, keepYearsMax = 18.0;
  double usedAgeMaxPoor = 14.0;    // years old a poor household's car is when bought
  double usedAgeMaxRich = 2.0;     // ... and a rich one's
  // Style mix by the age of the car (years old): an old car is likelier boxy.
  double styleWeights[3][int(Style::Count)] = {
      {0.15, 0.25, 0.60},  // car under 8 years old
      {0.30, 0.45, 0.25},  // 8..20
      {0.60, 0.35, 0.05}}; // over 20
  double styleAgeEdges[2] = {8.0, 20.0};
  // Wear (0..100, same scale as buildings)
  double wearPerYear = 3.2;        // a middling owner
  double careSpread = 0.5;         // care in [1-spread, 1+spread] (wear multiplier), hashed per car
  double poorCareMul = 1.25;       // poorest households' wear multiplier (lerp to 1 at richest)
  double townWearShare = 0.35;     // fraction of the town's mean building wear added to every car
  double homeWearShare = 0.25;     // fraction of the owner's house wear added
  double scrapWear = 92.0;         // at or above this a household car is replaced early
  // Abandoned cars at empty/derelict houses
  double abandonedChance = 0.35;   // per house at Shabby or worse with no occupant
  double abandonedMinHouseWear = 40.0;
  double yardWreckChance = 0.2;    // per lived-in house at Shabby or worse: a dead car on blocks in the yard
  // Run-down homes (house Wear >= rundownMinHouseWear) keep old cars longer
  double rundownMinHouseWear = 40.0;
  double rundownKeepMul = 1.5;     // cycle length x (1 + this x house stage floor / 100)
  double rundownUsedMul = 0.8;     // used age at purchase x (1 + this x house stage floor / 100)
  double rundownScrapWear = 96.0;  // they drive it until this (instead of scrapWear)
  // Town fleet
  int busMinPopulation = 60;       // below this the town bus stops running
  int schoolBusMinPupils = 6;
  int policeMinPopulation = 40;
  double deliveryPerOpenShop = 0.25;
  int maxDeliveryVans = 6;
  double townFleetKeepYears = 14.0; // town buys a new bus / cruiser this often (poorer town: older)
  double townFleetKeepWearMul = 1.0; // keep years x (1 + this x town mean wear / 100, at its stage's lower edge)
  // Misc
  int wealthBands = 3;             // wealth01 is quantised to this many bands for a car's choices (stable across small rank shifts)
  int visitorCars = 6;             // out-of-town cars on the county road this year (Role::Visitor)
  double dirtSpread = 0.4;         // dirt = wear/100 x [1-spread, 1+spread], hashed per car
};

struct TrafficConfig {
  // Car-following (Intelligent Driver Model) and driving manners.
  double minGapM = 2.0;
  double headwayS = 1.4;
  double accelExponent = 4.0;
  double speedFactorMin = 0.9, speedFactorMax = 1.08; // per driver, of the limit
  double turnSpeedKph = 18.0;      // through a junction when turning
  double stopDwellS = 1.2;         // full stop at a stop sign
  double signalCycleS = 40.0;      // per full cycle at a signal (two phases + amber)
  double amberS = 3.0;
  double junctionClearM = 9.0;     // stop line distance back from the node centre
  double fixedStepS = 0.1;         // Traffic::step integrates in steps of this
  // Weather (Lighting's state, 0..1)
  double rainSpeedMul = 0.85, snowSpeedMul = 0.6, fogSpeedMul = 0.8;
  double rainHeadwayMul = 1.3, snowHeadwayMul = 1.8;
  double headlightsNight = 0.35;   // Lighting nightAlpha above this: headlights on
  // Demand: share of a household's drivers that make a trip starting in each
  // clock hour (0..23), before season and weather. Commute peaks match NPC
  // life's calendar (work 9-17, school 8-15, one played day = one season).
  double hourly[24] = {0.00, 0.00, 0.00, 0.00, 0.00, 0.01, 0.03, 0.10, 0.16, 0.06,
                       0.04, 0.05, 0.07, 0.05, 0.05, 0.08, 0.10, 0.14, 0.08, 0.05,
                       0.04, 0.03, 0.01, 0.00};
  double seasonMul[4] = {1.0, 1.1, 1.0, 0.8};      // Spring, Summer, Autumn, Winter
  double bikeSeasonMul[4] = {0.8, 1.6, 0.6, 0.05};
  double rainTripMul = 0.85, snowTripMul = 0.55;   // fewer errands in bad weather
  double rainBikeMul = 0.2;
  double visitorsPerHour = 2.0;    // out-of-town cars on the county road at peak (x hourly shape)
  double maxActive = 60;           // cap on moving vehicles at once (perf); extra trips are skipped
  double hornAfterS = 2.5;         // blocked by the player/pedestrian this long: a short honk ...
  double hornRepeatS = 15.0;       // ... and not again for this long
  // Bus
  double busHeadwayH = 1.0;        // a bus every hour on the loop
  double busFirstHour = 6.0, busLastHour = 21.0;
  double busStopDwellS = 12.0;
  double schoolBusHours[2] = {7.25, 15.0};
  // Parking
  double kerbSpotM = 6.5;          // kerbside spot length
  double kerbSpotJunctionGapM = 12.0; // no parking this close to a node
  double drivewayOffsetM = 4.0;    // driveway spot: beside the house, this far from the door axis
};

struct Config {
  std::vector<Model> models;
  std::vector<Paint> paints;
  FleetConfig fleet;
  TrafficConfig traffic;
};

Config defaultConfig();
// Reads vehicles.json over the defaults; false (with a message) on a malformed file.
bool loadConfig(const std::string& jsonText, Config& out, std::string& error);
std::string dumpConfig(const Config& c);
int findModel(const Config& c, const std::string& id); // -1 if missing

// ---------------------------------------------------------------- the town, as Vehicles sees it
// Filled by the game from the sim (Adapters/FromSim.h) or by tests by hand.
struct Home {
  std::string address;       // sim Building::name == lots.json "address"
  uint64_t building = 0;     // sim BuildingId
  uint64_t household = 0;    // sim HouseholdId + 1 (0 = nobody lives here)
  int generation = 0;        // sim Building::generation (rebuilt lot = new abandoned-car roll)
  int drivers = 0;           // living members of driving age
  int children = 0;          // members aged 7..17 (bikes)
  double wealth01 = 0.5;     // household wealth rank in town, 0 poorest .. 1 richest
  double wear = 0.0;         // building Wear 0..100 (100 - condition)
  std::string district;      // lots.json district ("outskirts", "flats", ...), for pickups
};

struct Workplace {
  std::string address;
  uint64_t building = 0;
  std::string kind;          // "Shop", "Workplace", "School", "TownHall", ...
  bool open = true;
  int workers = 0;           // people who work (or study) here today
};

struct Town {
  uint64_t worldSeed = 1;
  int year = 0;              // sim year (World::year()): continuous across lives and gaps
  int population = 0;
  double meanWear = 0.0;     // mean building Wear 0..100
  std::vector<Home> homes;
  std::vector<Workplace> workplaces;
  int pupils = 0;
};

// ---------------------------------------------------------------- the fleet
struct Vehicle {
  uint32_t id = 0;           // index in Fleet::vehicles
  uint64_t key = 0;          // stable identity across rebuilds of the fleet (same car = same key)
  Role role = Role::Household;
  int model = -1;            // index into Config::models
  int paint = -1;            // index into Config::paints
  std::string home;          // address it parks at ("" for town fleet / visitors)
  uint64_t household = 0;    // owner (Home::household), 0 for town fleet
  int boughtYear = 0;        // sim year this owner got it
  double ageYears = 0.0;     // age of the vehicle itself now
  double wear = 0.0;         // 0..100
  WearStage stage = WearStage::New;
  double dirt = 0.0;         // 0..1 extra grime (material param), from wear + hash
  bool onBlocks = false;     // Abandoned: wheels off, never moves
  uint64_t seed = 0;         // per-vehicle seed for decals, dents, which hubcap is missing
};

struct Fleet {
  std::vector<Vehicle> vehicles;
  int count(Role r) const;
};

// The whole town's vehicles this year. Pure: same Config + Town = same Fleet.
Fleet buildFleet(const Config& c, const Town& town);

// A single household car slot, exposed for tests and the UE debug panel:
// what car household `household` has in `slot` in `year`.
Vehicle householdCar(const Config& c, const Town& town, const Home& home, int slot);

double vehicleWear(const Config& c, double ageYears, double care, double homeWear, double townWear);

} // namespace ihveh
