// Libs/VFX tests. Plain asserts, no framework. Run: its_history_vfx_tests [filter]
#include "ItsHistoryVFX/Effects.h"

#include <cmath> // tests only: checks ihv::sin against the C runtime
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

using namespace ihv;

static int g_fail = 0;
static int g_checks = 0;
#define CHECK(cond)                                                          \
  do {                                                                       \
    ++g_checks;                                                              \
    if (!(cond)) {                                                           \
      ++g_fail;                                                              \
      std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);          \
    }                                                                        \
  } while (0)

static std::string readFile(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

static void testMath() {
  for (int i = -40; i <= 40; ++i) {
    const double x = i * 0.37;
    CHECK(std::fabs(ihv::sin(x) - std::sin(x)) < 1e-6);
    CHECK(std::fabs(ihv::cos(x) - std::cos(x)) < 1e-6);
  }
  CHECK(std::fabs(ihv::sqrt(2.0) - 1.4142135623730951) < 1e-12);
  CHECK(ihv::sqrt(0.0) == 0.0);
  CHECK(std::fabs(wrap(-0.5, 4.0) - 3.5) < 1e-12);
  CHECK(std::fabs(wrapSigned(3.9, 4.0) - (-0.1)) < 1e-12);
  const Rgb a = hexToRgb("#E8A33D");
  CHECK(std::fabs(a.r - 232.0 / 255.0) < 1e-12 && std::fabs(a.b - 61.0 / 255.0) < 1e-12);
  CHECK(hexToRgb("nope").r == 0.0);
  CHECK(hash64(1) == hash64(1) && hash64(1) != hash64(2));
}

static void testDumpMatchesData() {
  const std::string want = dumpConfig(defaultConfig());
  const std::string have = readFile(std::string(IHV_DATA_DIR) + "/VFX/vfx.json");
  CHECK(!have.empty());
  CHECK(want == have);
  if (want != have) std::printf("  Data/VFX/vfx.json is stale: run its_history_vfx_tool --dump-config > Data/VFX/vfx.json\n");
}

static void testColoursAreArtTokens() {
  const std::string tokens = readFile(std::string(IHV_DATA_DIR) + "/World/art_tokens.json");
  CHECK(!tokens.empty());
  const Config& c = defaultConfig();
  auto has = [&](const std::string& hex) { return tokens.find("\"" + hex + "\"") != std::string::npos; };
  // The colours that claim to be tokens must still be tokens.
  for (const std::string& h : c.fields[int(Kind::Leaves)].colours) CHECK(has(h));
  for (const std::string& h : c.fields[int(Kind::Snow)].colours) CHECK(has(h));
  for (const std::string& h : c.fields[int(Kind::Embers)].colours) CHECK(has(h));
  CHECK(has(c.echo.colour));
  CHECK(tokens.find("\"echo_amber\": \"" + c.echo.colour + "\"") != std::string::npos);
  CHECK(has(c.smoke.colourClean));
  CHECK(has(c.smoke.colourSoot));
  CHECK(has(c.timeSkip.emberColour));
}

static void testConfigShape() {
  const Config& c = defaultConfig();
  CHECK(int(c.fields.size()) == kKindCount);
  CHECK(int(c.rules.size()) == kKindCount);
  for (int k = 0; k < kKindCount; ++k) {
    CHECK(c.fields[size_t(k)].id == kindName(Kind(k)));
    CHECK(c.fields[size_t(k)].maxCount > 0);
    CHECK(!c.fields[size_t(k)].colours.empty());
  }
}

static Scene clearDay(double season) {
  Scene s;
  s.season = season;
  s.weather.wind = 0.4;
  return s;
}

static void testAmbientSeasons() {
  const Config& c = defaultConfig();
  const Ambient autumn = evaluateAmbient(c, clearDay(2.5));
  const Ambient winter = evaluateAmbient(c, clearDay(3.5));
  const Ambient spring = evaluateAmbient(c, clearDay(0.35));
  CHECK(autumn.fields[int(Kind::Leaves)].count > 200);
  CHECK(winter.fields[int(Kind::Leaves)].count == 0);
  CHECK(spring.fields[int(Kind::Petals)].count > 100);
  CHECK(autumn.fields[int(Kind::Petals)].count == 0);
  // Clear sky: no rain, snow or fog wisps, and embers are never ambient.
  CHECK(autumn.fields[int(Kind::Rain)].count == 0);
  CHECK(winter.fields[int(Kind::Snow)].count == 0);
  CHECK(autumn.fields[int(Kind::FogWisps)].count == 0);
  CHECK(autumn.fields[int(Kind::Embers)].count == 0);
  // Fireflies: summer nights only.
  Scene sn = clearDay(1.55);
  sn.weather.wind = 0.0;
  CHECK(evaluateAmbient(c, sn).fields[int(Kind::Fireflies)].count == 0);
  sn.night = 1.0;
  CHECK(evaluateAmbient(c, sn).fields[int(Kind::Fireflies)].count > 50);
  sn.weather.rain = 1.0;
  CHECK(evaluateAmbient(c, sn).fields[int(Kind::Fireflies)].count == 0);
  // Season wheel wraps: late winter and early spring are neighbours.
  CHECK(std::fabs(seasonWeight(3.95, 0.05, 0.5) - seasonWeight(0.15, 0.05, 0.5)) < 1e-12);
}

static void testAmbientWeather() {
  const Config& c = defaultConfig();
  Scene s = clearDay(1.0);
  s.weather.rain = 1.0;
  const Ambient a = evaluateAmbient(c, s);
  CHECK(a.fields[int(Kind::Rain)].count == c.fields[int(Kind::Rain)].maxCount);
  CHECK(a.fields[int(Kind::Dust)].count == 0);
  CHECK(a.fields[int(Kind::Fluff)].count == 0);
  s.quality = 0;
  CHECK(evaluateAmbient(c, s).fields[int(Kind::Rain)].count < a.fields[int(Kind::Rain)].count);
  // A neglected town is dustier.
  Scene d1 = clearDay(1.0), d2 = clearDay(1.0);
  d1.upkeep = 1.0;
  d2.upkeep = 0.2;
  CHECK(evaluateAmbient(c, d2).fields[int(Kind::Dust)].count > evaluateAmbient(c, d1).fields[int(Kind::Dust)].count);
  // Wind direction: 90 degrees is +Y.
  Scene w = clearDay(1.0);
  w.weather.wind = 1.0;
  w.weather.windDirDeg = 90.0;
  const Ambient aw = evaluateAmbient(c, w);
  CHECK(std::fabs(aw.windX) < 1e-6 && std::fabs(aw.windY - 1.0) < 1e-6);
}

static void testBudget() {
  const Config& c = defaultConfig();
  for (int q = 0; q < 4; ++q) {
    Scene s;
    s.season = 2.5;
    s.night = 0.5;
    s.upkeep = 0.0;
    s.weather = Weather{1.0, 1.0, 1.0, 1.0, 45.0};
    s.quality = q;
    s.seasonBlur = 2.0;
    s.ambientScale = 2.0;
    const Ambient a = evaluateAmbient(c, s);
    CHECK(a.total <= int(double(c.quality.budget) * c.quality.scale[q]) + 0);
    int sum = 0;
    for (int k = 0; k < kKindCount; ++k) sum += a.fields[k].count;
    CHECK(sum == a.total);
  }
}

static void testFieldStateless() {
  const Config& c = defaultConfig();
  std::vector<Particle> a, b;
  evaluateField(c, Kind::Leaves, 300, 99, 12.5, 100.0, 200.0, 150.0, 0.3, 0.1, a);
  evaluateField(c, Kind::Leaves, 300, 99, 12.5, 100.0, 200.0, 150.0, 0.3, 0.1, b);
  CHECK(a.size() == 300 && b.size() == 300);
  bool same = true;
  for (size_t i = 0; i < a.size(); ++i) same = same && a[i].x == b[i].x && a[i].z == b[i].z && a[i].yaw == b[i].yaw;
  CHECK(same);
  // A different seed is a different field.
  evaluateField(c, Kind::Leaves, 300, 100, 12.5, 100.0, 200.0, 150.0, 0.3, 0.1, b);
  CHECK(a[0].x != b[0].x);
}

static void testFieldInBoxAndSmooth() {
  const Config& c = defaultConfig();
  for (int k = 0; k < kKindCount; ++k) {
    const FieldDef& f = c.fields[size_t(k)];
    std::vector<Particle> p0, p1;
    const double cx = 5000.0, cy = -3000.0, cz = 200.0;
    evaluateField(c, Kind(k), 200, 7, 100.0, cx, cy, cz, 0.5, 0.5, p0);
    evaluateField(c, Kind(k), 200, 7, 100.0 + 1.0 / 60.0, cx, cy, cz, 0.5, 0.5, p1);
    int jumps = 0;
    for (size_t i = 0; i < p0.size(); ++i) {
      CHECK(std::fabs(p0[i].x - cx) <= f.boxXY * 0.5 + 1e-6);
      CHECK(std::fabs(p0[i].y - cy) <= f.boxXY * 0.5 + 1e-6);
      CHECK(p0[i].z >= cz + f.boxZOffset - 1e-6 && p0[i].z <= cz + f.boxZOffset + f.boxZ + 1e-6);
      CHECK(p0[i].alpha >= 0.0 && p0[i].alpha <= 1.0);
      const double d = std::fabs(p1[i].x - p0[i].x) + std::fabs(p1[i].y - p0[i].y) + std::fabs(p1[i].z - p0[i].z);
      if (d > 60.0) ++jumps; // a wrap; must be rare and is faded out at the faces
    }
    CHECK(jumps <= 3);
  }
  // Moving the camera does not move particles in the middle of the box.
  std::vector<Particle> a, b;
  evaluateField(c, Kind::Snow, 400, 3, 20.0, 0.0, 0.0, 0.0, 0.0, 0.0, a);
  evaluateField(c, Kind::Snow, 400, 3, 20.0, 50.0, 0.0, 0.0, 0.0, 0.0, b);
  int moved = 0, compared = 0;
  for (size_t i = 0; i < a.size(); ++i) {
    if (std::fabs(a[i].x) < 1000.0) {
      ++compared;
      if (std::fabs(a[i].x - b[i].x) > 1e-6) ++moved;
    }
  }
  CHECK(compared > 50);
  CHECK(moved == 0);
}

static void testEcho() {
  const Config& c = defaultConfig();
  EchoInput in;
  in.strength = 5;
  CHECK(!evaluateEcho(c, in).visible);
  in.strength = 80;
  in.distanceCm = 200.0;
  const EchoGlow near = evaluateEcho(c, in);
  CHECK(near.visible && near.intensity > 0.3 && near.intensity <= 1.0);
  CHECK(near.motesPerSec > 0.0);
  in.distanceCm = 5000.0;
  CHECK(!evaluateEcho(c, in).visible);
  in.distanceCm = 2000.0;
  const double mid = evaluateEcho(c, in).intensity;
  CHECK(mid > 0.0 && mid < near.intensity);
  // Pulse stays within depth; reduce motion holds it steady and drops motes.
  in.distanceCm = 100.0;
  double lo = 9.0, hi = -1.0;
  for (int i = 0; i < 200; ++i) {
    in.timeSec = i * 0.05;
    const double v = evaluateEcho(c, in).intensity;
    lo = v < lo ? v : lo;
    hi = v > hi ? v : hi;
  }
  CHECK(lo >= hi * (1.0 - c.echo.pulseDepth) - 1e-9);
  CHECK(hi - lo > 0.05);
  in.reduceMotion = true;
  in.timeSec = 0.0;
  const double r0 = evaluateEcho(c, in).intensity;
  in.timeSec = 1.3;
  CHECK(evaluateEcho(c, in).intensity == r0);
  CHECK(evaluateEcho(c, in).motesPerSec == 0.0);
  // First sighting blooms in from nothing.
  in.reduceMotion = false;
  in.secondsSinceSeen = 0.0;
  CHECK(evaluateEcho(c, in).intensity == 0.0);
  in.secondsSinceSeen = c.echo.revealSec * 0.5;
  CHECK(evaluateEcho(c, in).intensity > 0.0);
  // Colour is Echo amber.
  CHECK(std::fabs(near.colour.g - 163.0 / 255.0) < 1e-12);
  // Buildings glow softer than people at the same strength.
  EchoInput p, b;
  p.strength = b.strength = 70;
  b.kind = EchoKind::Building;
  CHECK(evaluateEcho(c, b).intensity < evaluateEcho(c, p).intensity);
}

static uint64_t findFireplace(const Config& c, bool want) {
  for (uint64_t id = 1; id < 1000; ++id)
    if (hasFireplace(c, id) == want) return id;
  return 0;
}

static void testSmoke() {
  const Config& c = defaultConfig();
  int with = 0;
  for (uint64_t id = 0; id < 2000; ++id) with += hasFireplace(c, id) ? 1 : 0;
  CHECK(with > 1250 && with < 1550); // ~70%
  SmokeInput m;
  m.buildingId = findFireplace(c, true);
  m.occupied = true;
  m.season = 3.4;
  m.hour = 18.5;
  const Smoke evening = evaluateSmoke(c, m);
  CHECK(evening.active && evening.puffsPerSec > 0.0);
  m.hour = 13.0;
  CHECK(evaluateSmoke(c, m).puffsPerSec < evening.puffsPerSec);
  m.hour = 18.5;
  m.season = 1.4;
  CHECK(!evaluateSmoke(c, m).active); // summer
  m.season = 3.4;
  m.occupied = false;
  CHECK(!evaluateSmoke(c, m).active);
  m.occupied = true;
  m.buildingId = findFireplace(c, false);
  CHECK(!evaluateSmoke(c, m).active);
  m.buildingId = findFireplace(c, true);
  m.condition = 10.0;
  CHECK(evaluateSmoke(c, m).colour.r < evening.colour.r); // sootier
  m.condition = 100.0;
  m.weather.rain = 1.0;
  CHECK(evaluateSmoke(c, m).riseCmPerSec < evening.riseCmPerSec);
  m.weather = Weather{0, 0, 0, 1.0, 180.0};
  const Smoke windy = evaluateSmoke(c, m);
  CHECK(windy.driftX < -100.0 && std::fabs(windy.driftY) < 1e-6);
  // Puffs: bounded count, rise above the chimney, fade in and out.
  std::vector<Puff> puffs;
  smokePuffs(c, evening, m.buildingId, 12.0, puffs);
  CHECK(!puffs.empty() && int(puffs.size()) <= c.smoke.maxPuffs);
  for (const Puff& p : puffs) {
    CHECK(p.z >= 0.0);
    CHECK(p.alpha >= 0.0 && p.alpha <= c.smoke.puffAlpha + 1e-9);
    CHECK(p.scale > 0.0);
  }
  std::vector<Puff> none;
  smokePuffs(c, Smoke{}, 1, 12.0, none);
  CHECK(none.empty());
}

static void testTimeSkip() {
  const Config& c = defaultConfig();
  SkipFrame f;
  f.gapYears = 30;
  f.yearsProgress = 0.5;
  f.seasonPhase = 6.5;
  f.echoWeight = 1.0;
  const TimeSkipLayer mid = evaluateTimeSkip(c, f);
  CHECK(std::fabs(mid.season - 2.5) < 1e-12);
  CHECK(mid.ambientScale > 1.5);
  CHECK(mid.dust > 0.7);
  CHECK(mid.emberCount == c.timeSkip.emberCount);
  f.fade = 1.0;
  const TimeSkipLayer black = evaluateTimeSkip(c, f);
  CHECK(black.ambientScale == 0.0 && black.emberCount == 0);
  f.fade = 0.0;
  f.runEnd = true;
  CHECK(evaluateTimeSkip(c, f).emberCount == 0); // no life to return to: the light goes out
  f.runEnd = false;
  f.gapYears = 0;
  f.loop = true;
  f.echoWeight = 0.6;
  const TimeSkipLayer loop = evaluateTimeSkip(c, f);
  CHECK(loop.ambientScale == 1.0 && loop.dust == 0.0); // no years roll
  f.loop = false;
  f.gapYears = 30;
  CHECK(loop.emberCount > evaluateTimeSkip(c, f).emberCount);
  // Feeding the layer into the ambient scene keeps the budget.
  Scene s;
  s.season = mid.season;
  s.seasonBlur = mid.seasonBlur;
  s.ambientScale = mid.ambientScale;
  const Ambient a = evaluateAmbient(c, s);
  CHECK(a.total <= c.quality.budget);
  CHECK(a.fields[int(Kind::Leaves)].count > 0);
  // Dying: particles thin, a few embers start to rise.
  const TimeSkipLayer d0 = evaluateDying(c, 0.0, false), d1 = evaluateDying(c, 1.0, false);
  CHECK(d0.ambientScale == 1.0 && d0.emberCount == 0);
  CHECK(d1.ambientScale < 1.0 && d1.emberCount > 0 && d1.emberCount < c.timeSkip.emberCount);
  CHECK(evaluateDying(c, 1.0, true).emberCount < d1.emberCount);
}

static void testDriftAndBreath() {
  const Config& c = defaultConfig();
  Scene s;
  s.season = 3.5;
  s.weather.snowCover = 0.8;
  s.weather.wind = 0.9;
  CHECK(evaluateAmbient(c, s).fields[int(Kind::Drift)].count > 100);
  s.weather.snow = 0.5; // fresh snowfall: it's snowing, not drifting
  CHECK(evaluateAmbient(c, s).fields[int(Kind::Drift)].count == 0);
  s.weather.snow = 0.0;
  s.weather.wind = 0.2;
  CHECK(evaluateAmbient(c, s).fields[int(Kind::Drift)].count == 0);
  // Breath: temperature when given, else winter / shoulder hours.
  Scene b;
  b.season = 1.5;
  CHECK(evaluateAmbient(c, b).breath == 0.0);
  b.season = 3.2;
  CHECK(evaluateAmbient(c, b).breath == 1.0);
  b.season = 2.2;
  b.hour = 21.0;
  CHECK(evaluateAmbient(c, b).breath > 0.0);
  b.weather.hasAirTemp = true;
  b.weather.airTempC = 12.0;
  CHECK(evaluateAmbient(c, b).breath == 0.0);
  b.weather.airTempC = -4.0;
  CHECK(evaluateAmbient(c, b).breath == 1.0);
  b.weather.airTempC = 3.5;
  const double mid = evaluateAmbient(c, b).breath;
  CHECK(mid > 0.0 && mid < 1.0);
  std::vector<Puff> puffs;
  int seen = 0;
  for (int i = 0; i < 60; ++i) {
    breathPuffs(c, 1.0, 42, i * 0.1, puffs);
    for (const Puff& p : puffs) { CHECK(p.alpha <= c.breath.alpha + 1e-12); CHECK(p.x >= 0.0); CHECK(p.y == 0.0); CHECK(p.age >= 0.0); ++seen; }
  }
  CHECK(seen > 0);
  breathPuffs(c, 0.0, 42, 1.0, puffs);
  CHECK(puffs.empty());
}

static void testRobustAndSmooth() {
  const Config& c = defaultConfig();
  const double nan = std::nan(""), inf = HUGE_VAL;
  Scene s;
  s.season = nan; s.night = inf; s.ambientScale = inf; s.seasonBlur = nan; s.hour = nan;
  s.weather.rain = nan; s.weather.wind = -inf; s.weather.windDirDeg = nan; s.weather.snowCover = nan;
  s.weather.hasAirTemp = true; s.weather.airTempC = nan;
  const Ambient a = evaluateAmbient(c, s);
  CHECK(a.total >= 0 && a.total <= c.quality.budget);
  for (int k = 0; k < kKindCount; ++k) CHECK(a.fields[k].count >= 0);
  std::vector<Particle> ps;
  evaluateField(c, Kind::Snow, 50, 1, nan, inf, nan, 0.0, nan, inf, ps);
  for (const Particle& p : ps) CHECK(p.x == p.x && p.z == p.z);
  EchoInput e; e.strength = 80; e.distanceCm = nan; e.timeSec = inf;
  const EchoGlow g = evaluateEcho(c, e);
  CHECK(g.intensity == g.intensity);
  EchoInput e100, e900; e100.strength = 100; e900.strength = 900;
  CHECK(evaluateEcho(c, e900).motesPerSec == evaluateEcho(c, e100).motesPerSec);
  // Smoke: a small change in burn rate never moves an existing puff.
  Smoke sm; sm.active = true; sm.use = 1.0; sm.riseCmPerSec = 100.0; sm.puffsPerSec = 2.0;
  std::vector<Puff> p0, p1;
  smokePuffs(c, sm, 9, 33.0, p0);
  sm.puffsPerSec = 2.15;
  smokePuffs(c, sm, 9, 33.0, p1);
  int matched = 0;
  for (const Puff& a0 : p0)
    for (const Puff& b0 : p1)
      if (a0.age == b0.age) { CHECK(a0.x == b0.x && a0.z == b0.z); ++matched; }
  CHECK(matched == int(p0.size()));
  // And puffs move continuously frame to frame.
  smokePuffs(c, sm, 9, 33.0 + 1.0 / 60.0, p0);
  int big = 0;
  for (const Puff& a0 : p1) {
    double best = 1e9;
    for (const Puff& b0 : p0) { const double d = std::fabs(a0.z - b0.z) + std::fabs(a0.x - b0.x); best = d < best ? d : best; }
    if (best > 20.0) ++big;
  }
  CHECK(big == 0);
  // Night edges are eased: no step at 22:30.
  uint64_t id = 0;
  for (uint64_t i = 1; i < 1000 && !id; ++i) if (hasFireplace(c, i)) id = i;
  SmokeInput m; m.buildingId = id; m.occupied = true; m.season = 3.5;
  double prev = -1.0, maxStep = 0.0;
  for (int i = 0; i <= 240; ++i) {
    m.hour = 21.0 + i * (3.0 / 240.0);
    const double u = evaluateSmoke(c, m).use;
    if (prev >= 0.0) maxStep = std::fabs(u - prev) > maxStep ? std::fabs(u - prev) : maxStep;
    prev = u;
  }
  CHECK(maxStep < 0.02);
}

static void testFalls() {
  const Config& c = defaultConfig();
  FallsInput in;
  in.spray = 1.0; in.mist = 1.0; in.foam = 1.0; in.rainbow = 1.0;
  FallsLevels lv = evaluateFalls(c, in);
  CHECK(lv.part[0] == 1.0 && lv.rainbowAlpha > 0.0);
  std::vector<Puff> a, b;
  for (int part = 0; part < 3; ++part) {
    fallsPuffs(c, in, lv, FallsPart(part), 12.5, a);
    fallsPuffs(c, in, lv, FallsPart(part), 12.5, b);
    CHECK(!a.empty() && a.size() == b.size()); // stateless
    CHECK(int(a.size()) <= c.falls.maxPuffs[part]);
    for (size_t i = 0; i < a.size() && i < b.size(); ++i) CHECK(a[i].x == b[i].x && a[i].z == b[i].z);
    for (const Puff& p : a) {
      CHECK(p.z >= 0.0 && p.alpha >= 0.0 && p.alpha <= 1.0);
      CHECK(std::fabs(p.x) <= in.widthCm * 0.5 + c.falls.windCarryCmPerSec * c.falls.lifeSec[part] * 1.3);
    }
  }
  // Frozen falls and dry falls throw nothing; the rainbow needs mist.
  FallsInput ice = in; ice.ice = 1.0;
  FallsLevels li = evaluateFalls(c, ice);
  fallsPuffs(c, ice, li, FallsPart::Spray, 3.0, a);
  CHECK(a.empty() && li.rainbowAlpha == 0.0);
  FallsInput dry = in; dry.flow = 0.0;
  CHECK(evaluateFalls(c, dry).part[1] == 0.0);
  // Quality thins slots; a lower level is a subset (no puff moves).
  FallsInput low = in; low.quality = 0.2;
  fallsPuffs(c, low, lv, FallsPart::Mist, 4.0, a);
  fallsPuffs(c, in, lv, FallsPart::Mist, 4.0, b);
  CHECK(a.size() < b.size());
  // Smooth in time: every visible puff has a near neighbour one frame later
  // (nothing pops away or teleports while it can be seen).
  FallsLevels half = lv; half.part[0] = 0.5;
  int pops = 0;
  for (int part = 0; part < 3; ++part) {
    for (int f = 0; f < 300; ++f) {
      fallsPuffs(c, in, half, FallsPart(part), f / 60.0, a);
      fallsPuffs(c, in, half, FallsPart(part), (f + 1) / 60.0, b);
      for (const Puff& p : a) {
        if (p.alpha < 0.03) continue;
        double best = 1e30;
        for (const Puff& q : b) {
          const double d = std::fabs(p.x - q.x) + std::fabs(p.y - q.y) + std::fabs(p.z - q.z);
          if (d < best) best = d;
        }
        if (best > 25.0) ++pops;
      }
    }
  }
  CHECK(pops == 0);
  // The rainbow needs the sun behind the viewer.
  CHECK(rainbowOpacity(c, lv, 1.0) > 0.0 && rainbowOpacity(c, lv, 1.0) <= c.falls.rainbowAlpha);
  CHECK(rainbowOpacity(c, lv, -0.5) == 0.0 && rainbowOpacity(c, lv, std::nan("")) == 0.0);
  CHECK(rainbowOpacity(c, lv, 0.6) < rainbowOpacity(c, lv, 0.8));
  // Garbage in, nothing out (no NaN, no crash).
  FallsInput bad = in; bad.spray = std::nan(""); bad.widthCm = -5.0; bad.quality = std::nan("");
  FallsLevels lb = evaluateFalls(c, bad);
  CHECK(lb.part[0] == 0.0);
  fallsPuffs(c, bad, lv, FallsPart::Spray, 1e300, a);
  for (const Puff& p : a) CHECK(p.x == p.x && p.z == p.z);
}

static void testEchoMotes() {
  const Config& c = defaultConfig();
  EchoInput in;
  in.strength = 100; in.distanceCm = 100.0; in.timeSec = 5.0; in.objectId = 42;
  EchoGlow g = evaluateEcho(c, in);
  CHECK(g.motesPerSec > 0.0);
  std::vector<Puff> a, b;
  echoMotes(c, g, 42, 50.0, 50.0, 100.0, 7.0, a);
  echoMotes(c, g, 42, 50.0, 50.0, 100.0, 7.0, b);
  CHECK(!a.empty() && a.size() == b.size());
  for (const Puff& p : a) CHECK(p.alpha >= 0.0 && p.alpha <= 1.0 && p.z >= -100.0);
  // Weak echoes and Reduce Motion shed nothing.
  in.strength = 40; CHECK(evaluateEcho(c, in).motesPerSec == 0.0);
  in.strength = 100; in.reduceMotion = true;
  echoMotes(c, evaluateEcho(c, in), 42, 50.0, 50.0, 100.0, 7.0, a);
  CHECK(a.empty());
  // Smooth: every visible mote has a near neighbour a frame later.
  EchoGlow half = g; half.motesPerSec = g.motesPerSec * 0.5;
  int pops = 0;
  for (int f = 0; f < 600; ++f) {
    echoMotes(c, half, 7, 40.0, 40.0, 90.0, f / 60.0, a);
    echoMotes(c, half, 7, 40.0, 40.0, 90.0, (f + 1) / 60.0, b);
    for (const Puff& p : a) {
      if (p.alpha < 0.03) continue;
      double best = 1e30;
      for (const Puff& q : b) {
        const double d = std::fabs(p.x - q.x) + std::fabs(p.y - q.y) + std::fabs(p.z - q.z);
        if (d < best) best = d;
      }
      if (best > 5.0) ++pops;
    }
  }
  CHECK(pops == 0);
  // Garbage in, nothing bad out.
  EchoGlow bad = g; bad.moteRiseCmPerSec = std::nan("");
  echoMotes(c, bad, 1, std::nan(""), -1e300, 1e300, 1e300, a);
  for (const Puff& p : a) CHECK(p.x == p.x && p.z == p.z);
}

static void testSmokeHomeAndDust() {
  const Config& c = defaultConfig();
  // Find a building that burns wood, on a winter evening.
  SmokeInput in;
  in.occupied = true; in.season = 3.5; in.hour = 18.5;
  for (uint64_t id = 1; id < 50; ++id) { in.buildingId = id; if (hasFireplace(c, id)) break; }
  const Smoke unknown = evaluateSmoke(c, in);
  in.homeShare = 1.0; const Smoke all = evaluateSmoke(c, in);
  in.homeShare = 0.0; const Smoke none = evaluateSmoke(c, in);
  in.homeShare = 0.5; const Smoke half = evaluateSmoke(c, in);
  CHECK(unknown.active && all.active && unknown.use == all.use);
  CHECK(none.use < half.use && half.use < all.use);
  CHECK(std::fabs(none.use - all.use * c.smoke.awayUse) < 1e-9);
  in.homeShare = std::nan(""); CHECK(evaluateSmoke(c, in).use == all.use); // NaN = unknown

  // Dryness: summer dust, rain and snow put it out.
  Weather dry;
  CHECK(groundDryness(c, 1.5, dry) > 0.95);
  CHECK(groundDryness(c, 3.5, dry) < groundDryness(c, 1.5, dry));
  Weather wet = dry; wet.rain = 1.0; CHECK(groundDryness(c, 1.5, wet) == 0.0);
  Weather snowy = dry; snowy.snowCover = 1.0; CHECK(groundDryness(c, 1.5, snowy) == 0.0);

  std::vector<Puff> a, b;
  footDust(c, 1.0, 0.0, 3, 2.0, a); CHECK(a.empty());       // standing still
  footDust(c, 0.0, 300.0, 3, 2.0, a); CHECK(a.empty());     // wet ground
  footDust(c, 1.0, 300.0, 3, 2.0, a); CHECK(!a.empty());
  for (const Puff& p : a) CHECK(p.x < 0.0 && p.z > 0.0 && p.alpha >= 0.0 && p.alpha <= c.footDust.alpha);
  // Smooth in time and in speed: no visible puff jumps a frame later.
  int pops = 0;
  for (int f = 0; f < 600; ++f) {
    const double v0 = 150.0 + 100.0 * std::sin(f * 0.01), v1 = 150.0 + 100.0 * std::sin((f + 1) * 0.01);
    footDust(c, 0.8, v0, 9, f / 60.0, a);
    footDust(c, 0.8, v1, 9, (f + 1) / 60.0, b);
    for (const Puff& p : a) {
      if (p.alpha < 0.01) continue;
      double best = 1e30;
      for (const Puff& q : b) {
        // The walker moves on: compare in the ground frame (x + distance walked).
        const double d = std::fabs((p.x - v0 / 60.0) - q.x) + std::fabs(p.y - q.y) + std::fabs(p.z - q.z);
        if (d < best) best = d;
      }
      if (best > 6.0) ++pops;
    }
  }
  CHECK(pops == 0);
  footDust(c, std::nan(""), 1e300, 1, 1e300, a);
  for (const Puff& p : a) CHECK(p.x == p.x);
}

// Every visible puff has a near neighbour a frame later (world positions).
static int countPops(const std::vector<Puff>& a, const std::vector<Puff>& b, double tol) {
  int pops = 0;
  for (const Puff& p : a) {
    if (p.alpha < 0.02) continue;
    double best = 1e30;
    for (const Puff& q : b) {
      const double d = std::fabs(p.x - q.x) + std::fabs(p.y - q.y) + std::fabs(p.z - q.z);
      if (d < best) best = d;
    }
    if (best > tol) ++pops;
  }
  return pops;
}

static void testWetGround() {
  const Config& c = defaultConfig();
  Weather w; w.rain = 1.0;
  WetLevels L = evaluateWet(c, w, 1.0, 0.5);
  CHECK(L.impact[0] == 1.0 && std::fabs(L.impact[1] - 0.5) < 1e-12 && L.impact[2] == 0.0 && L.drip == 1.0);
  Weather after; // rain has stopped, the town is still wet: eaves keep dripping
  WetLevels La = evaluateWet(c, after, 1.0, 1.0);
  CHECK(La.impact[0] == 0.0 && La.impact[1] == 0.0 && La.drip > 0.0 && La.drip < 1.0);
  Weather snowing; snowing.snow = 1.0;
  CHECK(evaluateWet(c, snowing, 0.0, 0.0).impact[2] == 0.0);      // nothing lies yet
  snowing.snowCover = 1.0;
  CHECK(evaluateWet(c, snowing, 0.0, 0.0).impact[2] == 1.0);
  CHECK(evaluateWet(c, Weather(), std::nan(""), std::nan("")).drip == 0.0);

  std::vector<Puff> a, b;
  for (int k = 0; k < 3; ++k) {
    wetImpacts(c, Impact(k), 1.0, 1.0, 5000.0, -3000.0, 4.0, a);
    wetImpacts(c, Impact(k), 1.0, 1.0, 5000.0, -3000.0, 4.0, b);
    CHECK(!a.empty() && a.size() == b.size() && int(a.size()) <= c.wet.maxImpacts[k]);
    for (const Puff& p : a) {
      CHECK(std::fabs(p.x - 5000.0) <= c.wet.boxCm * 0.5 + 1e-6 && std::fabs(p.y + 3000.0) <= c.wet.boxCm * 0.5 + 1e-6);
      CHECK(p.alpha >= 0.0 && p.alpha <= c.wet.alpha[k] && p.z >= 0.0);
    }
    // World-anchored: a moving camera neither drags nor pops visible impacts.
    int pops = 0;
    for (int f = 0; f < 240; ++f) {
      wetImpacts(c, Impact(k), 0.6, 1.0, 5000.0 + f * 8.0, -3000.0, f / 60.0, a);
      wetImpacts(c, Impact(k), 0.6, 1.0, 5000.0 + (f + 1) * 8.0, -3000.0, (f + 1) / 60.0, b);
      pops += countPops(a, b, 4.0);
    }
    CHECK(pops == 0);
  }
  wetImpacts(c, Impact::Splash, 1.0, 0.2, 0.0, 0.0, 1.0, a);
  wetImpacts(c, Impact::Splash, 1.0, 1.0, 0.0, 0.0, 1.0, b);
  CHECK(a.size() < b.size());

  eaveDrips(c, 1.0, 900.0, 77, 3.0, a);
  CHECK(!a.empty());
  for (const Puff& p : a) CHECK(std::fabs(p.x) <= 450.0 && p.z < 0.0 && p.alpha <= c.wet.dripAlpha);
  int pops = 0;
  for (int f = 0; f < 600; ++f) {
    eaveDrips(c, 0.7, 900.0, 77, f / 60.0, a);
    eaveDrips(c, 0.7, 900.0, 77, (f + 1) / 60.0, b);
    pops += countPops(a, b, 20.0); // a falling drop moves up to ~10 cm a frame
  }
  CHECK(pops == 0);
  eaveDrips(c, 0.0, 900.0, 77, 3.0, a); CHECK(a.empty());
  wetImpacts(c, Impact::Ripple, std::nan(""), std::nan(""), 1e300, std::nan(""), 1e300, a);
  for (const Puff& p : a) CHECK(p.x == p.x && p.y == p.y);
  eaveDrips(c, 1.0, std::nan(""), 1, std::nan(""), a);
  CHECK(a.empty());
}

static void testRainLean() {
  const Config& c = defaultConfig();
  std::vector<Particle> still, windy;
  evaluateField(c, Kind::Rain, 200, 5, 3.0, 0.0, 0.0, 0.0, 0.0, 0.0, still);
  evaluateField(c, Kind::Rain, 200, 5, 3.0, 0.0, 0.0, 0.0, 0.0, 1.0, windy);
  double maxStill = 0.0, maxWindy = 0.0;
  for (const Particle& p : still) { CHECK(p.billboard); maxStill = std::fabs(p.roll) > maxStill ? std::fabs(p.roll) : maxStill; }
  for (const Particle& p : windy) maxWindy = std::fabs(p.roll) > maxWindy ? std::fabs(p.roll) : maxWindy;
  CHECK(maxStill == 0.0);
  CHECK(maxWindy > 5.0 && maxWindy <= c.timeSkip.maxLeanDeg + 1e-9);
  std::vector<Particle> leaves;
  evaluateField(c, Kind::Leaves, 10, 5, 3.0, 0.0, 0.0, 0.0, 0.0, 1.0, leaves);
  CHECK(!leaves.empty() && !leaves[0].billboard);
}

int main(int argc, char** argv) {
  const char* filter = argc > 1 ? argv[1] : "";
  struct T { const char* name; void (*fn)(); } tests[] = {
    {"math", testMath},
    {"dump_matches_data", testDumpMatchesData},
    {"colours_are_art_tokens", testColoursAreArtTokens},
    {"config_shape", testConfigShape},
    {"ambient_seasons", testAmbientSeasons},
    {"ambient_weather", testAmbientWeather},
    {"budget", testBudget},
    {"field_stateless", testFieldStateless},
    {"field_in_box_and_smooth", testFieldInBoxAndSmooth},
    {"echo", testEcho},
    {"smoke", testSmoke},
    {"time_skip", testTimeSkip},
    {"rain_lean", testRainLean},
    {"drift_and_breath", testDriftAndBreath},
    {"robust_and_smooth", testRobustAndSmooth},
    {"falls", testFalls},
    {"echo_motes", testEchoMotes},
    {"smoke_home_and_dust", testSmokeHomeAndDust},
    {"wet_ground", testWetGround},
  };
  int ran = 0;
  for (const T& t : tests) {
    if (filter[0] && !std::strstr(t.name, filter)) continue;
    const int before = g_fail;
    t.fn();
    ++ran;
    std::printf("%s %s\n", g_fail == before ? "ok  " : "FAIL", t.name);
  }
  std::printf("%d tests, %d checks, %d failures\n", ran, g_checks, g_fail);
  return g_fail == 0 ? 0 : 1;
}
