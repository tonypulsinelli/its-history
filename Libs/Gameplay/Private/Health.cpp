#include "ItsHistoryGameplay/Health.h"

#include "ItsHistoryGameplay/Rng.h"

#include <cmath>

namespace ihg {

// The sim's death chance as the card shows it: 0..1. A NaN chance can't be
// trusted, so it shows (and is refused) as certain.
static double shownChance(double p) { return std::isnan(p) ? 1.0 : (p < 0.0 ? 0.0 : (p > 1.0 ? 1.0 : p)); }

DareCheck checkDare(const GameplayConfig& cfg, const DareDef& d, double age, int daresToday,
                    double simChance, bool simHasDangerParam) {
  DareCheck c;
  if (!dareTierFromString(d.tier.c_str(), c.tier)) { c.reason = "unknown dare"; return c; }
  int minAge = cfg.dare.thrillMinAge;
  switch (c.tier) {
    case DareTier::Thrill:
      c.deathChance = 0.0;
      c.callsSim = false;
      break;
    case DareTier::Reckless:
      minAge = cfg.dare.recklessMinAge;
      c.deathChance = shownChance(simChance);
      c.callsSim = true;
      if (!simHasDangerParam) { c.reason = "not in this build"; return c; }
      break;
    case DareTier::Deadly:
      minAge = cfg.dare.deadlyMinAge;
      c.deathChance = shownChance(simChance);
      c.callsSim = true;
      break;
  }
  // A certain death isn't a dare: it would be a chosen death.
  if (c.callsSim && !(c.deathChance < 1.0)) { c.reason = "not in this build"; return c; }
  if (age < double(minAge)) { c.reason = "too young"; return c; }
  if (daresToday >= cfg.dare.perPlayedDay) { c.reason = "enough for one day"; return c; }
  c.allowed = true;
  return c;
}

bool thrillHurts(const GameplayConfig& cfg, uint64_t seed, int64_t day, const std::string& dareId) {
  uint64_t h = salt("thrill");
  for (char ch : dareId) h = (h ^ uint64_t(uint8_t(ch))) * 0x100000001B3ull;
  return roll01(seed, day, h) < cfg.dare.thrillHurtChance;
}

bool HealthState::has(const std::string& id) const {
  for (const std::string& h : habits)
    if (h == id) return true;
  return false;
}

bool setHabit(const GameplayConfig& cfg, HealthState& s, const std::string& id, bool on, double age) {
  const HabitDef* d = cfg.habit(id);
  if (!d) return false;
  if (!on) {
    for (size_t k = 0; k < s.habits.size(); ++k)
      if (s.habits[k] == id) { s.habits.erase(s.habits.begin() + long(k)); break; }
    return true;
  }
  if (age < double(d->minAge)) return false;
  if (!s.has(id)) s.habits.push_back(id);
  return true;
}

double seasonHealthDelta(const GameplayConfig& cfg, const HealthState& s, double miserableShare) {
  // The good first (healthy habits, then hard living), then each harmful
  // habit in config order, never past its floor (GPL-14: a year's harm is a
  // big step, so it stops at the floor exactly). Config order, not the order
  // the habits were taken up, so the result never depends on that.
  double d = 0.0;
  for (const HabitDef& h : cfg.habits)
    if (h.healthPerSeason > 0.0 && s.has(h.id)) d += h.healthPerSeason;
  if (miserableShare >= cfg.health.hardLivingShare) d += cfg.health.hardLivingPerSeason;
  for (const HabitDef& h : cfg.habits)
    if (h.healthPerSeason < 0.0 && s.has(h.id)) {
      const double now = s.score + d;
      if (now <= h.scoreFloor) continue;
      const double room = h.scoreFloor - now; // negative
      d += h.healthPerSeason < room ? room : h.healthPerSeason;
    }
  return d;
}

void applyHealthSeason(const GameplayConfig& cfg, HealthState& s, double miserableShare) {
  const double d = seasonHealthDelta(cfg, s, miserableShare);
  double score = s.score + d;
  if (d == 0.0) { // nothing pushing: drift back toward 0
    const double r = cfg.health.recoveryPerSeason;
    if (score > r) score -= r;
    else if (score < -r) score += r;
    else score = 0.0;
    // A harmful habit held at its floor keeps the score there: recovery may
    // lift a score that is below the floor up to it, never above it (no
    // -15/-13 swing once a year's harm reaches the floor).
    for (const HabitDef& h : cfg.habits)
      if (h.healthPerSeason < 0.0 && s.has(h.id) && s.score >= h.scoreFloor - 1e-9) {
        const double cap = s.score > h.scoreFloor ? s.score : h.scoreFloor;
        if (score > cap) score = cap;
      }
  }
  if (score < cfg.health.scoreMin) score = cfg.health.scoreMin;
  if (score > cfg.health.scoreMax) score = cfg.health.scoreMax;
  s.score = score;
}

double illnessMultiplier(const HealthConfig& c, double score) {
  if (score >= 0) {
    const double t = c.scoreMax > 0 ? (score > c.scoreMax ? 1.0 : score / c.scoreMax) : 0.0;
    return 1.0 + (c.illnessMultAtMax - 1.0) * t;
  }
  const double t = c.scoreMin < 0 ? (score < c.scoreMin ? 1.0 : score / c.scoreMin) : 0.0;
  return 1.0 + (c.illnessMultAtMin - 1.0) * t;
}

double habitPerformance(const GameplayConfig& cfg, const HealthState& s) {
  double p = 0.0;
  for (const std::string& id : s.habits)
    if (const HabitDef* h = cfg.habit(id)) p += h->performance;
  return p;
}

double habitSocialDrain(const GameplayConfig& cfg, const HealthState& s) {
  double m = 1.0;
  for (const std::string& id : s.habits)
    if (const HabitDef* h = cfg.habit(id)) m *= h->socialDrain;
  return m;
}

bool habitsAvoidCompany(const GameplayConfig& cfg, const HealthState& s) {
  for (const std::string& id : s.habits)
    if (const HabitDef* h = cfg.habit(id); h && h->avoidCompany) return true;
  return false;
}

std::vector<std::string> habitSeasonMoodlets(const GameplayConfig& cfg, const HealthState& s) {
  std::vector<std::string> out;
  for (const std::string& id : s.habits)
    if (const HabitDef* h = cfg.habit(id); h && !h->seasonMoodlet.empty()) out.push_back(h->seasonMoodlet);
  return out;
}

bool habitLeverOn(const GameplayConfig& cfg, const HealthState& s, const std::string& lever) {
  if (lever.empty()) return false;
  for (const std::string& id : s.habits)
    if (const HabitDef* h = cfg.habit(id); h && h->simLever == lever) return true;
  return false;
}

} // namespace ihg
