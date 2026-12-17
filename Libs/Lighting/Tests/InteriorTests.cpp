// LGT-08 indoor light tests. Plain asserts, no framework (like LightingTests).
#include "ItsHistoryLighting/Interior.h"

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

static InteriorInput room(RoomKind k, bool occupied, bool asleep = false, int32_t house = 7) {
  InteriorInput in;
  in.room = k;
  in.occupied = occupied;
  in.asleep = asleep;
  in.houseId = house;
  return in;
}

static bool same(const Rgb& a, const Rgb& b) { return a.r == b.r && a.g == b.g && a.b == b.b; }

static bool equal(const InteriorLight& a, const InteriorLight& b) {
  return a.daylight == b.daylight && same(a.daylightColor, b.daylightColor) && a.sunPatch == b.sunPatch &&
         a.ambient == b.ambient && same(a.ambientColor, b.ambientColor) && a.lamps == b.lamps &&
         same(a.lampColor, b.lampColor) && a.fluorescent == b.fluorescent && a.lampCandela == b.lampCandela &&
         a.lampFlicker == b.lampFlicker && a.tv == b.tv && same(a.tvColor, b.tvColor) &&
         a.windowEmissive == b.windowEmissive && same(a.windowColor, b.windowColor) && a.exposureBias == b.exposureBias;
}

static void testUnoccupied() {
  const InteriorConfig c = defaultInteriorConfig();
  for (int k = 0; k < int(RoomKind::Count); ++k) {
    for (double clock : {2.0, 12.0, 20.0, 22.0}) {
      for (int32_t house = 0; house < 40; ++house) {
        const InteriorLight L = evaluateInterior(c, outdoor(3, clock), room(RoomKind(k), false, false, house));
        CHECK(L.lamps == 0.0 && L.tv == 0.0 && L.windowEmissive == 0.0 && L.lampCandela == 0.0);
      }
    }
  }
  // An empty room still gets daylight.
  CHECK(evaluateInterior(c, outdoor(1, 12.5), room(RoomKind::Living, false)).daylight > 0.1);
}

static void testNightLamps() {
  const InteriorConfig c = defaultInteriorConfig();
  const LightState night = outdoor(2, 22.0);
  CHECK(night.nightAlpha > 0.9);
  for (int32_t house = 0; house < 40; ++house) {
    const InteriorLight L = evaluateInterior(c, night, room(RoomKind::Living, true, false, house));
    CHECK(L.lamps > 0.6);
    CHECK(!L.fluorescent);
    CHECK(L.lampColor.r > L.lampColor.b + 0.3); // warm tungsten
    CHECK(L.windowEmissive > 0.5);
    CHECK(L.lampCandela > 50.0);
    CHECK(L.exposureBias > 0.0); // a lamp-lit room is darker than day
  }
  // Some kitchens have a cool tube, most don't; workplaces mostly do.
  int tubes = 0, work = 0;
  for (int32_t house = 0; house < 200; ++house) {
    tubes += evaluateInterior(c, night, room(RoomKind::Kitchen, true, false, house)).fluorescent;
    work += evaluateInterior(c, night, room(RoomKind::Workplace, true, false, house)).fluorescent;
  }
  CHECK(tubes > 30 && tubes < 110);
  CHECK(work > 140);
  // By day a sunny room needs no lamps.
  CHECK(evaluateInterior(c, outdoor(1, 12.5), room(RoomKind::Living, true)).lamps == 0.0);
  // A basement with no window keeps its lamps on at noon.
  InteriorInput base = room(RoomKind::Basement, true);
  base.windowSize = 0.0;
  CHECK(evaluateInterior(c, outdoor(1, 12.5), base).lamps > 0.5);
  // Run-down homes are dimmer and some flicker.
  int flicker = 0;
  for (int32_t house = 0; house < 200; ++house) {
    InteriorInput poor = room(RoomKind::Living, true, false, house);
    poor.upkeep = 0.0;
    const InteriorLight P = evaluateInterior(c, night, poor);
    CHECK(P.lamps < evaluateInterior(c, night, room(RoomKind::Living, true, false, house)).lamps);
    flicker += P.lampFlicker > 0.0;
  }
  CHECK(flicker > 60 && flicker < 140);
  CHECK(evaluateInterior(c, night, room(RoomKind::Living, true)).lampFlicker == 0.0);
}

