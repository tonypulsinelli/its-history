#pragma once
// Room light from Lighting, our side of it (a game by Apoth/TP). Owner: Interiors (INT), INT-07.
//
// The Lighting studio's model (Libs/Lighting Interior.h, AIHLightingAtmosphere::EvaluateRoomLight
// in Unreal) lights one room through one window. These engine-free helpers decide what the
// Unreal module (AIHInteriorActor) asks it: which rooms have which windows, the room kind
// Lighting knows, who is in and whether they are asleep, the building's upkeep, and which of a
// room's windows wins. Same rules as Interiors.h: plain C++17, no engine headers, no libm
// transcendentals, no unordered containers.
#include "ItsHistoryInteriors/Interiors.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ihi {

// ---------------------------------------------------------------------------
// Rooms and their windows
// ---------------------------------------------------------------------------
// One room of a recipe and its windows. `windows` are indices into the recipe's own window
// list: the windows.csv rows of that recipe in file order, the order of
// AIHInteriorActor::GetWindows().
struct RoomWindows {
  std::string room, kind; // rooms.csv id and kind
  int floor = 0;
  std::vector<std::size_t> windows;
};
// Every room of the recipe, in rooms.csv order (rooms with no window have none listed).
std::vector<RoomWindows> roomWindows(const Data& data, const std::string& recipe);

// The window whose daylight is brightest (the first on a tie), or -1 for none. A room with
// two windows is evaluated once per window and lit from the brighter (Interiors.md, INT-07).
int brighterWindow(const std::vector<double>& daylight);

// ---------------------------------------------------------------------------
// Room kinds Lighting knows
// ---------------------------------------------------------------------------
// Lighting's room kinds (ihl::RoomKind names, plus "landing"), as its roomKindFromString reads.
const std::vector<std::string>& lightingRoomKinds();
// The Lighting kind for a rooms.csv kind: Lighting's own names pass through; ours map to the
// nearest (back_hall, corridor: hall; washroom: bath; storeroom: back_room; diner_kitchen:
// kitchen; shop, diner, staff_room: workplace). Unknown: "living", Lighting's fallback, and
// `known` (if given) is set false.
const char* lightingRoomKind(const std::string& kind, bool* known = nullptr);

// ---------------------------------------------------------------------------
// Who is in, and asleep
// ---------------------------------------------------------------------------
// Life stages as the sim's ih::LifeStage (Adolescent = Teen), for bedtimes.
enum class SleepStage : uint8_t { Infant, Child, Teen, Adult, Elder };

// The stage for an age in years: the same cut as the sim's World::stageOf (infant under 4,
// child under 13, then the sim's population.adultAge and elderAge).
SleepStage sleepStageForAge(double ageYears, int adultAge, int elderAge);

// When a stage wakes and goes to bed, clock hours 0..24. Not ours: the NPC studio's townsfolk
// rhythm (Data/NPC/townsfolk.json "stages" wake and bed, Libs/NPC StageRhythm, without the
// per-person jitter), which is what the town's households actually do. A test checks they match.
struct SleepHours {
  double wake = 6.5;
  double bed = 22.75;
};
SleepHours sleepHours(SleepStage s);

// Whether someone with these hours is asleep at the hour (any real number; taken mod 24).
// bed > wake: from bed to midnight and from midnight to wake. bed < wake: between them.
// bed == wake: never.
bool asleepAt(const SleepHours& h, double hour);
// The household has gone to bed: everyone in it is asleep. False for nobody.
bool householdAsleep(const std::vector<SleepStage>& people, double hour);

// What one room tells Lighting (EvaluateRoomLight bOccupied and bAsleep).
struct RoomPresence {
  bool occupied = false;
  bool asleep = false;
};
// people: anyone lives (or works, or learns) here now (the sim bridge; a shut business: none).
// householdAsleep: of those people (householdAsleep() above).
// workRoom: the room is on a work floor of a building with opening hours (recipes.csv
// work_floors); openNow: inside those hours. A work room is occupied when there are people
// and it is open, and nobody sleeps at work. Any other room (a home, the flat over the shop)
// is occupied when there are people, asleep when they all are.
RoomPresence roomPresence(bool people, bool householdAsleep, bool workRoom, bool openNow);

// The test override on an interior (AIHInteriorActor::ForceOccupied, the -ihintproof run):
// -1 = none (`computed` as is), 0 = vacant (nobody in, so nobody asleep), 1 = occupied (in, and
// asleep stays as computed: a household that has gone to bed is still asleep; an empty house has
// nobody to be asleep). Any other value: none.
RoomPresence forcePresence(const RoomPresence& computed, int forceOccupied);

// Lighting's upkeep 0..1 from the sim's Building::condition 0..100 (NaN: kept up, as dress()
// reads a NaN wear as 0).
double upkeepFromCondition(double condition);

// ---------------------------------------------------------------------------
// The interior light proof (-ihintproof, AIHInteriorProof)
// ---------------------------------------------------------------------------
// A camera for one proof view, in the interior actor's space (cm): where it stands and the
// point it looks at.
struct ProofCamera {
  double x = 0, y = 0, z = 0;
  double lookX = 0, lookY = 0, lookZ = 0;
};
// The street view: on the lot's centre line, `distance` cm out in front (-Y), `height` cm up,
// looking at the front's centre line (x 0, y 0) at `lookZ`.
ProofCamera streetProofCamera(double distance, double height, double lookZ);
// Inside a room (rooms.csv box, storeys.csv floor top): `inset` cm in from the corner farthest
// from the room's first windows.csv window (so the view takes in that window; a room with no
// window: the x0/y1 corner), `eye` cm above the floor, looking at the room's centre at
// `lookHeight` above the floor. False if the recipe has no such room. An inset over half the
// room's width or depth is clamped to the room's middle.
bool roomProofCamera(const Data& data, const std::string& recipe, const std::string& room,
                     double inset, double eye, double lookHeight, ProofCamera& out);
// The proof's clock hours: noon, dusk, evening, late night.
const std::vector<double>& proofHours();
// A shot's file stem: <building>_<view>_<HHMM>_<occ|vac|cur>, e.g. house_a_living_1930_occ.
// occupancy: 1 occ, 0 vac, anything else cur (no override: a build without Lighting).
std::string proofShotName(const std::string& building, const std::string& view, double hour,
                          int occupancy);

} // namespace ihi
