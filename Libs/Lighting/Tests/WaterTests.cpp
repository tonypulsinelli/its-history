// Libs/Lighting water tests (LGT-05). Plain asserts, no framework.
#include "ItsHistoryLighting/Water.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

using namespace ihl;

static int failures = 0, checks = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    ++checks;                                                           \
    if (!(cond)) {                                                      \
      ++failures;                                                       \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);       \
    }                                                                   \
  } while (0)

static const Config& light() {
  static const Config c = defaultConfig();
  return c;
}

static Input at(int season, double clock, int weather = int(Weather::Clear), uint64_t seed = 1, int64_t day = 0) {
  Input in;
  in.worldSeed = seed;
  in.playedDay = day;
  in.forceSeason = season;
  in.forceWeather = weather;
  in.clockHour = clock;
  return in;
}

static WaterState water(const Input& in, bool flood = false, const WaterConfig& wc = defaultWaterConfig()) {
  WaterInput wi = waterInputFor(in, &light());
  wi.simFlood = flood;
  return evaluateWater(wc, evaluate(light(), in), wi);
}

static double dawnClock(int season) { return clockHourAtSunElevation(light(), Season(season), 1.0, true); }

static void testSeasons() {
  const double noon = noonClockHour(light());
  for (uint64_t seed = 1; seed <= 20; ++seed) {
    const double spring = water(at(0, noon, int(Weather::Clear), seed, int64_t(seed))).fallsFlow;
    const double summer = water(at(1, noon, int(Weather::Clear), seed, int64_t(seed))).fallsFlow;
    const double autumn = water(at(2, noon, int(Weather::Clear), seed, int64_t(seed))).fallsFlow;
    CHECK(spring > autumn && autumn > summer);
    CHECK(spring > 0.85 && summer > 0.25 && summer < 0.45);
  }
  // Summer water is green-blue, winter's grey; icicles only in winter.
  const WaterState summer = water(at(1, noon));
  const WaterState winter = water(at(3, noon));
  CHECK(summer.tint.b > summer.tint.r && summer.tint.g > summer.tint.r);
  const double wMax = winter.tint.r > winter.tint.b ? winter.tint.r : winter.tint.b;
  const double wMin = winter.tint.g < winter.tint.r ? winter.tint.g : winter.tint.r;
  CHECK(wMax - wMin < 0.1);
  CHECK(summer.icicles == 0.0 && summer.riverIce == 0.0 && winter.icicles > 0.4);
  // A fuller Falls roars louder and sprays more.
  const WaterState spring = water(at(0, noon));
  CHECK(spring.roar > summer.roar && spring.spray > summer.spray && spring.foam > summer.foam);
  CHECK(spring.riverSpeed > summer.riverSpeed);
}

static void testIce() {
  // Winter dawn: ice on the edges, thinner after a sunny afternoon, more after a clear night than a snowy one.
  const WaterState dawn = water(at(3, dawnClock(3)));
  CHECK(dawn.riverIce > 0.3 && dawn.fallsIce > 0.0 && dawn.fallsIce < dawn.riverIce);
  const double afternoon = clockHourAtSunElevation(light(), Season::Winter, 10.0, false);
  const WaterState pm = water(at(3, afternoon));
  CHECK(pm.riverIce < dawn.riverIce && pm.riverIce > 0.1);
  CHECK(pm.icicles < dawn.icicles);
  const WaterState overcastDawn = water(at(3, dawnClock(3), int(Weather::Overcast)));
  CHECK(overcastDawn.riverIce < dawn.riverIce && overcastDawn.riverIce > 0.3);
  // Ice dulls the roar.
  WaterConfig noIce = defaultWaterConfig();
  noIce.seasons[3].ice = 0.0;
  CHECK(water(at(3, dawnClock(3)), false, noIce).roar > dawn.roar);
}

static void testSimStorm() {
  // A summer sim storm (no forced weather): its all-day rain swells the Falls by afternoon.
  for (uint64_t seed = 1; seed <= 4; ++seed) {
    Input storm = at(1, 16.0, -1, seed, 1);
    storm.simStorm = true;
    const WaterInput wi = waterInputFor(storm, &light());
    CHECK(wi.simStorm && !wi.simFlood);
    const WaterState s = evaluateWater(defaultWaterConfig(), evaluate(light(), storm), wi);
    const WaterState calm = water(at(1, 16.0, int(Weather::Clear), seed, 1));
    CHECK(s.runoff > 1.0 && calm.runoff == 0.0);
    CHECK(s.fallsFlow > calm.fallsFlow + 0.1 && s.turbidity > calm.turbidity + 0.15);
  }
}

static void testRain() {
  // A spring rain day: before the front the river is at its baseline; after it, muddier and fuller.
  int tried = 0;
  for (uint64_t seed = 1; seed <= 30; ++seed) {
    const DayWeather dw = weatherForDay(light(), seed, 0, int(Weather::Rain), 2);
    if (dw.start - light().rampHours < 0.6 || dw.end + 3.0 > 20.0) continue;
    ++tried;
    const double dawnH = light().dawnClockHour;
    const WaterState before = water(at(2, dawnH + dw.start - light().rampHours - 0.1, int(Weather::Rain), seed));
    const WaterState after = water(at(2, dawnH + dw.end + 2.0, int(Weather::Rain), seed));
    CHECK(before.runoff == 0.0);
    CHECK(after.runoff > 1.0);
    CHECK(after.turbidity > before.turbidity + 0.15);
    CHECK(after.fallsFlow > before.fallsFlow + 0.1);
    CHECK(after.riverLevel > before.riverLevel);
    CHECK(after.tint.r > before.tint.r); // browner
    // Rain on the water ripples it.
    const WaterState during = water(at(2, dawnH + (dw.start + dw.end) * 0.5, int(Weather::Rain), seed));
    CHECK(during.ripple > before.ripple + 0.2);
  }
  CHECK(tried > 3);
}

