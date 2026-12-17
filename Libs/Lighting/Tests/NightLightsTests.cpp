// LGT-06 night lights tests. Plain asserts, no framework (like LightingTests).
#include "ItsHistoryLighting/NightLights.h"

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

static LightState outdoor(int season, double clock, int weather = int(Weather::Clear)) {
  Input in;
  in.forceSeason = season;
  in.forceWeather = weather;
  in.clockHour = clock;
  return evaluate(defaultConfig(), in);
}
static StreetLamp lamp(const LightState& l, int id, double upkeep = 1.0, int64_t day = 2) {
  StreetLampInput s;
  s.lampId = id;
  s.upkeep = upkeep;
  s.playedDay = day;
  return evaluateStreetLamp(defaultNightLightConfig(), defaultConfig(), l, s);
}
static HouseWindows house(const LightState& l, int id, bool occupied, bool asleep, double upkeep = 1.0, int64_t day = 2) {
  HouseWindowsInput h;
  h.houseId = id;
  h.occupied = occupied;
  h.asleep = asleep;
  h.upkeep = upkeep;
  h.playedDay = day;
  return evaluateHouseWindows(defaultNightLightConfig(), defaultInteriorConfig(), l, h);
}

static void testDayDark() {
  const LightState noon = outdoor(1, 12.5);
  for (int id = 0; id < 50; ++id) {
    const StreetLamp s = lamp(noon, id);
    CHECK(s.level == 0.0 && s.candela == 0.0);
    const HouseWindows h = house(noon, id, false, false);
    CHECK(h.porch == 0.0 && h.litShare == 0.0);
  }
}

static void testMidnightAllOn() {
  const LightState night = outdoor(2, 0.5);
  CHECK(night.streetLights > 0.99);
  const NightLightConfig c = defaultNightLightConfig();
  for (int id = 0; id < 200; ++id) {
    const StreetLamp s = lamp(night, id);
    CHECK(!s.dead && !s.cycling);  // kept-up town: nothing broken
    CHECK(s.level > 0.99);         // warmed up by midnight
    CHECK(s.candela > 0.99 * defaultConfig().streetLightCandela);
    CHECK(s.globe == s.level);
  }
  (void)c;
}

// Photocells differ: during the evening ramp some lamps are on and some not, and
// a lamp that just struck is dimmer and redder than one that's warm.
static void testStaggerAndWarmup() {
  const Config light = defaultConfig();
  const double dusk = clockHourAtSunElevation(light, Season::Autumn, light.streetLightsElevDeg - 1.0, false);
  CHECK(dusk > 0.0);
  bool sawMixed = false, sawStrike = false;
  for (int q = 0; q < 24 && !(sawMixed && sawStrike); ++q) {
    const LightState l = outdoor(2, dusk + q * 0.05);
    int on = 0, off = 0;
    for (int id = 0; id < 100; ++id) {
      const StreetLamp s = lamp(l, id);
      if (s.level > 0.0) ++on; else ++off;
      if (s.level > 0.0 && s.level < 0.5) {
        sawStrike = true;
        CHECK(s.color.b < l.streetLightColor.b + 0.3); // pinkish red, never blue-white
        CHECK(s.color.r >= s.color.g);
      }
    }
    if (on > 0 && off > 0) sawMixed = true;
  }
  CHECK(sawMixed);
  CHECK(sawStrike);
  // Monotonic through the evening: once on, a lamp stays on and only brightens.
  for (int id = 0; id < 40; ++id) {
    double prev = 0.0;
    for (int q = 0; q < 60; ++q) {
      const double lv = lamp(outdoor(2, dusk - 0.5 + q * 0.05), id).level;
      CHECK(lv + 1e-12 >= prev);
      prev = lv;
    }
  }
}

static void testMorningNoWarmup() {
  const Config light = defaultConfig();
  const double dawn = clockHourAtSunElevation(light, Season::Autumn, light.streetLightsElevDeg - 1.0, true);
  CHECK(dawn > 0.0);
  const LightState l = outdoor(2, dawn);
  for (int id = 0; id < 100; ++id) {
    const StreetLamp s = lamp(l, id);
    CHECK(s.level == 0.0 || s.level == 1.0); // on at full or out, no re-strike at dawn
  }
}

static void testRunDown() {
  const LightState night = outdoor(3, 1.0);
  int dead = 0, cyc = 0;
  for (int id = 0; id < 1000; ++id) {
    const StreetLamp s = lamp(night, id, 0.0);
    if (s.dead) {
      ++dead;
      CHECK(s.level == 0.0 && s.candela == 0.0);
    }
    if (s.cycling) {
      ++cyc;
      CHECK(s.cyclePeriodSec >= 40.0 && s.cyclePeriodSec <= 110.0);
    }
    CHECK(!(s.dead && s.cycling));
  }
  CHECK(dead > 220 && dead < 380);  // ~30%
  CHECK(cyc > 60 && cyc < 160);     // ~15% of the rest
  // Breakage holds for a year of seasons (days 4..7 share a spell).
  for (int id = 0; id < 200; ++id) {
    CHECK(lamp(night, id, 0.0, 4).dead == lamp(night, id, 0.0, 7).dead);
  }
}

