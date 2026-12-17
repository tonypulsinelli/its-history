// Fills ihi::House from the sim's const World (Interiors studio, INT-03; workplaces INT-06).
// It's History, a game by Apoth/TP.
//
// Plain C++17 with no Unreal types, so it is also compiled and run headless against
// Sim/ and Libs/Interiors (see the INT-03 PR). Reads the world only, never writes it,
// and only from sim state, never from when or how often the game looked: the same
// history always dresses the same rooms (replays, a loaded save).
//
// Calls only inline sim code (struct fields and inline accessors): Model.h structs are
// not exported from ItsHistorySim, so out-of-line members such as Building::stage()
// would not link in modular editor builds. The caller passes the stage it read from
// UIHSimSubsystem::GetBuilding.
#pragma once

#if defined(IHI_UNREAL) && IHI_UNREAL
#include "HAL/Platform.h"
THIRD_PARTY_INCLUDES_START
#endif
#include "ItsHistory/World.h"
#include "ItsHistoryInteriors/Interiors.h"
#include "ItsHistoryInteriors/RoomLight.h"
#include "ItsHistoryInteriors/Workplaces.h"
#if defined(IHI_UNREAL) && IHI_UNREAL
THIRD_PARTY_INCLUDES_END
#endif

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ihint {

// Who is in a building now, for room light (INT-07; Interiors.md "Room light from Lighting").
struct Presence {
  bool people = false;                 // anyone lives (works, learns) here now
  std::vector<ihi::SleepStage> stages; // their life stages, for bedtimes (id order)
  double upkeep = 1.0;                 // Building::condition / 100
};

// The sim's RecordKind as its enum name ("Diary", "DeadLetter"), the ids records.csv uses.
// (ih::toString(RecordKind) gives display words like "sealed letter", which records.csv doesn't.)
const char* recordKindId(ih::RecordKind k);

// The sim's BuildingKind as its enum name ("House", "Workplace"), the ids recipes.csv uses.
// (ih::toString(BuildingKind) gives lower-case words, and is out of line in the sim.)
const char* buildingKindId(ih::BuildingKind k);

// One pass over the world: indexes built once, then any number of buildings filled.
// Don't keep it across a sim step (it holds a reference to the world).
//
// Houses: the household that lives there (INT-03). Workplaces and the school (INT-06,
// Interiors.md "Workplaces"): a House whose household is its staff, or its pupils.
class SimBridge {
public:
  explicit SimBridge(const ih::World& w);

  bool exists(ih::BuildingId id) const;
  bool isHouse(ih::BuildingId id) const;
  // The building's BuildingKind name and Building::name, for ihi::recipeFor ("" if no such building).
  const char* kindId(ih::BuildingId id) const;
  std::string name(ih::BuildingId id) const;
  // Building::open (a business or the school operating; always true for houses).
  bool isOpen(ih::BuildingId id) const;

  // Fills `out` for any building (recipe is left as the caller set it). `row` is the
  // building's recipes.csv row (ihi::recipeRow), used for a workplace's job tag fallback.
  // False for an unknown id.
  bool fill(ih::BuildingId id, const ihi::Tuning& tuning, ihi::House& out, const ihi::RecipeRow* row = nullptr) const;

  // Changes when what dress() reads about who lives (or works) here changes: the stage
  // (passed in), the generation, the household or staff and who in it is alive, open or
  // shut, the player's incarnation, past selves, and the records kept here. Wear alone
  // (slow daily decay) doesn't change it.
  uint64_t signature(ih::BuildingId id, int stage) const;

  // Room light (INT-07): a house's living household, a workplace's staff or the school's
  // pupils (none while the sim has it shut), their stages and the building's upkeep.
  // Read on every sim step, without a re-dress. Default (nobody, upkeep 1) for an unknown id.
  Presence presence(ih::BuildingId id) const;

private:
  bool fillHouse(const ih::Building& b, const ihi::Tuning& tuning, ihi::House& out) const;
  bool fillWorkplace(const ih::Building& b, const ihi::Tuning& tuning, const ihi::RecipeRow* row, ihi::House& out) const;
  void fillRecords(const ih::Building& b, const std::vector<ih::PersonId>& members, ihi::House& out) const;
  void fillLastTags(const ih::Building& b, const ihi::Tuning& tuning, ihi::House& out) const;
  void fillLastStaffTags(const ih::Building& b, const ihi::Tuning& tuning, ihi::House& out) const;
  ihi::Occupant occupant(const ih::Person& p, ih::Day asOf) const;
  bool isPastSelf(const ih::Building& b) const;
  bool isPastSelfAtWork(const ih::Building& b) const;
  bool hadChildren(const ih::Building& b, const std::vector<ih::PersonId>& members) const;
  int daysSinceDeath(const ih::Building& b, const std::vector<ih::PersonId>& members) const;
  std::vector<ih::PersonId> aliveMembers(const ih::Building& b) const;
  // Who is in a workplace now: its staff (Person::workplace), or for the school every living
  // child of school age. Empty while the sim has it shut. Id order.
  std::vector<ih::PersonId> staff(const ih::Building& b) const;
  bool schoolAge(const ih::Person& p, ih::Day asOf) const;
  ih::PersonId currentSelf() const;

  const ih::World& w_;
  std::map<ih::BuildingId, std::vector<ih::RecordId>> recordsAt_; // record id order
  std::map<ih::BuildingId, std::vector<ih::PersonId>> diedAt_;    // Person::homeAtDeath, id order
  std::map<ih::BuildingId, std::vector<ih::PersonId>> workAt_;    // living staff by Person::workplace, id order
  // People whose workplace closed under them (Person::laidOffOn) and who haven't worked
  // anywhere since (Person::careerWorkplace still names it), alive or not, id order.
  std::map<ih::BuildingId, std::vector<ih::PersonId>> laidOffAt_;
  std::vector<ih::PersonId> pupils_; // living children of school age, id order
};

} // namespace ihint