static void testFlood() {
  for (int s = 0; s < 4; ++s) {
    const WaterState f = water(at(s, 12.0), true);
    CHECK(f.riverLevel > 0.9 && f.fallsFlow > 0.9 && f.turbidity > 0.8);
    CHECK(f.roar > 0.9);
  }
  CHECK(water(at(3, dawnClock(3)), true).riverIce < water(at(3, dawnClock(3))).riverIce);
}

static void testMistAndRainbow() {
  // Night: no rainbow. Low clear sun in spring: a rainbow in the spray. High summer noon sun: none.
  CHECK(water(at(0, 1.0)).rainbow == 0.0);
  const double lowSun = clockHourAtSunElevation(light(), Season::Spring, 15.0, false);
  const WaterState bow = water(at(0, lowSun));
  CHECK(bow.rainbow > 0.5);
  CHECK(water(at(1, noonClockHour(light()))).rainbow == 0.0); // 71 degrees: too high
  // Cloud kills it.
  CHECK(water(at(0, lowSun, int(Weather::Overcast))).rainbow == 0.0);
  // No spray, no rainbow.
  WaterConfig dry = defaultWaterConfig();
  dry.sprayPerFlow = 0.0;
  const WaterState none = water(at(0, lowSun), false, dry);
  CHECK(none.rainbow == 0.0 && none.spray == 0.0);
  // The rainbow sits opposite the sun.
  const LightState l = evaluate(light(), at(0, lowSun));
  double d = bow.rainbowAzimuthDeg - l.sunAzimuthDeg;
  if (d < 0) d += 360.0;
  CHECK(d > 179.9 && d < 180.1);
  // Mist shows more on a cold winter morning than a summer noon, less in wind.
  const WaterState coldMorning = water(at(3, dawnClock(3)));
  const WaterState summerNoon = water(at(1, noonClockHour(light())));
  CHECK(coldMorning.mist / coldMorning.spray > summerNoon.mist / summerNoon.spray);
  WaterConfig still = defaultWaterConfig();
  still.mistWindLoss = 0.0;
  CHECK(water(at(0, 12.0, int(Weather::Storm)), false, still).mist >= water(at(0, 12.0, int(Weather::Storm))).mist);
  // Mist colour: dark blue at night, warm by a low sun.
  const WaterState night = water(at(1, 1.0));
  CHECK(night.mistColor.b > night.mistColor.r && night.mistColor.g < 0.3);
  CHECK(bow.mistColor.r >= bow.mistColor.b);
}

static void testDeterminism() {
  for (int k = 0; k < 24; ++k) {
    Input in;
    in.worldSeed = 77;
    in.playedDay = k;
    in.clockHour = k;
    const WaterState a = water(in), b = water(in);
    CHECK(std::memcmp(&a, &b, sizeof a) == 0);
    for (double v : {a.fallsFlow, a.riverLevel, a.riverSpeed, a.turbidity, a.riverIce, a.fallsIce, a.icicles,
                     a.spray, a.mist, a.rainbow, a.foam, a.ripple, a.roar, a.tint.r, a.mistColor.g})
      CHECK(v >= 0.0 && v <= 1.0);
  }
  // Per-day variation: not every spring is the same.
  CHECK(water(at(0, 12.0, 0, 1, 0)).fallsFlow != water(at(0, 12.0, 0, 1, 4)).fallsFlow);
}

static void testConfig() {
  const WaterConfig c = defaultWaterConfig();
  const std::string dumped = dumpWaterConfig(c);
  WaterConfig back = defaultWaterConfig();
  back.lagHours = 0;
  back.seasons[2].flow = 0;
  back.muddyTint = Rgb{0, 0, 0};
  std::string err;
  CHECK(loadWaterConfig(dumped, back, err));
  CHECK(dumpWaterConfig(back) == dumped);
  std::ifstream f(std::string(IHL_DATA_DIR) + "/water.json", std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  if (ss.str() != dumped) {
    std::printf("Data/Lighting/water.json is out of date. Regenerate with: "
                "its_history_water_proto --dump-config > Data/Lighting/water.json\n");
  }
  CHECK(ss.str() == dumped);
  WaterConfig bad = defaultWaterConfig();
  CHECK(!loadWaterConfig("{\"seasons\":[]}", bad, err));
  CHECK(!loadWaterConfig("{\"muddyTint\":\"brown\"}", bad, err));
  CHECK(!loadWaterConfig("[1]", bad, err));
  CHECK(loadWaterConfig("{\"history\":{\"lagHours\":3}}", bad, err) && bad.lagHours == 3.0);
}

int main(int argc, char** argv) {
  const char* filter = argc > 1 ? argv[1] : "";
  struct { const char* name; void (*fn)(); } tests[] = {
      {"seasons", testSeasons}, {"ice", testIce},     {"rain", testRain}, {"simstorm", testSimStorm}, {"flood", testFlood},
      {"mist", testMistAndRainbow}, {"determinism", testDeterminism}, {"config", testConfig},
  };
  for (auto& t : tests) {
    if (*filter && !std::strstr(t.name, filter)) continue;
    t.fn();
  }
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
