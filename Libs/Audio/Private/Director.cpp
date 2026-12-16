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
  m.thrivingDay = street * kept * day;
  m.thrivingNight = street * kept * nite;
  m.decayedDay = street * worn * day;
  m.decayedNight = street * worn * nite;
  return m;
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

} // namespace iha
