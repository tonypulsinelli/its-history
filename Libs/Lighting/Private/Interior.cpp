// Indoor light (LGT-08): defaults, Data/Lighting/interior.json round trip, and
// the per-room model. See Interior.h.
#include "ItsHistoryLighting/Interior.h"
#include "Json.h"

#include <cmath>

namespace ihl {

namespace {

// ---------------------------------------------------------------- helpers

double clamp01(double x) { return x < 0.0 ? 0.0 : (x > 1.0 ? 1.0 : x); }
double clampd(double x, double lo, double hi) { return x < lo ? lo : (x > hi ? hi : x); }
double lerp(double a, double b, double t) { return a + (b - a) * t; }
double smoothstep(double e0, double e1, double x) {
  if (e0 == e1) return x < e0 ? 0.0 : 1.0;
  const double t = clamp01((x - e0) / (e1 - e0));
  return t * t * (3.0 - 2.0 * t);
}
Rgb scale(const Rgb& a, double k) { return {a.r * k, a.g * k, a.b * k}; }
Rgb add(const Rgb& a, const Rgb& b) { return {a.r + b.r, a.g + b.g, a.b + b.b}; }
// Weighted mix of colours; white when nothing contributes.
Rgb normalised(const Rgb& sum, double weight) {
  if (weight <= 0.0) return Rgb{};
  const Rgb c = scale(sum, 1.0 / weight);
  return {clamp01(c.r), clamp01(c.g), clamp01(c.b)};
}
double wrap24(double h) { return h - 24.0 * std::floor(h / 24.0); }

// log2 with + - * / only: exponent by halving, mantissa by the atanh series.
double log2d(double x) {
  if (x <= 0.0) return -1074.0;
  int e = 0;
  while (x >= 2.0) { x *= 0.5; ++e; }
  while (x < 1.0) { x *= 2.0; --e; }
  const double t = (x - 1.0) / (x + 1.0); // <= 1/3
  const double t2 = t * t;
  double s = 0.0, p = t;
  for (int k = 1; k < 60; k += 2) {
    s += p / double(k);
    p *= t2;
  }
  return double(e) + 2.0 * s * 1.4426950408889634; // 1 / ln 2
}

uint64_t mix(uint64_t x) { // splitmix64 finaliser (as Lighting.cpp)
  x += 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}
// Uniform [0,1) per (seed, house, day, salt). Indoor light never uses World::rng.
double houseHash01(uint64_t seed, int32_t house, int64_t day, uint64_t salt) {
  uint64_t h = mix(seed ^ 0x494E54ull); // "INT"
  h = mix(h ^ uint64_t(uint32_t(house)));
  h = mix(h ^ uint64_t(day));
  h = mix(h ^ (salt * 0xA24BAED4963EE407ull));
  return double(h >> 11) * (1.0 / 9007199254740992.0);
}
// Salts. Lamp type is a fixture: it uses day kNoDay so it doesn't change nightly.
constexpr int64_t kNoDay = -0x7FFFFFFFll;
enum : uint64_t { kSaltFluorescent = 1, kSaltFlicker = 2, kSaltFlickerAmount = 3, kSaltHall = 4, kSaltTv = 5 };

// ---------------------------------------------------------------- colours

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

const char* const kRoomNames[size_t(RoomKind::Count)] = {"kitchen",  "living",   "dining",    "bedroom",   "bath",
                                                         "hall",     "basement", "back_room", "workplace", "classroom"};

RoomLightParams room(RoomKind k, double lamp, double fluorescent, double candela) {
  RoomLightParams r;
  r.id = toString(k);
  r.lampLevel = lamp;
  r.fluorescentChance = fluorescent;
  r.candelaMul = candela;
  return r;
}

// Every scalar and colour of InteriorConfig, listed once: dump and load both walk this.
struct Field {
  const char* group;
  const char* name;
  double* num;
  Rgb* color;
};
std::vector<Field> fields(InteriorConfig& c) {
  return {
      {"site", "dawnClockHour", &c.dawnClockHour, nullptr},
      {"daylight", "windowTransmission", &c.windowTransmission, nullptr},
      {"daylight", "skyShare", &c.skyShare, nullptr},
      {"daylight", "sunShare", &c.sunShare, nullptr},
      {"daylight", "skyColor", nullptr, &c.skyColor},
      {"daylight", "sunPatchFullDot", &c.sunPatchFullDot, nullptr},
      {"daylight", "sunPatchMinElevDeg", &c.sunPatchMinElevDeg, nullptr},
      {"daylight", "sunPatchFadeDeg", &c.sunPatchFadeDeg, nullptr},
      {"bounce", "daylight", &c.bounceDaylight, nullptr},
      {"bounce", "lamp", &c.bounceLamp, nullptr},
      {"bounce", "tv", &c.bounceTv, nullptr},
      {"lamps", "onDaylight", &c.lampOnDaylight, nullptr},
      {"lamps", "offDaylight", &c.lampOffDaylight, nullptr},
      {"lamps", "nightFrom", &c.lampNightFrom, nullptr},
      {"lamps", "nightFull", &c.lampNightFull, nullptr},
      {"lamps", "tungstenColor", nullptr, &c.tungstenColor},
      {"lamps", "fluorescentColor", nullptr, &c.fluorescentColor},
      {"lamps", "candela", &c.lampCandela, nullptr},
      {"lamps", "runDownDim", &c.runDownDim, nullptr},
      {"lamps", "flickerChanceRunDown", &c.flickerChanceRunDown, nullptr},
      {"lamps", "hallLeftOnChance", &c.hallLeftOnChance, nullptr},
      {"lamps", "hallLeftOnLevel", &c.hallLeftOnLevel, nullptr},
      {"tv", "chance", &c.tvChance, nullptr},
      {"tv", "startClockHour", &c.tvStartClockHour, nullptr},
      {"tv", "endClockHour", &c.tvEndClockHour, nullptr},
      {"tv", "fadeHours", &c.tvFadeHours, nullptr},
      {"tv", "level", &c.tvLevel, nullptr},
      {"tv", "color", nullptr, &c.tvColor},
      {"window", "fromLamp", &c.windowFromLamp, nullptr},
      {"window", "fromTv", &c.windowFromTv, nullptr},
      {"window", "dayVisible", &c.windowDayVisible, nullptr},
      {"exposure", "lampBrightness", &c.lampBrightness, nullptr},
      {"exposure", "key", &c.exposureKey, nullptr},
      {"exposure", "strength", &c.exposureStrength, nullptr},
      {"exposure", "min", &c.exposureMin, nullptr},
      {"exposure", "max", &c.exposureMax, nullptr},
  };
}

} // namespace

const char* toString(RoomKind k) { return size_t(k) < size_t(RoomKind::Count) ? kRoomNames[size_t(k)] : "?"; }

bool roomKindFromString(const std::string& s, RoomKind& out) {
  for (size_t i = 0; i < size_t(RoomKind::Count); ++i) {
    if (s == kRoomNames[i]) {
      out = RoomKind(i);
      return true;
    }
  }
  // Interiors' finer room ids (rooms.csv / INT-07) light like these kinds.
  static const struct { const char* alias; RoomKind kind; } kAliases[] = {
      {"landing", RoomKind::Hall},          {"back_hall", RoomKind::Hall},     {"corridor", RoomKind::Hall},
      {"washroom", RoomKind::Bath},         {"storeroom", RoomKind::BackRoom}, {"diner_kitchen", RoomKind::Kitchen},
      {"shop", RoomKind::Workplace},        {"diner", RoomKind::Workplace},    {"staff_room", RoomKind::Workplace},
  };
  for (const auto& a : kAliases) {
    if (s == a.alias) {
      out = a.kind;
      return true;
    }
  }
  return false;
}

InteriorConfig defaultInteriorConfig() {
  InteriorConfig c;
  c.skyColor = hex("#C9DBF2");
  c.tungstenColor = hex("#FFC98A");
  c.fluorescentColor = hex("#F2F5FF");
  c.tvColor = hex("#9CC8FF");
  c.rooms = {
      room(RoomKind::Kitchen, 1.00, 0.35, 1.0),  room(RoomKind::Living, 0.85, 0.00, 1.0),
      room(RoomKind::Dining, 0.80, 0.00, 1.0),   room(RoomKind::Bedroom, 0.60, 0.00, 0.7),
      room(RoomKind::Bath, 0.90, 0.30, 0.8),     room(RoomKind::Hall, 0.70, 0.00, 0.7),
      room(RoomKind::Basement, 0.70, 0.50, 0.8), room(RoomKind::BackRoom, 0.65, 0.10, 0.8),
      room(RoomKind::Workplace, 1.00, 0.85, 1.4), room(RoomKind::Classroom, 1.00, 0.90, 1.4),
  };
  return c;
}

// ---------------------------------------------------------------- JSON

std::string dumpInteriorConfig(const InteriorConfig& cIn) {
  InteriorConfig c = cIn;
  const std::vector<Field> fs = fields(c);
  std::string s = "{\n";
  s += "  \"_doc\": " +
       json::quote("Indoor light (Lighting studio, LGT-08). Generated from Libs/Lighting defaults by "
                   "its_history_lighting_interior_proto --dump-interior; edit the C++ defaults or tune here and read it back. "
                   "Intensities are multipliers on the project's noon values, colours are sRGB hex, hours are "
                   "clock-face hours. Lamps, TV and lit windows need someone home (the sim decides); bedtime turns "
                   "lamps off, except a hall light some nights. rooms: one per room kind (Libs/Interiors kind names).") +
       ",\n";
  for (size_t i = 0; i < fs.size();) {
    const char* group = fs[i].group;
    s += std::string("  ") + json::quote(group) + ": {";
    bool first = true;
    for (; i < fs.size() && std::string(fs[i].group) == group; ++i) {
      s += std::string(first ? " " : ", ") + json::quote(fs[i].name) + ": " +
           (fs[i].num ? json::formatNumber(*fs[i].num) : json::quote(toHex(*fs[i].color)));
      first = false;
    }
    s += " },\n";
  }
  s += "  \"rooms\": [\n";
  for (size_t i = 0; i < c.rooms.size(); ++i) {
    const RoomLightParams& r = c.rooms[i];
    s += "    { \"id\": " + json::quote(r.id) + ", \"lampLevel\": " + json::formatNumber(r.lampLevel) +
         ", \"fluorescentChance\": " + json::formatNumber(r.fluorescentChance) +
         ", \"candelaMul\": " + json::formatNumber(r.candelaMul) + " }" + (i + 1 < c.rooms.size() ? ",\n" : "\n");
  }
  s += "  ]\n}\n";
  return s;
}

bool loadInteriorConfig(const std::string& text, InteriorConfig& c, std::string& err) {
  json::Value root;
  if (!json::parse(text, root, err)) return false;
  if (root.type != json::Value::Type::Object) {
    err = "interior.json: top level must be an object";
    return false;
  }
  InteriorConfig out = c;
  for (const Field& f : fields(out)) {
    const json::Value* g = root.get(f.group);
    const json::Value* v = g ? g->get(f.name) : nullptr;
    if (!v) continue;
    if (f.num) {
      if (v->type != json::Value::Type::Number) {
        err = std::string("interior.json: ") + f.group + "." + f.name + " must be a number";
        return false;
      }
      *f.num = v->n;
    } else if (v->type != json::Value::Type::String || !parseHex(v->s, *f.color)) {
      err = std::string("interior.json: bad colour for ") + f.group + "." + f.name + " (want \"#RRGGBB\")";
      return false;
    }
  }
  if (const json::Value* rooms = root.get("rooms")) {
    if (rooms->type != json::Value::Type::Array || rooms->items.size() != size_t(RoomKind::Count)) {
      err = "interior.json: rooms must list every room kind, in order";
      return false;
    }
    out.rooms.resize(size_t(RoomKind::Count));
    for (size_t i = 0; i < rooms->items.size(); ++i) {
      const json::Value& v = rooms->items[i];
      RoomLightParams& r = out.rooms[i];
      const json::Value* id = v.get("id");
      RoomKind k;
      if (!id || id->type != json::Value::Type::String || !roomKindFromString(id->s, k) || size_t(k) != i ||
          id->s != toString(RoomKind(i))) {
        err = "interior.json: rooms[" + std::to_string(i) + "] must be " + toString(RoomKind(i));
        return false;
      }
      r.id = id->s;
      const struct { const char* k; double* v; } nums[] = {
          {"lampLevel", &r.lampLevel}, {"fluorescentChance", &r.fluorescentChance}, {"candelaMul", &r.candelaMul}};
      for (const auto& n : nums) {
        const json::Value* x = v.get(n.k);
        if (x && x->type == json::Value::Type::Number) *n.v = x->n;
      }
    }
  }
  c = out;
  return true;
}

// ---------------------------------------------------------------- model

InteriorLight evaluateInterior(const InteriorConfig& c, const LightState& o, const InteriorInput& in) {
  InteriorLight L;
  const size_t ri = size_t(in.room) < c.rooms.size() ? size_t(in.room) : 0;
  const RoomLightParams room = ri < c.rooms.size() ? c.rooms[ri] : RoomLightParams{};
  const double windowSize = clamp01(in.windowSize);
  const double upkeep = clamp01(in.upkeep);

  // Daylight: the sky through the glass, plus the sun when it faces the window.
  const double az = dmath::rad(in.windowAzimuthDeg);
  const double nx = dmath::sin(az), ny = dmath::cos(az); // +X east, +Y north
  const double facing = nx * o.sunDir[0] + ny * o.sunDir[1];
  const double sunUp = smoothstep(c.sunPatchMinElevDeg, c.sunPatchMinElevDeg + c.sunPatchFadeDeg, o.sunElevDeg);
  const double sunIn = facing > 0.0 ? facing * sunUp * o.sunIntensity : 0.0;
  const double skyPart = windowSize * c.windowTransmission * c.skyShare * o.skyIntensity;
  const double sunPart = windowSize * c.windowTransmission * c.sunShare * sunIn;
  L.daylight = skyPart + sunPart;
  L.daylightColor = normalised(add(scale(c.skyColor, skyPart), scale(o.sunColor, sunPart)), skyPart + sunPart);
  if (windowSize > 0.0 && facing > 0.0)
    L.sunPatch = clamp01(facing / c.sunPatchFullDot) * sunUp * clamp01(o.sunIntensity);

  // Per-house fixtures and tonight's habits.
  L.fluorescent = houseHash01(in.worldSeed, in.houseId, kNoDay, kSaltFluorescent + 16 * ri) < room.fluorescentChance;
  L.lampColor = L.fluorescent ? c.fluorescentColor : c.tungstenColor;
  L.tvColor = c.tvColor;
  const double clock = wrap24(c.dawnClockHour + o.hoursSinceDawn);

  if (in.occupied) {
    // Lamps: on when it's dim inside or night outside; most go off at bedtime.
    double need = 1.0 - smoothstep(c.lampOnDaylight, c.lampOffDaylight, L.daylight);
    const double night = smoothstep(c.lampNightFrom, c.lampNightFull, o.nightAlpha);
    if (night > need) need = night;
    double level = need * room.lampLevel;
    if (in.asleep) {
      const bool hallOn = in.room == RoomKind::Hall &&
                          houseHash01(in.worldSeed, in.houseId, in.playedDay, kSaltHall) < c.hallLeftOnChance;
      level = hallOn ? need * c.hallLeftOnLevel : 0.0;
    }
    level *= lerp(c.runDownDim, 1.0, upkeep);
    L.lamps = clamp01(level);
    if (L.lamps > 0.0 &&
        houseHash01(in.worldSeed, in.houseId, in.playedDay, kSaltFlicker + 16 * ri) <
            c.flickerChanceRunDown * (1.0 - upkeep)) {
      const double amount = houseHash01(in.worldSeed, in.houseId, in.playedDay, kSaltFlickerAmount + 16 * ri);
      L.lampFlicker = lerp(0.3, 1.0, amount);
    }
    L.lampCandela = L.lamps * c.lampCandela * room.candelaMul;

    // TV: living rooms, in the evening, someone awake, on most nights.
    if (in.room == RoomKind::Living && !in.asleep &&
        houseHash01(in.worldSeed, in.houseId, in.playedDay, kSaltTv) < c.tvChance) {
      const double f = c.tvFadeHours > 0.0 ? c.tvFadeHours : 1e-6;
      const double on = clamp01((clock - c.tvStartClockHour) / f) * clamp01((c.tvEndClockHour - clock) / f);
      L.tv = c.tvLevel * on;
    }

    // The window from the street: lamps and TV, plainer by day.
    const double vis = lerp(c.windowDayVisible, 1.0, clamp01(o.nightAlpha));
    const double lampW = L.lamps * c.windowFromLamp, tvW = L.tv * c.windowFromTv;
    L.windowEmissive = clamp01((lampW + tvW) * vis);
    L.windowColor = lampW + tvW > 0.0
                        ? normalised(add(scale(L.lampColor, lampW), scale(c.tvColor, tvW)), lampW + tvW)
                        : L.lampColor;
  } else {
    L.windowColor = L.lampColor;
  }

  // Bounce: a share of everything that lights the room, in its colours
  // (lamps and TV on the daylight scale through lampBrightness).
  const double bd = L.daylight * c.bounceDaylight;
  const double bl = L.lamps * c.lampBrightness * c.bounceLamp;
  const double bt = L.tv * c.lampBrightness * c.bounceTv;
  L.ambient = bd + bl + bt;
  L.ambientColor =
      normalised(add(add(scale(L.daylightColor, bd), scale(L.lampColor, bl)), scale(c.tvColor, bt)), L.ambient);

  // Exposure hint: open up in a lamp-lit room, stop down in a sunny one.
  double bright = L.daylight + L.ambient + L.lamps * c.lampBrightness;
  if (bright < 1e-4) bright = 1e-4;
  L.exposureBias = clampd(log2d(c.exposureKey / bright) * c.exposureStrength, c.exposureMin, c.exposureMax);
  return L;
}

} // namespace ihl
