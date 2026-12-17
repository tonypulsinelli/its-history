// Libs/Lighting tests. Plain asserts, no framework (like the other libs).
#include "ItsHistoryLighting/Lighting.h"

#include <cmath>
#include <cstdint>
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

static bool near(double a, double b, double eps) { return std::fabs(a - b) <= eps; }

static Input at(int season, double clock, int weather = int(Weather::Clear)) {
  Input in;
  in.forceSeason = season;
  in.forceWeather = weather;
  in.clockHour = clock;
  return in;
}

static void testMath() {
  // The test may use the C runtime to check the deterministic versions.
  for (double x = -20.0; x <= 20.0; x += 0.173) {
    CHECK(near(dmath::sin(x), std::sin(x), 1e-11));
    CHECK(near(dmath::cos(x), std::cos(x), 1e-11));
  }
  for (double y = -3; y <= 3; y += 0.37)
    for (double x = -3; x <= 3; x += 0.41) CHECK(near(dmath::atan2(y, x), std::atan2(y, x), 1e-10));
  for (double x = -1; x <= 1; x += 0.01) CHECK(near(dmath::asin(x), std::asin(x), 1e-9));
}

static void testSunPath() {
  const Config c = defaultConfig();
  // Noon height = 90 - latitude + declination.
  for (int s = 0; s < 4; ++s) {
    const LightState st = evaluate(c, at(s, c.solarNoonClockHour));
    CHECK(near(st.sunElevDeg, 90.0 - c.latitudeDeg + c.seasons[size_t(s)].declinationDeg, 1e-6));
    CHECK(near(st.sunAzimuthDeg, 180.0, 1e-6)); // due south at noon
  }
  // Summer days are long, winter days short; the sun rises in the east.
  const double sumRise = clockHourAtSunElevation(c, Season::Summer, 0, true);
  const double sumSet = clockHourAtSunElevation(c, Season::Summer, 0, false);
  const double winRise = clockHourAtSunElevation(c, Season::Winter, 0, true);
  const double winSet = clockHourAtSunElevation(c, Season::Winter, 0, false);
  CHECK(sumSet - sumRise > 14.5 && sumSet - sumRise < 15.8);
  CHECK(winSet - winRise > 8.6 && winSet - winRise < 9.6);
  const LightState morning = evaluate(c, at(1, 8.0));
  CHECK(morning.sunDir[0] > 0.5);
  const LightState evening = evaluate(c, at(1, 18.0));
  CHECK(evening.sunDir[0] < -0.5);
  // The sun's elevation where we said it would be.
  const double dawn = clockHourAtSunElevation(c, Season::Autumn, c.proofDawnElevDeg, true);
  CHECK(near(evaluate(c, at(2, dawn)).sunElevDeg, c.proofDawnElevDeg, 1e-6));
  // Unit vectors.
  const LightState s = evaluate(c, at(0, 15.25));
  CHECK(near(s.sunDir[0] * s.sunDir[0] + s.sunDir[1] * s.sunDir[1] + s.sunDir[2] * s.sunDir[2], 1.0, 1e-9));
}

