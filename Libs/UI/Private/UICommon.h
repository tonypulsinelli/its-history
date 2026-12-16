#pragma once
// Internal helpers shared by the builders. Everything here takes const World&.
// Unique names only, so a unity build could merge these files safely (the
// Unreal module compiles them with unity off anyway).
#include "ItsHistoryUI/ContentSafety.h"
#include "ItsHistoryUI/ViewModels.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace ih {
namespace ui {
namespace detail {

inline bool validPersonId(const World& w, PersonId p) { return p >= 0 && p < PersonId(w.people.size()); }
inline bool validSoulId(const World& w, SoulId s) { return s >= 0 && s < SoulId(w.souls.size()); }

// The living incarnation, or kNone.
inline PersonId currentSelf(const World& w, SoulId soul) {
  if (!validSoulId(w, soul)) return kNone;
  const PersonId cur = w.soul(soul).current;
  if (!validPersonId(w, cur) || !w.person(cur).alive()) return kNone;
  return cur;
}

inline bool isPastSelfOf(const World& w, SoulId soul, PersonId p) {
  if (!validSoulId(w, soul) || p == kNone) return false;
  const Soul& s = w.soul(soul);
  for (PersonId inc : s.incarnations)
    if (inc == p && inc != s.current) return true;
  return false;
}

inline int lifeNumberOf(const World& w, SoulId soul, PersonId p) {
  if (!validSoulId(w, soul)) return 0;
  const auto& inc = w.soul(soul).incarnations;
  for (size_t i = 0; i < inc.size(); ++i)
    if (inc[i] == p) return int(i) + 1;
  return 0;
}

inline int ageYearsAt(const Person& p, Day d) {
  const Day end = p.deathDay != kNone && p.deathDay < d ? p.deathDay : d;
  const int a = int(daysToYears(end - p.birthDay));
  return a < 0 ? 0 : a;
}

// Same thresholds as Building::stage() (Sim/Private/Types.cpp), kept here so
// the UI calls only IH_API-exported sim functions (Building is a plain struct,
// not exported). The test ui_building_stage_mirrors_the_sim keeps them equal.
inline BuildingStage buildingStage(const World& w, const Building& b) {
  const double c = b.condition;
  if (c < w.cfg.buildings.emptyLotBelow) return BuildingStage::EmptyLot;
  if (c < w.cfg.buildings.ruinBelow) return BuildingStage::Ruin;
  if (c < 40) return BuildingStage::Derelict;
  if (c < 60) return BuildingStage::Shabby;
  if (c < 80) return BuildingStage::Worn;
  return BuildingStage::Pristine;
}

// Soul::hasAchievement() without calling it (Soul is not exported either).
inline bool soulHasAchievement(const Soul& s, const std::string& name) {
  return std::find(s.achievements.begin(), s.achievements.end(), name) != s.achievements.end();
}

inline bool containsId(const std::vector<PersonId>& v, PersonId id) {
  return std::find(v.begin(), v.end(), id) != v.end();
}

inline bool sharesParent(const Person& a, const Person& b) {
  return (a.mother != kNone && a.mother == b.mother) || (a.father != kNone && a.father == b.father);
}

// The sim's own adulthood age (World::stageOf uses the same config value).
inline bool isMinor(const World& w, const Person& p) {
  return p.ageYears(w.today) < double(w.cfg.population.adultAge);
}

// The day someone left town: the sim's "<name> left town" fact
// (FactKind::MovedOut, written by emigrate()); `fallback` if none is found.
Day departureDay(const World& w, PersonId id, Day fallback);

std::string firstNameOf(const World& w, PersonId id);
std::string fullNameOf(const World& w, PersonId id);

// Kin words by sex: ("son", "daughter").
const char* sexed(const Person& p, const char* male, const char* female);

// Echo notes for everyone with a tie to a past self, built in one pass.
using EchoIndex = std::map<PersonId, EchoNote>;
EchoIndex buildEchoIndex(const World& w, SoulId soul);
// Partner at death, from the chronicle when `partner` was already cleared.
PersonId formerPartner(const World& w, PersonId self);
// Tie of `p` to a past self, for birth candidates (descendant, past home).
std::string pastLifeTie(const World& w, SoulId soul, PersonId p, bool* tied);

std::string formatYearsLater(int years);

} // namespace detail
} // namespace ui
} // namespace ih
