// Fills ihi::House from the sim's const World (Interiors studio, INT-03). It's History, a game by Apoth/TP.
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
#if defined(IHI_UNREAL) && IHI_UNREAL
THIRD_PARTY_INCLUDES_END
#endif

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ihint {

// The sim's RecordKind as its enum name ("Diary", "DeadLetter"), the ids records.csv uses.
// (ih::toString(RecordKind) gives display words like "sealed letter", which records.csv doesn't.)
const char* recordKindId(ih::RecordKind k);

// One pass over the world: indexes built once, then any number of houses filled.
// Don't keep it across a sim step (it holds a reference to the world).
class SimBridge {
public:
  explicit SimBridge(const ih::World& w);

  bool isHouse(ih::BuildingId id) const;

  // Fills `out` for a house (recipe is left as the caller set it). False for an unknown
  // id or a building that isn't a house.
  bool fill(ih::BuildingId id, const ihi::Tuning& tuning, ihi::House& out) const;

  // Changes when what dress() reads about who lives here changes: the stage (passed in),
  // the generation, the household and who in it is alive, the player's incarnation, past
  // selves, and the records kept here. Wear alone (slow daily decay) doesn't change it.
  uint64_t signature(ih::BuildingId id, int stage) const;

private:
  void fillLastTags(const ih::Building& b, const ihi::Tuning& tuning, ihi::House& out) const;
  ihi::Occupant occupant(const ih::Person& p, ih::Day asOf) const;
  bool isPastSelf(const ih::Building& b) const;
  bool hadChildren(const ih::Building& b, const std::vector<ih::PersonId>& members) const;
  int daysSinceDeath(const ih::Building& b, const std::vector<ih::PersonId>& members) const;
  std::vector<ih::PersonId> aliveMembers(const ih::Building& b) const;
  ih::PersonId currentSelf() const;

  const ih::World& w_;
  std::map<ih::BuildingId, std::vector<ih::RecordId>> recordsAt_; // record id order
  std::map<ih::BuildingId, std::vector<ih::PersonId>> diedAt_;    // Person::homeAtDeath, id order
};

} // namespace ihint
