#pragma once
// House interiors for It's History (a game by Apoth/TP). Owner: Interiors (INT).
//
// Dresses a home from data (Data/Interiors/*.csv): hand-placed furniture slots,
// whose prop is chosen by who lives there, plus clutter that tells the
// household's story and ages with the building's Wear. Same inputs, same rooms:
// every choice is seeded from the building id and generation, so a later life
// that walks back in finds the same mug on the same table, only dustier.
//
// Plain C++17 under the sim core's rules: no engine headers, no exceptions,
// no RTTI, no <random>, no unordered containers, no libm transcendental calls.
// Unreal (and the tool in Tools/) turn the result into meshes.
#include <cstdint>
#include <string>
#include <vector>

namespace ihi {

// ---------------------------------------------------------------------------
// Data (loaded from Data/Interiors)
// ---------------------------------------------------------------------------
struct Rect {
  double x0 = 0, y0 = 0, x1 = 0, y1 = 0; // actor cm, x0 <= x1, y0 <= y1
  double area() const { return (x1 - x0) * (y1 - y0); }
  bool contains(double x, double y) const { return x >= x0 && x <= x1 && y >= y0 && y <= y1; }
  bool overlaps(const Rect& o) const { return x0 < o.x1 && o.x0 < x1 && y0 < o.y1 && o.y0 < y1; }
};

struct Room {
  std::string house, id, kind, label;
  int floor = 0;
  Rect box;
};

struct KeepOut {
  std::string house, id, why;
  int floor = 0;
  Rect box;
};

struct Slot {
  std::string house, room, id, group, needs, label;
  double x = 0, y = 0, z = 0; // z above the room's floor
  int yaw = 0;                // degrees, the way the prop's front faces (0 = +X)
};

struct Prop {
  std::string id, group, surface, catalog, needs, source, label;
  double w = 0, d = 0, h = 0, surfaceZ = 0;
  bool flat = false;
  int takenAt = 0, tipsAt = 0, coverAt = 0; // Wear thresholds in a vacant home; 0 = never
};

struct ClutterRule {
  std::string id, group, on, rooms, needs, note;
  double perM2 = 0;
  int max = 0;      // per surface (or room, for floor/wall/ceiling)
  int houseMax = 0; // per home; 0 = no cap
  double wearFrom = 0, wearFull = 0, fadeFrom = 0, fadeFull = 0;
  bool echo = false;
};

struct RecordRule {
  std::string kind, group, on;
  int hideBelow = 0;
};

// Data/Interiors/storeys.csv (INT-04): where each floor of a recipe stands. A recipe or
// floor with no row uses House A's (floor 0 at z 40 under 300 cm, floor 1 at z 360 under 280).
struct Storey {
  std::string house;
  int floor = 0;
  double z = 0;      // top of the floor, actor cm
  double height = 0; // floor to ceiling, cm
};

// Data/Interiors/windows.csv: each window's place, glass size and the way it faces
// (azimuth, degrees clockwise from north in the actor's frame; +Y = north). For Lighting.
struct Window {
  std::string house, room, id, curtain, note;
  int floor = 0;
  double x = 0, y = 0, sill = 0, width = 0, height = 0;
  double azimuth = 0; // 0 north, 90 east, 180 front (-Y), 270 west
  double size = 0;    // glass area / 6 m^2, 0..1
};

// Data/Interiors/doors.csv (INT-08): each recipe's outside doors, for porch lights and Gameplay.
// Same frame and wall line as Window; facing is 0, 90, 180 or 270 (the way the door faces out).
struct Door {
  std::string house, id, kind, note; // kind: "front" (the street door, porch light) or "back"
  int floor = 0;
  double x = 0, y = 0, z = 0;        // centre of the doorway in the wall; z = the threshold (floor top)
  double width = 0, height = 0;      // the opening, cm
  double facing = 0;                 // 0 north (+Y, back), 90 east, 180 front (-Y), 270 west
};

// Data/Interiors/recipes.csv (INT-06): which recipe dresses which sim building. A row
// matches the sim's BuildingKind name ("House", "School", "TownHall", "Cemetery",
// "Workplace") and Building::name ('*' = any other name of that kind). Lookups:
// Workplaces.h.
struct RecipeRow {
  std::string kind, workplace, recipe; // recipe "-" = no interior (yet)
  std::string jobTag;                  // "-" = from the workplace name (job_<snake case>)
  bool hasHours = false;
  double opens = 0, closes = 0;        // 0..24: lit hours of the work floors
  std::string workFloors;              // "*" or "0|1": floors the opening hours apply to
  std::string note;
};

struct LookRow {
  std::string stage, look;
  double wearMin = 0, wearMax = 0;
  int floors = 2;
};

struct Param {
  std::string name;
  double wearFrom = 0, wearFull = 0, lo = 0, hi = 0;
  bool hasVacant = false;
  double vacant = 0;
};

// Data/Interiors/tuning.csv. The defaults here must match the file (tests check).
struct Tuning {
  int elderAge = 65;
  int youngHomeMaxAge = 40;
  double readerMin = 0.65;
  double ambitiousMin = 0.7;
  double socialMin = 0.65;
  double romanticMin = 0.7;
  double tidyMin = 0.6;
  double messyMax = 0.4;
  double unhealthyMax = 0.3;
  double educatedMin = 0.6;
  double wealthyMin = 400;
  double poorMax = 40;
  int mourningDays = 365;
  int wearJitter = 8;
  double clutterGapCm = 4;
};

struct Data {
  std::vector<Room> rooms;
  std::vector<KeepOut> keepouts;
  std::vector<Slot> slots;
  std::vector<Prop> props;
  std::vector<ClutterRule> clutter;
  std::vector<RecordRule> records;
  std::vector<LookRow> looks;
  std::vector<Param> params;
  std::vector<Storey> storeys;
  std::vector<Window> windows;
  std::vector<Door> doors;
  std::vector<RecipeRow> recipes;
  Tuning tuning;

