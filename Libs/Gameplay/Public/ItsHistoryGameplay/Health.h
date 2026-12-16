// Risk, habits and the health score: the player's levers on life length.
//
// Dares: Thrill dares are gameplay only (a scrape at worst). Deadly dares call
// PlayerApi::takeRisk, so the sim rolls the death and an accident can close a
// causal loop. Reckless dares need a per-dare danger from the sim (SIM card);
// until the sim offers it they are unavailable, so the danger shown is never
// wrong. No dare, habit or menu ever offers a chosen death.
//
// Habits move a health score each season; the score maps to an illness-risk
// multiplier the sim is asked to apply (SIM card: lifestyle). Medicine is the
// sim's own verb and isn't modelled here.
#pragma once

#include "ItsHistoryGameplay/Config.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ihg {

struct DareCheck {
  bool allowed = false;
  std::string reason;          // why not, for the greyed-out wheel entry
  DareTier tier = DareTier::Thrill;
  double deathChance = 0.0;    // shown to the player before they commit
  bool callsSim = false;       // true: run PlayerApi::takeRisk(label)
};

// simChance = the sim's death chance for this dare: PlayerApi::riskDeathChance(d.danger)
// when the sim takes a danger (simHasDangerParam), else the plain takeRisk's chance
// (riskDeathChance(health.plainRiskDanger)). Reckless needs the danger param.
// A chance of 1 or more is never offered (that would be a chosen death).
DareCheck checkDare(const GameplayConfig& cfg, const DareDef& d, double ageYears, int daresToday,
                    double simChance, bool simHasDangerParam);

// A Thrill dare's scrape (gameplay only): deterministic per person and day.
bool thrillHurts(const GameplayConfig& cfg, uint64_t personSeed, int64_t simDay, const std::string& dareId);

struct HealthState {
  double score = 0.0;              // scoreMin..scoreMax
  std::vector<std::string> habits; // active HabitDef ids, in the order taken up
  bool has(const std::string& id) const;
};

// Take up or drop a habit. False if unknown or too young.
bool setHabit(const GameplayConfig& cfg, HealthState& s, const std::string& id, bool on, double ageYears);

// One season's change to the score from habits and hard living.
double seasonHealthDelta(const GameplayConfig& cfg, const HealthState& s, double miserableShare);
void applyHealthSeason(const GameplayConfig& cfg, HealthState& s, double miserableShare);

// 1.0 at score 0, illnessMultAtMin at scoreMin, illnessMultAtMax at scoreMax.
double illnessMultiplier(const HealthConfig& c, double score);

// Sum of HabitDef::performance for the active habits.
double habitPerformance(const GameplayConfig& cfg, const HealthState& s);

// Ways of living (Keep to yourself): product of the active habits' socialDrain,
// whether any avoids company (AutopilotContext::avoidCompany), their season-close
// moodlets in habit order, and whether one switches the named sim lever.
double habitSocialDrain(const GameplayConfig& cfg, const HealthState& s);
bool habitsAvoidCompany(const GameplayConfig& cfg, const HealthState& s);
std::vector<std::string> habitSeasonMoodlets(const GameplayConfig& cfg, const HealthState& s);
bool habitLeverOn(const GameplayConfig& cfg, const HealthState& s, const std::string& lever);

} // namespace ihg