static void testSunPatch() {
  const InteriorConfig c = defaultInteriorConfig();
  const LightState noon = outdoor(1, 12.5);
  InteriorInput south = room(RoomKind::Living, true);
  south.windowAzimuthDeg = 180.0;
  InteriorInput north = south;
  north.windowAzimuthDeg = 0.0;
  const InteriorLight S = evaluateInterior(c, noon, south), N = evaluateInterior(c, noon, north);
  CHECK(S.sunPatch > 0.5);
  CHECK(N.sunPatch == 0.0);
  CHECK(S.daylight > N.daylight);
  // Morning sun comes in the east window, not the west.
  InteriorInput east = south, west = south;
  east.windowAzimuthDeg = 90.0;
  west.windowAzimuthDeg = 270.0;
  CHECK(evaluateInterior(c, outdoor(1, 8.0), east).sunPatch > 0.3);
  CHECK(evaluateInterior(c, outdoor(1, 8.0), west).sunPatch == 0.0);
  // No sun patch at night or under overcast-dim sun as strong as a clear one.
  CHECK(evaluateInterior(c, outdoor(1, 1.0), south).sunPatch == 0.0);
  CHECK(evaluateInterior(c, outdoor(1, 12.5, int(Weather::Overcast)), south).sunPatch < S.sunPatch);
  // No window, no patch.
  south.windowSize = 0.0;
  CHECK(evaluateInterior(c, noon, south).sunPatch == 0.0);
}

static void testAsleep() {
  const InteriorConfig c = defaultInteriorConfig();
  const LightState late = outdoor(3, 2.0);
  double sum = 0.0, sumWin = 0.0;
  int n = 0, hallOn = 0;
  for (int k = 0; k < int(RoomKind::Count); ++k) {
    for (int32_t house = 0; house < 100; ++house) {
      const InteriorLight L = evaluateInterior(c, late, room(RoomKind(k), true, true, house));
      sum += L.lamps;
      sumWin += L.windowEmissive;
      ++n;
      CHECK(L.tv == 0.0);
      if (RoomKind(k) != RoomKind::Hall) CHECK(L.lamps == 0.0);
      else hallOn += L.lamps > 0.0;
    }
  }
  CHECK(sum / n < 0.05);
  CHECK(sumWin / n < 0.05);
  CHECK(hallOn > 3 && hallOn < 30); // a few halls stay lit
}

static void testTv() {
  const InteriorConfig c = defaultInteriorConfig();
  int on = 0;
  for (int32_t house = 0; house < 100; ++house) {
    const InteriorLight L = evaluateInterior(c, outdoor(2, 20.5), room(RoomKind::Living, true, false, house));
    on += L.tv > 0.0;
    if (L.tv > 0.0) CHECK(same(L.tvColor, c.tvColor));
    CHECK(evaluateInterior(c, outdoor(2, 12.5), room(RoomKind::Living, true, false, house)).tv == 0.0);
    CHECK(evaluateInterior(c, outdoor(2, 20.5), room(RoomKind::Living, true, true, house)).tv == 0.0);
    for (int k = 0; k < int(RoomKind::Count); ++k) {
      if (RoomKind(k) == RoomKind::Living) continue;
      CHECK(evaluateInterior(c, outdoor(2, 20.5), room(RoomKind(k), true, false, house)).tv == 0.0);
    }
  }
  CHECK(on > 50 && on < 90);
  CHECK(c.tvColor.b > c.tvColor.r);
}