  const Room* room(const std::string& house, const std::string& id) const;
  const Prop* prop(const std::string& id) const;
  // Props of a group, in file order.
  std::vector<const Prop*> group(const std::string& group) const;
  // Floor top (actor cm) and floor-to-ceiling height of a recipe's floor (storeys.csv).
  double floorZ(const std::string& house, int floor) const;
  double ceilingHeight(const std::string& house, int floor) const;
};

// Parses one file's text (the name picks the format: "rooms.csv", "slots.csv", ...).
bool parseFile(const std::string& name, const std::string& text, Data& out, std::string& error);
// Reads every file from a directory (Data/Interiors). Plain fopen, no filesystem library.
bool loadDir(const std::string& dir, Data& out, std::string& error);
// The file names loadDir reads, in order.
const std::vector<std::string>& fileNames();

// ---------------------------------------------------------------------------
// Who lives here (filled from the sim by Unreal or a tool)
// ---------------------------------------------------------------------------
struct Occupant {
  int age = 30;
  double conscientiousness = 0.5, intelligence = 0.5, ambition = 0.5, sociability = 0.5,
         romanticism = 0.5;
  double lifestyle = 0.5;  // sim Person::lifestyle, 0 unhealthy .. 1 healthy
  double education = 0.0;  // sim Person::education
  std::string job;         // sim workplace name ("Diner"), "" if none
  bool player = false;     // the player's current incarnation
};

struct RecordIn {
  int64_t id = -1;         // sim RecordId
  std::string kind;        // sim toString(RecordKind), e.g. "Diary"
  bool destroyed = false;
  bool byOccupant = false; // written by someone who lives here now
};

struct Blocked {           // a piece the player placed in build mode: the slot under it stays empty
  int floor = 0;
  Rect box;
};

struct House {
  std::string recipe = "house_a"; // rooms.csv 'house'
  int64_t buildingId = 0;         // sim BuildingId
  int generation = 0;             // sim Building::generation
  double wear = 0;                // 0..100 = 100 - sim Building::condition
  std::vector<Occupant> occupants; // empty = nobody lives here
  bool married = false;
  double wealth = 120;            // sim Household::wealth
  int daysSinceDeath = -1;        // a member of this household died this many days ago; -1 = none
  bool pastSelf = false;          // one of the player's past incarnations lived here
  bool hadChildren = false;       // children grew up here (now or before)
  std::vector<RecordIn> records;  // sim Records whose location is this building
  std::vector<Blocked> blocked;
  std::vector<std::string> extraTags; // anything else Unreal wants to test in 'needs'
                                      // (a workplace: "workplace", "job_<name>"; Interiors.md)
  // Tags of the last household that lived here (tagsFor on them, the day they left
  // or died). An empty house keeps their furniture and what they left behind, so
  // a later life walks into the widow's front room, not a stranger's.
  std::vector<std::string> lastTags;
};

// The story tags 'needs' columns test, sorted and unique: vacant, baby, toddler,
// child, teen, elder, family, family_big, was_family, young_home, married,
// reader, ambitious, social, romantic, tidy, messy, unhealthy, educated,
// wealthy, poor, mourning, echo, player, job_<workplace in snake case>.
std::vector<std::string> tagsFor(const House& house, const Tuning& t);
// The tags dress() tests: tagsFor, and in an empty house also the last household's
// lasting tags (not mourning, player or anything about being there now).
std::vector<std::string> dressTags(const House& house, const Tuning& t);

// Evaluates a needs expression ("-", "a+!b", "a|b+c") against sorted tags.
bool needsMet(const std::string& needs, const std::vector<std::string>& tags);
// Number of positive tags an expression asks for (how specific a variant is).
int needsWeight(const std::string& needs);

// ---------------------------------------------------------------------------
// Result
// ---------------------------------------------------------------------------
enum class Kind : uint8_t { Furniture, Clutter, Record };
const char* kindName(Kind k);

struct Placement {
  Kind kind = Kind::Furniture;
  std::string prop, group, room, slot, rule; // slot for furniture, rule for clutter
  int floor = 0;
  double x = 0, y = 0, z = 0; // actor cm; z absolute (the prop's base)
  double yaw = 0;             // degrees
  int tilt = 0;               // 0 upright; 90 knocked over on its side
  bool covered = false;       // under a dust sheet
  bool echo = false;          // belonged to one of the player's past lives
  bool hidden = false;        // a record tucked away (drawer, under the mattress)
  double dust = 0;            // 0..1
  int64_t record = -1;        // sim RecordId for readable records
};

struct ParamValue {
  std::string name;
  double value = 0;
};

struct Result {
  std::string stage, look;    // e.g. "shabby", "worn"
  std::vector<std::string> tags;
  std::vector<ParamValue> params;
  std::vector<Placement> placements;
  int taken = 0;              // furniture carried off (vacant homes)
};

// Dresses one home. Never fails: unknown recipe or empty lot = no placements.
Result dress(const Data& data, const House& house);

// Stable JSON of a result (the Unreal editor script reads it) and a hash of it,
// so GCC, Clang and MSVC can be checked to agree.
std::string toJson(const Result& r, const House& house);
uint64_t resultHash(const Result& r, const House& house);

// Small shared helpers (also used by tests and tools).
double smoothstep(double e0, double e1, double x);
uint64_t mix(uint64_t h, uint64_t v);
uint64_t mixStr(uint64_t h, const std::string& s);
// The tag a job (sim workplace name) gives: "job_" + snake case ("Corner Store" ->
// "job_corner_store"); "" when the name has no letters or digits.
std::string jobTag(const std::string& job);

} // namespace ihi
