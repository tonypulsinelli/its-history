#include "ItsHistoryAudio/Director.h"

#include <cmath>

namespace iha {
namespace {

// NaN counts as 0.
double clamp01(double x) { return x > 0.0 ? (x < 1.0 ? x : 1.0) : 0.0; }

double smoothstep(double e0, double e1, double x) {
  const double t = clamp01((x - e0) / (e1 - e0));
  return t * t * (3.0 - 2.0 * t);
}

// Equal-power pair for a 0..1 crossfade position (sqrt is exact in IEEE).
double powerA(double x) { return std::sqrt(clamp01(1.0 - x)); }
double powerB(double x) { return std::sqrt(clamp01(x)); }

char lower(char c) { return (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c; }

bool equalsNoCase(const char* a, const char* b) {
  for (; *a && *b; ++a, ++b)
    if (lower(*a) != lower(*b)) return false;
  return *a == *b;
}

} // namespace

double nightAmount(double hour) {
  if (!std::isfinite(hour)) return 0.0; // a broken clock reads as day
  double h = std::fmod(hour, 24.0);
  if (h < 0) h += 24.0;
  if (h < 12.0) return 1.0 - smoothstep(5.0, 7.0, h); // dawn
  return smoothstep(19.0, 21.0, h);                    // dusk
}

double decayMix(double townUpkeep, int population) {
  if (!std::isfinite(townUpkeep)) townUpkeep = 1.0; // unknown upkeep reads as kept
  // Same 100..5 ramp the per-building layers use (decayAmountForCondition).
  const double worn = clamp01((100.0 - clamp01(townUpkeep) * 100.0) / 95.0);
  // The street empties below ~150 people and is a ghost town by 35.
  const double empty = 1.0 - smoothstep(35.0, 150.0, double(population));
  return worn > empty ? worn : empty;
}

BedMix bedMix(const DirectorInput& in) {
  BedMix m;
  double music = 0, street = 0, skip = 0;
  switch (in.phase) {
    case Phase::Living:   music = in.paused ? 0.6 : 1.0; street = 1.0; break;
    case Phase::Dying:    music = 0.0; street = 0.5; break;
    case Phase::TimeSkip: skip = 1.0; break;
    case Phase::Reborn:   music = 0.0; street = 1.0; break;
    case Phase::Boot:
    case Phase::Ended:    break;
  }
  const double night = nightAmount(in.hour);
  const double decay = decayMix(in.townUpkeep, in.population);
  const double day = powerA(night), nite = powerB(night);
  const double kept = powerA(decay), worn = powerB(decay);
  m.stageMusic = music;
  m.timeSkipMusic = skip;
  // Weather plays wherever the street does, and quiets the street.
  const WeatherMix wx = weatherMix(in.weather);
  // Inside, the outdoor weather beds give way (equal power) to the house's own:
  // the roof and window take the rain, the walls the wind. Drips and the snow
  // hush carry on faintly through the glass.
  const double in01 = clamp01(in.indoors);
  const double out = powerA(in01), ins = powerB(in01);
  m.rainLight = street * wx.rainLight * out;
  m.rainHeavy = street * wx.rainHeavy * out;
  m.wind = street * wx.wind * out;
  m.drips = street * wx.drips * (1.0 - 0.7 * in01);
  m.snow = street * wx.snow * (1.0 - 0.5 * in01);
  // Rain on the roof: louder the harder it rains (light rain is a patter).
  m.rainRoof = street * ins * (wx.rainLight + wx.rainHeavy > 0.0 ? 0.55 * wx.rainLight + wx.rainHeavy : 0.0);
  if (m.rainRoof > street) m.rainRoof = street;
  m.windHouse = street * ins * wx.wind;
  street *= wx.streetDuck * indoorStreetGain(in01);
  m.thrivingDay = street * kept * day;
  m.thrivingNight = street * kept * nite;
  m.decayedDay = street * worn * day;
  m.decayedNight = street * worn * nite;
  return m;
}

double indoorStreetGain(double indoors) {
  return 1.0 - (1.0 - kIndoorStreet) * clamp01(indoors);
}

double approach(double current, double target, double dtSeconds, double seconds) {
  if (!std::isfinite(target)) return std::isfinite(current) ? current : 0.0;
  if (!std::isfinite(current)) return target;
  if (!std::isfinite(dtSeconds) || !std::isfinite(seconds)) return current;
  if (seconds <= 0 || dtSeconds <= 0) return seconds <= 0 ? target : current;
  const double step = dtSeconds / seconds;
  if (target > current) return current + step >= target ? target : current + step;
  return current - step <= target ? target : current - step;
}

const char* surfaceName(Surface s) {
  switch (s) {
    case Surface::Grass: return "Grass";
    case Surface::Concrete: return "Concrete";
    case Surface::Wood: return "Wood";
    case Surface::Gravel: return "Gravel";
    case Surface::Count: break;
  }
  return "Concrete";
}

Surface surfaceFromName(const char* name) {
  if (!name) return Surface::Concrete;
  if ((name[0] == 'P' || name[0] == 'p') && (name[1] == 'M' || name[1] == 'm') && name[2] == '_') name += 3;
  static const struct { const char* name; Surface s; } kMap[] = {
    {"grass", Surface::Grass}, {"lawn", Surface::Grass}, {"dirt", Surface::Grass},
    {"mud", Surface::Grass}, {"soil", Surface::Grass}, {"leaves", Surface::Grass},
    {"concrete", Surface::Concrete}, {"asphalt", Surface::Concrete}, {"stone", Surface::Concrete},
    {"tile", Surface::Concrete}, {"brick", Surface::Concrete}, {"pavement", Surface::Concrete},
    {"wood", Surface::Wood}, {"floor", Surface::Wood}, {"planks", Surface::Wood},
    {"deck", Surface::Wood}, {"carpet", Surface::Wood},
    {"gravel", Surface::Gravel}, {"sand", Surface::Gravel},
  };
  for (const auto& e : kMap)
    if (equalsNoCase(name, e.name)) return e.s;
  return Surface::Concrete;
}

void FootstepPicker::reseed(uint32_t seed) {
  state_ = seed ? seed : 1u;
  last_.fill(0);
}

int FootstepPicker::next(Surface s) {
  const size_t i = s < Surface::Count ? size_t(s) : size_t(Surface::Concrete);
  // xorshift32
  state_ ^= state_ << 13;
  state_ ^= state_ >> 17;
  state_ ^= state_ << 5;
  const int prev = last_[i];
  int pick;
  if (prev == 0) {
    pick = 1 + int(state_ % uint32_t(kFootstepVariations));
  } else {
    // One of the other three, so the same step never plays twice in a row.
    const int offset = 1 + int(state_ % uint32_t(kFootstepVariations - 1));
    pick = 1 + (prev - 1 + offset) % kFootstepVariations;
  }
  last_[i] = pick;
  return pick;
}

WeatherMix weatherMix(const WeatherInput& in) {
  WeatherMix m;
  const double rain = clamp01(in.rain), snow = clamp01(in.snow), wind = clamp01(in.wind);
  const double wet = clamp01(in.wet);
  // Light rain fades in first, heavy rain takes over above ~0.45 (equal power).
  const double heavy = smoothstep(0.35, 0.75, rain);
  const double present = smoothstep(0.02, 0.2, rain);
  m.rainLight = present * powerA(heavy);
  m.rainHeavy = present * powerB(heavy);
  // Wind is audible from a breeze up; rain masks a little of it.
  m.wind = smoothstep(0.15, 0.9, wind) * (1.0 - 0.3 * heavy);
  // Drips: the street is still wet but the rain has stopped (or nearly).
  m.drips = smoothstep(0.1, 0.5, wet) * (1.0 - present);
  m.snow = smoothstep(0.05, 0.4, snow);
  // People go in when it pours or snows; never below 35% so the town lives.
  double duck = 1.0 - 0.55 * rain - 0.35 * m.snow - 0.15 * smoothstep(0.6, 1.0, wind);
  m.streetDuck = duck < 0.35 ? 0.35 : duck;
  return m;
}

Thunder thunderForStrike(uint32_t seed, int strike, double lightning) {
  // splitmix-style hash of (seed, strike): presentation only, never World::rng.
  uint64_t z = (uint64_t(seed) << 32) ^ uint64_t(uint32_t(strike)) ^ 0x9E3779B97F4A7C15ull;
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  z ^= z >> 31;
  const double u = double(z >> 11) * (1.0 / 9007199254740992.0); // 0..1
  // Stronger storms put strikes closer: distance 300 m .. 4 km.
  const double storm = clamp01(lightning);
  const double km = 0.3 + 3.7 * u * (1.0 - 0.5 * storm);
  Thunder t;
  t.isNear = km < 1.2;
  t.variation = 1 + int((z >> 7) & 1u);
  t.delaySeconds = km * 1000.0 / 343.0;
  t.gain = t.isNear ? 1.0 : (1.0 - 0.12 * (km - 1.2)); // ~0.66 at 4 km
  return t;
}

VehicleFamily vehicleFamilyFromName(const char* name) {
  if (!name) return VehicleFamily::Unknown;
  if ((name[0] == 'V' || name[0] == 'v') && (name[1] == 'E' || name[1] == 'e') &&
      (name[2] == 'H' || name[2] == 'h') && name[3] == '_')
    name += 4;
  static const struct { const char* name; VehicleFamily f; } kMap[] = {
    {"Car80s", VehicleFamily::Car80s}, {"Car90s", VehicleFamily::Car90s},
    {"CarModern", VehicleFamily::CarModern}, {"EV", VehicleFamily::EV},
    {"Truck", VehicleFamily::Truck}, {"Bus", VehicleFamily::Bus}, {"Bike", VehicleFamily::Bike},
  };
  for (const auto& e : kMap)
    if (equalsNoCase(name, e.name)) return e.f;
  return VehicleFamily::Unknown;
}

const char* vehicleFamilyName(VehicleFamily f) {
  switch (f) {
    case VehicleFamily::Car80s: return "Car80s";
    case VehicleFamily::Car90s: return "Car90s";
    case VehicleFamily::CarModern: return "CarModern";
    case VehicleFamily::EV: return "EV";
    case VehicleFamily::Truck: return "Truck";
    case VehicleFamily::Bus: return "Bus";
    case VehicleFamily::Bike: return "Bike";
    case VehicleFamily::Unknown: break;
  }
  return "";
}

const char* vehicleIdleEvent(VehicleFamily f) {
  switch (f) {
    case VehicleFamily::Car80s: return "VEH_Car80s_Idle";
    case VehicleFamily::Car90s: return "VEH_Car90s_Idle";
    case VehicleFamily::CarModern: return "VEH_CarModern_Idle";
    case VehicleFamily::Truck: return "VEH_Truck_Idle";
    case VehicleFamily::Bus: return "VEH_Bus_Idle";
    default: return "";
  }
}

const char* vehicleDriveEvent(VehicleFamily f) {
  switch (f) {
    case VehicleFamily::Car80s: return "VEH_Car80s_Drive";
    case VehicleFamily::Car90s: return "VEH_Car90s_Drive";
    case VehicleFamily::CarModern: return "VEH_CarModern_Drive";
    case VehicleFamily::EV: return "VEH_EV_Drive";
    case VehicleFamily::Truck: return "VEH_Truck_Drive";
    case VehicleFamily::Bus: return "VEH_Bus_Drive";
    case VehicleFamily::Bike: return "VEH_Bike_Freewheel";
    default: return "";
  }
}

const char* vehicleHornEvent(VehicleFamily f) {
  switch (f) {
    case VehicleFamily::Car80s: case VehicleFamily::Car90s: case VehicleFamily::Truck: return "VEH_Horn_Old";
    case VehicleFamily::CarModern: case VehicleFamily::EV: return "VEH_Horn_Modern";
    case VehicleFamily::Bus: return "VEH_Horn_Bus";
    case VehicleFamily::Bike: return "VEH_Bike_Bell";
    default: return "";
  }
}

VehicleVoice vehicleVoice(VehicleFamily f, double speedMps, bool braking, VehicleMode mode, double wear01) {
  VehicleVoice v;
  if (mode == VehicleMode::Parked || f == VehicleFamily::Unknown) return v;
  const double speed = std::isfinite(speedMps) && speedMps > 0 ? speedMps : 0.0;
  const double moving = smoothstep(1.0, 6.0, speed);
  const bool hasIdle = vehicleIdleEvent(f)[0] != 0;
  if (f == VehicleFamily::Bike) {
    // A bike only ticks while it rolls.
    v.drive = smoothstep(0.3, 2.0, speed);
    v.pitch = 0.7 + 0.6 * smoothstep(0.0, 8.0, speed);
    return v;
  }
  v.idle = hasIdle ? powerA(moving) : 0.0;
  v.drive = hasIdle ? powerB(moving) : smoothstep(0.5, 4.0, speed); // EV: tyres and whine only when moving
  double pitch = 0.8 + speed / 25.0;
  v.pitch = pitch > 1.6 ? 1.6 : pitch;
  const double wear = clamp01(wear01);
  const double busy = (braking || mode == VehicleMode::Pulling) ? 1.25 : 1.0;
  const double r = wear * busy * (0.5 + 0.5 * moving);
  v.rattle = r > 1.0 ? 1.0 : r;
  return v;
}

SkipAction skipCueAction(const char* cue) {
  if (!cue) return SkipAction::None;
  static const struct { const char* name; SkipAction a; } kMap[] = {
    {"skip.lift", SkipAction::Lift}, {"skip.years", SkipAction::StartYears},
    {"skip.bell", SkipAction::Bell}, {"skip.title", SkipAction::Title},
    {"skip.descend", SkipAction::Descend}, {"skip.land", SkipAction::Land},
    {"skip.loop", SkipAction::Loop},
  };
  for (const auto& e : kMap)
    if (equalsNoCase(cue, e.name)) return e.a;
  return SkipAction::None;
}

double bellPitch(int strike) {
  static const double kPitch[4] = {1.0, 0.97, 1.02, 0.985};
  const int i = strike < 0 ? 0 : strike % 4;
  return kPitch[i];
}

namespace {
bool startsWithNoCase(const char* s, const char* prefix) {
  for (; *prefix; ++s, ++prefix)
    if (lower(*s) != lower(*prefix)) return false;
  return true;
}
} // namespace

SceneAction sceneCueAction(const char* cue) {
  if (!cue) return SceneAction::None;
  static const struct { const char* name; SceneAction a; } kMap[] = {
    {"death.settle", SceneAction::DeathSettle}, {"death.music_stop", SceneAction::MusicStop},
    {"death.silence", SceneAction::Silence}, {"death.release", SceneAction::Release},
    {"birth.motif", SceneAction::BirthMotif}, {"birth.breath", SceneAction::Breath},
    {"birth.face", SceneAction::Face}, {"birth.echo", SceneAction::Echo},
    {"birth.handoff", SceneAction::Handoff},
    {"milestone.in", SceneAction::MilestoneIn}, {"milestone.out", SceneAction::MilestoneOut},
  };
  for (const auto& e : kMap)
    if (equalsNoCase(cue, e.name)) return e.a;
  if (startsWithNoCase(cue, "milestone.") && cue[10]) return SceneAction::MilestoneCue;
  return SceneAction::None;
}

DeathKind deathKindFromSceneArg(int arg) {
  switch (arg) {
    case 0: return DeathKind::None;
    case 1: return DeathKind::Illness;
    case 2: return DeathKind::OldAge;
    case 3: return DeathKind::Childbirth;
    case 4: return DeathKind::Accident;
    case 5: return DeathKind::Violence;
    default: return DeathKind::Other; // 6 = suicide: the neutral tail
  }
}

const char* birthMotifEvent(DeathKind previousDeath, bool loop) {
  if (loop) return "SCN_Birth_Loop";
  switch (previousDeath) {
    case DeathKind::OldAge: return "SCN_Birth_OldAge";
    case DeathKind::Illness: return "SCN_Birth_Illness";
    case DeathKind::Accident: return "SCN_Birth_Accident";
    case DeathKind::Violence: return "SCN_Birth_Violence";
    case DeathKind::Childbirth: return "SCN_Birth_Childbirth";
    case DeathKind::None:
    case DeathKind::Other:
    default: return "SCN_Birth_None";
  }
}

double motifPitchForLife(int lifeIndex) {
  // 2^(n/12) for n = -5..6, the only offsets tonicForLife can give from life 0.
  static const double kRatio[12] = {
    0.7491535384383408, 0.7937005259840998, 0.8408964152537145, 0.8908987181403393,
    0.9438743126816935, 1.0, 1.0594630943592953, 1.122462048309373,
    1.189207115002721, 1.2599210498948732, 1.3348398541700344, 1.4142135623730951,
  };
  const int n = tonicForLife(lifeIndex) - tonicForLife(0);
  const int i = n + 5;
  return (i >= 0 && i < 12) ? kRatio[i] : 1.0;
}

double facePitch(int faceIndex) {
  static const double kPitch[3] = {1.0, 1.125, 1.25};
  const int i = faceIndex < 0 ? 0 : faceIndex % 3;
  return kPitch[i];
}

const char* milestoneEvent(const char* cue) {
  if (!cue) return "Milestone.Tender";
  if (startsWithNoCase(cue, "milestone.")) cue += 10;
  static const struct { const char* name; const char* ev; } kMap[] = {
    {"school_bell", "Milestone.SchoolBell"},
    {"coming_of_age", "Milestone.Proud"}, {"graduated", "Milestone.Proud"},
    {"first_job", "Milestone.Proud"}, {"promoted", "Milestone.Proud"},
    {"retirement", "Milestone.Proud"},
    {"loss", "Milestone.Sorrow"}, {"deathbed", "Milestone.Sorrow"},
    {"omen", "Milestone.Echo"}, {"all_omens", "Milestone.Echo"},
    {"recognize_grave", "Milestone.Echo"}, {"recognize_home", "Milestone.Echo"},
    {"recognize_face", "Milestone.Echo"}, {"recognize_words", "Milestone.Echo"},
  };
  for (const auto& e : kMap)
    if (equalsNoCase(cue, e.name)) return e.ev;
  return "Milestone.Tender";
}

SceneDuck sceneDuckAfter(SceneAction a, SceneDuck d) {
  switch (a) {
    case SceneAction::MusicStop: d.music = 0.0; break;
    case SceneAction::Silence: d.music = 0.0; d.street = 0.0; break;
    case SceneAction::Handoff: d.music = 1.0; d.street = 1.0; break;
    case SceneAction::MilestoneIn: d.music = kMilestoneMusic; d.street = kMilestoneStreet; break;
    case SceneAction::MilestoneOut: d.music = 1.0; d.street = 1.0; break;
    default: break;
  }
  return d;
}

} // namespace iha