static void testLightScript() {
  const Config c = defaultConfig();
  const LightState noon = evaluate(c, at(1, c.solarNoonClockHour));
  const LightState night = evaluate(c, at(1, 1.0));
  CHECK(noon.nightAlpha == 0.0 && noon.streetLights == 0.0);
  CHECK(night.nightAlpha == 1.0 && night.streetLights == 1.0 && night.windowLights == 1.0);
  CHECK(night.sunIntensity == 0.0 && night.moonIntensity > 0.0);
  CHECK(night.streetLightCandela == c.streetLightCandela && noon.streetLightCandela == 0.0);
  CHECK(night.streetLightColor.r == 1.0 && night.streetLightColor.b < 0.5); // sodium, not white
  // Seasons read differently at the same hour: winter noon dimmer and lower than summer noon.
  const LightState winterNoon = evaluate(c, at(3, c.solarNoonClockHour));
  CHECK(winterNoon.sunIntensity < noon.sunIntensity * 0.85);
  CHECK(winterNoon.mieScale < noon.mieScale);
  // Dusk proof shots: sun down, lamps on, sky not black.
  for (const ProofShot& p : proofShots(c)) {
    const LightState s = evaluate(c, at(int(p.season), p.clockHour));
    if (p.name.find("dusk") != std::string::npos) {
      CHECK(s.sunElevDeg < 0 && s.streetLights > 0.9 && s.skyIntensity > 0.3);
    } else if (p.name.find("dawn") != std::string::npos) {
      CHECK(s.sunElevDeg > 0 && s.sunIntensity > 0.1 && s.sunIntensity < 0.5);
    } else {
      CHECK(s.nightAlpha == 0.0);
    }
  }
  CHECK(proofShots(c).size() == 12);
  // Weather proof shots: in daylight and inside the front (fog in the morning).
  for (const ProofShot& p : weatherShots(c, 1, 0)) {
    Input in = at(int(p.season), p.clockHour, int(p.weather));
    const LightState s = evaluate(c, in);
    CHECK(s.sunElevDeg > 5.0);
    CHECK(s.weather == p.weather);
    if (p.weather == Weather::Fog) CHECK(s.fog > 0.5);
    if (p.weather == Weather::Rain || p.weather == Weather::Storm) CHECK(s.rain > 0.3 && s.wet > 0.3);
    if (p.weather == Weather::Snow) CHECK(s.snow > 0.3 && s.snowCover > 0.5);
  }
}

static void testWeather() {
  const Config c = defaultConfig();
  // Deterministic: same seed and day, same weather; seeds differ.
  int same = 0;
  for (int d = 0; d < 200; ++d) {
    const DayWeather a = weatherForDay(c, 7, d), b = weatherForDay(c, 7, d), o = weatherForDay(c, 8, d);
    CHECK(a.type == b.type && a.start == b.start && a.windDirDeg == b.windDirDeg);
    same += a.type == o.type;
  }
  CHECK(same < 150);
  // Snow only in winter, storms never in winter; every type shows up over a long run.
  int seen[int(Weather::Count)] = {};
  for (int d = 0; d < 4000; ++d) {
    const DayWeather w = weatherForDay(c, 3, d);
    seen[int(w.type)]++;
    if (w.type == Weather::Snow) CHECK(w.season == Season::Winter);
    if (w.type == Weather::Storm) CHECK(w.season != Season::Winter);
    CHECK(w.season == seasonOfDay(d));
  }
  for (int i = 0; i < int(Weather::Count); ++i) CHECK(seen[i] > 0);
  CHECK(seasonOfDay(-1) == Season::Winter);
  // A rain day: rain inside the window, dry before it, the street gets wet and dries after.
  Input in;
  in.forceSeason = 0;
  in.forceWeather = int(Weather::Rain);
  const DayWeather w = weatherForDay(c, in.worldSeed, 0, in.forceWeather, in.forceSeason);
  const double mid = (w.start + w.end) * 0.5;
  in.clockHour = c.dawnClockHour + mid;
  const LightState wet = evaluate(c, in);
  CHECK(wet.rain > 0.4 && wet.weather == Weather::Rain && wet.wet > 0.5 && wet.cloudCover > 0.85);
  CHECK(wet.streetLights >= 0.0);
  // Overcast by day is exposed down so the white sky doesn't blow out.
  CHECK(wet.exposureBias < -0.5);
  CHECK(evaluate(c, at(1, 12.5)).exposureBias > -0.1);
  in.clockHour = c.dawnClockHour + w.start - c.rampHours - 0.1;
  if (w.start - c.rampHours - 0.1 > 0) {
    const LightState before = evaluate(c, in);
    CHECK(before.rain == 0.0 && before.weather == Weather::Cloudy);
  }
  // Winter: snow lies on the ground, and a snow day adds more.
  const LightState winter = evaluate(c, at(3, 12.0));
  CHECK(winter.snowCover > 0.4);
  Input snowy;
  snowy.forceSeason = 3;
  snowy.forceWeather = int(Weather::Snow);
  const DayWeather sw = weatherForDay(c, 1, 0, snowy.forceWeather, 3);
  snowy.clockHour = c.dawnClockHour + sw.end;
  CHECK(evaluate(c, snowy).snowCover > winter.snowCover);
  // Summer never has snow on the ground.
  CHECK(evaluate(c, at(1, 12.0)).snowCover == 0.0);
}

