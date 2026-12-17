#include "ItsHistoryLighting/Lighting.h"

#include <cmath> // std::floor and std::sqrt only: both exact in IEEE, so the same on every compiler

namespace ihl {

// ---------------------------------------------------------------- names

const char* toString(Season s) {
  switch (s) {
    case Season::Spring: return "spring";
    case Season::Summer: return "summer";
    case Season::Autumn: return "autumn";
    case Season::Winter: return "winter";
  }
  return "spring";
}

static const char* const kWeatherNames[] = {"clear", "hazy", "cloudy", "overcast", "fog", "rain", "storm", "snow"};

const char* toString(Weather w) {
  const int i = int(w);
  return i >= 0 && i < int(Weather::Count) ? kWeatherNames[i] : "clear";
}

bool weatherFromString(const std::string& s, Weather& out) {
  for (int i = 0; i < int(Weather::Count); ++i) {
    if (s == kWeatherNames[i]) { out = Weather(i); return true; }
  }
  return false;
}

// ---------------------------------------------------------------- deterministic math

namespace dmath {

// Odd/even Taylor series on [-pi/2, pi/2]; error < 1e-12 there.
static double sinCore(double x) {
  const double x2 = x * x;
  double term = x, sum = x;
  for (int n = 1; n <= 9; ++n) {
    term = -term * x2 / double((2 * n) * (2 * n + 1));
    sum += term;
  }
  return sum;
}

double sin(double x) {
  const double twoPi = 2.0 * kPi;
  x -= twoPi * std::floor(x / twoPi + 0.5); // -> [-pi, pi]
  if (x > kPi / 2) x = kPi - x;
  else if (x < -kPi / 2) x = -kPi - x;
  return sinCore(x);
}

double cos(double x) { return sin(x + kPi / 2); }

// atan on [0, tan(pi/8)] by series, reduced with atan(x) = pi/4 + atan((x-1)/(x+1)) and 1/x.
static double atanCore(double x) {
  const double x2 = x * x;
  double term = x, sum = x;
  for (int n = 1; n <= 14; ++n) {
    term = -term * x2;
    sum += term / double(2 * n + 1);
  }
  return sum;
}

static double atanPos(double x) { // x >= 0
  if (x > 1.0) return kPi / 2 - atanPos(1.0 / x);
  if (x > 0.41421356237309503) return kPi / 4 + atanCore((x - 1.0) / (x + 1.0));
  return atanCore(x);
}

double atan2(double y, double x) {
  if (x == 0.0 && y == 0.0) return 0.0;
  const double ay = y < 0 ? -y : y, ax = x < 0 ? -x : x;
  double a = ax >= ay ? atanPos(ay / ax) : kPi / 2 - atanPos(ax / ay);
  if (x < 0) a = kPi - a;
  return y < 0 ? -a : a;
}

double asin(double x) {
  if (x >= 1.0) return kPi / 2;
  if (x <= -1.0) return -kPi / 2;
  return atan2(x, std::sqrt(1.0 - x * x));
}

double acos(double x) { return kPi / 2 - asin(x); }

} // namespace dmath

// ---------------------------------------------------------------- helpers

namespace {

double clamp01(double v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
double lerp(double a, double b, double t) { return a + (b - a) * t; }
Rgb lerp(const Rgb& a, const Rgb& b, double t) { return {lerp(a.r, b.r, t), lerp(a.g, b.g, t), lerp(a.b, b.b, t)}; }
Rgb mul(const Rgb& a, const Rgb& b) { return {a.r * b.r, a.g * b.g, a.b * b.b}; }
Rgb clampRgb(const Rgb& a) { return {clamp01(a.r), clamp01(a.g), clamp01(a.b)}; }
double smoothstep(double e0, double e1, double x) {
  if (e0 == e1) return x < e0 ? 0.0 : 1.0;
  const double t = clamp01((x - e0) / (e1 - e0));
  return t * t * (3.0 - 2.0 * t);
}
double wrap24(double h) { return h - 24.0 * std::floor(h / 24.0); }
double wrap360(double d) { return d - 360.0 * std::floor(d / 360.0); }

uint64_t mix(uint64_t x) { // splitmix64 finaliser
  x += 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}
// Uniform [0,1) from (seed, day, salt, slot). Weather never uses World::rng.
double hash01(uint64_t seed, int64_t day, uint64_t salt, int64_t slot = 0) {
  uint64_t h = mix(seed ^ 0x4C4754ull);        // "LGT"
  h = mix(h ^ uint64_t(day));
  h = mix(h ^ (salt * 0xA24BAED4963EE407ull));
  h = mix(h ^ uint64_t(slot));
  return double(h >> 11) * (1.0 / 9007199254740992.0);
}
// Smooth 0..1 value noise over hours.
double noise(uint64_t seed, int64_t day, uint64_t salt, double hours, double period) {
  const double x = hours / period;
  const double i = std::floor(x);
  const double f = x - i;
  const double a = hash01(seed, day, salt, int64_t(i));
  const double b = hash01(seed, day, salt, int64_t(i) + 1);
  return lerp(a, b, f * f * (3.0 - 2.0 * f));
}

SeasonParams lerp(const SeasonParams& a, const SeasonParams& b, double t) {
  SeasonParams o = a;
  o.declinationDeg = lerp(a.declinationDeg, b.declinationDeg, t);
  o.sunMul = lerp(a.sunMul, b.sunMul, t);
  o.skyMul = lerp(a.skyMul, b.skyMul, t);
  o.fogMul = lerp(a.fogMul, b.fogMul, t);
  o.mieScale = lerp(a.mieScale, b.mieScale, t);
  o.sunTint = lerp(a.sunTint, b.sunTint, t);
  o.fogTint = lerp(a.fogTint, b.fogTint, t);
  o.tempMeanC = lerp(a.tempMeanC, b.tempMeanC, t);
  o.tempSwingC = lerp(a.tempSwingC, b.tempSwingC, t);
  o.gradeHighlight = lerp(a.gradeHighlight, b.gradeHighlight, t);
  o.gradeMidSat = lerp(a.gradeMidSat, b.gradeMidSat, t);
  return o;
}

WeatherParams lerp(const WeatherParams& a, const WeatherParams& b, double t) {
  WeatherParams o = t < 0.5 ? a : b;
  o.cloud = lerp(a.cloud, b.cloud, t);
  o.sunMul = lerp(a.sunMul, b.sunMul, t);
  o.skyMul = lerp(a.skyMul, b.skyMul, t);
  o.fogMul = lerp(a.fogMul, b.fogMul, t);
  o.fog = lerp(a.fog, b.fog, t);
  o.mieMul = lerp(a.mieMul, b.mieMul, t);
  o.rain = lerp(a.rain, b.rain, t);
  o.snow = lerp(a.snow, b.snow, t);
  o.wind = lerp(a.wind, b.wind, t);
  o.lightning = lerp(a.lightning, b.lightning, t);
  return o;
}

SunKey sunKeyAt(const Config& c, double elev) {
  if (c.sunKeys.empty()) return SunKey{};
  if (elev <= c.sunKeys.front().elevDeg) return c.sunKeys.front();
  if (elev >= c.sunKeys.back().elevDeg) return c.sunKeys.back();
  for (size_t i = 1; i < c.sunKeys.size(); ++i) {
    const SunKey& b = c.sunKeys[i];
    if (elev > b.elevDeg) continue;
    const SunKey& a = c.sunKeys[i - 1];
    const double t = b.elevDeg > a.elevDeg ? (elev - a.elevDeg) / (b.elevDeg - a.elevDeg) : 1.0;
    SunKey k;
    k.elevDeg = elev;
    k.sun = lerp(a.sun, b.sun, t);
    k.sunColor = lerp(a.sunColor, b.sunColor, t);
    k.sky = lerp(a.sky, b.sky, t);
    k.fogDensity = lerp(a.fogDensity, b.fogDensity, t);
    k.fogColor = lerp(a.fogColor, b.fogColor, t);
    k.exposureBias = lerp(a.exposureBias, b.exposureBias, t);
    k.night = lerp(a.night, b.night, t);
    return k;
  }
  return c.sunKeys.back();
}

const SeasonParams& seasonParams(const Config& c, int s) {
  static const SeasonParams kNone;
  if (c.seasons.empty()) return kNone;
  return c.seasons[size_t(s) % c.seasons.size()];
}

const WeatherParams& weatherParams(const Config& c, Weather w) {
  static const WeatherParams kNone;
  return size_t(w) < c.weather.size() ? c.weather[size_t(w)] : kNone;
}

// Sun direction (to the sun) for a declination and clock hour.
void sunVector(const Config& c, double declDeg, double clockHour, double out[3]) {
  const double phi = dmath::rad(c.latitudeDeg);
  const double dec = dmath::rad(declDeg);
  const double H = dmath::rad(15.0 * (clockHour - c.solarNoonClockHour));
  const double sp = dmath::sin(phi), cp = dmath::cos(phi);
  const double sd = dmath::sin(dec), cd = dmath::cos(dec);
  const double sH = dmath::sin(H), cH = dmath::cos(H);
  out[0] = -cd * sH;                 // east
  out[1] = sd * cp - cd * cH * sp;   // north
  out[2] = sd * sp + cd * cH * cp;   // up
}

// The weather profile of a day at an hour since its dawn, with the front's envelope.
WeatherParams profileAt(const Config& c, const DayWeather& dw, double h, double* envelopeOut) {
  if (dw.allDay) { // LGT-09: the sim's storm or flood, full strength all day
    WeatherParams w = weatherParams(c, dw.type);
    if (dw.blizzard) {
      w.snow = c.blizzardSnow;
      w.wind = c.blizzardWind;
      w.lightning = 0.0;
      w.rain = 0.0;
    }
    if (dw.flood) {
      if (w.cloud < c.floodCloud) w.cloud = c.floodCloud;
      if (!dw.blizzard && w.rain < c.floodRain) w.rain = c.floodRain;
    }
    if (envelopeOut) *envelopeOut = 1.0;
    return w;
  }
  const WeatherParams& w = weatherParams(c, dw.type);
  double e = 1.0;
  if (w.windowed) {
    e = smoothstep(dw.start - c.rampHours, dw.start, h) * (1.0 - smoothstep(dw.end, dw.end + c.rampHours, h));
    Weather around = Weather::Cloudy;
    weatherFromString(w.around, around);
    if (envelopeOut) *envelopeOut = e;
    return lerp(weatherParams(c, around), w, e);
  }
  if (envelopeOut) *envelopeOut = e;
  return w;
}

struct Ground { double wet = 0.0, snow = 0.0; };

Ground groundAtDawn(const Config& c, Season s) {
  const SeasonParams& sp = seasonParams(c, int(s));
  return {clamp01(sp.dew), clamp01(sp.snowBase)};
}

// Integrates wetness and snow cover from the day's dawn to hour h (stateless:
// the same answer whenever it is asked).
Ground groundAt(const Config& c, uint64_t seed, int64_t day, const DayWeather& dw, double h) {
  const SeasonParams& sp = seasonParams(c, int(dw.season));
  Ground g = groundAtDawn(c, dw.season);
  const double step = 0.25;
  for (double t = 0.0; t < h - 1e-9; t += step) {
    const double dt = (h - t) < step ? (h - t) : step;
    const double mid = t + dt * 0.5;
    const WeatherParams w = profileAt(c, dw, mid, nullptr);
    double v[3];
    sunVector(c, sp.declinationDeg, wrap24(c.dawnClockHour + mid), v);
    const double sunEff = sunKeyAt(c, dmath::deg(dmath::asin(v[2]))).sun * w.sunMul;
    const double rain = w.rain * (0.7 + 0.3 * noise(seed, day, 11, mid, 0.5));
    const double snow = w.snow * (0.7 + 0.3 * noise(seed, day, 12, mid, 0.5));
    const double melt = (sp.meltPerHour * sunEff + rain * 0.25) * dt;
    const double melted = melt < g.snow ? melt : g.snow;
    g.snow = clamp01(g.snow + snow * c.snowRisePerHour * dt - melted);
    const double dry = (c.dryPerHour * sunEff + c.dryShadePerHour) * (1.0 - rain) * dt;
    g.wet = clamp01(g.wet + rain * c.wetRisePerHour * dt + melted * 0.5 - dry);
  }
  return g;
}

// LGT-09: the sim's storm and flood flags replace the rolled weather (never a forced one).
DayWeather dayWeather(const Config& c, const Input& in, int64_t day) {
  DayWeather dw = weatherForDay(c, in.worldSeed, day, in.forceWeather, in.forceSeason);
  const bool forced = in.forceWeather >= 0 && in.forceWeather < int(Weather::Count);
  if (forced || (!in.simStorm && !in.simFlood)) return dw;
  dw.allDay = true;
  dw.flood = in.simFlood;
  if (in.simStorm) {
    dw.blizzard = dw.season == Season::Winter;
    dw.type = dw.blizzard ? Weather::Snow : Weather::Storm;
  } else {
    dw.type = Weather::Rain;
  }
  dw.start = 0.0;
  dw.end = 24.0;
  return dw;
}

} // namespace

// ---------------------------------------------------------------- public

int64_t weatherDayOf(const Input& in) {
  const double sp = in.seasonPos;
  if (sp == sp && sp >= 0.0 && sp < 4503599627370496.0) return int64_t(std::floor(sp));
  return in.playedDay;
}

Season seasonOfDay(int64_t playedDay) {
  return Season(int(((playedDay % 4) + 4) % 4));
}

DayWeather weatherForDay(const Config& c, uint64_t seed, int64_t day, int forceWeather, int forceSeason) {
  DayWeather dw;
  dw.season = forceSeason >= 0 && forceSeason < 4 ? Season(forceSeason) : seasonOfDay(day);
  if (forceWeather >= 0 && forceWeather < int(Weather::Count)) {
    dw.type = Weather(forceWeather);
  } else {
    const SeasonParams& sp = seasonParams(c, int(dw.season));
    double total = 0.0;
    for (double w : sp.weights) total += w > 0 ? w : 0;
    double r = hash01(seed, day, 1) * total;
    dw.type = Weather::Clear;
    for (int i = 0; i < int(Weather::Count); ++i) {
      const double w = sp.weights[i] > 0 ? sp.weights[i] : 0;
      if (w <= 0) continue;
      dw.type = Weather(i);
      if (r < w) break;
      r -= w;
    }
  }
  const WeatherParams& w = weatherParams(c, dw.type);
  dw.start = lerp(w.startMin, w.startMax, hash01(seed, day, 2));
  dw.end = dw.start + lerp(w.durationMin, w.durationMax, hash01(seed, day, 3));
  // Prevailing westerlies: fronts blow toward the east, give or take 70 degrees.
  dw.windDirDeg = wrap360(-70.0 + 140.0 * hash01(seed, day, 4));
  return dw;
}

double noonClockHour(const Config& c) { return c.solarNoonClockHour; }

double clockHourAtSunElevation(const Config& c, Season s, double elevDeg, bool rising) {
  const SeasonParams& sp = seasonParams(c, int(s));
  const double phi = dmath::rad(c.latitudeDeg), dec = dmath::rad(sp.declinationDeg);
  const double cosH = (dmath::sin(dmath::rad(elevDeg)) - dmath::sin(phi) * dmath::sin(dec)) /
                      (dmath::cos(phi) * dmath::cos(dec));
  if (cosH > 1.0 || cosH < -1.0) return -1.0;
  const double hours = dmath::deg(dmath::acos(cosH)) / 15.0;
  return wrap24(rising ? c.solarNoonClockHour - hours : c.solarNoonClockHour + hours);
}

std::vector<ProofShot> proofShots(const Config& c) {
  std::vector<ProofShot> out;
  for (int s = 0; s < 4; ++s) {
    const Season season = Season(s);
    const char* times[] = {"dawn", "noon", "dusk"};
    const double hours[] = {clockHourAtSunElevation(c, season, c.proofDawnElevDeg, true), c.solarNoonClockHour,
                            clockHourAtSunElevation(c, season, c.proofDuskElevDeg, false)};
    for (int t = 0; t < 3; ++t) {
      ProofShot p;
      p.name = std::string("lgt01_") + toString(season) + "_" + times[t];
      p.season = season;
      p.clockHour = hours[t];
      out.push_back(p);
    }
  }
  return out;
}

std::vector<ProofShot> weatherShots(const Config& c, uint64_t seed, int64_t day) {
  struct Want { Weather w; Season s; const char* name; };
  const Want wants[] = {{Weather::Fog, Season::Autumn, "lgt02_autumn_fog"},
                        {Weather::Rain, Season::Spring, "lgt02_spring_rain"},
                        {Weather::Storm, Season::Summer, "lgt02_summer_storm"},
                        {Weather::Snow, Season::Winter, "lgt02_winter_snow"}};
  std::vector<ProofShot> out;
  for (const Want& want : wants) {
    const DayWeather dw = weatherForDay(c, seed, day, int(want.w), int(want.s));
    const double rise = clockHourAtSunElevation(c, want.s, 8.0, true);
    const double set = clockHourAtSunElevation(c, want.s, 8.0, false);
    double hour = wrap24(c.dawnClockHour + (dw.start + dw.end) * 0.5);
    if (want.w == Weather::Fog) hour = rise; // morning fog, sun just up
    if (hour < rise) hour = rise;
    if (hour > set) hour = set;
    ProofShot p;
    p.name = want.name;
    p.season = want.s;
    p.clockHour = hour;
    p.weather = want.w;
    out.push_back(p);
  }
  return out;
}

// Inputs outside sane ranges (QA fuzz): a NaN/inf/astronomical clock becomes dawn,
// a huge clock is wrapped first (keeps sun vectors unit length), days stay clear of int64 overflow.
Input sanitize(const Config& c, const Input& raw) {
  Input in = raw;
  const double x = in.clockHour;
  const bool finite = x == x && x < 1e15 && x > -1e15;
  in.clockHour = finite ? wrap24(x) : wrap24(c.dawnClockHour == c.dawnClockHour ? c.dawnClockHour : 0.0);
  const int64_t kDayLimit = int64_t(1) << 62;
  if (in.playedDay > kDayLimit) in.playedDay = kDayLimit;
  if (in.playedDay < -kDayLimit) in.playedDay = -kDayLimit;
  // LGT-18: a sane season position replaces playedDay with its segment; anything else is ignored.
  const double sp = in.seasonPos;
  if (sp == sp && sp >= 0.0 && sp < 4503599627370496.0) { // 2^52: the fraction still means something
    const double seg = std::floor(sp);
    in.playedDay = int64_t(seg);
    in.seasonPos = sp - seg; // keep only the fraction
  } else {
    in.seasonPos = -1.0;
  }
  return in;
}

// Shortest-way blend between two compass angles (degrees).
double lerpAngle(double a, double b, double t) {
  double d = wrap360(b - a);
  if (d > 180.0) d -= 360.0;
  return wrap360(a + d * t);
}

LightState evaluate(const Config& c, const Input& rawIn) {
  const Input in = sanitize(c, rawIn);
  LightState o;
  o.playedDay = in.playedDay;
  // Hours through the weather day: from the season position when set (LGT-18), else the clock.
  const double h = in.seasonPos >= 0.0 ? in.seasonPos * 24.0 : wrap24(in.clockHour - c.dawnClockHour);
  o.hoursSinceDawn = h;

  const bool pinned = in.forceSeason >= 0 && in.forceSeason < 4;
  const DayWeather today = dayWeather(c, in, in.playedDay);
  // The last hours of the night blend into tomorrow's season and weather (unless pinned for a shot).
  const double t = pinned ? 0.0 : smoothstep(24.0 - c.seasonBlendHours, 24.0, h);
  // The sim's storm/flood flags hold into tomorrow's blend too: the town says it is still storming now.
  const DayWeather tomorrow = dayWeather(c, in, in.playedDay + 1);
  o.seasonIndex = today.season;
  o.season = double(int(today.season)) + t;

  const SeasonParams sp = lerp(seasonParams(c, int(today.season)), seasonParams(c, int(tomorrow.season)), t);

  // Sun and moon.
  sunVector(c, sp.declinationDeg, in.clockHour, o.sunDir);
  o.sunElevDeg = dmath::deg(dmath::asin(o.sunDir[2]));
  o.sunAzimuthDeg = wrap360(dmath::deg(dmath::atan2(o.sunDir[0], o.sunDir[1])));
  const SunKey k = sunKeyAt(c, o.sunElevDeg);

  // Weather profile (today's front, blending into tomorrow's at the end of the night).
  double envelope = 1.0;
  WeatherParams w = profileAt(c, today, h, &envelope);
  if (t > 0.0) w = lerp(w, profileAt(c, tomorrow, h - 24.0, nullptr), t);
  const WeatherParams& base = weatherParams(c, today.type);
  o.weather = base.windowed && envelope < 0.5 ? Weather::Cloudy : today.type;
  if (base.windowed && envelope < 0.5) weatherFromString(base.around, o.weather);

  o.cloudCover = clamp01(w.cloud);
  o.sunIntensity = k.sun * sp.sunMul * w.sunMul;
  o.sunColor = clampRgb(lerp(mul(k.sunColor, sp.sunTint), Rgb{1, 1, 1}, o.cloudCover * 0.5));
  o.skyIntensity = k.sky * sp.skyMul * w.skyMul;
  o.mieScale = sp.mieScale * w.mieMul;
  o.fogDensity = k.fogDensity * sp.fogMul * w.fogMul;
  const Rgb fc = mul(k.fogColor, sp.fogTint);
  const double grey = 0.3 * fc.r + 0.55 * fc.g + 0.15 * fc.b;
  const double greyCloud = o.cloudCover * c.fogGreyCloud, greyFog = clamp01(w.fog) * c.fogGreyFog;
  o.fogColor = clampRgb(lerp(fc, Rgb{grey, grey, grey * 1.04}, greyCloud > greyFog ? greyCloud : greyFog));
  o.exposureBias = k.exposureBias + c.exposureCloud * o.cloudCover * (1.0 - clamp01(k.night));
  o.nightAlpha = clamp01(k.night);

  // Moon: opposite the sun, phase by played day.
  const double moonAz = dmath::rad(o.sunAzimuthDeg + 180.0), moonEl = dmath::rad(c.moonElevDeg);
  o.moonDir[0] = dmath::sin(moonAz) * dmath::cos(moonEl);
  o.moonDir[1] = dmath::cos(moonAz) * dmath::cos(moonEl);
  o.moonDir[2] = dmath::sin(moonEl);
  const int cycle = c.moonCycleDays > 0 ? c.moonCycleDays : 8;
  const int64_t dayInCycle = ((in.playedDay % cycle) + cycle) % cycle;
  o.moonPhase = 0.5 + 0.5 * dmath::cos(2.0 * dmath::kPi * double(dayInCycle) / double(cycle));
  o.moonIntensity = c.moonLux * o.nightAlpha * (1.0 - c.moonPhaseSwing * (1.0 - o.moonPhase)) * (1.0 - 0.85 * o.cloudCover);

  // Night lights: lamps at sundown, or early under a heavy sky.
  const double byDark = smoothstep(c.streetLightsElevDeg, c.streetLightsElevDeg - 3.0, o.sunElevDeg);
  const double byCloud = smoothstep(c.streetLightsCloud, 1.0, o.cloudCover) *
                         smoothstep(c.streetLightsCloudElevDeg, c.streetLightsCloudElevDeg - 3.0, o.sunElevDeg);
  o.streetLights = byDark > byCloud ? byDark : byCloud;
  o.streetLightColor = c.streetLightColor;
  o.streetLightCandela = c.streetLightCandela * o.streetLights;
  const double winDark = smoothstep(4.0, -2.0, o.sunElevDeg);
  const double winCloud = 0.6 * smoothstep(0.8, 1.0, o.cloudCover);
  o.windowLights = winDark > winCloud ? winDark : winCloud;

  // Weather for VFX / Audio / NPC life.
  // Noise blends into tomorrow's with the night blend, so nothing jumps at dawn.
  auto blendedNoise = [&](uint64_t salt, double period) {
    const double today = noise(in.worldSeed, in.playedDay, salt, h, period);
    return t > 0.0 ? lerp(today, noise(in.worldSeed, in.playedDay + 1, salt, h - 24.0, period), t) : today;
  };
  const double rainNoise = blendedNoise(11, 0.5);
  const double snowNoise = blendedNoise(12, 0.5);
  o.rain = clamp01(w.rain * (0.7 + 0.3 * rainNoise));
  o.snow = clamp01(w.snow * (0.7 + 0.3 * snowNoise));
  o.fog = clamp01(w.fog);
  const double gust = blendedNoise(13, 0.35);
  o.wind = clamp01(w.wind * (0.75 + 0.5 * gust));
  if (today.blizzard && t <= 0.0) o.wind = clamp01(c.blizzardWind + c.blizzardGust * (gust - 0.5));
  if (today.flood && !today.blizzard && o.rain < c.floodRain) o.rain = c.floodRain;
  o.windDirDeg = wrap360(lerpAngle(today.windDirDeg, tomorrow.windDirDeg, t) + 20.0 * (gust - 0.5));
  o.lightning = clamp01(w.lightning);

  // Surfaces.
  Ground g = groundAt(c, in.worldSeed, in.playedDay, today, h);
  if (t > 0.0) {
    const Ground next = groundAtDawn(c, tomorrow.season);
    g.wet = lerp(g.wet, next.wet, t);
    g.snow = lerp(g.snow, next.snow, t);
  }
  if (today.flood) g.wet = 1.0; // the sim's flood: soaked ground all day
  o.wet = g.wet;
  o.snowCover = g.snow;
  o.puddles = smoothstep(c.puddleStart, 1.0, g.wet);

  // Air temperature: season mean, swung by sun height (less under cloud), cooled by rain and snow.
  const double day = smoothstep(c.tempSunLowDeg, c.tempSunHighDeg, o.sunElevDeg) * 2.0 - 1.0;
  double air = sp.tempMeanC + sp.tempSwingC * day * (1.0 - c.tempCloudDamp * o.cloudCover);
  air += c.tempRainC * o.rain;
  if (today.blizzard) air += c.tempBlizzardC * (1.0 - t);
  if (air > c.tempSnowCapC) air = lerp(air, c.tempSnowCapC, o.snow);
  o.airTempC = air;

  // Grade (LGT-12): moonlit blue shadows at night, warm highlights with the sun low, the
  // season's highlight gain and midtone saturation, a little less colour under heavy cloud.
  const Rgb one{1.0, 1.0, 1.0};
  o.gradeShadowGain = lerp(one, c.gradeNightShadow, o.nightAlpha);
  o.gradeShadowSat = lerp(1.0, c.gradeNightShadowSat, o.nightAlpha);
  const double golden = smoothstep(c.gradeGoldenLowDeg, c.gradeGoldenPeakDeg, o.sunElevDeg) *
                        (1.0 - smoothstep(c.gradeGoldenPeakDeg, c.gradeGoldenHighDeg, o.sunElevDeg)) *
                        (1.0 - o.cloudCover);
  o.gradeHighlightGain = mul(sp.gradeHighlight, lerp(one, c.gradeGolden, golden));
  o.gradeMidSat = sp.gradeMidSat * (1.0 - c.gradeCloudDesat * o.cloudCover);

  // Volumetric clouds (LGT-14): coverage and density follow the day's cloud, rain greys them,
  // storms tower.
  o.cloudCoverageParam = lerp(c.cloudCoverageClear, c.cloudCoverageFull, o.cloudCover);
  o.cloudDensityParam = lerp(c.cloudDensityClear, c.cloudDensityFull, o.cloudCover);
  const double wetSky = o.rain > o.snow ? o.rain : o.snow;
  o.cloudAlbedo = lerp(c.cloudAlbedoClear, c.cloudAlbedoRain, clamp01(wetSky));
  o.cloudStorm = clamp01(o.lightning * c.cloudStormFromLightning);
  return o;
}

} // namespace ihl
