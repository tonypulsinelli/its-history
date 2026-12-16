#pragma once
// Checking and applying one build or buy action on a plan. The sim calls
// checkAction() to price an action and say why not, then apply() once money is
// spent (through PlayerApi) and any permit is granted. Nothing here touches
// money: the caller deducts Verdict::cost from the household.
#include "ItsHistoryBuild/Plan.h"

#include <vector>

namespace ihb {

// Why an action was refused. Ok means allowed. UI shows refusalText() or its own copy.
enum class Refusal : uint8_t {
  Ok,
  TooYoung,        // a child
  TeenInteriorOnly, // teens: interior work only (pieces marked `teen`), no additions
  NotOwner,        // the household doesn't own this building
  TenantOwnRoomOnly,
  UnknownPiece,
  OutsideLot,
  InSetback,       // rooms and pools keep back from the street
  Occupied,        // something is already there
  NoSupport,       // upper room with nothing under it, stairs with no room above, ...
  NotTouching,     // a new room or porch must touch the house
  NotInRoom,       // indoor furniture, surfaces, walls need a room
  NotInYard,       // yard pieces and outdoor furniture can't go inside
  TooTall,
  TooMuchCover,    // lot coverage limit
  NeedsRepair,     // the building is too run down to extend
  NeedsPermit,     // file a permit first (fee in Verdict::permitFee)
  CantAfford,
  NoSuchPiece,     // demolish: uid not in the plan
  HoldsUp,         // demolish: something rests on it (a room above, stairs)
  SignatureUsed,   // one signature piece per life
  TooSteep,        // a pool on a sloping lot
  Count,
  TeenOwnRoomOnly = TeenInteriorOnly // old name (before Apoth/TP's 16 Dec 2026 decision)
};
const char* refusalName(Refusal r);
const char* refusalText(Refusal r); // plain English fallback for the UI

// Who is acting, and what the sim knows about them right now.
struct Builder {
  PersonKey person = kNobody;
  SoulKey soul = kNobody;
  double ageYears = 30;
  double wealth = 0;           // household wealth
  bool owns = false;           // household owns the building
  bool tenant = false;         // lives there without owning it
  std::vector<int> ownRoom;    // a tenant's own room: x + y * 1000 + (floor + 1) * 1000000
  double buildingCondition = 100; // the sim's Building::condition, 0..100
  bool permitGranted = false;  // the sim granted a permit for this exact action
  bool signatureUsed = false;  // already placed a signature piece this life
  Day today = 0;
};
// Cells are 0..999 on a lot (lots are far smaller), floors -1..
inline int cellKey(int x, int y, int floor) { return x + y * 1000 + (floor + 1) * 1000000; }

struct Action {
  enum class Kind : uint8_t { Place, Demolish } kind = Kind::Place;
  std::string def;          // Place
  int x = 0, y = 0, floor = 0;
  Side side = Side::None;
  int rot = 0;
  std::string mark;         // signature text
  uint32_t uid = 0;         // Demolish
  static Action place(const std::string& def, int x, int y, int floor = 0, Side side = Side::None, int rot = 0);
  static Action demolish(uint32_t uid);
};

// cost, buildDays and the permit fields are filled in whenever the piece is
// known, even when the action is refused (UnknownPiece and NoSuchPiece leave
// them 0). A refused demolish prices the piece alone, without what goes with it.
struct Verdict {
  Refusal refusal = Refusal::Ok;
  double cost = 0;          // money to pay (negative = refund)
  int buildDays = 0;
  bool permit = false;      // this action needs a permit
  int permitFee = 0;
  int permitDays = 0;
  uint32_t blocker = 0;     // the piece in the way, if any
  std::vector<uint32_t> alsoRemoved; // demolish: furniture, walls, surfaces that go with it
  bool ok() const { return refusal == Refusal::Ok; }
};

// Named checkAction, not check: Unreal defines a function-like `check`
// macro (Misc/AssertionMacros.h), so UE code can include this header after
// CoreMinimal and call ihb::checkAction with no macro guard.
Verdict checkAction(const Plan& plan, const Catalog& cat, const Rules& rules,
                    const Builder& who, const Action& act);

// Old name, kept for plain C++ callers (Libs/UI). It disappears wherever
// Unreal's check macro is defined; new code calls checkAction.
#ifndef check
inline Verdict check(const Plan& plan, const Catalog& cat, const Rules& rules,
                     const Builder& who, const Action& act) {
  return checkAction(plan, cat, rules, who, act);
}
#endif

// Checks, then changes the plan. Returns the verdict; on Ok, `newUid` is the
// placed piece (0 for demolish).
Verdict apply(Plan& plan, const Catalog& cat, const Rules& rules,
              const Builder& who, const Action& act, uint32_t* newUid = nullptr);

// The house as the town built it, before anyone remodels: a `wide` x `deep`
// block of rooms centred on the frontage just behind the setback, `storeys`
// high, with a front door and a roof. Pieces have no builder (kNobody), so no
// soul ever recognises them. Fits as much as the lot allows.
Plan startingPlan(const Lot& lot, const Catalog& cat, const Rules& rules, int wide, int deep, int storeys, Day builtOn);

// For the catalog panel: per catalog piece, the refusal that applies whatever
// the cursor position (age, ownership, money, repair), so UI can grey it out.
std::vector<Refusal> availability(const Plan& plan, const Catalog& cat,
                                  const Rules& rules, const Builder& who);

} // namespace ihb
