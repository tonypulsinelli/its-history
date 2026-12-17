// Lighting defaults and Data/Lighting/lighting.json round trip.
#include "ItsHistoryLighting/Lighting.h"
#include "Json.h"

namespace ihl {

namespace {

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

SunKey key(double elev, double sun, const char* sunColor, double sky, double fog, const char* fogColor,
           double exposure, double night) {
  SunKey k;
  k.elevDeg = elev;
  k.sun = sun;
  k.sunColor = hex(sunColor);
  k.sky = sky;
  k.fogDensity = fog;
  k.fogColor = hex(fogColor);
  k.exposureBias = exposure;
  k.night = night;
  return k;
}

SeasonParams season(const char* id, double decl, double sunMul, double skyMul, double fogMul, double mie,
                    const char* sunTint, const char* fogTint, double dew, double snowBase, double melt,
                    std::initializer_list<double> weights) {
  SeasonParams s;
  s.id = id;
  s.declinationDeg = decl;
  s.sunMul = sunMul;
  s.skyMul = skyMul;
  s.fogMul = fogMul;
  s.mieScale = mie;
  s.sunTint = hex(sunTint);
  s.fogTint = hex(fogTint);
  s.dew = dew;
  s.snowBase = snowBase;
  s.meltPerHour = melt;
  size_t i = 0;
  for (double w : weights) {
    if (i < size_t(Weather::Count)) s.weights[i++] = w;
  }
  return s;
}

WeatherParams weather(const char* id, double cloud, double sunMul, double skyMul, double fogMul, double fog,
                      double mieMul, double rain, double snow, double wind, double lightning) {
  WeatherParams w;
  w.id = id;
  w.cloud = cloud;
  w.sunMul = sunMul;
  w.skyMul = skyMul;
  w.fogMul = fogMul;
  w.fog = fog;
  w.mieMul = mieMul;
  w.rain = rain;
  w.snow = snow;
  w.wind = wind;
  w.lightning = lightning;
  return w;
}

WeatherParams windowed(WeatherParams w, const char* around, double s0, double s1, double d0, double d1) {
  w.windowed = true;
  w.around = around;
  w.startMin = s0;
  w.startMax = s1;
  w.durationMin = d0;
  w.durationMax = d1;
  return w;
}

} // namespace

Config defaultConfig() {
  Config c;
  c.streetLightColor = hex("#FFB25E"); // sodium, as the art direction asks
  // The light script: what the sky looks like at each sun height. Sun colours
  // are a gentle warm tint on top of the sky atmosphere's own reddening
  // ("Lived-in Real": real light, warmed by our palette). Night is blue, never grey.
  c.sunKeys = {
      key(-18, 0.00, "#FFFFFF", 0.08, 0.018, "#0B1222", -1.6, 1.00),
      key(-8, 0.00, "#FFFFFF", 0.14, 0.019, "#1E2A44", -1.5, 1.00),
      key(-4, 0.00, "#FFC49A", 0.26, 0.021, "#4F4A6E", -1.25, 0.80),
      key(-1, 0.03, "#FFC49A", 0.42, 0.024, "#9C8FB0", -0.8, 0.45),
      key(2, 0.20, "#FFD2A8", 0.55, 0.026, "#E9C9B8", -0.15, 0.12),
      key(6, 0.42, "#FFE0C0", 0.68, 0.020, "#F1D2AE", 0.0, 0.00),
      key(15, 0.70, "#FFEAD4", 0.84, 0.014, "#DCE4EA", 0.0, 0.00),
      key(30, 0.88, "#FFF1E2", 0.94, 0.011, "#D8E3EC", 0.0, 0.00),
      key(60, 1.00, "#FFF6EA", 1.00, 0.010, "#D8E3EC", 0.0, 0.00),
  };
  // Weights in Weather order: clear, hazy, cloudy, overcast, fog, rain, storm, snow.
  c.seasons = {
      season("spring", 10.0, 1.00, 1.00, 1.25, 1.10, "#FFFFFA", "#F7FFFA", 0.35, 0.0, 0.30,
             {28, 8, 22, 10, 10, 19, 3, 0}),
      season("summer", 23.44, 1.08, 1.00, 0.80, 1.40, "#FFFAF0", "#FFFAF0", 0.12, 0.0, 0.30,
             {42, 20, 14, 4, 3, 7, 10, 0}),
      season("autumn", -8.0, 0.95, 0.97, 1.15, 1.15, "#FFF2DB", "#FFF5E6", 0.30, 0.0, 0.30,
             {26, 8, 20, 15, 13, 16, 2, 0}),
      season("winter", -23.44, 0.85, 1.02, 1.50, 0.75, "#F7FAFF", "#F0F7FF", 0.0, 0.55, 0.015,
             {26, 2, 16, 18, 10, 4, 0, 24}),
  };
  // Air temperature (New England town): mean, half day-night range.
  const double temps[4][2] = {{10.0, 6.0}, {22.0, 6.0}, {11.0, 6.0}, {-3.0, 4.5}};
  // Season grade: spring fresh, summer warm and rich, autumn amber, winter cool and muted.
  // Midtone saturation stays near 1 (PC batch 20b: the lawns already read lime-saturated).
  const double grades[4][4] = {{1.0, 1.02, 0.98, 1.0}, {1.03, 1.0, 0.95, 1.0},
                               {1.06, 0.99, 0.88, 1.02}, {0.96, 0.99, 1.04, 0.86}};
  for (size_t i = 0; i < 4; ++i) {
    c.seasons[i].tempMeanC = temps[i][0];
    c.seasons[i].tempSwingC = temps[i][1];
    c.seasons[i].gradeHighlight = Rgb{grades[i][0], grades[i][1], grades[i][2]};
    c.seasons[i].gradeMidSat = grades[i][3];
  }
  c.weather = {
      weather("clear", 0.08, 1.00, 1.00, 1.0, 0.00, 1.0, 0.0, 0.0, 0.15, 0.0),
      weather("hazy", 0.20, 0.90, 1.05, 1.6, 0.15, 1.6, 0.0, 0.0, 0.10, 0.0),
      weather("cloudy", 0.55, 0.70, 0.95, 1.1, 0.00, 1.0, 0.0, 0.0, 0.30, 0.0),
      weather("overcast", 0.95, 0.18, 0.80, 1.3, 0.05, 1.0, 0.0, 0.0, 0.35, 0.0),
      windowed(weather("fog", 0.70, 0.35, 0.85, 7.0, 1.00, 1.2, 0.0, 0.0, 0.05, 0.0), "hazy", -2, -2, 5, 7.5),
      windowed(weather("rain", 0.92, 0.12, 0.70, 1.8, 0.25, 1.0, 0.7, 0.0, 0.45, 0.0), "cloudy", 2, 15, 2, 7),
      windowed(weather("storm", 1.00, 0.05, 0.50, 2.0, 0.20, 1.0, 1.0, 0.0, 0.90, 0.7), "cloudy", 6, 14, 1.5, 4),
      windowed(weather("snow", 0.90, 0.22, 0.90, 2.2, 0.30, 1.0, 0.0, 0.8, 0.35, 0.0), "overcast", 1, 14, 3, 9),
  };
  return c;
}

// ---------------------------------------------------------------- JSON

namespace {

using json::formatNumber;
using json::quote;

std::string num(double d) { return formatNumber(d); }
std::string gain(const Rgb& v) { return "[" + num(v.r) + ", " + num(v.g) + ", " + num(v.b) + "]"; }

void readNum(const json::Value* o, const char* k, double& v) {
  if (!o) return;
  const json::Value* x = o->get(k);
  if (x && x->type == json::Value::Type::Number) v = x->n;
}
void readInt(const json::Value* o, const char* k, int& v) {
  double d = v;
  readNum(o, k, d);
  if (!(d == d)) return;           // NaN: keep the default
  if (d > 1e9) d = 1e9;            // keep the int cast defined
  if (d < -1e9) d = -1e9;
  v = int(d);
}
// A gain triple [r, g, b] (values may exceed 1, unlike "#RRGGBB" colours).
bool readGain(const json::Value* o, const char* k, Rgb& v, std::string& err) {
  if (!o) return true;
  const json::Value* x = o->get(k);
  if (!x) return true;
  if (x->type != json::Value::Type::Array || x->items.size() != 3 ||
      x->items[0].type != json::Value::Type::Number || x->items[1].type != json::Value::Type::Number ||
      x->items[2].type != json::Value::Type::Number) {
    err = std::string("bad gain for ") + k + " (want [r, g, b])";
    return false;
  }
  v = Rgb{x->items[0].n, x->items[1].n, x->items[2].n};
  return true;
}
bool readColor(const json::Value* o, const char* k, Rgb& v, std::string& err) {
  if (!o) return true;
  const json::Value* x = o->get(k);
  if (!x) return true;
  if (x->type != json::Value::Type::String || !parseHex(x->s, v)) {
    err = std::string("bad colour for ") + k + " (want \"#RRGGBB\")";
    return false;
  }
  return true;
}
void readStr(const json::Value* o, const char* k, std::string& v) {
  if (!o) return;
  const json::Value* x = o->get(k);
  if (x && x->type == json::Value::Type::String) v = x->s;
}
void readBool(const json::Value* o, const char* k, bool& v) {
  if (!o) return;
  const json::Value* x = o->get(k);
  if (x && x->type == json::Value::Type::Bool) v = x->b;
}

} // namespace

std::string dumpConfig(const Config& c) {
  std::string s = "{\n";
  s += "  \"_doc\": " + quote("Lighting and weather (Lighting studio, LGT). Generated from Libs/Lighting defaults by "
                              "its_history_lighting_proto --dump-config; edit the C++ defaults or tune here and read it "
                              "back (Unreal loads this file at startup). Hours are clock-face hours; one played day is "
                              "one season. sunKeys: the light at each sun elevation (degrees), intensities are "
                              "multipliers on the project's noon values, colours are sRGB hex. seasons: declination "
                              "sets how high the sun climbs; weights pick each day's weather (clear, hazy, cloudy, "
                              "overcast, fog, rain, storm, snow). weather: windowed types happen between a start and "
                              "end hour (hours since dawn) and are 'around' outside it. simWeather: the sim's storms (a blizzard in "
                              "winter) and floods, which replace the rolled weather all day.") + ",\n";
  s += "  \"site\": {\n";
  s += "    \"latitudeDeg\": " + num(c.latitudeDeg) + ",\n";
  s += "    \"solarNoonClockHour\": " + num(c.solarNoonClockHour) + ",\n";
  s += "    \"dawnClockHour\": " + num(c.dawnClockHour) + ",\n";
  s += "    \"seasonBlendHours\": " + num(c.seasonBlendHours) + ",\n";
  s += "    \"rampHours\": " + num(c.rampHours) + "\n";
  s += "  },\n";
  s += "  \"moon\": { \"elevDeg\": " + num(c.moonElevDeg) + ", \"lux\": " + num(c.moonLux) +
       ", \"phaseSwing\": " + num(c.moonPhaseSwing) + ", \"cycleDays\": " + num(c.moonCycleDays) + " },\n";
  s += "  \"ground\": { \"wetRisePerHour\": " + num(c.wetRisePerHour) + ", \"dryPerHour\": " + num(c.dryPerHour) +
       ", \"dryShadePerHour\": " + num(c.dryShadePerHour) + ", \"snowRisePerHour\": " + num(c.snowRisePerHour) +
       ", \"puddleStart\": " + num(c.puddleStart) + " },\n";
  s += "  \"exposure\": { \"cloud\": " + num(c.exposureCloud) + " },\n";
  s += "  \"fogGrey\": { \"cloud\": " + num(c.fogGreyCloud) + ", \"fog\": " + num(c.fogGreyFog) + " },\n";
  s += "  \"nightLights\": { \"streetLightColor\": " + quote(toHex(c.streetLightColor)) +
       ", \"streetLightCandela\": " + num(c.streetLightCandela) + ", \"streetLightsElevDeg\": " + num(c.streetLightsElevDeg) +
       ", \"streetLightsCloud\": " + num(c.streetLightsCloud) +
       ", \"streetLightsCloudElevDeg\": " + num(c.streetLightsCloudElevDeg) + " },\n";
  s += "  \"proof\": { \"dawnElevDeg\": " + num(c.proofDawnElevDeg) + ", \"duskElevDeg\": " + num(c.proofDuskElevDeg) +
       " },\n";
  s += "  \"simWeather\": { \"blizzardSnow\": " + num(c.blizzardSnow) + ", \"blizzardWind\": " + num(c.blizzardWind) +
       ", \"blizzardGust\": " + num(c.blizzardGust) + ", \"floodRain\": " + num(c.floodRain) +
       ", \"floodCloud\": " + num(c.floodCloud) + " },\n";
  s += "  \"airTemp\": { \"sunLowDeg\": " + num(c.tempSunLowDeg) + ", \"sunHighDeg\": " + num(c.tempSunHighDeg) +
       ", \"cloudDamp\": " + num(c.tempCloudDamp) + ", \"rainC\": " + num(c.tempRainC) +
       ", \"snowCapC\": " + num(c.tempSnowCapC) + ", \"blizzardC\": " + num(c.tempBlizzardC) + " },\n";
  s += "  \"grade\": { \"nightShadow\": " + gain(c.gradeNightShadow) + ", \"nightShadowSat\": " + num(c.gradeNightShadowSat) +
       ", \"golden\": " + gain(c.gradeGolden) + ", \"goldenLowDeg\": " + num(c.gradeGoldenLowDeg) +
       ", \"goldenPeakDeg\": " + num(c.gradeGoldenPeakDeg) + ", \"goldenHighDeg\": " + num(c.gradeGoldenHighDeg) +
       ", \"cloudDesat\": " + num(c.gradeCloudDesat) + " },\n";
  s += "  \"clouds\": { \"coverageClear\": " + num(c.cloudCoverageClear) + ", \"coverageFull\": " + num(c.cloudCoverageFull) +
       ", \"densityClear\": " + num(c.cloudDensityClear) + ", \"densityFull\": " + num(c.cloudDensityFull) +
       ", \"albedoClear\": " + num(c.cloudAlbedoClear) + ", \"albedoRain\": " + num(c.cloudAlbedoRain) +
       ", \"stormFromLightning\": " + num(c.cloudStormFromLightning) + " },\n";
  s += "  \"sunKeys\": [\n";
  for (size_t i = 0; i < c.sunKeys.size(); ++i) {
    const SunKey& k = c.sunKeys[i];
    s += "    { \"elevDeg\": " + num(k.elevDeg) + ", \"sun\": " + num(k.sun) + ", \"sunColor\": " +
         quote(toHex(k.sunColor)) + ", \"sky\": " + num(k.sky) + ", \"fogDensity\": " + num(k.fogDensity) +
         ", \"fogColor\": " + quote(toHex(k.fogColor)) + ", \"exposureBias\": " + num(k.exposureBias) +
         ", \"night\": " + num(k.night) + " }" + (i + 1 < c.sunKeys.size() ? ",\n" : "\n");
  }
  s += "  ],\n";
  s += "  \"seasons\": [\n";
  for (size_t i = 0; i < c.seasons.size(); ++i) {
    const SeasonParams& p = c.seasons[i];
    s += "    { \"id\": " + quote(p.id) + ", \"declinationDeg\": " + num(p.declinationDeg) +
         ", \"sunMul\": " + num(p.sunMul) + ", \"skyMul\": " + num(p.skyMul) + ", \"fogMul\": " + num(p.fogMul) +
         ", \"mieScale\": " + num(p.mieScale) + ",\n      \"sunTint\": " + quote(toHex(p.sunTint)) +
         ", \"fogTint\": " + quote(toHex(p.fogTint)) + ", \"dew\": " + num(p.dew) +
         ", \"snowBase\": " + num(p.snowBase) + ", \"meltPerHour\": " + num(p.meltPerHour) +
         ", \"tempMeanC\": " + num(p.tempMeanC) + ", \"tempSwingC\": " + num(p.tempSwingC) +
         ", \"gradeHighlight\": " + gain(p.gradeHighlight) + ", \"gradeMidSat\": " + num(p.gradeMidSat) +
         ",\n      \"weights\": {";
    for (int w = 0; w < int(Weather::Count); ++w) {
      s += std::string(w ? ", " : " ") + quote(toString(Weather(w))) + ": " + num(p.weights[w]);
    }
    s += std::string(" } }") + (i + 1 < c.seasons.size() ? ",\n" : "\n");
  }
  s += "  ],\n";
  s += "  \"weather\": [\n";
  for (size_t i = 0; i < c.weather.size(); ++i) {
    const WeatherParams& w = c.weather[i];
    s += "    { \"id\": " + quote(w.id) + ", \"cloud\": " + num(w.cloud) + ", \"sunMul\": " + num(w.sunMul) +
         ", \"skyMul\": " + num(w.skyMul) + ", \"fogMul\": " + num(w.fogMul) + ", \"fog\": " + num(w.fog) +
         ", \"mieMul\": " + num(w.mieMul) + ",\n      \"rain\": " + num(w.rain) + ", \"snow\": " + num(w.snow) +
         ", \"wind\": " + num(w.wind) + ", \"lightning\": " + num(w.lightning);
    if (w.windowed) {
      s += ",\n      \"windowed\": true, \"around\": " + quote(w.around) + ", \"startMin\": " + num(w.startMin) +
           ", \"startMax\": " + num(w.startMax) + ", \"durationMin\": " + num(w.durationMin) +
           ", \"durationMax\": " + num(w.durationMax);
    }
    s += std::string(" }") + (i + 1 < c.weather.size() ? ",\n" : "\n");
  }
  s += "  ]\n}\n";
  return s;
}

namespace {
bool loadConfigInto(const std::string& text, Config& c, std::string& err);
}

// Reads into a copy (short tables filled from the defaults) and only commits on success.
bool loadConfig(const std::string& text, Config& out, std::string& err) {
  Config c = out;
  const Config d = defaultConfig();
  if (c.sunKeys.empty()) c.sunKeys = d.sunKeys;
  if (c.seasons.size() < d.seasons.size()) c.seasons = d.seasons;
  if (c.weather.size() < d.weather.size()) c.weather = d.weather;
  if (!loadConfigInto(text, c, err)) return false;
  out = c;
  return true;
}

namespace {
bool loadConfigInto(const std::string& text, Config& c, std::string& err) {
  json::Value root;
  if (!json::parse(text, root, err)) return false;
  if (root.type != json::Value::Type::Object) {
    err = "lighting.json: top level must be an object";
    return false;
  }
  const json::Value* site = root.get("site");
  readNum(site, "latitudeDeg", c.latitudeDeg);
  readNum(site, "solarNoonClockHour", c.solarNoonClockHour);
  readNum(site, "dawnClockHour", c.dawnClockHour);
  readNum(site, "seasonBlendHours", c.seasonBlendHours);
  readNum(site, "rampHours", c.rampHours);
  const json::Value* moon = root.get("moon");
  readNum(moon, "elevDeg", c.moonElevDeg);
  readNum(moon, "lux", c.moonLux);
  readNum(moon, "phaseSwing", c.moonPhaseSwing);
  readInt(moon, "cycleDays", c.moonCycleDays);
  const json::Value* ground = root.get("ground");
  readNum(ground, "wetRisePerHour", c.wetRisePerHour);
  readNum(ground, "dryPerHour", c.dryPerHour);
  readNum(ground, "dryShadePerHour", c.dryShadePerHour);
  readNum(ground, "snowRisePerHour", c.snowRisePerHour);
  readNum(ground, "puddleStart", c.puddleStart);
  const json::Value* lights = root.get("nightLights");
  readNum(lights, "streetLightsElevDeg", c.streetLightsElevDeg);
  readNum(lights, "streetLightCandela", c.streetLightCandela);
  if (!readColor(lights, "streetLightColor", c.streetLightColor, err)) return false;
  readNum(root.get("exposure"), "cloud", c.exposureCloud);
  readNum(root.get("fogGrey"), "cloud", c.fogGreyCloud);
  readNum(root.get("fogGrey"), "fog", c.fogGreyFog);
  readNum(lights, "streetLightsCloud", c.streetLightsCloud);
  readNum(lights, "streetLightsCloudElevDeg", c.streetLightsCloudElevDeg);
  const json::Value* proof = root.get("proof");
  readNum(proof, "dawnElevDeg", c.proofDawnElevDeg);
  readNum(proof, "duskElevDeg", c.proofDuskElevDeg);
  const json::Value* simWeather = root.get("simWeather");
  readNum(simWeather, "blizzardSnow", c.blizzardSnow);
  readNum(simWeather, "blizzardWind", c.blizzardWind);
  readNum(simWeather, "blizzardGust", c.blizzardGust);
  readNum(simWeather, "floodRain", c.floodRain);
  readNum(simWeather, "floodCloud", c.floodCloud);
  const json::Value* airTemp = root.get("airTemp");
  readNum(airTemp, "sunLowDeg", c.tempSunLowDeg);
  readNum(airTemp, "sunHighDeg", c.tempSunHighDeg);
  readNum(airTemp, "cloudDamp", c.tempCloudDamp);
  readNum(airTemp, "rainC", c.tempRainC);
  readNum(airTemp, "snowCapC", c.tempSnowCapC);
  readNum(airTemp, "blizzardC", c.tempBlizzardC);
  const json::Value* grade = root.get("grade");
  if (!readGain(grade, "nightShadow", c.gradeNightShadow, err) || !readGain(grade, "golden", c.gradeGolden, err)) return false;
  readNum(grade, "nightShadowSat", c.gradeNightShadowSat);
  readNum(grade, "goldenLowDeg", c.gradeGoldenLowDeg);
  readNum(grade, "goldenPeakDeg", c.gradeGoldenPeakDeg);
  readNum(grade, "goldenHighDeg", c.gradeGoldenHighDeg);
  readNum(grade, "cloudDesat", c.gradeCloudDesat);
  const json::Value* clouds = root.get("clouds");
  readNum(clouds, "coverageClear", c.cloudCoverageClear);
  readNum(clouds, "coverageFull", c.cloudCoverageFull);
  readNum(clouds, "densityClear", c.cloudDensityClear);
  readNum(clouds, "densityFull", c.cloudDensityFull);
  readNum(clouds, "albedoClear", c.cloudAlbedoClear);
  readNum(clouds, "albedoRain", c.cloudAlbedoRain);
  readNum(clouds, "stormFromLightning", c.cloudStormFromLightning);

  if (const json::Value* keys = root.get("sunKeys")) {
    if (keys->type != json::Value::Type::Array || keys->items.size() < 2) {
      err = "lighting.json: sunKeys must be an array of at least 2 keys";
      return false;
    }
    std::vector<SunKey> out;
    for (const json::Value& v : keys->items) {
      SunKey k;
      readNum(&v, "elevDeg", k.elevDeg);
      readNum(&v, "sun", k.sun);
      readNum(&v, "sky", k.sky);
      readNum(&v, "fogDensity", k.fogDensity);
      readNum(&v, "exposureBias", k.exposureBias);
      readNum(&v, "night", k.night);
      if (!readColor(&v, "sunColor", k.sunColor, err) || !readColor(&v, "fogColor", k.fogColor, err)) return false;
      if (!out.empty() && k.elevDeg <= out.back().elevDeg) {
        err = "lighting.json: sunKeys must be sorted by rising elevDeg";
        return false;
      }
      out.push_back(k);
    }
    c.sunKeys = out;
  }
  if (const json::Value* seasons = root.get("seasons")) {
    if (seasons->type != json::Value::Type::Array || seasons->items.size() != 4) {
      err = "lighting.json: seasons must list spring, summer, autumn, winter";
      return false;
    }
    for (size_t i = 0; i < 4; ++i) {
      const json::Value& v = seasons->items[i];
      SeasonParams& p = c.seasons[i];
      readStr(&v, "id", p.id);
      readNum(&v, "declinationDeg", p.declinationDeg);
      readNum(&v, "sunMul", p.sunMul);
      readNum(&v, "skyMul", p.skyMul);
      readNum(&v, "fogMul", p.fogMul);
      readNum(&v, "mieScale", p.mieScale);
      readNum(&v, "dew", p.dew);
      readNum(&v, "snowBase", p.snowBase);
      readNum(&v, "meltPerHour", p.meltPerHour);
      readNum(&v, "tempMeanC", p.tempMeanC);
      readNum(&v, "tempSwingC", p.tempSwingC);
      readNum(&v, "gradeMidSat", p.gradeMidSat);
      if (!readGain(&v, "gradeHighlight", p.gradeHighlight, err)) return false;
      if (!readColor(&v, "sunTint", p.sunTint, err) || !readColor(&v, "fogTint", p.fogTint, err)) return false;
      if (const json::Value* w = v.get("weights")) {
        for (int k = 0; k < int(Weather::Count); ++k) readNum(w, toString(Weather(k)), p.weights[k]);
      }
    }
  }
  if (const json::Value* weather = root.get("weather")) {
    if (weather->type != json::Value::Type::Array || weather->items.size() != size_t(Weather::Count)) {
      err = "lighting.json: weather must list clear, hazy, cloudy, overcast, fog, rain, storm, snow";
      return false;
    }
    for (size_t i = 0; i < weather->items.size(); ++i) {
      const json::Value& v = weather->items[i];
      if (v.type != json::Value::Type::Object) {
        err = "lighting.json: each weather entry must be an object";
        return false;
      }
      WeatherParams& w = c.weather[i];
      readStr(&v, "id", w.id);
      Weather check;
      if (!weatherFromString(w.id, check) || size_t(check) != i) {
        err = "lighting.json: weather[" + std::to_string(i) + "] must be " + toString(Weather(i));
        return false;
      }
      readNum(&v, "cloud", w.cloud);
      readNum(&v, "sunMul", w.sunMul);
      readNum(&v, "skyMul", w.skyMul);
      readNum(&v, "fogMul", w.fogMul);
      readNum(&v, "fog", w.fog);
      readNum(&v, "mieMul", w.mieMul);
      readNum(&v, "rain", w.rain);
      readNum(&v, "snow", w.snow);
      readNum(&v, "wind", w.wind);
      readNum(&v, "lightning", w.lightning);
      readBool(&v, "windowed", w.windowed);
      readStr(&v, "around", w.around);
      readNum(&v, "startMin", w.startMin);
      readNum(&v, "startMax", w.startMax);
      readNum(&v, "durationMin", w.durationMin);
      readNum(&v, "durationMax", w.durationMax);
      if (w.windowed) {
        Weather a;
        if (!weatherFromString(w.around, a) || size_t(a) >= c.weather.size() || c.weather[size_t(a)].windowed) {
          err = "lighting.json: weather " + w.id + " needs an 'around' that is not windowed";
          return false;
        }
      }
    }
  }
  return true;
}
} // namespace

} // namespace ihl
