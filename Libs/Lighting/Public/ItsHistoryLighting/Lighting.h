// Lighting and weather for Marrow Falls (Lighting studio, cards LGT-xx).
//
// One played day (one visual day/night) is one season of the sim year, so the
// light has to say "spring", "summer", "autumn" or "winter" within a few
// seconds of looking at the screen. This library turns (world seed, played
// day, clock hour) into everything the sky, sun, fog and wet/snowy surfaces
// need, plus the weather state other studios read (VFX particles, Audio rain
// and wind, NPC life umbrellas).
//
// Rules (the sim core's, see the repo CLAUDE.md):
// - Plain C++17, no engine headers, no exceptions, no RTTI, no third-party deps.
// - Stateless and deterministic: evaluate() is a pure function of its Input,
//   so replays, shots and every compiler agree. No <random>, no std:: trig;
//   weather rolls hash the world seed and played day and never touch
//   World::rng (visual only: nothing here changes a life's outcome).
// - Every tunable number is in Config, which round-trips through
//   Data/Lighting/lighting.json (regenerate with its_history_lighting_proto
//   --dump-config; a test byte-compares the file with the C++ defaults).
//
// Axes follow the Town/Slice contract: +X east, +Y north, +Z up.
// Colours are sRGB 0..1 (convert in the engine with FLinearColor::FromSRGBColor).
// Light intensities are multipliers on the project's noon values (UIHEraLook
// SunLux etc.), so auto exposure keeps working while values are tuned.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ihl {

enum class Season : uint8_t { Spring, Summer, Autumn, Winter };
const char* toString(Season s);

enum class Weather : uint8_t { Clear, Hazy, Cloudy, Overcast, Fog, Rain, Storm, Snow, Count };
const char* toString(Weather w);
bool weatherFromString(const std::string& s, Weather& out);

struct Rgb { double r = 1.0, g = 1.0, b = 1.0; };

// The look of the sky at one sun elevation (the "light script"). Keys are
// sorted by elevation and blended linearly between neighbours.
struct SunKey {
  double elevDeg = 0.0;
  double sun = 0.0;        // sun intensity, x noon
  Rgb sunColor;            // tint on top of the atmosphere's own reddening (keep it gentle)
  double sky = 1.0;        // sky light intensity, x noon
  double fogDensity = 0.01;
  Rgb fogColor;
  double exposureBias = 0.0; // EV added to auto exposure
  double night = 0.0;      // 0 day .. 1 deep night (windows, lamps, MPC Night)
};

struct SeasonParams {
  std::string id;
  double declinationDeg = 0.0; // sun height through the day: + summer, - winter
  double sunMul = 1.0;
  double skyMul = 1.0;
  double fogMul = 1.0;
  double mieScale = 1.0;       // atmosphere haze (summer high, winter crisp)
  Rgb sunTint;                 // multiplies SunKey::sunColor
  Rgb fogTint;                 // multiplies SunKey::fogColor
  double dew = 0.0;            // ground wetness at dawn, dries in sun
  double snowBase = 0.0;       // snow lying on the ground at dawn
  double meltPerHour = 0.0;    // snow cover lost per sunny hour
  double tempMeanC = 10.0;     // air temperature, degrees C, halfway between night low and day high
  double tempSwingC = 5.0;     // half the day-night range (clear sky)
  // LGT-12 season grade (on top of the per-life grade: only highlight gain and midtone saturation)
  Rgb gradeHighlight{1.0, 1.0, 1.0}; // highlight gain (1 = neutral; may exceed 1)
  double gradeMidSat = 1.0;           // midtone saturation multiplier
  double weights[size_t(Weather::Count)] = {}; // chance of each weather, any scale
};

