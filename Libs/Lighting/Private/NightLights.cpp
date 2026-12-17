// Night lights (LGT-06): street lamps and houses seen from the street. See NightLights.h.
#include "ItsHistoryLighting/NightLights.h"
#include "Json.h"

#include <cmath>
#include <vector>

namespace ihl {

namespace {

double nlClamp01(double x) { return x < 0.0 ? 0.0 : (x > 1.0 ? 1.0 : x); }
double nlLerp(double a, double b, double t) { return a + (b - a) * t; }
double nlSmooth(double e0, double e1, double x) {
  if (e0 == e1) return x < e0 ? 0.0 : 1.0;
  const double t = nlClamp01((x - e0) / (e1 - e0));
  return t * t * (3.0 - 2.0 * t);
}
Rgb nlMix(const Rgb& a, const Rgb& b, double t) { return {nlLerp(a.r, b.r, t), nlLerp(a.g, b.g, t), nlLerp(a.b, b.b, t)}; }

uint64_t nlMix64(uint64_t x) { // splitmix64 finaliser (as Lighting.cpp)
  x += 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}
// Uniform [0,1) per (seed, kind, id, day, salt). Night lights never use World::rng.
double nlHash01(uint64_t seed, uint64_t kind, int32_t id, int64_t day, uint64_t salt) {
  uint64_t h = nlMix64(seed ^ kind);
  h = nlMix64(h ^ uint64_t(uint32_t(id)));
  h = nlMix64(h ^ uint64_t(day));
  h = nlMix64(h ^ (salt * 0xA24BAED4963EE407ull));
  return double(h >> 11) * (1.0 / 9007199254740992.0);
}
constexpr uint64_t kLamp = 0x4C414D50ull;  // "LAMP"
constexpr uint64_t kHouse = 0x484F5553ull; // "HOUS"
constexpr int64_t kNoDay = -0x7FFFFFFFll;  // fixtures (photocell, bulb type) don't change nightly
enum : uint64_t {
  kSaltPhotocell = 1, kSaltDead = 2, kSaltCycling = 3, kSaltPeriod = 4,
  kSaltShare = 11, kSaltPorch = 12, kSaltPorchBed = 13, kSaltBug = 14, kSaltPorchDead = 15, kSaltWindow = 16,
};

int nlHexDigit(char ch) {
  if (ch >= '0' && ch <= '9') return ch - '0';
  if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
  if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
  return -1;
}
bool nlParseHex(const std::string& s, Rgb& out) {
  if (s.size() != 7 || s[0] != '#') return false;
  int v[6];
  for (int i = 0; i < 6; ++i) {
    v[i] = nlHexDigit(s[size_t(i) + 1]);
    if (v[i] < 0) return false;
  }
  out.r = double(v[0] * 16 + v[1]) / 255.0;
  out.g = double(v[2] * 16 + v[3]) / 255.0;
  out.b = double(v[4] * 16 + v[5]) / 255.0;
  return true;
}
Rgb nlHex(const char* s) {
  Rgb c;
  nlParseHex(s, c);
  return c;
}
std::string nlToHex(const Rgb& c) {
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

// Every scalar and colour of NightLightConfig, listed once: dump and load both walk this.
struct NlField {
  const char* group;
  const char* name;
  double* num;
  Rgb* color;
};
std::vector<NlField> nlFields(NightLightConfig& c) {
  return {
      {"streetLamps", "photocellMin", &c.photocellMin, nullptr},
      {"streetLamps", "photocellMax", &c.photocellMax, nullptr},
      {"streetLamps", "warmupSpan", &c.warmupSpan, nullptr},
      {"streetLamps", "strikeLevel", &c.strikeLevel, nullptr},
      {"streetLamps", "strikeColor", nullptr, &c.strikeColor},
      {"streetLamps", "deadChanceRunDown", &c.deadChanceRunDown, nullptr},
      {"streetLamps", "cyclingChanceRunDown", &c.cyclingChanceRunDown, nullptr},
      {"streetLamps", "repairDays", &c.repairDays, nullptr},
      {"streetLamps", "cyclePeriodMin", &c.cyclePeriodMin, nullptr},
      {"streetLamps", "cyclePeriodMax", &c.cyclePeriodMax, nullptr},
      {"streetLamps", "globeOffGlow", &c.globeOffGlow, nullptr},
      {"houses", "litShareAwakeMin", &c.litShareAwakeMin, nullptr},
      {"houses", "litShareAwakeMax", &c.litShareAwakeMax, nullptr},
      {"houses", "litShareAsleep", &c.litShareAsleep, nullptr},
      {"porch", "homeChance", &c.porchHomeChance, nullptr},
      {"porch", "awayChance", &c.porchAwayChance, nullptr},
      {"porch", "offAfterBed", &c.porchOffAfterBed, nullptr},
      {"porch", "bugBulbChance", &c.bugBulbChance, nullptr},
      {"porch", "color", nullptr, &c.porchColor},
      {"porch", "bugBulbColor", nullptr, &c.bugBulbColor},
      {"porch", "candela", &c.porchCandela, nullptr},
      {"porch", "runDownDead", &c.porchRunDownDead, nullptr},
  };
}

} // namespace

NightLightConfig defaultNightLightConfig() {
  NightLightConfig c;
  c.strikeColor = nlHex("#FF5E5E");
  c.porchColor = nlHex("#FFD49A");
  c.bugBulbColor = nlHex("#FFD84A");
  return c;
}

std::string dumpNightLightConfig(const NightLightConfig& cIn) {
  NightLightConfig c = cIn;
  std::string s = "{\n";
  s += "  \"_doc\": " +
       json::quote("Night lights (Lighting studio, LGT-06). Generated from Libs/Lighting defaults by "
                   "its_history_nightlights_proto --dump-config; edit the C++ defaults or tune here and read it "
                   "back. streetLamps: each lamp's photocell switches it on when LightState.streetLights passes "
                   "a threshold in [photocellMin, photocellMax]; in the evening it strikes at strikeLevel in "
                   "strikeColor and warms to full sodium over warmupSpan. Run-down streets have dead and "
                   "cycling lamps (chances at upkeep 0), held for repairDays. houses: share of windows lit. "
                   "porch: per house and night chances, colours sRGB.") +
       ",\n";
  std::string group;
  bool first = true;
  for (const NlField& f : nlFields(c)) {
    if (group != f.group) {
      if (!group.empty()) s += " },\n";
      s += "  " + json::quote(f.group) + ": {";
      group = f.group;
      first = true;
    }
    s += std::string(first ? " " : ", ") + json::quote(f.name) + ": " +
         (f.num ? json::formatNumber(*f.num) : json::quote(nlToHex(*f.color)));
    first = false;
  }
  s += " }\n}\n";
  return s;
}

bool loadNightLightConfig(const std::string& text, NightLightConfig& out, std::string& err) {
  json::Value root;
  if (!json::parse(text, root, err)) return false;
  if (root.type != json::Value::Type::Object) {
    err = "nightlights.json: top level must be an object";
    return false;
  }
  NightLightConfig c = out;
  for (const NlField& f : nlFields(c)) {
    const json::Value* g = root.get(f.group);
    const json::Value* x = g ? g->get(f.name) : nullptr;
    if (!x) continue;
    if (f.num) {
      if (x->type != json::Value::Type::Number) {
        err = std::string("nightlights.json: ") + f.group + "." + f.name + " must be a number";
        return false;
      }
      *f.num = x->n;
    } else if (x->type != json::Value::Type::String || !nlParseHex(x->s, *f.color)) {
      err = std::string("nightlights.json: bad colour for ") + f.group + "." + f.name + " (want \"#RRGGBB\")";
      return false;
    }
  }
  if (c.photocellMax < c.photocellMin || c.cyclePeriodMax < c.cyclePeriodMin || c.litShareAwakeMax < c.litShareAwakeMin) {
    err = "nightlights.json: a Max is below its Min";
    return false;
  }
  if (c.repairDays < 1.0) {
    err = "nightlights.json: streetLamps.repairDays must be at least 1";
    return false;
  }
  out = c;
  return true;
}

StreetLamp evaluateStreetLamp(const NightLightConfig& c, const Config& light, const LightState& outdoor,
                              const StreetLampInput& in) {
  StreetLamp o;
  o.color = outdoor.streetLightColor;
  const double upkeep = nlClamp01(in.upkeep);
  // Breakage holds for repairDays, then the council gets round to it (or not).
  const int64_t spell = int64_t(std::floor(double(in.playedDay) / c.repairDays));
  const double runDown = 1.0 - upkeep;
  o.dead = nlHash01(in.worldSeed, kLamp, in.lampId, spell, kSaltDead) < c.deadChanceRunDown * runDown;
  o.cycling = !o.dead && nlHash01(in.worldSeed, kLamp, in.lampId, spell, kSaltCycling) < c.cyclingChanceRunDown * runDown;
  if (o.cycling) {
    o.cyclePeriodSec = nlLerp(c.cyclePeriodMin, c.cyclePeriodMax, nlHash01(in.worldSeed, kLamp, in.lampId, spell, kSaltPeriod));
  }
  o.globe = c.globeOffGlow;
  if (o.dead) return o;

  const double threshold =
      nlLerp(c.photocellMin, c.photocellMax, nlHash01(in.worldSeed, kLamp, in.lampId, kNoDay, kSaltPhotocell));
  if (outdoor.streetLights < threshold || outdoor.streetLights <= 0.0) return o;
  // Evening (sun in the west half of the sky, azimuth 180..360): the arc strikes and warms up.
  // Morning: a warm lamp just goes out when its photocell sees enough light.
  const bool evening = outdoor.sunAzimuthDeg >= 180.0;
  const double warm = evening ? nlSmooth(threshold, threshold + c.warmupSpan, outdoor.streetLights) : 1.0;
  o.level = nlLerp(c.strikeLevel, 1.0, warm);
  o.color = nlMix(c.strikeColor, outdoor.streetLightColor, warm);
  o.candela = light.streetLightCandela * o.level;
  o.globe = o.level > c.globeOffGlow ? o.level : c.globeOffGlow;
  return o;
}

HouseWindows evaluateHouseWindows(const NightLightConfig& c, const InteriorConfig& interior,
                                  const LightState& outdoor, const HouseWindowsInput& in) {
  HouseWindows o;
  o.color = Rgb{};
  o.porchColor = c.porchColor;
  const double upkeep = nlClamp01(in.upkeep);

  // The front room (living) when awake; the hall (left on, or not) when asleep.
  InteriorInput r;
  r.room = in.asleep ? RoomKind::Hall : RoomKind::Living;
  r.occupied = in.occupied;
  r.asleep = in.asleep;
  r.windowAzimuthDeg = in.frontAzimuthDeg;
  r.windowSize = 0.5;
  r.upkeep = upkeep;
  r.worldSeed = in.worldSeed;
  r.playedDay = in.playedDay;
  r.houseId = in.houseId;
  const InteriorLight room = evaluateInterior(interior, outdoor, r);
  if (room.windowEmissive > 0.0) {
    o.emissive = room.windowEmissive;
    o.color = room.windowColor;
    o.flicker = room.lampFlicker;
    o.tv = room.lamps + room.tv > 0.0 ? room.tv / (room.lamps + room.tv) : 0.0;
    o.litShare = in.asleep ? c.litShareAsleep
                           : nlLerp(c.litShareAwakeMin, c.litShareAwakeMax,
                                    nlHash01(in.worldSeed, kHouse, in.houseId, in.playedDay, kSaltShare));
  }

  // Porch: on with the street lamps' darkness ramp, left on for whoever is out.
  const double dark = nlSmooth(interior.lampNightFrom, interior.lampNightFull, outdoor.nightAlpha);
  if (dark > 0.0) {
    const double chance = in.occupied ? c.porchHomeChance : c.porchAwayChance;
    bool on = nlHash01(in.worldSeed, kHouse, in.houseId, in.playedDay, kSaltPorch) < chance;
    if (on && in.occupied && in.asleep) {
      on = nlHash01(in.worldSeed, kHouse, in.houseId, in.playedDay, kSaltPorchBed) >= c.porchOffAfterBed;
    }
    // A burnt-out bulb stays out as long as a broken street lamp (repairDays).
    const int64_t spell = int64_t(std::floor(double(in.playedDay) / c.repairDays));
    if (on && nlHash01(in.worldSeed, kHouse, in.houseId, spell, kSaltPorchDead) < c.porchRunDownDead * (1.0 - upkeep)) {
      on = false;
    }
    if (on) {
      o.porch = dark;
      o.porchCandela = c.porchCandela * dark;
    }
  }
  if (nlHash01(in.worldSeed, kHouse, in.houseId, kNoDay, kSaltBug) < c.bugBulbChance) o.porchColor = c.bugBulbColor;
  return o;
}

bool windowLit(const HouseWindows& w, uint64_t worldSeed, int32_t houseId, int64_t playedDay, int32_t windowIndex) {
  if (w.litShare <= 0.0 || w.emissive <= 0.0) return false;
  // Rank this window among the house's tonight: a fixed per-night order, so a
  // rising share only ever adds windows.
  const double rank = nlHash01(worldSeed ^ uint64_t(uint32_t(windowIndex)) * 0x9E3779B97F4A7C15ull, kHouse, houseId,
                               playedDay, kSaltWindow);
  return rank < w.litShare;
}

} // namespace ihl