// Everything the readers see, summed (compares states without touching padding bytes).
static double stateSum(const LightState& s) {
  return s.sunIntensity + s.skyIntensity + s.cloudCover + s.fogDensity + s.rain + s.snow + s.fog + s.wind +
         s.windDirDeg / 360.0 + s.lightning + s.wet + s.puddles + s.snowCover + s.exposureBias +
         double(int(s.weather));
}
static bool sameState(const LightState& a, const LightState& b) {
  return a.weather == b.weather && a.rain == b.rain && a.snow == b.snow && a.fog == b.fog && a.wind == b.wind &&
         a.windDirDeg == b.windDirDeg && a.lightning == b.lightning && a.wet == b.wet && a.puddles == b.puddles &&
         a.snowCover == b.snowCover && a.cloudCover == b.cloudCover && a.sunIntensity == b.sunIntensity &&
         a.skyIntensity == b.skyIntensity && a.fogDensity == b.fogDensity && a.exposureBias == b.exposureBias &&
         a.streetLights == b.streetLights && a.windowLights == b.windowLights;
}

// LGT-09: the sim's storms and floods replace the rolled weather all day.
static void testSimWeather() {
  const Config c = defaultConfig();
  for (uint64_t seed = 1; seed <= 6; ++seed) {
    // Summer storm: Storm through every daylight hour, lightning and heavy rain.
    Input in;
    in.worldSeed = seed;
    in.playedDay = 1 + 4 * int64_t(seed); // summer, not pinned
    in.simStorm = true;
    const double rise = clockHourAtSunElevation(c, Season::Summer, 0, true);
    const double set = clockHourAtSunElevation(c, Season::Summer, 0, false);
    for (double hr = rise; hr <= set; hr += 0.5) {
      in.clockHour = hr;
      const LightState s = evaluate(c, in);
      CHECK(s.weather == Weather::Storm && s.lightning > 0.0 && s.rain > 0.7 && s.cloudCover > 0.95);
    }
    // Winter storm: a blizzard, Snow with high wind and no lightning.
    in.playedDay = 3 + 4 * int64_t(seed);
    const double wRise = clockHourAtSunElevation(c, Season::Winter, 0, true);
    const double wSet = clockHourAtSunElevation(c, Season::Winter, 0, false);
    for (double hr = wRise; hr <= wSet; hr += 0.5) {
      in.clockHour = hr;
      const LightState s = evaluate(c, in);
      CHECK(s.weather == Weather::Snow && s.wind >= 0.8 && s.lightning == 0.0 && s.snow > 0.6 && s.rain == 0.0);
    }
    // Flood (any season): steady rain on soaked ground, heavy cloud, all day.
    Input fl;
    fl.worldSeed = seed;
    fl.simFlood = true;
    for (int64_t d = 0; d < 4; ++d) {
      fl.playedDay = d + 4 * int64_t(seed);
      for (double hr = 5.0; hr < 29.0; hr += 1.0) {
        fl.clockHour = hr >= 24.0 ? hr - 24.0 : hr;
        const LightState s = evaluate(c, fl);
        CHECK(s.wet == 1.0 && s.puddles == 1.0 && s.rain >= 0.5 && s.cloudCover >= c.floodCloud);
      }
    }
    // Storm + flood: the storm's look on flooded ground (a blizzard keeps its snow).
    Input both = in;
    both.simFlood = true;
    both.playedDay = 1 + 4 * int64_t(seed);
    both.clockHour = 12.5;
    const LightState sb = evaluate(c, both);
    CHECK(sb.weather == Weather::Storm && sb.lightning > 0.0 && sb.wet == 1.0 && sb.puddles == 1.0);
    both.playedDay = 3 + 4 * int64_t(seed);
    const LightState wb = evaluate(c, both);
    CHECK(wb.weather == Weather::Snow && wb.wind >= 0.8 && wb.wet == 1.0 && wb.puddles == 1.0);
    for (int64_t d = 0; d < 8; ++d) {
      const DayWeather dw = weatherForDay(c, seed, d);
      CHECK(!dw.allDay && !dw.blizzard && !dw.flood);
    }
    // forceWeather (shots) beats the sim's storm and flood.
    Input shot;
    shot.worldSeed = seed;
    shot.forceSeason = 1;
    shot.forceWeather = int(Weather::Clear);
    shot.clockHour = 12.5;
    const LightState clear = evaluate(c, shot);
    shot.simStorm = true;
    shot.simFlood = true;
    const LightState forced = evaluate(c, shot);
    CHECK(forced.weather == Weather::Clear && forced.lightning == 0.0 && forced.rain == 0.0);
    CHECK(sameState(clear, forced));
  }
  // Flags off: exactly the rolled weather from before LGT-09 (sum taken with the pre-LGT-09 build),
  // outside the night blend (the dawn-continuity fix changed wind and noise inside it on purpose).
  // Re-pinned for the batch 20b tuning (greyer fog colour, autumn fogMul 1.15): 3172.3206402190817 before.
  double sum = 0.0;
  for (uint64_t seed = 1; seed <= 3; ++seed)
    for (int64_t d = 0; d < 8; ++d)
      for (int k = 0; k < 48; ++k) {
        Input in;
        in.worldSeed = seed;
        in.playedDay = d;
        in.clockHour = k * 0.5;
        const LightState s = evaluate(c, in);
        if (s.hoursSinceDawn >= 24.0 - c.seasonBlendHours) continue;
        sum += stateSum(s);
      }
  CHECK(near(sum, 3171.2153144688182, 1e-9));
  // Same flags, same answer (deterministic).
  Input r;
  r.playedDay = 5;
  r.simStorm = r.simFlood = true;
  r.clockHour = 15.0;
  const LightState r1 = evaluate(c, r), r2 = evaluate(c, r);
  CHECK(sameState(r1, r2));
}