struct WeatherParams {
  std::string id;
  double cloud = 0.1;        // 0 clear .. 1 solid overcast
  double sunMul = 1.0;
  double skyMul = 1.0;
  double fogMul = 1.0;       // fog density multiplier
  double fog = 0.0;          // 0..1 "it is foggy" for VFX/Audio
  double mieMul = 1.0;
  double rain = 0.0;
  double snow = 0.0;
  double wind = 0.1;
  double lightning = 0.0;    // storm activity 0..1 (UE turns it into flashes)
  bool windowed = false;     // only between a start and end hour; outside it the day is `around`
  std::string around;        // weather id outside the window
  double startMin = 0.0, startMax = 0.0;       // window start, hours since dawn
  double durationMin = 0.0, durationMax = 0.0; // window length, hours
};

struct Config {
  double latitudeDeg = 42.4;        // Marrow Falls sits about where New England does
  double solarNoonClockHour = 12.5; // clock-face hour of solar noon (summer-time feel)
  double dawnClockHour = 5.0;       // played day starts here (Gameplay ClockConfig::dawnHour)
  double seasonBlendHours = 3.0;    // last hours of the night blend into the next season
  double rampHours = 1.25;          // weather fronts arrive and leave over this long
  double moonElevDeg = 38.0;
  double moonLux = 0.12;            // x noon sun
  double moonPhaseSwing = 0.6;      // how much the moon dims from full to new
  int moonCycleDays = 8;            // played days per lunar cycle
  double wetRisePerHour = 1.6;      // per hour of full rain
  double dryPerHour = 0.35;         // per hour of full sun
  double dryShadePerHour = 0.06;
  double snowRisePerHour = 0.35;    // per hour of full snowfall
  double puddleStart = 0.45;        // wet above this pools in puddles
  double fogGreyCloud = 0.6;        // fog colour goes this far to grey under full cloud ...
  double fogGreyFog = 0.85;         // ... and this far in a full fog bank (PC shots: brown fog read as smog)
  double exposureCloud = -0.8;      // EV under full cloud by day (a bright overcast sky must not blow out)
  Rgb streetLightColor;             // sodium lamps (set in defaultConfig)
  double streetLightCandela = 320.0;// per lamp at full
  double streetLightsElevDeg = 3.0; // lamps on below this sun height ...
  double streetLightsCloud = 0.85;  // ... or under heavy cloud before this height:
  double streetLightsCloudElevDeg = 12.0;
  double proofDawnElevDeg = 3.0;    // LGT-01 shots: "dawn" = sun this high, rising
  double proofDuskElevDeg = -2.0;   // "dusk" = sun this far down, setting (sky still glowing, lamps on)
  // LGT-09: storms and floods the sim owns (Input::simStorm / simFlood).
  double blizzardSnow = 1.0;        // a winter sim storm is a blizzard: snowfall at this strength ...
  double blizzardWind = 0.9;        // ... with this wind (before gusts) and no lightning
  double blizzardGust = 0.1;        // gusts swing blizzard wind by +-half this
  double floodRain = 0.6;           // a sim flood rains at least this hard (after noise)
  double floodCloud = 0.95;         // and the sky is at least this cloudy
  // Air temperature (VFX breath fog, NPC life coats, Audio): season mean +- swing by sun height.
  double tempSunLowDeg = -6.0;      // sun at or below this = night low ...
  double tempSunHighDeg = 30.0;     // ... at or above this = day high
  double tempCloudDamp = 0.6;       // full cloud shrinks the day-night swing by this share
  double tempRainC = -2.0;          // full rain cools by this much
  double tempSnowCapC = 0.5;        // falling snow pulls the air toward this (never warmer)
  double tempBlizzardC = -6.0;      // a sim blizzard cools by this much more
  // LGT-12 night and golden-hour grade (shadow gain/saturation, highlight warmth); the
  // per-life grade owns overall saturation, contrast, tint, white balance and LUTs.
  Rgb gradeNightShadow{0.88, 0.95, 1.12}; // shadow gain at full night (moonlit blue)
  double gradeNightShadowSat = 0.7;       // shadow saturation at full night
  Rgb gradeGolden{1.08, 1.0, 0.88};       // highlight gain with the sun low (multiplies the season's)
  double gradeGoldenLowDeg = -2.0;        // golden from this sun height ...
  double gradeGoldenPeakDeg = 4.0;        // ... full at this ...
  double gradeGoldenHighDeg = 14.0;       // ... gone by this
  double gradeCloudDesat = 0.15;          // full cloud takes this share off midtone saturation
  // LGT-14 volumetric clouds (engine m_SimpleVolumetricCloud parameters)
  double cloudCoverageClear = -0.6;       // Cloud_GlobalCoverage at cloudCover 0 (engine default -0.2)
  double cloudCoverageFull = 0.45;        // ... at cloudCover 1 (solid overcast)
  double cloudDensityClear = 0.008;       // Cloud_GlobalDensity at cloudCover 0 (engine default)
  double cloudDensityFull = 0.02;         // ... at cloudCover 1 (thick, dark-bottomed)
  double cloudAlbedoClear = 0.98;         // Cloud_AlbedoColor grey level, fair weather
  double cloudAlbedoRain = 0.55;          // ... under full rain or snow
  double cloudStormFromLightning = 1.0;   // StormClouds = lightning x this (towering storm look)
  std::vector<SunKey> sunKeys;
  std::vector<SeasonParams> seasons;   // Spring, Summer, Autumn, Winter
  std::vector<WeatherParams> weather;  // one per Weather, in enum order
};

