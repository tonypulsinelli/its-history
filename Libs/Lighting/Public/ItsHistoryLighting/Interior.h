// Indoor light for Marrow Falls (Lighting studio, card LGT-08).
//
// One room, one moment: daylight through its window (with a sun patch on the
// floor when the sun is in front of the glass), bounce light, practical lamps,
// the TV's blue flicker, and how bright its window reads from the street at
// night. The outdoor light comes from ihl::evaluate(); the room (kind, window
// facing and size) from the Interiors studio; who is home and awake from the sim.
//
// Rules (the sim core's, see the repo CLAUDE.md):
// - Stateless and deterministic: evaluateInterior() is a pure function of its
//   arguments. Per-house variation (which kitchens have a fluorescent tube,
//   whether the TV is on tonight, the hall light left on) hashes the world
//   seed, played day and house id; it never touches World::rng (visual only).
// - Only + - * / sqrt floor and ihl::dmath: same bits on every compiler.
// - Every tunable is in InteriorConfig, which round-trips through
//   Data/Lighting/interior.json (its_history_lighting_interior_proto
//   --dump-interior;
//   a test byte-compares the file with the C++ defaults).
// - "Only occupied homes light up": an empty room has no lamps, no TV and a
//   dark window, whatever the hour.
//
// Colours are sRGB 0..1; intensities are multipliers on the project's noon
// values, like LightState.
#pragma once

#include "ItsHistoryLighting/Lighting.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ihl {

// Room kinds. The lower-case names match Libs/Interiors room `kind`
// (Data/Interiors/rooms.csv); "landing" reads as Hall.
enum class RoomKind : uint8_t {
  Kitchen, Living, Dining, Bedroom, Bath, Hall, Basement, BackRoom, Workplace, Classroom, Count
};
const char* toString(RoomKind k); // "kitchen", "living", ..., "back_room", "workplace", "classroom"
bool roomKindFromString(const std::string& s, RoomKind& out); // also Interiors' aliases: landing/back_hall/corridor (Hall), washroom (Bath), storeroom (BackRoom), diner_kitchen (Kitchen), shop/diner/staff_room (Workplace)

struct RoomLightParams {
  std::string id;                // toString(RoomKind), in enum order
  double lampLevel = 1.0;        // lamps at full when on, 0..1 (bedrooms dimmer than kitchens)
  double fluorescentChance = 0.0;// share of houses whose lamp here is a cool tube instead of tungsten
  double candelaMul = 1.0;       // x InteriorConfig::lampCandela
};

struct InteriorConfig {
  double dawnClockHour = 5.0;        // keep equal to lighting.json site.dawnClockHour (clock = dawn + hoursSinceDawn)
  // Daylight through the window
  double windowTransmission = 0.55;  // glass, frame and curtains
  double skyShare = 0.6;             // how much of the sky light a window passes (x windowSize)
  double sunShare = 0.5;             // direct sun when it faces the glass square on (x windowSize)
  Rgb skyColor;                      // diffuse sky light colour (set in defaultInteriorConfig)
  double sunPatchFullDot = 0.35;     // window normal . sun direction at which the patch is full
  double sunPatchMinElevDeg = 0.5;   // no patch below this sun height ...
  double sunPatchFadeDeg = 4.0;      // ... fading in over this many degrees
  // Bounce
  double bounceDaylight = 0.35;
  double bounceLamp = 0.3;
  double bounceTv = 0.15;
  // Lamps
  double lampOnDaylight = 0.05;      // lamps fully on when daylight inside is below this ...
  double lampOffDaylight = 0.14;     // ... and off above this
  double lampNightFrom = 0.25;       // or when outdoor nightAlpha rises from here ...
  double lampNightFull = 0.7;        // ... to here
  Rgb tungstenColor;                 // ~#FFC98A
  Rgb fluorescentColor;              // ~#F2F5FF
  double lampCandela = 180.0;        // per lamp at full
  double runDownDim = 0.65;          // lamps at upkeep 0 are this bright (x full)
  double flickerChanceRunDown = 0.5; // chance (per house and day) a lamp flickers at upkeep 0; 0 at upkeep 1
  double hallLeftOnChance = 0.12;    // per house and night: the hall light stays on after bedtime
  double hallLeftOnLevel = 0.35;
  // TV (Living rooms, evening, someone home and awake)
  double tvChance = 0.7;             // per house and evening
  double tvStartClockHour = 18.0;
  double tvEndClockHour = 23.5;
  double tvFadeHours = 0.25;
  double tvLevel = 0.6;
  Rgb tvColor;                       // #9CC8FF (lighting_presets.json night_lights.window_tv)
  // Window seen from the street
  double windowFromLamp = 1.0;
  double windowFromTv = 0.45;
  double windowDayVisible = 0.1;     // a lit window by day reads this much (x at night)
  // Indoor exposure hint (EV added to auto exposure indoors)
  double lampBrightness = 0.12;      // lamps at full, on the daylight scale
  double exposureKey = 0.25;         // indoor brightness that needs no correction
  double exposureStrength = 0.6;     // fraction of the full log2 correction
  double exposureMin = -1.0, exposureMax = 2.0;
  std::vector<RoomLightParams> rooms; // one per RoomKind, in enum order
};

InteriorConfig defaultInteriorConfig();
// Reads interior.json over the defaults; false (with a message) on a malformed file.
bool loadInteriorConfig(const std::string& jsonText, InteriorConfig& out, std::string& error);
std::string dumpInteriorConfig(const InteriorConfig& c);

struct InteriorInput {
  RoomKind room = RoomKind::Living;
  bool occupied = false;       // someone is home (the sim decides)
  bool asleep = false;         // the household has gone to bed
  double windowAzimuthDeg = 180.0; // direction the window faces OUT, clockwise from north (like sunAzimuthDeg)
  double windowSize = 0.5;     // 0 no window (basement) .. 1 a big bay
  double upkeep = 1.0;         // 0 run-down (dimmer, flicker-prone) .. 1 kept up
  uint64_t worldSeed = 1;
  int64_t playedDay = 0;
  int32_t houseId = 0;
};

struct InteriorLight {
  double daylight = 0.0;       // daylight inside, x noon
  Rgb daylightColor;
  double sunPatch = 0.0;       // 0..1 the sun's square on the floor
  double ambient = 0.0;        // bounce light, x noon
  Rgb ambientColor;
  double lamps = 0.0;          // practical lamps 0..1
  Rgb lampColor;
  bool fluorescent = false;
  double lampCandela = 0.0;    // per lamp, now: already lamps x config candela x room (don't multiply by lamps again)
  double lampFlicker = 0.0;    // 0 steady .. 1 badly flickering (the engine animates it)
  double tv = 0.0;             // 0..1
  Rgb tvColor;                 // the engine flickers around this
  double windowEmissive = 0.0; // 0..1, the window seen from the street
  Rgb windowColor;
  double exposureBias = 0.0;   // EV hint for an indoor camera
};

InteriorLight evaluateInterior(const InteriorConfig& c, const LightState& outdoor, const InteriorInput& in);

} // namespace ihl
