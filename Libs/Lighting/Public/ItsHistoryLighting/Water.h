// The Falls and the Marrow through the seasons (Lighting studio, card LGT-05).
//
// The Marrow drops 7.9 m over a limestone shelf at the north end of town (the
// Falls, Data/Town/town_plan.json river.falls) and runs south past River
// Street and Marrow's Walk. This turns the outdoor light and the day's weather
// into everything the water needs: how hard the Falls pour, how high, fast and
// muddy the river runs, ice and icicles in winter, the mist and spray (and its
// colour), the chance of a rainbow in the spray, foam, the water's tint,
// surface ripples, and a loudness hint for Audio's roar.
//
// Same rules as Lighting.h: plain C++17, stateless and deterministic (a pure
// function of its inputs; per-day variation hashes the world seed and played
// day, never World::rng), no std:: trig or exp. Every tunable is in
// WaterConfig, which round-trips through Data/Lighting/water.json
// (its_history_water_proto --dump-config; a test byte-compares it).
//
// Rain earlier in the played day raises the river later: the history since
// dawn is re-evaluated through ihl::evaluate with the same seed, day and
// forced season/weather, so pass the same values in WaterInput as in Input.
// Each played day starts from the season's baseline at dawn (one played day is
// one season, so yesterday's water belongs to another season).
#pragma once

#include "ItsHistoryLighting/Lighting.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ihl {

// What the water does in one season, on a dry day with no history.
struct WaterSeasonParams {
  std::string id;
  double flow = 0.5;       // Falls flow 0..1 (spring melt ~1, summer ~0.35)
  double level = 0.5;      // river level 0..1 (0 summer low water .. 1 bank-full)
  double turbidity = 0.1;  // 0 clear .. 1 thick brown
  double ice = 0.0;        // edge ice at dawn after a clear night 0..1
  double icicles = 0.0;    // icicle curtain on the Falls' lip 0..1
  double cold = 0.0;       // how cold the air is at dawn 0..1 (mist shows more)
  Rgb tint;                // water colour (sRGB) when clear
};

struct WaterConfig {
  // History: rain (and melting snow) since dawn reaches the river with a lag.
  double stepHours = 0.5;         // integration step over the day so far
  double lagHours = 2.0;          // runoff ramps up over this long after rain falls ...
  double decayHours = 4.0;        // ... then halves after this long again
  double meltRunoff = 6.0;        // snow cover lost (0..1) counts as this many hours of full rain
  double flowPerRunoff = 0.13;    // Falls flow per hour of full rain (lagged)
  double levelPerRunoff = 0.10;
  double turbidityPerRunoff = 0.22;
  double dayJitter = 0.06;        // +- this fraction of flow/level, per played day
  // River speed (0 still .. 1 torrent)
  double speedBase = 0.15;
  double speedPerFlow = 0.55;
  double speedPerLevel = 0.25;
  // Ice
  double iceCloudLoss = 0.35;     // an overcast dawn has this much less ice than a clear one
  double thawSunHours = 3.0;      // hours of full sun to reach the full afternoon thaw
  double thawMax = 0.5;           // the most ice a sunny afternoon melts
  double refreezePerHour = 0.12;  // thaw lost per hour without sun
  double fallsIceRatio = 0.55;    // the Falls freeze less than the slack edges
  double icicleThaw = 0.4;
  // Mist and spray
  double sprayPerFlow = 1.0;      // spray amount per unit flow
  double mistBase = 0.45;         // visible mist per unit spray, mild air, high sun, still
  double mistColdBoost = 0.9;     // x (1 + this) on a cold morning
  double mistLowSunBoost = 0.5;   // x (1 + this) backlit by a low sun
  double mistLowSunElevDeg = 20.0;// the low-sun boost is gone above this
  double mistWarmElevDeg = 35.0;  // the cold boost is gone with the sun this high
  double mistWindLoss = 0.6;      // full wind blows this fraction away
  double mistFromFog = 0.3;       // valley fog adds to the mist
  double mistSunMix = 0.65;       // mist colour: fog colour -> sun colour when sunlit
  // Rainbow in the spray (sun behind the viewer, 5..42 degrees high)
  double rainbowMinElevDeg = 5.0;
  double rainbowMaxElevDeg = 42.0;
  double rainbowEdgeDeg = 3.0;    // soft edges of the window
  double rainbowSprayMin = 0.2;
  double rainbowSprayFull = 0.6;
  double rainbowCloudClear = 0.3; // full chance up to this cloud cover ...
  double rainbowCloudNone = 0.7;  // ... none from this
  // Foam, ripples, roar
  double foamPerFlow = 0.75;
  double foamPerTurbidity = 0.2;
  double ripplePerRain = 0.8;
  double ripplePerWind = 0.45;
  double roarBase = 0.12;
  double roarPerFlow = 0.85;
  double roarIceDamp = 0.35;      // a part-frozen Falls is quieter
  // Tint
  Rgb muddyTint;                  // after storms and melt (set in defaultWaterConfig)
  double muddyMix = 0.85;         // tint at full turbidity
  // The sim's flood (WaterInput::simFlood)
  double floodLevel = 0.97;
  double floodFlow = 1.0;
  double floodTurbidity = 0.9;
  double floodIceKeep = 0.3;      // floods break up the ice
  std::vector<WaterSeasonParams> seasons; // Spring, Summer, Autumn, Winter
};

