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
  CantMove,        // move: not a piece that can be picked up (structure, paving, a remnant, still being built)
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

// Restore fixes up a piece that is already there, keeping who built it, their
// soul and mark: a worn piece goes back to new for the share of its price it
// has worn (no permit), and a remnant (pool outline, basement hole) is rebuilt
// where it stood for its full price, with its permit and build days, if the
// spot is still free. The restorer becomes Piece::renovator, which is how a
// later life sees its past work "restored by someone else" (recognise()).
// Restoring needs the same person rules as building that piece.
//
// Move picks up a finished piece and sets it down at (x, y, floor, side, rot),
// keeping its uid, builder, soul, mark, condition, renovator and builtOn, so a
// later life still recognises it. Only loose pieces move (movable()):
// furniture, indoors or out, and garden beds. Structure, paving, fences, porches,
// pools and trees (rooted, and they grow) are demolished and built again
// instead; they, remnants and pieces still being built are refused with
// CantMove. The destination is checked exactly as placing that piece there
// would be, on the plan without the piece itself (so a sofa can shift onto its
// own old spot), and the person rules are those for placing it at both ends
// (a tenant moves only within their own room). Free, instant, no permit;
// the household's money isn't checked.
struct Action {
  enum class Kind : uint8_t { Place, Demolish, Restore, Move } kind = Kind::Place;
  std::string def;          // Place
  int x = 0, y = 0, floor = 0; // Place, Move (the destination)
  Side side = Side::None;
  int rot = 0;
  std::string mark;         // signature text
  uint32_t uid = 0;         // Demolish, Restore, Move
  static Action place(const std::string& def, int x, int y, int floor = 0, Side side = Side::None, int rot = 0);
  static Action demolish(uint32_t uid);
  static Action restore(uint32_t uid);
  static Action move(uint32_t uid, int x, int y, int floor = 0, Side side = Side::None, int rot = 0);
};

// Whether pieces of this kind can be moved (Action::move): furniture and garden beds.
bool movable(const PieceDef& d);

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
// placed piece (0 for demolish, restore and move).
Verdict apply(Plan& plan, const Catalog& cat, const Rules& rules,
              const Builder& who, const Action& act, uint32_t* newUid = nullptr);

// The house as the town built it, before anyone remodels: a `wide` x `deep`
// block of rooms centred on the frontage just behind the setback, `storeys`
// high, with a front door and a roof. Pieces have no builder (kNobody), so no
// soul ever recognises them. Fits as much as the lot allows.
Plan startingPlan(const Lot& lot, const Catalog& cat, const Rules& rules, int wide, int deep, int storeys, Day builtOn);

// ---------------------------------------------------------------- empty lots (BLD-06)
// A player can buy an empty lot and build a whole new house on it. The sim
// sells the lot (lotPrice) and moves the household in once habitable() says yes.

// A home someone can move into on `today`: a finished ground-floor room, a
// finished door from such a room to the outside (the edge's other side is no
// room), and a finished roof. Remnants don't count. When false, `why` gets a
// short plain-English reason for the UI.
bool habitable(const Plan& plan, const Catalog& cat, Day today, std::string* why = nullptr);

// What an empty lot sells for: cells x lot_price_per_cell, twice that for shop
// and civic lots. The library never moves money; the sim charges it.
int lotPrice(const Lot& lot, const Rules& rules);

// A starter house kit: place actions for a compact house of `rooms` ground
// rooms (`storeys` high, each upper floor over the whole footprint), in build
// order: rooms, upper rooms, stairs, a front door facing the street, windows,
// a roof. It is laid out like startingPlan() (centred on the frontage just
// behind the setback), moved aside or back if something on the lot is in the
// way, and shrunk to what the lot's coverage and storey rules allow. Empty
// when not even one room fits.
std::vector<Action> houseKit(const Plan& plan, const Catalog& cat, const Rules& rules, int rooms, int storeys);

// Prices a list of actions as one purchase: checks them in order on a copy of
// the plan and sums cost (place costs less kit_discount_pct), the longest
// build time and one permit fee if any piece needs a permit (one application
// covers the whole kit). Permits are
// reported (permit, permitFee, permitDays), not refused; CantAfford counts the
// fees unless who.permitGranted. Returns the first refusal (NotOwner,
// TeenInteriorOnly, Occupied, ..., or CantAfford on the total) with the whole
// list's price still filled in. On a plan with no standing rooms (an empty
// lot) the building's condition doesn't matter: there is nothing to repair.
Verdict priceKit(const Plan& plan, const Catalog& cat, const Rules& rules, const Builder& who,
                 const std::vector<Action>& kit);

// Applies a whole kit or nothing. Refused as priceKit() refuses, and with
// NeedsPermit when pieces need a permit and who.permitGranted is false (the
// one permit covers the kit). Pieces are built by `who` on who.today.
Verdict applyKit(Plan& plan, const Catalog& cat, const Rules& rules, const Builder& who,
                 const std::vector<Action>& kit);

// For the catalog panel: per catalog piece, the refusal that applies whatever
// the cursor position (age, ownership, money, repair), so UI can grey it out.
std::vector<Refusal> availability(const Plan& plan, const Catalog& cat,
                                  const Rules& rules, const Builder& who);

} // namespace ihb