static void testAirTemp() {
  const Config& c = defaultConfig();
  const double noon = noonClockHour(c);
  auto temp = [&](int season, double clock, int weather) { return evaluate(c, at(season, clock, weather)).airTempC; };
  // Summer noon is warm, winter noon is cold, nights are colder than days.
  CHECK(temp(1, noon, int(Weather::Clear)) > 24.0);
  CHECK(temp(3, noon, int(Weather::Clear)) < 3.0);
  for (int s = 0; s < 4; ++s) CHECK(temp(s, noon, int(Weather::Clear)) > temp(s, 3.0, int(Weather::Clear)) + 4.0);
  // Breath-fog weather (< 7 C): every winter hour, spring and autumn small hours; never a summer afternoon.
  for (double h = 0.0; h < 24.0; h += 0.5) CHECK(temp(3, h, int(Weather::Clear)) < 7.0);
  CHECK(temp(0, 4.0, int(Weather::Clear)) < 7.0 && temp(2, 4.0, int(Weather::Clear)) < 7.0);
  CHECK(temp(1, 15.0, int(Weather::Clear)) > 20.0);
  // Cloud narrows the swing; a sim blizzard is bitter.
  CHECK(temp(1, noon, int(Weather::Overcast)) < temp(1, noon, int(Weather::Clear)));
  CHECK(temp(3, noon, int(Weather::Overcast)) > temp(3, 3.0, int(Weather::Clear)));
  for (uint64_t seed = 1; seed <= 4; ++seed) {
    Input in = at(3, noon, -1);
    in.worldSeed = seed;
    in.simStorm = true;
    const LightState b = evaluate(c, in);
    CHECK(b.snow > 0.5 && b.airTempC < -6.0);
  }
}

static double angleGap(double a, double b) {
  double d = std::fabs(a - b);
  while (d > 360.0) d -= 360.0;
  return d > 180.0 ? 360.0 - d : d;
}