static void testDeterminism() {
  const InteriorConfig c = defaultInteriorConfig();
  for (double clock = 0.0; clock < 24.0; clock += 1.5) {
    InteriorInput in = room(RoomKind::Kitchen, true, clock < 6.0, 11);
    in.windowAzimuthDeg = 135.0;
    in.upkeep = 0.3;
    in.playedDay = 9;
    const InteriorLight a = evaluateInterior(c, outdoor(0, clock), in);
    const InteriorLight b = evaluateInterior(c, outdoor(0, clock), in);
    CHECK(equal(a, b));
    CHECK(a.windowEmissive >= 0.0 && a.windowEmissive <= 1.0 && a.lamps >= 0.0 && a.lamps <= 1.0);
    CHECK(a.exposureBias >= c.exposureMin && a.exposureBias <= c.exposureMax);
  }
  RoomKind k;
  CHECK(roomKindFromString("landing", k) && k == RoomKind::Hall);
  CHECK(roomKindFromString("back_room", k) && k == RoomKind::BackRoom);
  CHECK(!roomKindFromString("attic", k));
  CHECK(roomKindFromString("corridor", k) && k == RoomKind::Hall);
  CHECK(roomKindFromString("back_hall", k) && k == RoomKind::Hall);
  CHECK(roomKindFromString("washroom", k) && k == RoomKind::Bath);
  CHECK(roomKindFromString("storeroom", k) && k == RoomKind::BackRoom);
  CHECK(roomKindFromString("diner_kitchen", k) && k == RoomKind::Kitchen);
  CHECK(roomKindFromString("shop", k) && k == RoomKind::Workplace);
  CHECK(roomKindFromString("diner", k) && k == RoomKind::Workplace);
  CHECK(roomKindFromString("staff_room", k) && k == RoomKind::Workplace);
  for (int i = 0; i < int(RoomKind::Count); ++i) CHECK(roomKindFromString(toString(RoomKind(i)), k) && int(k) == i);
}

static void testConfigRoundTrip() {
  const InteriorConfig c = defaultInteriorConfig();
  const std::string dumped = dumpInteriorConfig(c);
  InteriorConfig back = defaultInteriorConfig();
  back.tvChance = 0.0;
  back.rooms[2].lampLevel = 0.1;
  back.skyColor = Rgb{0, 0, 0};
  std::string err;
  CHECK(loadInteriorConfig(dumped, back, err));
  CHECK(dumpInteriorConfig(back) == dumped);
  std::ifstream f(std::string(IHL_DATA_DIR) + "/interior.json", std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  if (ss.str() != dumped) {
    std::printf("Data/Lighting/interior.json is out of date. Regenerate with: "
                "its_history_lighting_interior_proto --dump-interior > Data/Lighting/interior.json\n");
  }
  CHECK(ss.str() == dumped);
  InteriorConfig bad = defaultInteriorConfig();
  CHECK(!loadInteriorConfig("{\"rooms\":[]}", bad, err));
  CHECK(!loadInteriorConfig("{\"tv\":{\"color\":\"blue\"}}", bad, err));
  CHECK(!loadInteriorConfig("{\"tv\":{\"level\":\"high\"}}", bad, err));
  CHECK(!loadInteriorConfig("[1]", bad, err));
  CHECK(dumpInteriorConfig(bad) == dumped); // a failed load changes nothing
  CHECK(loadInteriorConfig("{\"tv\":{\"level\":0.9}}", bad, err) && bad.tvLevel == 0.9);
}

int main(int argc, char** argv) {
  const char* filter = argc > 1 ? argv[1] : "";
  struct { const char* name; void (*fn)(); } tests[] = {
      {"unoccupied", testUnoccupied}, {"night_lamps", testNightLamps}, {"sun_patch", testSunPatch},
      {"asleep", testAsleep},         {"tv", testTv},                  {"determinism", testDeterminism},
      {"config", testConfigRoundTrip},
  };
  for (auto& t : tests) {
    if (*filter && !std::strstr(t.name, filter)) continue;
    t.fn();
  }
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