Config defaultConfig();
// Reads lighting.json over the defaults; false (with a message) on a malformed file.
bool loadConfig(const std::string& jsonText, Config& out, std::string& error);
std::string dumpConfig(const Config& c);

// The weather a played day rolls, from the world seed (ih::World seed) and the
// day: same seed and day, same weather, on every machine.
struct DayWeather {
  Weather type = Weather::Clear;
  Season season = Season::Spring;
  double start = 0.0, end = 0.0; // window, hours since dawn (windowed types)
  double windDirDeg = 0.0;       // direction the wind blows TOWARD: 0 = +X east, 90 = +Y north
  // LGT-09: set when the sim's storm/flood flags decided the day (see Input).
  bool allDay = false;           // no front window: full strength from dawn to dawn
  bool blizzard = false;         // winter sim storm: Snow with blizzard snow and wind, no lightning
  bool flood = false;            // sim flood: steady rain floor, ground soaked (wet = puddles = 1)
};
Season seasonOfDay(int64_t playedDay); // playedDay % 4 (one season per played day, year starts in spring)
DayWeather weatherForDay(const Config& c, uint64_t worldSeed, int64_t playedDay,
                         int forceWeather = -1, int forceSeason = -1);

struct Input {
  uint64_t worldSeed = 1;
  int64_t playedDay = 0;   // FIHDate::DayIndex
  double clockHour = 12.0; // FIHDate::Hour, 0..24 clock face (day starts at dawnClockHour)
  int forceSeason = -1;    // 0..3 to pin the season (shots), -1 = from the day
  int forceWeather = -1;   // Weather value to pin the weather, -1 = rolled
  // LGT-09: the sim owns storms and floods as town history (World::stormUntil /
  // World::floodUntil); pass "is it storming / flooded now" so what players see
  // matches what the town remembers. They replace the rolled weather for the
  // whole day (forceWeather still wins, for shots). A storm in winter is a
  // blizzard; a flood is steady rain on soaked ground; both = storm + flood ground.
  bool simStorm = false;
  bool simFlood = false;
  // LGT-18: seasons lived since the town's founding, with the fraction through the
  // current one (UE: (FIHDate::SimDay + SimDayAlpha) / 91). When >= 0 it drives the
  // season, the weather roll, the night blend and the ground instead of playedDay
  // and the clock: segment = floor(seasonPos) acts as the "day" (season = segment % 4)
  // and the fraction maps onto that day's 24 hours since dawn. The sun still follows
  // clockHour. One played day may then hold all four seasons (Gameplay GPL-14: a
  // played day is a year: spring at dawn, summer by day, autumn at dusk, winter at
  // night). With 91 sim days per played day it gives exactly the old behaviour.
  // < 0 (default) = the old one-season-per-played-day keying.
  double seasonPos = -1.0;
};
// The weather "day" an Input uses: floor(seasonPos) when set, else playedDay.
int64_t weatherDayOf(const Input& in);