// QA fuzz findings (2026-12-16): dawn continuity, bad inputs, loading into an empty Config.
static void testRobustness() {
  const Config& c = defaultConfig();
  // Nothing jumps at dawn: the end of day D's night matches day D+1's dawn.
  for (uint64_t seed = 1; seed <= 8; ++seed) {
    for (int64_t day = 0; day < 8; ++day) {
      Input late;
      late.worldSeed = seed;
      late.playedDay = day;
      late.clockHour = c.dawnClockHour - 1e-7;
      Input dawn = late;
      dawn.playedDay = day + 1;
      dawn.clockHour = c.dawnClockHour;
      const LightState a = evaluate(c, late), b = evaluate(c, dawn);
      CHECK(angleGap(a.windDirDeg, b.windDirDeg) < 0.01);
      CHECK(near(a.wind, b.wind, 1e-3) && near(a.rain, b.rain, 1e-3) && near(a.snow, b.snow, 1e-3));
    }
  }
  // Bad clocks never give NaN or broken vectors, and return quickly.
  const double nan = std::nan("");
  const double clocks[] = {nan, 1e300, -1e300, 5.6e41, 1e17, 1e9 + 0.5, -3.0};
  for (double clock : clocks) {
    Input in;
    in.clockHour = clock;
    in.playedDay = INT64_MAX;
    const LightState s = evaluate(c, in);
    const double len = std::sqrt(s.sunDir[0] * s.sunDir[0] + s.sunDir[1] * s.sunDir[1] + s.sunDir[2] * s.sunDir[2]);
    const double mlen = std::sqrt(s.moonDir[0] * s.moonDir[0] + s.moonDir[1] * s.moonDir[1] + s.moonDir[2] * s.moonDir[2]);
    CHECK(s.hoursSinceDawn >= 0.0 && s.hoursSinceDawn < 24.0);
    CHECK(near(len, 1.0, 1e-9) && near(mlen, 1.0, 1e-9));
    CHECK(s.rain == s.rain && s.wind == s.wind && s.exposureBias == s.exposureBias && s.airTempC == s.airTempC);
  }
  // Loading into an empty Config fills the tables; a failed load changes nothing.
  Config empty;
  std::string err;
  CHECK(loadConfig(dumpConfig(c), empty, err));
  CHECK(dumpConfig(empty) == dumpConfig(c));
  Config kept = c;
  kept.latitudeDeg = 10.0;
  CHECK(!loadConfig("{\"site\": {\"latitudeDeg\": 50}, \"weather\": [1,2,3,4,5,6,7,8]}", kept, err));
  CHECK(kept.latitudeDeg == 10.0);
  CHECK(!loadConfig("{\"weather\": [1,2,3,4,5,6,7,8]}", empty, err));
}

static void testGrade() {
  const Config& c = defaultConfig();
  const double noon = noonClockHour(c);
  auto at2 = [&](int season, double clock, int weather) { return evaluate(c, at(season, clock, weather)); };
  // Clear noon: neutral shadows, the season's own highlight and saturation.
  for (int s = 0; s < 4; ++s) {
    const LightState l = at2(s, noon, int(Weather::Clear));
    CHECK(near(l.gradeShadowGain.b, 1.0, 1e-9) && near(l.gradeShadowSat, 1.0, 1e-9));
    CHECK(l.gradeMidSat > 0.8 && l.gradeMidSat < 1.1);
  }
  // Autumn warmer than winter, winter more muted than summer.
  const LightState autumn = at2(2, noon, int(Weather::Clear)), winter = at2(3, noon, int(Weather::Clear));
  const LightState summer = at2(1, noon, int(Weather::Clear));
  CHECK(autumn.gradeHighlightGain.r - autumn.gradeHighlightGain.b > winter.gradeHighlightGain.r - winter.gradeHighlightGain.b);
  CHECK(winter.gradeMidSat < summer.gradeMidSat);
  // Night: blue, desaturated shadows.
  const LightState night = at2(1, 1.0, int(Weather::Clear));
  CHECK(night.gradeShadowGain.b > night.gradeShadowGain.r && night.gradeShadowSat < 0.8);
  // Golden hour: warmer highlights than noon on a clear evening, not under full overcast.
  const double dusk = clockHourAtSunElevation(c, Season::Summer, c.gradeGoldenPeakDeg, false);
  const LightState gold = at2(1, dusk, int(Weather::Clear));
  CHECK(gold.gradeHighlightGain.r / gold.gradeHighlightGain.b > summer.gradeHighlightGain.r / summer.gradeHighlightGain.b + 0.1);
  const LightState grey = at2(1, dusk, int(Weather::Overcast));
  CHECK(grey.gradeHighlightGain.r / grey.gradeHighlightGain.b < gold.gradeHighlightGain.r / gold.gradeHighlightGain.b);
  CHECK(grey.gradeMidSat < gold.gradeMidSat);
  // Smooth over a whole day (no jumps between half-hour samples bigger than 0.05).
  for (int s = 0; s < 4; ++s) {
    LightState prev = at2(s, 0.0, int(Weather::Clear));
    for (double h = 0.25; h < 24.0; h += 0.25) {
      const LightState l = at2(s, h, int(Weather::Clear));
      CHECK(std::fabs(l.gradeHighlightGain.r - prev.gradeHighlightGain.r) < 0.05);
      CHECK(std::fabs(l.gradeShadowSat - prev.gradeShadowSat) < 0.1);
      prev = l;
    }
  }
}

