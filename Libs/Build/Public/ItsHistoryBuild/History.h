#pragma once
// What happens to a plan between lives, and what a later life recognises.
//
// Determinism: nothing here draws random numbers. The sim passes one seed it
// drew from World::rng; each piece's fate is a hash of (seed, piece uid,
// owner index), so visiting order never changes the result.
#include "ItsHistoryBuild/Plan.h"

#include <vector>

namespace ihb {

// How an owner during the gap felt about one builder.
struct Regard {
  PersonKey builder = kNobody;
  double affinity = 0; // -1 hated .. 1 loved (the sim's Opinion::affinity, or a memory of them)
  bool kin = false;    // the builder's descendant or family
};

// One household that held the building during the gap, oldest first.
struct OwnerSpan {
  PersonKey owner = kNobody; // the person who made the calls (household head)
  double wealth = 0;
  Day from = 0;
  std::vector<Regard> regard; // builders they had feelings about; others count as strangers
};

struct GapInput {
  uint64_t seed = 0;
  double conditionAfter = 100;   // the sim's building condition at the end of the gap
  double ruinBelow = 20;         // the sim's BuildingConfig values (pass them, don't copy them)
  double emptyLotBelow = 5;
  Day dayAfter = 0;
  bool listed = false;           // heritage-listed by a rare civic event: owners keep far more
  std::vector<OwnerSpan> owners; // new owners only; empty = nobody touched it
};

enum class Fate : uint8_t { Kept, Renovated, Replaced, Demolished, Ruined, Remnant };
const char* fateName(Fate f);

struct FateEvent {
  uint32_t uid = 0;
  std::string def;
  Fate fate = Fate::Kept;
  PersonKey by = kNobody;
  Day on = 0;
};

// Ages every piece to the building's condition, lets each owner keep,
// renovate, replace or tear out what they found, and turns a ruin into
// remnants. Events are in plan order per owner, then the ruin.
std::vector<FateEvent> ageThroughGap(Plan& plan, const Catalog& cat, const Rules& rules,
                                     const GapInput& gap);

// A trace of a soul's past work that a later incarnation can notice.
struct Echo {
  uint32_t uid = 0;
  std::string def;
  int strength = 0;        // 0..100: how strongly it pulls (signature, condition, remnant)
  bool missing = false;    // it is gone: "there was a pool here"
  bool restoredByOther = false;
  std::string mark;
};

// Echoes for `soul` on this plan, strongest first (ties by uid).
std::vector<Echo> recognise(const Plan& plan, const Catalog& cat, SoulKey soul);

// splitmix64, exposed for tests and for UE previews of the same roll.
uint64_t mix(uint64_t x);
int rollBp(uint64_t seed, uint32_t uid, int salt); // 0..9999

} // namespace ihb
