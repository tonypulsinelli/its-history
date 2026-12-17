// School and work as played seasons. Each obligation block the player picks a
// stance and answers one beat; the season's performance (0..1) turns into a
// grade and an education multiplier (school) or a ladder step (work).
//
// The sim decides enrolment, hiring and wages. These numbers are what the
// gameplay layer asks the sim to apply (SIM card: education effort, career
// level); until then the UE glue shows them and the sim ignores them.
#pragma once

#include "ItsHistoryGameplay/Config.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ihg {

struct SeasonInput {
  Stance stance = Stance::HeadDown;
  double moodModifier = 0.0;  // Needs::modifier at the door
  double beat = 0.0;          // the beat card's performance effect
  double habits = 0.0;        // sum of HabitDef::performance in force
  uint64_t personSeed = 0;    // ih::Person::seed, for the stance's variance roll
  int64_t seasonIndex = 0;    // played day index, so each season rolls fresh
};

// Performance for the season, 0..1.
double seasonPerformance(const GameplayConfig& cfg, const SeasonInput& in);

// "A".."F" for school.
char grade(const CareerConfig& c, double performance);
// Multiplier on the sim's education gain (eduMultAtZero..eduMultAtOne).
double educationMultiplier(const CareerConfig& c, double performance);

enum class CareerOutcome : uint8_t { None, Promoted, Demoted, LetGo };
const char* toString(CareerOutcome o);

struct CareerState {
  std::string workplace; // sim workplace name, "" when not employed
  int level = 1;         // 1..CareerConfig::levels
  int goodStreak = 0;
  int poorStreak = 0;
  int seasons = 0;
};

// Applies one season's performance to a job. A promotion or demotion resets
// both streaks. LetGo leaves the state at level 1 with workplace cleared; the
// engine reports it to the sim (quit/fired SIM card).
CareerOutcome applySeason(const CareerConfig& c, CareerState& s, double performance);

double wageMultiplier(const CareerConfig& c, int level);
// Title for a level at a workplace ("" when no ladder is defined).
std::string jobTitle(const GameplayConfig& cfg, const std::string& workplace, int level);

// --- Looking for work (GPL-12) ---------------------------------------------------------
// The sim hires (PlayerApi::applyForJob, SIM-23); these only choose when to ask
// and where. SimJobs.h builds the openings from a running sim.

// A workplace the sim would take the player at, apart from free places: open,
// schooled enough, not the player's own. In the sim's buildings order.
struct JobOpening {
  int building = -1;               // ih::BuildingId
  double wage = 1.0;               // WorkplaceDef::wageMultiplier
  int freeSlots = 0;               // jobSlots less the workers who stay (retiring ones don't)
  double weakestPerformance = 2.0; // the weakest staying worker's sim performance; > 1 when none
};

// Index into `openings` of the place to apply at, or -1: a place with a free
// slot, best wage first; else (with outdoWeakest) a full place whose weakest
// worker the player outperforms, best wage first. Ties go to the earlier entry.
int pickOpening(const std::vector<JobOpening>& openings, double myPerformance, bool outdoWeakest);

// Whether to ask for work this season: roll01(seed, season, "job_hunt") < chance.
bool applyThisSeason(double chance, uint64_t personSeed, int64_t season);

} // namespace ihg