static void testClouds() {
  const Config& c = defaultConfig();
  const double noon = noonClockHour(c);
  const LightState clear = evaluate(c, at(1, noon, int(Weather::Clear)));
  const LightState over = evaluate(c, at(1, noon, int(Weather::Overcast)));
  const LightState rain = evaluate(c, at(0, noon, int(Weather::Rain)));
  CHECK(clear.cloudCoverageParam < -0.3 && over.cloudCoverageParam > 0.2);
  CHECK(over.cloudDensityParam > clear.cloudDensityParam);
  CHECK(rain.cloudAlbedo < clear.cloudAlbedo && clear.cloudStorm == 0.0);
  bool storm = false;
  for (double h = 0.0; h < 24.0; h += 0.5) {
    const LightState s = evaluate(c, at(1, h, int(Weather::Storm)));
    CHECK(s.cloudStorm >= 0.0 && s.cloudStorm <= 1.0);
    storm = storm || s.cloudStorm > 0.3;
  }
  CHECK(storm);
}

static void testSeasonBlend() {
  const Config c = defaultConfig();
  // Played day 3 is winter; in its last hours (clock 2..5) it blends toward spring.
  Input in;
  in.worldSeed = 5;
  in.playedDay = 3;
  in.clockHour = 23.0;
  CHECK(evaluate(c, in).season == 3.0);
  in.clockHour = 4.999;
  const LightState late = evaluate(c, in);
  CHECK(late.season > 3.95 && late.seasonIndex == Season::Winter);
  in.playedDay = 4;
  in.clockHour = 5.0;
  CHECK(evaluate(c, in).season == 0.0);
  // Ground continuity across the day boundary: snow cover at the end of winter ~ spring's dawn.
  CHECK(near(late.snowCover, c.seasons[0].snowBase, 0.02));
}

