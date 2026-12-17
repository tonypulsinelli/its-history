#include "ItsHistoryGameplay/Needs.h"

#include <cmath>

namespace ihg {

// NaN-safe: a NaN reads as lo (QA-LF-GPL, Needs.cpp:7).
static double clamp(double v, double lo, double hi) { return !(v >= lo) ? lo : (v > hi ? hi : v); }

void Needs::set(Need n, double v) {
  if (std::isnan(v)) return; // a NaN can't be a need level: keep the old one
  values_[size_t(n)] = clamp(v, 0.0, 1.0);
}

void Needs::tick(const GameplayConfig& cfg, Stage stage, double hours, const ActivityDef* activity,
                 const DrainScale* drain) {
  if (!(hours > 0)) return; // zero, negative or NaN: nothing passes (QA-LF-GPL-3)
  if (hours > kMaxTickHours) hours = kMaxTickHours; // inf or an absurd tick
  // Integrate in steps of at most a quarter hour so a long tick and many short
  // ones agree closely, and band hours are counted at the mood of each step.
  double left = hours;
  while (left > 1e-9) {
    // A very long tick that has settled (no moodlets left, no need moving)
    // can't change any more: count the rest at the current band in one go.
    // Ticks under kSettleAfterHours never take this path, so play is unchanged.
    if (left >= kSettleAfterHours && moodlets_.empty() && settled(cfg, stage, activity, drain)) {
      bandHours_[size_t(band(cfg))] += left;
      break;
    }
    const double h = left < 0.25 ? left : 0.25;
    left -= h;
    bandHours_[size_t(band(cfg))] += h;
    for (int i = 0; i < kNeedCount; ++i) {
      const Need n = Need(i);
      const NeedDef* d = cfg.need(n);
      double decay = d ? d->decayPerHour.at(stage) : 0.0;
      if (drain) decay *= drain->scale[size_t(i)];
      if (activity && activity->sleep && n != Need::Energy) decay *= cfg.mood.sleepDrain;
      const double gain = activity ? activity->delta(n) : 0.0;
      values_[size_t(i)] = clamp(values_[size_t(i)] + (gain - decay) * h, 0.0, 1.0);
    }
    for (ActiveMoodlet& m : moodlets_) m.hoursLeft -= h;
    for (size_t k = moodlets_.size(); k-- > 0;)
      if (!(moodlets_[k].hoursLeft > 0)) moodlets_.erase(moodlets_.begin() + long(k));
  }
}

bool Needs::settled(const GameplayConfig& cfg, Stage stage, const ActivityDef* activity,
                    const DrainScale* drain) const {
  for (int i = 0; i < kNeedCount; ++i) {
    const Need n = Need(i);
    const NeedDef* d = cfg.need(n);
    double decay = d ? d->decayPerHour.at(stage) : 0.0;
    if (drain) decay *= drain->scale[size_t(i)];
    if (activity && activity->sleep && n != Need::Energy) decay *= cfg.mood.sleepDrain;
    const double gain = activity ? activity->delta(n) : 0.0;
    const double rate = gain - decay;
    const double v = values_[size_t(i)];
    if (std::isnan(rate)) { // clamp() pins a NaN step to 0
      if (v > 0.0) return false;
      continue;
    }
    if (rate > 0 && v < 1.0) return false;
    if (rate < 0 && v > 0.0) return false;
  }
  return true;
}

bool Needs::addMoodlet(const GameplayConfig& cfg, const std::string& id) {
  const MoodletDef* d = cfg.moodlet(id);
  if (!d) return false;
  for (ActiveMoodlet& m : moodlets_)
    if (m.id == id) { m.hoursLeft = d->hours; return true; }
  moodlets_.push_back({d->id, d->value, d->hours});
  return true;
}

bool Needs::hasMoodlet(const std::string& id) const {
  for (const ActiveMoodlet& m : moodlets_)
    if (m.id == id) return true;
  return false;
}

double Needs::mood(const GameplayConfig& cfg) const {
  double wsum = 0.0, vsum = 0.0, penalty = 0.0;
  for (int i = 0; i < kNeedCount; ++i) {
    const NeedDef* d = cfg.need(Need(i));
    const double w = d ? d->weight : 1.0;
    wsum += w;
    vsum += w * values_[size_t(i)];
    if (values_[size_t(i)] < cfg.mood.criticalBelow) penalty += cfg.mood.criticalPenalty;
  }
  const double base = wsum > 0 ? (vsum / wsum) * 2.0 - 1.0 : 0.0;
  double lets = 0.0;
  for (const ActiveMoodlet& m : moodlets_) lets += m.value;
  lets = clamp(lets, -cfg.mood.moodletCap, cfg.mood.moodletCap);
  return clamp(base + lets + penalty, -1.0, 1.0);
}

MoodBand bandFor(const MoodConfig& c, double mood) {
  if (mood < c.miserableBelow) return MoodBand::Miserable;
  if (mood < c.lowBelow) return MoodBand::Low;
  if (mood < c.okayBelow) return MoodBand::Okay;
  if (mood < c.goodBelow) return MoodBand::Good;
  return MoodBand::Glowing;
}

double modifierFor(const MoodConfig& c, MoodBand b) {
  switch (b) {
    case MoodBand::Miserable: return c.modMiserable;
    case MoodBand::Low: return c.modLow;
    case MoodBand::Okay: return c.modOkay;
    case MoodBand::Good: return c.modGood;
    case MoodBand::Glowing: return c.modGlowing;
  }
  return 0.0;
}

MoodBand Needs::band(const GameplayConfig& cfg) const { return bandFor(cfg.mood, mood(cfg)); }
double Needs::modifier(const GameplayConfig& cfg) const { return modifierFor(cfg.mood, band(cfg)); }

bool Needs::critical(const GameplayConfig& cfg, Need n) const {
  return values_[size_t(n)] < cfg.mood.criticalBelow;
}

Need Needs::mostUrgent(const GameplayConfig& cfg) const {
  Need best = Need::Hunger;
  double bestScore = -1.0;
  for (int i = 0; i < kNeedCount; ++i) {
    const NeedDef* d = cfg.need(Need(i));
    const double w = d ? d->weight : 1.0;
    const double gap = 1.0 - values_[size_t(i)];
    const double score = gap * gap * w;
    if (score > bestScore) { bestScore = score; best = Need(i); } // ties: first in Need order
  }
  return best;
}

double Needs::miserableShare() const {
  double total = 0.0;
  for (double h : bandHours_) total += h;
  return total > 0 ? bandHours_[size_t(MoodBand::Miserable)] / total : 0.0;
}

} // namespace ihg
