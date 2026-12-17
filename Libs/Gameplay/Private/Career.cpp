#include "ItsHistoryGameplay/Career.h"

#include "ItsHistoryGameplay/Rng.h"

namespace ihg {

// NaN-safe: a NaN reads as 0 (QA-LF-GPL, Career.cpp:7).
static double clamp01(double v) { return !(v >= 0) ? 0 : (v > 1 ? 1 : v); }

double seasonPerformance(const GameplayConfig& cfg, const SeasonInput& in) {
  const StanceDef* st = cfg.stance(in.stance);
  double stance = 0.0, variance = 0.0, attendance = 1.0;
  if (st) {
    stance = st->performance;
    attendance = clamp01(st->attendance);
    if (st->variance > 0) {
      const double r = roll01(in.personSeed, in.seasonIndex, salt("stance"));
      variance = st->variance * (r * 2.0 - 1.0);
    }
  }
  const double raw = cfg.career.basePerformance + stance + variance + in.moodModifier + in.beat + in.habits;
  return clamp01(raw) * attendance;
}

char grade(const CareerConfig& c, double p) {
  if (p >= c.gradeA) return 'A';
  if (p >= c.gradeB) return 'B';
  if (p >= c.gradeC) return 'C';
  if (p >= c.gradeD) return 'D';
  return 'F';
}

double educationMultiplier(const CareerConfig& c, double p) {
  p = clamp01(p);
  return c.eduMultAtZero + (c.eduMultAtOne - c.eduMultAtZero) * p;
}

const char* toString(CareerOutcome o) {
  switch (o) {
    case CareerOutcome::None: return "none";
    case CareerOutcome::Promoted: return "promoted";
    case CareerOutcome::Demoted: return "demoted";
    case CareerOutcome::LetGo: return "let_go";
  }
  return "?";
}

CareerOutcome applySeason(const CareerConfig& c, CareerState& s, double p) {
  ++s.seasons;
  if (p >= c.goodAtOrAbove) { ++s.goodStreak; s.poorStreak = 0; }
  else if (p < c.poorBelow) { ++s.poorStreak; s.goodStreak = 0; }
  else { s.goodStreak = 0; s.poorStreak = 0; }

  if (s.goodStreak >= c.promoteAfterGood && s.level < c.levels) {
    ++s.level;
    s.goodStreak = s.poorStreak = 0;
    return CareerOutcome::Promoted;
  }
  if (s.level <= 1) {
    if (s.poorStreak >= c.fireAfterPoorAtFloor) {
      s.level = 1;
      s.workplace.clear();
      s.goodStreak = s.poorStreak = 0;
      return CareerOutcome::LetGo;
    }
  } else if (s.poorStreak >= c.demoteAfterPoor) {
    --s.level;
    s.goodStreak = s.poorStreak = 0;
    return CareerOutcome::Demoted;
  }
  return CareerOutcome::None;
}

double wageMultiplier(const CareerConfig& c, int level) {
  if (level < 1) level = 1;
  if (level > c.levels) level = c.levels;
  return 1.0 + c.wagePerLevel * double(level - 1);
}

std::string jobTitle(const GameplayConfig& cfg, const std::string& workplace, int level) {
  const LadderDef* l = cfg.ladder(workplace);
  if (!l || l->titles.empty()) return "";
  if (level < 1) level = 1;
  if (level > int(l->titles.size())) level = int(l->titles.size());
  return l->titles[size_t(level - 1)];
}

} // namespace ihg