static void testHouses() {
  const LightState evening = outdoor(2, 21.0);
  int porchHome = 0, porchAway = 0;
  for (int id = 0; id < 400; ++id) {
    const HouseWindows empty = house(evening, id, false, false);
    CHECK(empty.litShare == 0.0 && empty.emissive == 0.0); // only occupied homes light up
    if (empty.porch > 0.0) ++porchAway;
    const HouseWindows home = house(evening, id, true, false);
    CHECK(home.litShare >= 0.35 && home.litShare <= 0.8);
    CHECK(home.emissive > 0.0);
    if (home.porch > 0.0) ++porchHome;
    CHECK(home.porchCandela <= defaultNightLightConfig().porchCandela);
    const HouseWindows bed = house(outdoor(2, 2.0), id, true, true);
    CHECK(bed.litShare == 0.0 || bed.litShare == defaultNightLightConfig().litShareAsleep);
  }
  CHECK(porchAway > porchHome);
  CHECK(porchAway > 250 && porchHome > 50 && porchHome < 160);
}

static void testWindowLit() {
  const LightState evening = outdoor(2, 21.0);
  int lit = 0, total = 0;
  for (int id = 0; id < 200; ++id) {
    HouseWindows h = house(evening, id, true, false);
    for (int w = 0; w < 10; ++w) {
      const bool a = windowLit(h, 1, id, 2, w);
      ++total;
      if (a) ++lit;
      // A higher share only adds windows.
      HouseWindows more = h;
      more.litShare = h.litShare + 0.1;
      CHECK(!a || windowLit(more, 1, id, 2, w));
    }
    HouseWindows none = h;
    none.litShare = 0.0;
    CHECK(!windowLit(none, 1, id, 2, 0));
  }
  CHECK(lit > total * 0.4 && lit < total * 0.75);
}

static void testDeterminism() {
  const LightState l = outdoor(0, 20.0);
  for (int id = 0; id < 50; ++id) {
    const StreetLamp a = lamp(l, id, 0.3), b = lamp(l, id, 0.3);
    CHECK(a.level == b.level && a.dead == b.dead && a.color.r == b.color.r);
    const HouseWindows x = house(l, id, true, false, 0.3), y = house(l, id, true, false, 0.3);
    CHECK(x.litShare == y.litShare && x.porch == y.porch && x.emissive == y.emissive);
  }
  // Checksum over a spread of inputs: guards GCC/Clang/MSVC agreement.
  double sum = 0.0;
  for (int q = 0; q < 48; ++q) {
    const LightState s = outdoor(q % 4, q * 0.5);
    for (int id = 0; id < 12; ++id) {
      const StreetLamp a = lamp(s, id, (id % 5) * 0.25, q);
      sum += a.level * 3.0 + a.color.r + a.color.g * 2.0 + a.cyclePeriodSec * 0.001;
      const HouseWindows h = house(s, id, id % 3 != 0, q < 12, (id % 5) * 0.25, q);
      sum += h.litShare + h.emissive * 2.0 + h.porch * 5.0 + h.porchColor.b;
    }
  }
  std::printf("night lights checksum %.17g\n", sum);
}

static void testConfigRoundTrip() {
  const NightLightConfig c = defaultNightLightConfig();
  const std::string dumped = dumpNightLightConfig(c);
  NightLightConfig back = defaultNightLightConfig();
  back.photocellMin = 0.4;
  std::string err;
  CHECK(loadNightLightConfig(dumped, back, err));
  CHECK(dumpNightLightConfig(back) == dumped);
  // Bad input leaves the config alone.
  NightLightConfig keep = defaultNightLightConfig();
  CHECK(!loadNightLightConfig("{ \"porch\": { \"color\": \"orange\" } }", keep, err));
  CHECK(!loadNightLightConfig("{ \"streetLamps\": { \"photocellMin\": 0.9, \"photocellMax\": 0.1 } }", keep, err));
  CHECK(!loadNightLightConfig("{ \"streetLamps\": { \"repairDays\": 0 } }", keep, err));
  CHECK(!loadNightLightConfig("[1]", keep, err));
  CHECK(dumpNightLightConfig(keep) == dumped);
  std::ifstream f(std::string(IHL_DATA_DIR) + "/nightlights.json", std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  if (ss.str() != dumped) {
    std::printf("Data/Lighting/nightlights.json is out of date. Regenerate with: "
                "its_history_nightlights_proto --dump-config > Data/Lighting/nightlights.json\n");
  }
  CHECK(ss.str() == dumped);
}

int main(int argc, char** argv) {
  const char* filter = argc > 1 ? argv[1] : "";
  struct { const char* name; void (*fn)(); } tests[] = {
      {"day_dark", testDayDark},       {"midnight", testMidnightAllOn}, {"stagger", testStaggerAndWarmup},
      {"morning", testMorningNoWarmup}, {"run_down", testRunDown},       {"houses", testHouses},
      {"window_lit", testWindowLit},   {"determinism", testDeterminism}, {"config", testConfigRoundTrip},
  };
  for (auto& t : tests) {
    if (*filter && !std::strstr(t.name, filter)) continue;
    t.fn();
  }
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