static void testConfigRoundTrip() {
  const Config c = defaultConfig();
  const std::string dumped = dumpConfig(c);
  Config back = defaultConfig();
  back.latitudeDeg = 0;
  back.sunKeys.clear();
  std::string err;
  CHECK(loadConfig(dumped, back, err));
  CHECK(dumpConfig(back) == dumped);
  // The checked-in data file is the C++ defaults.
  std::ifstream f(std::string(IHL_DATA_DIR) + "/lighting.json", std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  if (ss.str() != dumped) {
    std::printf("Data/Lighting/lighting.json is out of date. Regenerate with: "
                "its_history_lighting_proto --dump-config > Data/Lighting/lighting.json\n");
  }
  CHECK(ss.str() == dumped);
  // Bad files say what's wrong instead of half-loading.
  Config bad = defaultConfig();
  CHECK(!loadConfig("{\"sunKeys\":[{\"elevDeg\":5},{\"elevDeg\":1}]}", bad, err));
  CHECK(!loadConfig("{\"seasons\":[]}", bad, err));
  CHECK(!loadConfig("{\"sunKeys\":[{\"elevDeg\":1,\"sunColor\":\"red\"},{\"elevDeg\":2}]}", bad, err));
  CHECK(!loadConfig("[1,2]", bad, err));
}

// LGT-18: Input::seasonPos (seasons since founding) drives season and weather; the sun follows the clock.
static bool sameSeasonState(const LightState& a, const LightState& b) {
  return a.seasonIndex == b.seasonIndex && a.season == b.season && a.weather == b.weather &&
         a.sunElevDeg == b.sunElevDeg && a.cloudCover == b.cloudCover && a.rain == b.rain && a.snow == b.snow &&
         a.wet == b.wet && a.snowCover == b.snowCover && a.fogDensity == b.fogDensity && a.wind == b.wind &&
         a.airTempC == b.airTempC && a.playedDay == b.playedDay;
}
static void testSeasonsInADay() {
  const Config c = defaultConfig();
  // One season per played day: seasonPos = day + hours/24 gives exactly the old state.
  for (int64_t day = 0; day < 12; ++day) {
    for (int q = 0; q < 16; ++q) {
      const double hs = q * 1.5; // hs / 24 = q / 16: exact in binary, so the paths agree bit for bit
      Input a;
      a.worldSeed = 7;
      a.playedDay = day;
      a.clockHour = c.dawnClockHour + hs;
      Input b = a;
      b.playedDay = 999; // ignored when seasonPos is set
      b.seasonPos = double(day) + hs / 24.0;
      CHECK(sameSeasonState(evaluate(c, a), evaluate(c, b)));
      CHECK(weatherDayOf(b) == day);
    }
  }
  // One played day = one year (GPL-14): spring at dawn, summer by day, autumn at dusk, winter at night.
  const int64_t year = 5;
  auto at = [&](double clock) {
    Input in;
    in.worldSeed = 3;
    in.playedDay = year;
    in.clockHour = clock;
    const double alpha = (clock - c.dawnClockHour < 0 ? clock - c.dawnClockHour + 24.0 : clock - c.dawnClockHour) / 24.0;
    in.seasonPos = double(year * 4) + alpha * 4.0;
    return evaluate(c, in);
  };
  CHECK(at(7.0).seasonIndex == Season::Spring);
  CHECK(at(13.0).seasonIndex == Season::Summer);
  CHECK(at(19.0).seasonIndex == Season::Autumn);
  CHECK(at(1.0).seasonIndex == Season::Winter);
  // The sun is the clock's, under the season's own path: summer noon is higher than a pinned spring noon.
  Input spring;
  spring.forceSeason = 0;
  spring.clockHour = 12.5;
  CHECK(at(12.5).sunElevDeg > evaluate(c, spring).sunElevDeg + 3.0);
  // Each season segment rolls its own weather.
  CHECK(at(13.0).playedDay == year * 4 + 1 && at(1.0).playedDay == year * 4 + 3);
  // Junk positions fall back to playedDay.
  Input bad;
  bad.playedDay = 2;
  bad.clockHour = 12.0;
  Input plain = bad;
  for (double junk : {-1.0, -0.5, 1e300}) {
    bad.seasonPos = junk;
    CHECK(sameSeasonState(evaluate(c, bad), evaluate(c, plain)));
  }
  volatile double zero = 0.0;
  bad.seasonPos = zero / zero; // NaN
  CHECK(sameSeasonState(evaluate(c, bad), evaluate(c, plain)));
  CHECK(weatherDayOf(bad) == 2);
}

int main(int argc, char** argv) {
  const char* filter = argc > 1 ? argv[1] : "";
  struct { const char* name; void (*fn)(); } tests[] = {
      {"math", testMath},           {"sun_path", testSunPath},       {"light_script", testLightScript},
      {"weather", testWeather},     {"season_blend", testSeasonBlend}, {"config", testConfigRoundTrip},
      {"sim_weather", testSimWeather}, {"air_temp", testAirTemp},
      {"robust", testRobustness}, {"grade", testGrade}, {"clouds", testClouds}, {"seasons_in_a_day", testSeasonsInADay},
  };
  for (auto& t : tests) {
    if (*filter && !std::strstr(t.name, filter)) continue;
    t.fn();
  }
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
