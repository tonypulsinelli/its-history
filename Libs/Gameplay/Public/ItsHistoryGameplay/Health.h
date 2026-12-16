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

// simDeadlyChance = the sim's own chance for the risk, from
// PlayerApi::riskDeathChance(danger) = health.deathChanceAtFullDanger x danger^3
// (the plain takeRisk uses danger health.plainRiskDanger). The sim then refuses
// another risk for health.riskCooldownDays (91).
// simHasDangerParam = the sim offers takeRisk(what, danger) (SIM-10).
DareCheck checkDare(const GameplayConfig& cfg, const DareDef& d, double ageYears, int daresToday,
                    double simDeadlyChance, bool simHasDangerParam);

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

} // namespace ihg