WaterConfig defaultWaterConfig();
// Reads water.json over the defaults; false (with a message) on a malformed file.
bool loadWaterConfig(const std::string& jsonText, WaterConfig& out, std::string& error);
std::string dumpWaterConfig(const WaterConfig& c);

struct WaterInput {
  uint64_t worldSeed = 1;
  int64_t playedDay = 0;
  bool simFlood = false;      // the sim says the river is in flood (Input::simFlood)
  bool simStorm = false;      // the sim's storm (Input::simStorm): its rain feeds the runoff
  int forceSeason = -1;       // same as Input (shots); -1 = from the day
  int forceWeather = -1;      // same as Input; -1 = rolled
  const Config* lighting = nullptr; // the lighting config the outdoor state came from (null = defaults)
};
// The water input matching a light Input.
WaterInput waterInputFor(const Input& in, const Config* lighting = nullptr);

struct WaterState {
  double fallsFlow = 0.0;     // how hard the Falls pour (mesh speed, curtain thickness)
  double riverLevel = 0.0;    // 0 low water .. 1 bank-full (water plane height)
  double riverSpeed = 0.0;    // flow speed (flowmap panning)
  double turbidity = 0.0;     // 0 clear .. 1 brown (depth fade, scattering)
  double runoff = 0.0;        // lagged rain + melt reaching the river now, in hours of full rain (unbounded)
  double riverIce = 0.0;      // ice on the slack river edges and the plunge pool rim
  double fallsIce = 0.0;      // ice on the Falls' face and rocks
  double icicles = 0.0;       // icicle curtain on the lip
  double spray = 0.0;         // spray amount (particle spawn rate)
  double mist = 0.0;          // how visible the mist is (opacity)
  Rgb mistColor;              // sRGB, lit by the sun or the fog
  double rainbow = 0.0;       // 0..1 chance/strength of a spray rainbow now
  double rainbowAzimuthDeg = 0.0; // where it shows: opposite the sun, clockwise from north
  double foam = 0.0;          // white water at the foot of the Falls and the riffles
  Rgb tint;                   // water colour sRGB (green-blue summer, brown after storms, grey winter)
  double ripple = 0.0;        // surface ripple from rain and wind
  double roar = 0.0;          // loudness hint for Audio's Falls loop
};

WaterState evaluateWater(const WaterConfig& c, const LightState& outdoor, const WaterInput& in);

} // namespace ihl
