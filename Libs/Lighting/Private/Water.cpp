// The Falls and the Marrow through the seasons (LGT-05). See Water.h.
#include "ItsHistoryLighting/Water.h"
#include "Json.h"

#include <cmath> // std::floor only (exact in IEEE)

namespace ihl {

namespace {

double clamp01(double v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
double lerp(double a, double b, double t) { return a + (b - a) * t; }
Rgb lerp(const Rgb& a, const Rgb& b, double t) { return {lerp(a.r, b.r, t), lerp(a.g, b.g, t), lerp(a.b, b.b, t)}; }
Rgb clampRgb(const Rgb& a) { return {clamp01(a.r), clamp01(a.g), clamp01(a.b)}; }
double smoothstep(double e0, double e1, double x) {
  if (e0 == e1) return x < e0 ? 0.0 : 1.0;
  const double t = clamp01((x - e0) / (e1 - e0));
  return t * t * (3.0 - 2.0 * t);
}
double wrap24(double h) { return h - 24.0 * std::floor(h / 24.0); }
double wrap360(double d) { return d - 360.0 * std::floor(d / 360.0); }
double maxd(double a, double b) { return a > b ? a : b; }

uint64_t mix(uint64_t x) { // splitmix64 finaliser
  x += 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}
// Uniform [0,1) from (seed, day, salt). Never World::rng.
double hash01(uint64_t seed, int64_t day, uint64_t salt) {
  uint64_t h = mix(seed ^ 0x575452ull); // "WTR"
  h = mix(h ^ uint64_t(day));
  h = mix(h ^ (salt * 0xA24BAED4963EE407ull));
  return double(h >> 11) * (1.0 / 9007199254740992.0);
}

// ---------------------------------------------------------------- colours (as in Config.cpp)

int hexDigit(char ch) {
  if (ch >= '0' && ch <= '9') return ch - '0';
  if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
  if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
  return -1;
}
bool parseHex(const std::string& s, Rgb& out) {
  if (s.size() != 7 || s[0] != '#') return false;
  int v[6];
  for (int i = 0; i < 6; ++i) {
    v[i] = hexDigit(s[size_t(i) + 1]);
    if (v[i] < 0) return false;
  }
  out.r = double(v[0] * 16 + v[1]) / 255.0;
  out.g = double(v[2] * 16 + v[3]) / 255.0;
  out.b = double(v[4] * 16 + v[5]) / 255.0;
  return true;
}
Rgb hex(const char* s) {
  Rgb c;
  parseHex(s, c);
  return c;
}
std::string toHex(const Rgb& c) {
  auto byte = [](double v) {
    int b = int(v * 255.0 + 0.5);
    return b < 0 ? 0 : (b > 255 ? 255 : b);
  };
  static const char* d = "0123456789ABCDEF";
  std::string s = "#";
  for (int b : {byte(c.r), byte(c.g), byte(c.b)}) {
    s += d[b >> 4];
    s += d[b & 15];
  }
  return s;
}

WaterSeasonParams season(const char* id, double flow, double level, double turbidity, double ice, double icicles,
                         double cold, const char* tint) {
  WaterSeasonParams s;
  s.id = id;
  s.flow = flow;
  s.level = level;
  s.turbidity = turbidity;
  s.ice = ice;
  s.icicles = icicles;
  s.cold = cold;
  s.tint = hex(tint);
  return s;
}

WaterSeasonParams lerp(const WaterSeasonParams& a, const WaterSeasonParams& b, double t) {
  WaterSeasonParams o = a;
  o.flow = lerp(a.flow, b.flow, t);
  o.level = lerp(a.level, b.level, t);
  o.turbidity = lerp(a.turbidity, b.turbidity, t);
  o.ice = lerp(a.ice, b.ice, t);
  o.icicles = lerp(a.icicles, b.icicles, t);
  o.cold = lerp(a.cold, b.cold, t);
  o.tint = lerp(a.tint, b.tint, t);
  return o;
}

const WaterSeasonParams& seasonParams(const WaterConfig& c, int s) {
  static const WaterSeasonParams kNone;
  if (c.seasons.empty()) return kNone;
  return c.seasons[size_t(s) % c.seasons.size()];
}

// Every scalar tunable, once: (section, key, value). Dump and load both walk it.
template <class C, class F>
void visitScalars(C& c, F f) {
  f("history", "stepHours", c.stepHours);
  f("history", "lagHours", c.lagHours);
  f("history", "decayHours", c.decayHours);
  f("history", "meltRunoff", c.meltRunoff);
  f("history", "flowPerRunoff", c.flowPerRunoff);
  f("history", "levelPerRunoff", c.levelPerRunoff);
  f("history", "turbidityPerRunoff", c.turbidityPerRunoff);
  f("history", "dayJitter", c.dayJitter);
  f("river", "speedBase", c.speedBase);
  f("river", "speedPerFlow", c.speedPerFlow);
  f("river", "speedPerLevel", c.speedPerLevel);
  f("ice", "cloudLoss", c.iceCloudLoss);
  f("ice", "thawSunHours", c.thawSunHours);
  f("ice", "thawMax", c.thawMax);
  f("ice", "refreezePerHour", c.refreezePerHour);
  f("ice", "fallsRatio", c.fallsIceRatio);
  f("ice", "icicleThaw", c.icicleThaw);
  f("mist", "sprayPerFlow", c.sprayPerFlow);
  f("mist", "base", c.mistBase);
  f("mist", "coldBoost", c.mistColdBoost);
  f("mist", "lowSunBoost", c.mistLowSunBoost);
  f("mist", "lowSunElevDeg", c.mistLowSunElevDeg);
  f("mist", "warmElevDeg", c.mistWarmElevDeg);
  f("mist", "windLoss", c.mistWindLoss);
  f("mist", "fromFog", c.mistFromFog);
  f("mist", "sunMix", c.mistSunMix);
  f("rainbow", "minElevDeg", c.rainbowMinElevDeg);
  f("rainbow", "maxElevDeg", c.rainbowMaxElevDeg);
  f("rainbow", "edgeDeg", c.rainbowEdgeDeg);
  f("rainbow", "sprayMin", c.rainbowSprayMin);
  f("rainbow", "sprayFull", c.rainbowSprayFull);
  f("rainbow", "cloudClear", c.rainbowCloudClear);
  f("rainbow", "cloudNone", c.rainbowCloudNone);
  f("surface", "foamPerFlow", c.foamPerFlow);
  f("surface", "foamPerTurbidity", c.foamPerTurbidity);
  f("surface", "ripplePerRain", c.ripplePerRain);
  f("surface", "ripplePerWind", c.ripplePerWind);
  f("surface", "muddyMix", c.muddyMix);
  f("roar", "base", c.roarBase);
  f("roar", "perFlow", c.roarPerFlow);
  f("roar", "iceDamp", c.roarIceDamp);
  f("flood", "level", c.floodLevel);
  f("flood", "flow", c.floodFlow);
  f("flood", "turbidity", c.floodTurbidity);
  f("flood", "iceKeep", c.floodIceKeep);
}

// Runoff response to rain that fell `age` hours ago: ramps up over lagHours,
// then falls off hyperbolically (half after decayHours more).
double kernel(const WaterConfig& c, double age) {
  if (age <= 0.0) return 0.0;
  if (age < c.lagHours) return smoothstep(0.0, c.lagHours, age);
  const double d = c.decayHours > 1e-6 ? c.decayHours : 1e-6;
  return 1.0 / (1.0 + (age - c.lagHours) / d);
}

} // namespace

WaterConfig defaultWaterConfig() {
  WaterConfig c;
  c.muddyTint = hex("#6B5536");
  // flow, level, turbidity, ice at dawn, icicles, cold, tint
  c.seasons = {
      season("spring", 0.95, 0.80, 0.40, 0.00, 0.00, 0.35, "#4A6452"), // snowmelt: full, silty green
      season("summer", 0.35, 0.30, 0.08, 0.00, 0.00, 0.05, "#2F6B66"), // low and clear, green-blue
      season("autumn", 0.58, 0.50, 0.15, 0.10, 0.00, 0.45, "#3B5A52"), // leaf-dark, frosty edges at dawn
      season("winter", 0.25, 0.35, 0.05, 0.80, 0.85, 1.00, "#6E7A80"), // grey, iced edges, icicles
  };
  return c;
}

WaterInput waterInputFor(const Input& in, const Config* lighting) {
  WaterInput w;
  w.worldSeed = in.worldSeed;
  w.playedDay = weatherDayOf(in); // LGT-18: the season segment when seasonPos is set
  w.forceSeason = in.forceSeason;
  w.forceWeather = in.forceWeather;
  w.simFlood = in.simFlood;
  w.simStorm = in.simStorm;
  w.lighting = lighting;
  return w;
}

WaterState evaluateWater(const WaterConfig& c, const LightState& outdoor, const WaterInput& in) {
  static const Config kDefaultLighting = defaultConfig();
  const Config& lc = in.lighting ? *in.lighting : kDefaultLighting;
  WaterState o;

  // Season, blending into tomorrow's in the small hours like the light does.
  const int s = int(outdoor.seasonIndex);
  const double blend = clamp01(outdoor.season - double(s));
  const WaterSeasonParams sp = lerp(seasonParams(c, s), seasonParams(c, s + 1), blend);

  // The day so far: lagged runoff from rain and melting snow, and the ice's thaw.
  const double h = outdoor.hoursSinceDawn;
  Input li;
  li.worldSeed = in.worldSeed;
  li.playedDay = in.playedDay;
  li.forceSeason = in.forceSeason;
  li.forceWeather = in.forceWeather;
  li.simStorm = in.simStorm;
  li.simFlood = in.simFlood;
  li.clockHour = wrap24(lc.dawnClockHour);
  const LightState dawn = evaluate(lc, li);
  double runoff = 0.0, thaw = 0.0, prevSnow = dawn.snowCover;
  const double step = c.stepHours > 0.05 ? c.stepHours : 0.05;
  for (double t = 0.0; t < h - 1e-9; t += step) {
    const double dt = (h - t) < step ? (h - t) : step;
    const double mid = t + dt * 0.5;
    li.clockHour = wrap24(lc.dawnClockHour + mid);
    const LightState st = evaluate(lc, li);
    // Snow that melts today runs off (not the night's blend into tomorrow's ground).
    const bool blending = st.season != double(int(st.seasonIndex));
    const double melted = blending ? 0.0 : maxd(0.0, prevSnow - st.snowCover);
    prevSnow = st.snowCover;
    runoff += (st.rain * dt + melted * c.meltRunoff) * kernel(c, h - mid);
    if (st.sunIntensity > 0.02) {
      thaw += st.sunIntensity * dt / (c.thawSunHours > 1e-6 ? c.thawSunHours : 1e-6);
    } else {
      thaw -= c.refreezePerHour * dt;
    }
    thaw = clamp01(thaw);
  }
  o.runoff = runoff;

  // Per-day variation: some years the melt is bigger.
  const double jitter = 1.0 + c.dayJitter * (2.0 * hash01(in.worldSeed, in.playedDay, 1) - 1.0);

  o.fallsFlow = clamp01(sp.flow * jitter + c.flowPerRunoff * runoff);
  o.riverLevel = clamp01(sp.level * jitter + c.levelPerRunoff * runoff);
  o.turbidity = clamp01(sp.turbidity + c.turbidityPerRunoff * runoff);

  // Ice: set by how clear the night was, eased by the afternoon sun.
  const double iceDawn = sp.ice * (1.0 - c.iceCloudLoss * clamp01(dawn.cloudCover));
  o.riverIce = clamp01(iceDawn * (1.0 - c.thawMax * thaw));
  o.fallsIce = clamp01(o.riverIce * c.fallsIceRatio);
  o.icicles = clamp01(sp.icicles * (1.0 - c.icicleThaw * thaw));

  if (in.simFlood) {
    o.riverLevel = maxd(o.riverLevel, clamp01(c.floodLevel));
    o.fallsFlow = maxd(o.fallsFlow, clamp01(c.floodFlow));
    o.turbidity = maxd(o.turbidity, clamp01(c.floodTurbidity));
    o.riverIce *= c.floodIceKeep;
    o.fallsIce *= c.floodIceKeep;
    o.icicles *= c.floodIceKeep;
  }
  o.riverSpeed = clamp01(c.speedBase + c.speedPerFlow * o.fallsFlow + c.speedPerLevel * o.riverLevel);

  // Mist and spray.
  const double elev = outdoor.sunElevDeg;
  o.spray = clamp01(c.sprayPerFlow * o.fallsFlow);
  const double cold = sp.cold * (1.0 - smoothstep(0.0, c.mistWarmElevDeg, elev));
  const double lowSun = smoothstep(-1.0, 3.0, elev) * (1.0 - smoothstep(5.0, c.mistLowSunElevDeg, elev));
  const double mist = o.spray * c.mistBase * (1.0 + c.mistColdBoost * cold) * (1.0 + c.mistLowSunBoost * lowSun) *
                      (1.0 - c.mistWindLoss * clamp01(outdoor.wind));
  o.mist = clamp01(mist + c.mistFromFog * clamp01(outdoor.fog));
  const double sunLit = clamp01(outdoor.sunIntensity / 0.6) * (1.0 - clamp01(outdoor.cloudCover));
  o.mistColor = clampRgb(lerp(outdoor.fogColor, outdoor.sunColor, c.mistSunMix * sunLit));

  // Rainbow: sun up but low, behind the viewer; spray to catch it; a clear sky.
  const double e = c.rainbowEdgeDeg > 1e-6 ? c.rainbowEdgeDeg : 1e-6;
  const double window = smoothstep(c.rainbowMinElevDeg, c.rainbowMinElevDeg + e, elev) *
                        (1.0 - smoothstep(c.rainbowMaxElevDeg - e, c.rainbowMaxElevDeg, elev));
  const double sprayOk = smoothstep(c.rainbowSprayMin, c.rainbowSprayFull, o.spray);
  const double clear = 1.0 - smoothstep(c.rainbowCloudClear, c.rainbowCloudNone, outdoor.cloudCover);
  o.rainbow = outdoor.sunIntensity > 0.0 ? clamp01(window * sprayOk * clear * (1.0 - clamp01(outdoor.fog))) : 0.0;
  o.rainbowAzimuthDeg = wrap360(outdoor.sunAzimuthDeg + 180.0);

  // Surface.
  o.foam = clamp01(c.foamPerFlow * o.fallsFlow + c.foamPerTurbidity * o.turbidity);
  const double muddy = clamp01((o.turbidity - sp.turbidity) / maxd(1e-6, 1.0 - sp.turbidity));
  o.tint = clampRgb(lerp(sp.tint, c.muddyTint, c.muddyMix * muddy));
  o.ripple = clamp01(c.ripplePerRain * outdoor.rain + c.ripplePerWind * outdoor.wind) * (1.0 - 0.5 * o.riverIce);
  o.roar = clamp01((c.roarBase + c.roarPerFlow * o.fallsFlow) * (1.0 - c.roarIceDamp * o.fallsIce));
  return o;
}

// ---------------------------------------------------------------- JSON

std::string dumpWaterConfig(const WaterConfig& c) {
  using json::formatNumber;
  using json::quote;
  std::string s = "{\n";
  s += "  \"_doc\": " + quote("The Falls and the Marrow river (Lighting studio, LGT-05). Generated from Libs/Lighting "
                              "defaults by its_history_water_proto --dump-config; edit the C++ defaults or "
                              "tune here and read it back. Outputs are 0..1. seasons: the water on a dry day (flow, "
                              "level, turbidity, dawn ice after a clear night, icicles, cold air, sRGB tint). history: "
                              "rain and melting snow since dawn reach the river after lagHours and fade over "
                              "decayHours; runoff is counted in hours of full rain.") + ",\n";
  std::string section;
  bool first = true;
  visitScalars(c, [&](const char* sec, const char* key, const double& v) {
    if (section != sec) {
      if (!section.empty()) s += " },\n";
      s += "  " + quote(sec) + ": {";
      section = sec;
      first = true;
    }
    s += std::string(first ? " " : ", ") + quote(key) + ": " + formatNumber(v);
    first = false;
  });
  s += " },\n";
  s += "  \"muddyTint\": " + quote(toHex(c.muddyTint)) + ",\n";
  s += "  \"seasons\": [\n";
  for (size_t i = 0; i < c.seasons.size(); ++i) {
    const WaterSeasonParams& p = c.seasons[i];
    s += "    { \"id\": " + quote(p.id) + ", \"flow\": " + formatNumber(p.flow) + ", \"level\": " +
         formatNumber(p.level) + ", \"turbidity\": " + formatNumber(p.turbidity) + ", \"ice\": " +
         formatNumber(p.ice) + ", \"icicles\": " + formatNumber(p.icicles) + ", \"cold\": " + formatNumber(p.cold) +
         ", \"tint\": " + quote(toHex(p.tint)) + " }" + (i + 1 < c.seasons.size() ? ",\n" : "\n");
  }
  s += "  ]\n}\n";
  return s;
}

bool loadWaterConfig(const std::string& text, WaterConfig& c, std::string& err) {
  json::Value root;
  if (!json::parse(text, root, err)) return false;
  if (root.type != json::Value::Type::Object) {
    err = "water.json: top level must be an object";
    return false;
  }
  visitScalars(c, [&](const char* sec, const char* key, double& v) {
    const json::Value* o = root.get(sec);
    const json::Value* x = o ? o->get(key) : nullptr;
    if (x && x->type == json::Value::Type::Number) v = x->n;
  });
  auto readColor = [&](const json::Value* o, const char* k, Rgb& v) {
    const json::Value* x = o ? o->get(k) : nullptr;
    if (!x) return true;
    if (x->type != json::Value::Type::String || !parseHex(x->s, v)) {
      err = std::string("water.json: bad colour for ") + k + " (want \"#RRGGBB\")";
      return false;
    }
    return true;
  };
  if (!readColor(&root, "muddyTint", c.muddyTint)) return false;
  if (const json::Value* seasons = root.get("seasons")) {
    if (seasons->type != json::Value::Type::Array || seasons->items.size() != 4) {
      err = "water.json: seasons must list spring, summer, autumn, winter";
      return false;
    }
    if (c.seasons.size() != 4) c.seasons = defaultWaterConfig().seasons;
    for (size_t i = 0; i < 4; ++i) {
      const json::Value& v = seasons->items[i];
      WaterSeasonParams& p = c.seasons[i];
      if (const json::Value* x = v.get("id")) {
        if (x->type == json::Value::Type::String) p.id = x->s;
      }
      if (p.id != toString(Season(i))) {
        err = "water.json: seasons[" + std::to_string(i) + "] must be " + toString(Season(i));
        return false;
      }
      auto rd = [&](const char* k, double& d) {
        const json::Value* x = v.get(k);
        if (x && x->type == json::Value::Type::Number) d = x->n;
      };
      rd("flow", p.flow);
      rd("level", p.level);
      rd("turbidity", p.turbidity);
      rd("ice", p.ice);
      rd("icicles", p.icicles);
      rd("cold", p.cold);
      if (!readColor(&v, "tint", p.tint)) return false;
    }
  }
  return true;
}

} // namespace ihl
