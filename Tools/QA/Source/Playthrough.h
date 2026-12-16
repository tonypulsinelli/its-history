#pragma once
// One scripted playthrough with invariant checks and per-life metrics. Shared
// by qa_playtest (CMake) and the Unreal automation tests (ItsHistoryQA), so
// both compilers play exactly the same game and must print the same hash.
#include "Invariants.h"

#include <cstdint>
#include <string>
#include <vector>

namespace qa {

struct PlayOptions {
  int lives = 12;       // stop after this many lives
  int maxYears = 700;   // stop after this many years since the founding
  int checkEvery = 13;  // full invariant check every N weeks
};

// Per-life numbers for the pacing report.
struct LifeRow {
  int life = 0;
  ih::PersonId id = ih::kNone;
  std::string sex;
  double ageAtDeath = 0;
  std::string deathKind, cause;
  int children = 0;
  bool married = false;
  int gapYearsAfter = -1;     // years until the next birth (0 = loop)
  std::string loopAfter;      // causal rule that pulled the soul, if any
  int omensMet = 0, omens = 0;
  bool choiceUnlocked = false;
  int beats = 0;              // significant facts about or caused by the player
  double beatsPerYear = 0;
  double longestQuietYears = 0; // longest stretch (age 6+) with no beat
  double firstBondAge = -1, firstChildAge = -1;
  int echoesAt12 = -1;        // traces of past lives present at age 12
  int achievementsEarned = 0;
  double realMinutesStandard = 0; // this life at the Standard pace
  double skipWallSec = -1;        // wall time of the time-skip after this life (UE runs it on a worker)
};

struct RunRow {
  std::string policy;
  uint64_t seed = 0;
  int lives = 0;
  std::string end;
  int years = 0;
  int finalPop = 0, peakPop = 0, minPop = 1 << 30;
  std::vector<std::string> achievements;
  uint64_t hash = 0;
  double wallSec = 0;
  int facts = 0, records = 0, peopleEver = 0;
  bool stuck = false;
  std::string stuckWhy;
};

RunRow playRun(const ih::SimConfig& cfg, const std::string& policyName, uint64_t seed, const PlayOptions& opt,
               std::vector<LifeRow>& lives, Violations& v);

} // namespace qa
