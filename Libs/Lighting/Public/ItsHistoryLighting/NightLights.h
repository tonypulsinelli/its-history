// Night lights for Marrow Falls (Lighting studio, card LGT-06).
//
// Street lamps: high-pressure sodium on cobra heads. Each lamp has its own
// photocell (they don't all switch at once), strikes dim and pinkish and warms
// to full orange over the evening ramp, and in a run-down town some are dead
// and some cycle on and off at end of life. In the morning they just go out.
//
// Houses seen from the street: how many of a house's windows are lit (the
// share; which ones comes from windowLit()), how bright and what colour (TV
// blue in the evening), and the porch light (left on for whoever is out, some
// houses with a yellow bug bulb). Built on evaluateInterior(), so a lit window
// outside agrees with the room inside. "Only occupied homes light up": an
// empty house shows at most its porch light.
//
// Rules (the sim core's, see the repo CLAUDE.md):
// - Stateless and deterministic: pure functions of their arguments. Variation
//   hashes the world seed, lamp/house id and played day; never World::rng.
// - Only + - * / and floor: same bits on every compiler.
// - Every tunable is in NightLightConfig, which round-trips through
//   Data/Lighting/nightlights.json (its_history_nightlights_proto --dump-config;
//   a test byte-compares the file with the C++ defaults).
//
// Colours are sRGB 0..1.
#pragma once

#include "ItsHistoryLighting/Interior.h"
#include "ItsHistoryLighting/Lighting.h"

#include <cstdint>
#include <string>

namespace ihl {

struct NightLightConfig {
  // Street lamps. LightState.streetLights (0..1) is the town's darkness ramp;
  // each lamp switches on when it passes the lamp's own photocell threshold.
  double photocellMin = 0.05;      // the most sensitive photocell
  double photocellMax = 0.55;      // the laziest
  double warmupSpan = 0.35;        // evening: full output this far (in streetLights) past the threshold
  double strikeLevel = 0.12;       // output the moment the arc strikes, x full
  Rgb strikeColor;                 // ~#FF5E5E pinkish red, warming to LightState.streetLightColor
  double deadChanceRunDown = 0.3;  // share of lamps out at upkeep 0 (none at upkeep 1)
  double cyclingChanceRunDown = 0.15; // share cycling on and off at upkeep 0
  double repairDays = 4.0;         // played days a dead or cycling lamp (or burnt-out porch bulb) stays that way (4 = a year)
  double cyclePeriodMin = 40.0;    // seconds per off-on cycle (the engine animates it)
  double cyclePeriodMax = 110.0;
  double globeOffGlow = 0.0;       // globe emissive with the lamp off (0 = dark glass)

  // Houses from the street
  double litShareAwakeMin = 0.35;  // share of windows lit with someone home and awake at night ...
  double litShareAwakeMax = 0.8;   // ... per house and night between these
  double litShareAsleep = 0.15;    // asleep with the hall light left on (else dark)
  double porchHomeChance = 0.25;   // per house and night: porch light on while everyone is home
  double porchAwayChance = 0.8;    // ... while the house is empty (left on for whoever comes back)
  double porchOffAfterBed = 0.6;   // share of those porches switched off at bedtime
  double bugBulbChance = 0.15;     // per house (fixture): a yellow bug bulb
  Rgb porchColor;                  // ~#FFD49A
  Rgb bugBulbColor;                // ~#FFD84A
  double porchCandela = 45.0;      // at full
  double porchRunDownDead = 0.4;   // share of porch bulbs burnt out at upkeep 0
};

NightLightConfig defaultNightLightConfig();
// Reads nightlights.json over the defaults; false (with a message) and `out` untouched on a malformed file.
bool loadNightLightConfig(const std::string& jsonText, NightLightConfig& out, std::string& error);
std::string dumpNightLightConfig(const NightLightConfig& c);

struct StreetLampInput {
  int32_t lampId = 0;        // stable per lamp (street dressing index)
  double upkeep = 1.0;       // 0 run-down .. 1 kept up (the street's or town's)
  uint64_t worldSeed = 1;
  int64_t playedDay = 0;
};

struct StreetLamp {
  double level = 0.0;        // 0..1 output now (x LightState full candela)
  Rgb color;                 // sRGB: strike colour warming to sodium
  double candela = 0.0;      // per lamp, now
  double globe = 0.0;        // 0..1 globe emissive
  bool dead = false;         // burnt out (dark all night)
  bool cycling = false;      // end-of-life: the engine fades it off and back on
  double cyclePeriodSec = 0.0;
};

StreetLamp evaluateStreetLamp(const NightLightConfig& c, const Config& light, const LightState& outdoor,
                              const StreetLampInput& in);

struct HouseWindowsInput {
  int32_t houseId = 0;
  bool occupied = false;     // someone is home (the sim decides)
  bool asleep = false;       // the household has gone to bed
  double frontAzimuthDeg = 180.0; // the direction the front windows face OUT (clockwise from north)
  double upkeep = 1.0;
  uint64_t worldSeed = 1;
  int64_t playedDay = 0;
};

struct HouseWindows {
  double litShare = 0.0;     // 0..1 share of windows lit (windowLit picks which)
  double emissive = 0.0;     // 0..1 brightness of a lit window
  Rgb color;                 // sRGB (lamp warmth, TV blue in the evening)
  double flicker = 0.0;      // 0..1 run-down lamp flicker (from the front room)
  double tv = 0.0;           // 0..1 TV share of the front room's glow
  double porch = 0.0;        // 0..1 porch light
  Rgb porchColor;
  double porchCandela = 0.0;
};

HouseWindows evaluateHouseWindows(const NightLightConfig& c, const InteriorConfig& interior,
                                  const LightState& outdoor, const HouseWindowsInput& in);

// Is window `windowIndex` of this house lit tonight? Stable per house and night,
// so the same windows stay lit while litShare holds; more turn on as it rises.
bool windowLit(const HouseWindows& w, uint64_t worldSeed, int32_t houseId, int64_t playedDay, int32_t windowIndex);

} // namespace ihl
