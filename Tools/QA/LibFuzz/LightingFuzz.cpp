// Edge inputs for Libs/Lighting (sun path, daily weather, exposure, wet/snow, config JSON).
#include "Common.h"

#include "ItsHistoryLighting/Lighting.h"

using namespace ihl;

namespace {

const std::vector<qa::Known> kKnown = {
    {"LGT-1", "clockHour >= ~1e17: wrap24 (h - 24*floor(h/24)) rounds outside [0,24), so hoursSinceDawn is 32 or -16, and at "
              "5.6231831722704086e41 it is 7.7e25 and groundAt's 0.25 h loop never ends (a hang)"},
    {"LGT-2", "evaluate() with a NaN or infinite clockHour converts NaN to int64 in noise() (UB) and returns NaN state"},
    {"LGT-3", "evaluate() with playedDay = INT64_MAX overflows playedDay + 1 (UB)"},
    {"LGT-4", "wind direction (and rain/snow/gust noise) jump at dawn: the end-of-night blend to tomorrow covers season, "
              "weather and ground but windDirDeg stays on today's roll and the noise is keyed by today's day"},
    {"LGT-5", "loadConfig over a Config without the 4 seasons / 8 weathers (e.g. Config{}) writes past the vectors "
              "(c.seasons[i], c.weather[i] in Config.cpp): heap overflow"},
    {"LGT-6", "loadConfig: a huge moon.cycleDays (1e300) is converted to int unchecked (UB in readInt)"},
    {"LGT-7", "loadConfig leaves the Config half-written when it fails (earlier fields already replaced)"},
    {"LGT-8", "loadConfig accepts entries of the wrong type in seasons/weather (\"weather\": [1,2,3,4,5,6,7,8] loads, keeping "
              "the old values): readStr/readNum skip non-objects silently"},
    {"LGT-9", "clockHour far outside 0..24 (|h| >= 1e9) gives a non-unit sun/moon direction: sunVector feeds the raw, unwrapped "
              "clockHour to dmath::sin/cos, which lose precision"},
};

bool unit3(const double v[3]) {
  const double l = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
  return std::fabs(l - 1.0) < 1e-9;
}
bool rgb01(const Rgb& c) { return qa::in01(c.r) && qa::in01(c.g) && qa::in01(c.b); }
double wrap24(double h) { return h - 24.0 * std::floor(h / 24.0); }  // the lib's own formula
double angDiff(double a, double b) {
  const double d = std::fmod(std::fabs(a - b), 360.0);
  return d > 180 ? 360 - d : d;
}

void checkState(qa::Harness& h, const Config& c, const Input& in, const LightState& o, const char* id) {
  const bool fracs = qa::in01(o.cloudCover) && qa::in01(o.nightAlpha) && qa::in01(o.streetLights) && qa::in01(o.windowLights) &&
                     qa::in01(o.rain) && qa::in01(o.snow) && qa::in01(o.fog) && qa::in01(o.wind) && qa::in01(o.lightning) &&
                     qa::in01(o.wet) && qa::in01(o.puddles) && qa::in01(o.snowCover) && qa::in01(o.moonPhase);
  h.check(fracs, "evaluate.fractions", nullptr,
          "%s: cloud %g night %g lamps %g windows %g rain %g snow %g fog %g wind %g wet %g puddles %g snowCover %g moon %g", id,
          o.cloudCover, o.nightAlpha, o.streetLights, o.windowLights, o.rain, o.snow, o.fog, o.wind, o.wet, o.puddles, o.snowCover,
          o.moonPhase);
  h.check(o.season >= 0 && o.season <= 4 && o.hoursSinceDawn >= 0 && o.hoursSinceDawn < 24, "evaluate.time",
          std::fabs(in.clockHour) < 1e15 ? nullptr : "LGT-1",
          "%s: season %g hoursSinceDawn %g", id, o.season, o.hoursSinceDawn);
  const bool sane = std::fabs(in.clockHour) < 1e6;
  h.check(unit3(o.sunDir) && unit3(o.moonDir), "evaluate.unitDirs", sane ? nullptr : "LGT-9", "%s: sun/moon direction not unit", id);
  h.check(o.sunElevDeg >= -90 && o.sunElevDeg <= 90 && o.sunAzimuthDeg >= 0 && o.sunAzimuthDeg < 360 && o.windDirDeg >= 0 &&
              o.windDirDeg < 360,
          "evaluate.angles", nullptr, "%s: elev %g az %g windDir %g", id, o.sunElevDeg, o.sunAzimuthDeg, o.windDirDeg);
  h.check(rgb01(o.sunColor) && rgb01(o.fogColor) && rgb01(o.streetLightColor), "evaluate.colours", nullptr,
          "%s: colour out of 0..1", id);
  h.check(qa::finite(o.sunIntensity) && o.sunIntensity >= 0 && qa::finite(o.skyIntensity) && o.skyIntensity >= 0 &&
              qa::finite(o.fogDensity) && o.fogDensity >= 0 && qa::finite(o.moonIntensity) && o.moonIntensity >= 0 &&
              qa::finite(o.exposureBias) && qa::finite(o.mieScale),
          "evaluate.intensities", nullptr, "%s: sun %g sky %g fog %g moon %g ev %g", id, o.sunIntensity, o.skyIntensity,
          o.fogDensity, o.moonIntensity, o.exposureBias);
  h.check(std::fabs(o.streetLightCandela - c.streetLightCandela * o.streetLights) < 1e-9, "evaluate.candela", nullptr,
          "%s: candela %g", id, o.streetLightCandela);
  h.check(int(o.weather) < int(Weather::Count) && int(o.seasonIndex) < 4, "evaluate.enums", nullptr, "%s: weather %d season %d", id,
          int(o.weather), int(o.seasonIndex));
  const bool pinned = in.forceSeason >= 0 && in.forceSeason < 4;
  const Season want = pinned ? Season(in.forceSeason) : seasonOfDay(in.playedDay);
  // Lighting may clamp absurd days (LGT fix #171 clamps to +-2^62); only days in
  // that range must echo and map to their season.
  const bool dayInRange = in.playedDay > -(int64_t(1) << 62) && in.playedDay < (int64_t(1) << 62);
  if (dayInRange) {
    h.check(o.seasonIndex == want, "evaluate.season", nullptr, "%s: season %d want %d", id, int(o.seasonIndex), int(want));
    h.check(o.playedDay == in.playedDay, "evaluate.day", nullptr, "%s: playedDay echoed wrong", id);
  }
}

void evaluateEdges(qa::Harness& h, const Config& c) {
  const int64_t days[] = {0, 1, 2, 3, 4, 5, -1, -4, -5, 365, 366, 1000000007, int64_t(1e12),
                          std::numeric_limits<int64_t>::min() + 1, std::numeric_limits<int64_t>::max() - 1};
  const double hours[] = {-1, 0, 4.999999, 5, 5.0000001, 7.25, 12, 12.5, 18.75, 21, 23.999999, 24, 25, 48.5, 1e9, -1e9, 1e17, -1e17,
                          2.162298902552586e17, 1.080913569198484e17};
  const int seasons[] = {-1, 0, 1, 2, 3, 4, -5, 100};
  const int weathers[] = {-1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 200, -7};
  const uint64_t seeds[] = {0, 1, 0xFFFFFFFFFFFFFFFFull, 0x8000000000000000ull, 42};
  int n = 0;
  for (uint64_t seed : seeds) {
    for (int64_t day : days) {
      for (double hr : hours) {
        for (int s : seasons) {
          for (int w : weathers) {
            if ((n++ % 3) != 0) continue;  // a third of the grid keeps the run short
            Input in;
            in.worldSeed = seed;
            in.playedDay = day;
            in.clockHour = hr;
            in.forceSeason = s;
            in.forceWeather = w;
            char id[200];
            std::snprintf(id, sizeof id, "evaluate(seed=%" PRIu64 " day=%" PRId64 " hour=%.17g forceSeason=%d forceWeather=%d)", seed,
                          day, hr, s, w);
            const LightState o = evaluate(c, in);
            checkState(h, c, in, o, id);
            if (w >= 0 && w < int(Weather::Count) && !c.weather[size_t(w)].windowed)
              h.check(o.weather == Weather(w), "evaluate.forceWeather", nullptr, "%s: weather %d", id, int(o.weather));
            const LightState again = evaluate(c, in);
            h.check(qa::same(o.sunIntensity, again.sunIntensity) && qa::same(o.wet, again.wet) && qa::same(o.rain, again.rain) &&
                        qa::same(o.windDirDeg, again.windDirDeg),
                    "evaluate.deterministic", nullptr, "%s: two calls differ", id);
          }
        }
      }
    }
  }
  for (double hr : {-1.0, 0.0, 6.5, 13.25, 23.5}) {
    for (int k : {-2, -1, 1, 2, 40}) {
      Input a, b;
      a.forceSeason = b.forceSeason = 2;
      a.clockHour = hr;
      b.clockHour = hr + 24.0 * k;
      const LightState x = evaluate(c, a), y = evaluate(c, b);
      h.check(std::fabs(x.sunDir[0] - y.sunDir[0]) + std::fabs(x.sunDir[1] - y.sunDir[1]) + std::fabs(x.sunDir[2] - y.sunDir[2]) < 1e-9 &&
                  std::fabs(x.wet - y.wet) < 1e-12,
              "evaluate.clockWraps", nullptr, "clockHour %g vs %g: sun or ground differs", hr, hr + 24.0 * k);
    }
  }
  // Hours and days the lib cannot take.
  const double kHang = 5.6231831722704086e41;
  if (h.probe("LGT-1", "evaluate(defaultConfig(), Input{clockHour = 5.6231831722704086e41}) hangs")) {
    Input in;
    in.clockHour = kHang;
    std::printf("PROBE lighting [LGT-1]: wrap24(%.17g - dawn) = %g; calling evaluate (expect a hang)...\n", kHang,
                wrap24(kHang - c.dawnClockHour));
    std::fflush(stdout);
    const LightState o = evaluate(c, in);
    h.probed("LGT-1", !(o.hoursSinceDawn < 24), "returned");
  } else {
    const double hs = wrap24(kHang - c.dawnClockHour);
    h.check(hs >= 0 && hs < 24, "evaluate.hugeHour", "LGT-1", "wrap24(5.6231831722704086e41 - 5) = %g, so groundAt would loop %g "
            "quarter-hours", hs, hs * 4);
  }
  if (h.probe("LGT-2", "evaluate(defaultConfig(), Input{clockHour = NaN})")) {
    for (double hr : {qa::kNaN, qa::kInf, -qa::kInf}) {
      Input in;
      in.clockHour = hr;
      const LightState o = evaluate(c, in);
      h.probed("LGT-2", !qa::finite(o.sunIntensity) || !qa::in01(o.rain), "NaN light state");
    }
  }
  if (h.probe("LGT-3", "evaluate(defaultConfig(), Input{playedDay = INT64_MAX})")) {
    Input in;
    in.playedDay = std::numeric_limits<int64_t>::max();
    const LightState o = evaluate(c, in);
    (void)o;
    h.probed("LGT-3", false, "playedDay + 1 overflowed");
  }
}

// The end of a played day must flow into the next one (the header: the last hours of the
// night blend into tomorrow's season and weather).
void dawnContinuity(qa::Harness& h, const Config& c) {
  for (uint64_t seed : {1ull, 7ull, 1234567ull}) {
    for (int64_t day = 0; day < 120; ++day) {
      Input a, b;
      a.worldSeed = b.worldSeed = seed;
      a.playedDay = day;
      b.playedDay = day + 1;
      a.clockHour = c.dawnClockHour - 1e-7;
      b.clockHour = c.dawnClockHour + 1e-7;
      const LightState x = evaluate(c, a), y = evaluate(c, b);
      char id[160];
      std::snprintf(id, sizeof id, "seed %" PRIu64 " day %" PRId64 " -> %" PRId64 " at dawn", seed, day, day + 1);
      const double tol = 1e-4;
      h.check(std::fabs(x.cloudCover - y.cloudCover) < tol && std::fabs(x.fogDensity - y.fogDensity) < tol &&
                  std::fabs(x.sunIntensity - y.sunIntensity) < tol && std::fabs(x.skyIntensity - y.skyIntensity) < tol &&
                  std::fabs(x.exposureBias - y.exposureBias) < tol && std::fabs(x.lightning - y.lightning) < tol,
              "dawn.light", nullptr, "%s: cloud %g->%g fog %g->%g sun %g->%g", id, x.cloudCover, y.cloudCover, x.fogDensity,
              y.fogDensity, x.sunIntensity, y.sunIntensity);
      h.check(std::fabs(x.wet - y.wet) < tol && std::fabs(x.snowCover - y.snowCover) < tol, "dawn.ground", nullptr,
              "%s: wet %g->%g snow %g->%g", id, x.wet, y.wet, x.snowCover, y.snowCover);
      const double sd = std::fabs(x.season - y.season);
      h.check(std::min(sd, std::fabs(sd - 4.0)) < tol, "dawn.season", nullptr, "%s: season %g->%g", id, x.season,
              y.season);
      const double wd = angDiff(x.windDirDeg, y.windDirDeg);
      const bool windy = y.wind > 0.05 || x.wind > 0.05;
      h.check(!windy || (wd < 1.0 && std::fabs(x.wind - y.wind) < 0.02 && std::fabs(x.rain - y.rain) < 0.02 &&
                         std::fabs(x.snow - y.snow) < 0.02),
              "dawn.wind", "LGT-4", "%s: wind dir %.1f->%.1f deg, wind %.3f->%.3f, rain %.3f->%.3f", id, x.windDirDeg, y.windDirDeg,
              x.wind, y.wind, x.rain, y.rain);
    }
  }
}

void weatherRolls(qa::Harness& h, const Config& c) {
  for (int s = 0; s < 4; ++s) {
    const SeasonParams& sp = c.seasons[size_t(s)];
    double total = 0;
    for (double w : sp.weights) total += w > 0 ? w : 0;
    int counts[int(Weather::Count)] = {};
    const int N = 40000;
    for (int i = 0; i < N; ++i) {
      const int64_t day = int64_t(i) * 4 + s;
      const DayWeather dw = weatherForDay(c, 99, day);
      h.check(int(dw.type) < int(Weather::Count) && int(dw.season) == s, "weatherForDay.valid", nullptr, "day %" PRId64, day);
      h.check(dw.end >= dw.start && dw.windDirDeg >= 0 && dw.windDirDeg < 360, "weatherForDay.window", nullptr,
              "day %" PRId64 ": [%g, %g] wind %g", day, dw.start, dw.end, dw.windDirDeg);
      ++counts[int(dw.type)];
    }
    for (int w = 0; w < int(Weather::Count); ++w) {
      const double want = (sp.weights[w] > 0 ? sp.weights[w] : 0) / total;
      const double got = double(counts[w]) / N;
      h.check(std::fabs(got - want) < 0.015, "weatherForDay.weights", nullptr, "%s %s: rolled %.3f, weight share %.3f",
              toString(Season(s)), toString(Weather(w)), got, want);
    }
  }
  for (int fw : {-1, 0, 7, 8, 255}) {
    for (int fs : {-1, 0, 3, 4}) {
      const DayWeather a = weatherForDay(c, 5, 17, fw, fs), b = weatherForDay(c, 5, 17, fw, fs);
      h.check(a.type == b.type && qa::same(a.start, b.start) && qa::same(a.windDirDeg, b.windDirDeg), "weatherForDay.deterministic",
              nullptr, "force %d/%d", fw, fs);
      if (fw >= 0 && fw < 8) h.check(int(a.type) == fw, "weatherForDay.force", nullptr, "forceWeather %d gave %d", fw, int(a.type));
      if (fs >= 0 && fs < 4)
        h.check(int(a.season) == fs, "weatherForDay.forceSeason", nullptr, "forceSeason %d gave %d", fs, int(a.season));
    }
  }
  for (int64_t d : {int64_t(-1), int64_t(-2), int64_t(-3), int64_t(-4), std::numeric_limits<int64_t>::min(),
                    std::numeric_limits<int64_t>::max()}) {
    const Season s = seasonOfDay(d);
    h.check(int(s) < 4 && int(s) == int(((d % 4) + 4) % 4), "seasonOfDay", nullptr, "seasonOfDay(%" PRId64 ") = %d", d, int(s));
  }
  for (int w = -1; w <= 9; ++w) {
    const char* n = toString(Weather(w));
    Weather back;
    h.check(n && n[0] && weatherFromString(n, back), "weather.names", nullptr, "toString(Weather(%d))", w);
  }
  for (int s = -1; s <= 5; ++s) h.check(toString(Season(s)) && toString(Season(s))[0], "season.names", nullptr, "toString(Season(%d))", s);
  Weather dummy;
  h.check(!weatherFromString("", dummy) && !weatherFromString("Clear", dummy) && !weatherFromString(std::string(100000, 'x'), dummy),
          "weatherFromString.reject", nullptr, "accepted a bad name");
}

void sunAndShots(qa::Harness& h, const Config& c) {
  for (int s = 0; s < 4; ++s) {
    for (double elev : {-20.0, -2.0, 0.0, 3.0, 8.0, 30.0, 60.0, 89.0, 95.0}) {
      const double rise = clockHourAtSunElevation(c, Season(s), elev, true);
      const double set = clockHourAtSunElevation(c, Season(s), elev, false);
      h.check((rise == -1.0 || (rise >= 0 && rise < 24)) && (set == -1.0 || (set >= 0 && set < 24)), "sunHour.range", nullptr,
              "season %d elev %g: rise %g set %g", s, elev, rise, set);
      if (rise < 0) continue;
      h.check(rise <= noonClockHour(c) && set >= noonClockHour(c), "sunHour.order", nullptr, "season %d elev %g: rise %g set %g", s,
              elev, rise, set);
      for (double hr : {rise, set}) {
        Input in;
        in.forceSeason = s;
        in.forceWeather = int(Weather::Clear);
        in.clockHour = hr;
        const LightState o = evaluate(c, in);
        h.check(std::fabs(o.sunElevDeg - elev) < 0.01, "sunHour.matches", nullptr, "season %d hour %g: elevation %g want %g", s, hr,
                o.sunElevDeg, elev);
      }
    }
  }
  const auto shots = proofShots(c);
  h.check(shots.size() == 12, "proofShots.count", nullptr, "%zu shots", shots.size());
  for (const ProofShot& p : shots)
    h.check(!p.name.empty() && p.clockHour >= 0 && p.clockHour < 24, "proofShots.valid", nullptr, "%s at %g", p.name.c_str(),
            p.clockHour);
  for (uint64_t seed : {0ull, 1ull, ~0ull}) {
    for (int64_t day : {int64_t(0), int64_t(-1), int64_t(123456789)}) {
      const auto ws = weatherShots(c, seed, day);
      h.check(ws.size() == 4, "weatherShots.count", nullptr, "%zu", ws.size());
      for (const ProofShot& p : ws) {
        h.check(!p.name.empty() && p.clockHour >= 0 && p.clockHour < 24, "weatherShots.valid", nullptr, "%s at %g", p.name.c_str(),
                p.clockHour);
        Input in;
        in.worldSeed = seed;
        in.playedDay = day;
        in.forceSeason = int(p.season);
        in.forceWeather = int(p.weather);
        in.clockHour = p.clockHour;
        const LightState o = evaluate(c, in);
        h.check(o.sunElevDeg > 0, "weatherShots.daylight", nullptr, "%s seed %" PRIu64 " day %" PRId64 ": sun at %g deg",
                p.name.c_str(), seed, day, o.sunElevDeg);
      }
    }
  }
  // Deterministic maths against the C library (the harness may use it; the lib may not).
  qa::SplitMix rng(0x5A11);
  double worst = 0;
  for (int i = 0; i < 20000; ++i) {
    const double x = rng.range(-200, 200);
    const double y = rng.range(-2, 2);
    const double u = rng.range(-1, 1);
    worst = std::max(worst, std::fabs(dmath::sin(x) - std::sin(x)));
    worst = std::max(worst, std::fabs(dmath::cos(x) - std::cos(x)));
    worst = std::max(worst, std::fabs(dmath::atan2(y, x) - std::atan2(y, x)));
    worst = std::max(worst, std::fabs(dmath::asin(u) - std::asin(u)));
    worst = std::max(worst, std::fabs(dmath::acos(u) - std::acos(u)));
  }
  h.check(worst < 1e-9, "dmath.accuracy", nullptr, "worst error %g", worst);
  h.check(dmath::asin(2) == dmath::kPi / 2 && dmath::asin(-2) == -dmath::kPi / 2 && dmath::atan2(0, 0) == 0, "dmath.edges", nullptr,
          "asin/atan2 edges");
}

void configJson(qa::Harness& h) {
  const Config def = defaultConfig();
  const std::string text = dumpConfig(def);
  {
    Config c = defaultConfig();
    std::string err;
    const bool ok = loadConfig(text, c, err);
    h.check(ok && dumpConfig(c) == text, "config.roundTrip", nullptr, "defaults do not round-trip: %s", err.c_str());
  }
  {
    std::FILE* f = std::fopen(IH_ROOT "/Data/Lighting/lighting.json", "rb");
    std::string file;
    if (f) {
      char buf[4096];
      size_t n;
      while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) file.append(buf, n);
      std::fclose(f);
    }
    h.check(file == text, "config.fileCurrent", nullptr, "Data/Lighting/lighting.json differs from dumpConfig(defaultConfig())");
  }
  qa::SplitMix rng(0x11A);
  auto tryText = [&](const std::string& s, const char* what) {
    Config c = defaultConfig();
    std::string err;
    const bool ok = loadConfig(s, c, err);
    if (!ok) {
      h.check(!err.empty(), "config.failMessage", nullptr, "%s: failed without a message", what);
      h.check(dumpConfig(c) == text, "config.failUnchanged", "LGT-7", "%s: a failed load changed the config", what);
    } else {
      h.check(c.seasons.size() == 4 && c.weather.size() == size_t(Weather::Count) && c.sunKeys.size() >= 2, "config.okShape", nullptr,
              "%s: accepted a config of the wrong shape", what);
      // Whatever loads must still evaluate without crashing (values may be odd).
      Input in;
      in.clockHour = 7.5;
      in.playedDay = 3;
      const LightState o = evaluate(c, in);
      (void)o;
    }
    return ok;
  };
  tryText("{\"site\": {\"latitudeDeg\": 10}, \"sunKeys\": []}", "loadConfig(\"{site: {latitudeDeg: 10}, sunKeys: []}\") "
          "fails on sunKeys but keeps latitudeDeg 10");
  for (size_t cut = 0; cut < text.rfind('}'); cut += 7) {
    char what[64];
    std::snprintf(what, sizeof what, "lighting.json cut at byte %zu", cut);
    h.check(!tryText(text.substr(0, cut), what), "config.truncated", nullptr, "%s was accepted", what);
  }
  for (int i = 0; i < 1500; ++i) {
    std::string s = text;
    const int flips = 1 + int(rng.next() % 3);
    for (int f = 0; f < flips; ++f) {
      // Hit digits and punctuation more than letters, so numbers and structure break.
      static const char kPool[] = "0123456789-.eE,:{}[]\" tn#";
      const size_t at = size_t(rng.next() % s.size());
      const bool fromPool = rng.next() & 1;
      s[at] = fromPool ? kPool[rng.next() % (sizeof kPool - 1)] : char(rng.next() & 0xFF);
    }
    tryText(s, "byte flips");
  }
  struct Case { std::string text; bool ok; };
  const Case cases[] = {
      {"{}", true}, {"", false}, {"[]", false}, {"{\"site\": {\"latitudeDeg\": 1e400}}", false},
      {"{\"site\": {\"latitudeDeg\": 90}}", true}, {"{\"sunKeys\": []}", false}, {"{\"seasons\": [{}, {}, {}]}", false},
 {std::string(70, '[') + std::string(70, ']'), false},
      {"{\"a\": \"\\u12\"}", false}, {"{\"a\": \"\\uD83D\"}", true}, {"{} x", false}, {"{\"a\": -}", false}, {"{\"a\": 1e}", false},
      {"{\"moon\": {\"cycleDays\": -3}}", true}, {"{\"moon\": {\"cycleDays\": 0}}", true},
  };
  for (const Case& c : cases) {
    const std::string what = c.text.substr(0, 60);
    const bool ok = tryText(c.text, what.c_str());
    h.check(ok == c.ok, "config.cases", nullptr, "loadConfig(%s) = %d, want %d", what.c_str(), int(ok), int(c.ok));
  }
  h.check(!tryText("{\"weather\": [1,2,3,4,5,6,7,8]}", "weather of numbers"), "config.wrongTypes", "LGT-8",
          "loadConfig(\"{\\\"weather\\\": [1,2,3,4,5,6,7,8]}\") accepted");
  if (h.probe("LGT-6", "loadConfig(\"{\\\"moon\\\": {\\\"cycleDays\\\": 1e300}}\", defaultConfig())")) {
    Config c = defaultConfig();
    std::string err;
    loadConfig("{\"moon\": {\"cycleDays\": 1e300}}", c, err);
    h.probed("LGT-6", c.moonCycleDays <= 0, "cycleDays wrapped");
  }
  if (h.probe("LGT-5", "Config c; loadConfig(dumpConfig(defaultConfig()), c, err)")) {
    Config c;  // no seasons, no weather
    std::string err;
    const bool ok = loadConfig(text, c, err);
    // Fixed = the load fills a proper 4-season / 8-weather config; on the old
    // code it "succeeds" with the vectors still empty (writing past them).
    const bool filled = c.seasons.size() == 4 && c.weather.size() == size_t(Weather::Count);
    h.probed("LGT-5", ok && !filled, "loaded into an empty Config (ASan reports the overflow)");
  } else {
    const Config c;
    h.check(c.seasons.size() == 4 && c.weather.size() == size_t(Weather::Count), "config.emptyTarget", "LGT-5",
            "Config{} has %zu seasons and %zu weathers, and loadConfig indexes 4 and 8 without a size check", c.seasons.size(),
            c.weather.size());
  }
}

}  // namespace

int main(int argc, char** argv) {
  qa::Harness h("lighting", kKnown, argc, argv);
  const Config c = defaultConfig();
  evaluateEdges(h, c);
  dawnContinuity(h, c);
  weatherRolls(h, c);
  sunAndShots(h, c);
  configJson(h);
  return h.finish();
}