struct LightState {
  // Time
  int64_t playedDay = 0;     // the weather day used (Input::seasonPos segment when set)
  double hoursSinceDawn = 0.0; // through that weather day (virtual hours when seasonPos is set)
  Season seasonIndex = Season::Spring;
  double season = 0.0;     // 0..4: integer part = season, fraction = blend to the next (small hours)
  // Sun and moon (unit vectors pointing TO the light, +X east, +Y north, +Z up)
  double sunElevDeg = 0.0, sunAzimuthDeg = 0.0; // azimuth clockwise from north
  double sunDir[3] = {0, 0, 1};
  double sunIntensity = 1.0;  // x noon
  Rgb sunColor;
  double moonDir[3] = {0, 0, 1};
  double moonIntensity = 0.0; // x noon sun
  double moonPhase = 1.0;     // 0 new .. 1 full
  // Sky, atmosphere, fog, exposure
  double skyIntensity = 1.0;  // x noon
  double mieScale = 1.0;
  double cloudCover = 0.0;
  double fogDensity = 0.01;
  Rgb fogColor;
  double exposureBias = 0.0;
  // Night lights
  double nightAlpha = 0.0;
  double streetLights = 0.0;  // 0..1
  Rgb streetLightColor;       // sRGB
  double streetLightCandela = 0.0; // per lamp, now (streetLights x the config's full value)
  double windowLights = 0.0;  // 0..1 (occupied homes only: the sim decides which)
  // Weather (VFX, Audio, NPC life read these)
  Weather weather = Weather::Clear;
  double rain = 0.0, snow = 0.0, fog = 0.0, wind = 0.0, windDirDeg = 0.0, lightning = 0.0;
  // Surfaces (MPC_ITH_World Wet / Snow)
  double wet = 0.0, puddles = 0.0, snowCover = 0.0;
  // Air temperature, degrees C (breath fog below ~7, frost, coats)
  double airTempC = 10.0;
  // LGT-12 grade (post-process shadows/midtones/highlights; neutral = 1)
  Rgb gradeShadowGain{1.0, 1.0, 1.0};
  double gradeShadowSat = 1.0;
  double gradeMidSat = 1.0;
  Rgb gradeHighlightGain{1.0, 1.0, 1.0};
  // LGT-14 volumetric cloud material parameters
  double cloudCoverageParam = -0.2;  // Cloud_GlobalCoverage
  double cloudDensityParam = 0.008;  // Cloud_GlobalDensity
  double cloudAlbedo = 0.98;         // Cloud_AlbedoColor (grey)
  double cloudStorm = 0.0;           // StormClouds 0..1
};

LightState evaluate(const Config& c, const Input& in);

// Clock-face hour (0..24) at which the sun crosses elevDeg in this season,
// rising (morning) or setting; negative when it never does. Shots use it to
// find dawn and dusk per season.
double clockHourAtSunElevation(const Config& c, Season s, double elevDeg, bool rising);
double noonClockHour(const Config& c);

// LGT-01 proof: dawn, noon and dusk in each of the four seasons (12 shots), clear weather.
struct ProofShot {
  std::string name;  // e.g. "lgt01_winter_dawn"
  Season season = Season::Spring;
  double clockHour = 12.0;
  Weather weather = Weather::Clear;
};
std::vector<ProofShot> proofShots(const Config& c);
// LGT-02 proof: one shot each of fog, rain, storm and snow on this run's played
// day, at the middle of the front (in daylight), seasons that suit them.
std::vector<ProofShot> weatherShots(const Config& c, uint64_t worldSeed, int64_t playedDay);

// Deterministic math (only + - * / sqrt floor: same bits on every compiler).
namespace dmath {
double sin(double x);
double cos(double x);
double atan2(double y, double x);
double asin(double x);
double acos(double x);
constexpr double kPi = 3.14159265358979323846;
inline double deg(double rad) { return rad * (180.0 / kPi); }
inline double rad(double deg) { return deg * (kPi / 180.0); }
} // namespace dmath

} // namespace ihl
