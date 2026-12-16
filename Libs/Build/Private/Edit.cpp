#include "ItsHistoryBuild/Edit.h"

#include "Geometry.h"

#include <algorithm>

namespace ihb {

const char* refusalName(Refusal r) {
  static const char* const k[] = {"Ok", "TooYoung", "TeenInteriorOnly", "NotOwner", "TenantOwnRoomOnly",
                                  "UnknownPiece", "OutsideLot", "InSetback", "Occupied", "NoSupport",
                                  "NotTouching", "NotInRoom", "NotInYard", "TooTall", "TooMuchCover",
                                  "NeedsRepair", "NeedsPermit", "CantAfford", "NoSuchPiece", "HoldsUp",
                                  "SignatureUsed", "TooSteep"};
  static_assert(sizeof(k) / sizeof(k[0]) == size_t(Refusal::Count), "refusal names");
  return size_t(r) < size_t(Refusal::Count) ? k[size_t(r)] : "?";
}

const char* refusalText(Refusal r) {
  switch (r) {
    case Refusal::Ok: return "";
    case Refusal::TooYoung: return "You're too young to build.";
    case Refusal::TeenInteriorOnly: return "Teens can only work on the inside of the house.";
    case Refusal::NotOwner: return "Your family doesn't own this place.";
    case Refusal::TenantOwnRoomOnly: return "You rent here: only your own room is yours to change.";
    case Refusal::UnknownPiece: return "That isn't something you can build.";
    case Refusal::OutsideLot: return "That's past the edge of the lot.";
    case Refusal::InSetback: return "Too close to the street.";
    case Refusal::Occupied: return "Something is already there.";
    case Refusal::NoSupport: return "There's nothing to hold it up.";
    case Refusal::NotTouching: return "It has to join onto the house.";
    case Refusal::NotInRoom: return "That goes inside a room.";
    case Refusal::NotInYard: return "That goes outside, in the yard.";
    case Refusal::TooTall: return "The town won't allow it that tall.";
    case Refusal::TooMuchCover: return "That would cover too much of the lot.";
    case Refusal::NeedsRepair: return "Fix the place up before you add to it.";
    case Refusal::NeedsPermit: return "You need a permit from the town hall first.";
    case Refusal::CantAfford: return "You can't afford it.";
    case Refusal::NoSuchPiece: return "That's not there any more.";
    case Refusal::HoldsUp: return "Something else rests on it.";
    case Refusal::SignatureUsed: return "You've already left your mark this life.";
    case Refusal::TooSteep: return "The ground slopes too much here.";
    default: return "";
  }
}

Action Action::place(const std::string& def, int x, int y, int floor, Side side, int rot) {
  Action a;
  a.kind = Kind::Place;
  a.def = def;
  a.x = x; a.y = y; a.floor = floor; a.side = side; a.rot = rot & 3;
  return a;
}

Action Action::demolish(uint32_t uid) {
  Action a;
  a.kind = Kind::Demolish;
  a.uid = uid;
  return a;
}

namespace {

bool inOwnRoom(const Builder& who, int x, int y, int floor) {
  return std::find(who.ownRoom.begin(), who.ownRoom.end(), cellKey(x, y, floor)) != who.ownRoom.end();
}

// Cells (x, y, floor) a piece needs to be in the builder's own room, for teens and tenants.
bool allInOwnRoom(const Plan& plan, const Catalog& cat, const Builder& who, const PieceDef& d,
                  int x, int y, int floor, int rot) {
  if (d.category == Category::Surface) return inOwnRoom(who, x, y, floor);
  if (d.category != Category::Furniture || d.outdoor) return false;
  (void)plan; (void)cat;
  const Rect r = furnitureRect(d, x, y, rot);
  for (int cy = floorDiv(r.y0, kSubPerCell); cy <= floorDiv(r.y1 - 1, kSubPerCell); ++cy)
    for (int cx = floorDiv(r.x0, kSubPerCell); cx <= floorDiv(r.x1 - 1, kSubPerCell); ++cx)
      if (!inOwnRoom(who, cx, cy, floor)) return false;
  return true;
}

// Who may act at all, before looking at where. `ownRoomOk` is whether the
// target sits in the builder's own room (computed by the caller when it matters).
Refusal personCheck(const Rules& rules, const Builder& who, const PieceDef& d, bool ownRoomOk) {
  if (who.ageYears < rules.teenAge) return Refusal::TooYoung;
  // Teens (Apoth/TP, 16 Dec 2026): any interior work anywhere in the home, no additions.
  if (who.ageYears < rules.adultAge && !d.teen) return Refusal::TeenInteriorOnly;
  if (!who.owns) {
    if (!who.tenant) return Refusal::NotOwner;
    const bool indoorDecor = (d.category == Category::Furniture && !d.outdoor) || d.category == Category::Surface;
    if (!indoorDecor || !ownRoomOk) return Refusal::TenantOwnRoomOnly;
  }
  return Refusal::Ok;
}

bool extendsBuilding(const PieceDef& d) {
  return durabilityOf(d.category) != Durability::Decor && d.category != Category::Fence &&
         d.category != Category::Garden && d.category != Category::Tree && d.category != Category::Paving;
}

Refusal placeGeometry(const Plan& plan, const Catalog& cat, const Rules& rules, const PieceDef& d,
                      const Action& a, uint32_t& blocker) {
  const int maxStoreys = plan.lot.kind == LotKind::House ? rules.maxStoreysHouse : rules.maxStoreysShop;
  switch (d.category) {
    case Category::Room: {
      if (a.floor != 0) return Refusal::NoSupport;
      if (!plan.inLot(a.x, a.y)) return Refusal::OutsideLot;
      if (a.y < rules.setbackCells) return Refusal::InSetback;
      if ((blocker = roomAt(plan, cat, a.x, a.y, 0))) return Refusal::Occupied;
      if ((blocker = yardAt(plan, cat, a.x, a.y))) return Refusal::Occupied;
      {
        const Rect cell{a.x * kSubPerCell, a.y * kSubPerCell, (a.x + 1) * kSubPerCell, (a.y + 1) * kSubPerCell};
        if ((blocker = furnitureOverlapping(plan, cat, cell, 0, 0))) return Refusal::Occupied; // outdoor furniture
        const Side sides[] = {Side::N, Side::E, Side::S, Side::W};
        for (Side s : sides)
          if ((blocker = edgePieceAt(plan, cat, edgeOf(a.x, a.y, 0, s), true))) return Refusal::Occupied; // a fence
      }
      if (groundRoomCells(plan, cat) > 0 && !touchesGroundRoom(plan, cat, a.x, a.y)) return Refusal::NotTouching;
      if ((groundRoomCells(plan, cat) + 1) * 100 > rules.maxCoveragePct * plan.lot.width * plan.lot.depth)
        return Refusal::TooMuchCover;
      return Refusal::Ok;
    }
    case Category::UpperRoom: {
      if (a.floor < 1) return Refusal::NoSupport;
      if (!plan.inLot(a.x, a.y)) return Refusal::OutsideLot;
      if (a.floor + 1 > maxStoreys) return Refusal::TooTall;
      if ((blocker = roomAt(plan, cat, a.x, a.y, a.floor))) return Refusal::Occupied;
      if (!roomAt(plan, cat, a.x, a.y, a.floor - 1)) return Refusal::NoSupport;
      return Refusal::Ok;
    }
    case Category::Basement: {
      if (a.floor != -1) return Refusal::NoSupport;
      if (!plan.inLot(a.x, a.y)) return Refusal::OutsideLot;
      if ((blocker = roomAt(plan, cat, a.x, a.y, -1))) return Refusal::Occupied;
      if (!roomAt(plan, cat, a.x, a.y, 0)) return Refusal::NoSupport;
      return Refusal::Ok;
    }
    case Category::Wall: case Category::Door: case Category::Window: {
      if (a.side == Side::None) return Refusal::NoSupport;
      if (!plan.inLot(a.x, a.y)) return Refusal::OutsideLot;
      if (!roomAt(plan, cat, a.x, a.y, a.floor)) return Refusal::NotInRoom;
      if ((blocker = edgePieceAt(plan, cat, edgeOf(a.x, a.y, a.floor, a.side), false))) return Refusal::Occupied;
      return Refusal::Ok;
    }
    case Category::Stairs: {
      if (!plan.inLot(a.x, a.y)) return Refusal::OutsideLot;
      if (!roomAt(plan, cat, a.x, a.y, a.floor) || !roomAt(plan, cat, a.x, a.y, a.floor + 1)) return Refusal::NoSupport;
      if ((blocker = stairsAt(plan, cat, a.x, a.y, a.floor))) return Refusal::Occupied;
      if ((blocker = stairsAt(plan, cat, a.x, a.y, a.floor - 1))) return Refusal::Occupied; // our foot is its landing
      if ((blocker = stairsAt(plan, cat, a.x, a.y, a.floor + 1))) return Refusal::Occupied; // our landing is its foot
      const Rect cell{a.x * kSubPerCell, a.y * kSubPerCell, (a.x + 1) * kSubPerCell, (a.y + 1) * kSubPerCell};
      if ((blocker = furnitureOverlapping(plan, cat, cell, a.floor, 0))) return Refusal::Occupied;
      if ((blocker = furnitureOverlapping(plan, cat, cell, a.floor + 1, 0))) return Refusal::Occupied; // the landing
      return Refusal::Ok;
    }
    case Category::Roof: {
      if (topFloor(plan, cat) < 0) return Refusal::NoSupport;
      return Refusal::Ok; // replaces the current roof style
    }
    case Category::Porch: case Category::Pool: case Category::Paving: case Category::Garden: case Category::Tree: {
      if (a.floor != 0) return Refusal::NotInYard;
      if (d.category == Category::Pool && plan.lot.dropCm > rules.maxPoolDropCm) return Refusal::TooSteep;
      const Rect r = yardRect(d, a.x, a.y, a.rot);
      for (int y = r.y0; y < r.y1; ++y)
        for (int x = r.x0; x < r.x1; ++x) {
          if (!plan.inLot(x, y)) return Refusal::OutsideLot;
          if ((blocker = roomAt(plan, cat, x, y, 0))) return Refusal::NotInYard;
          if ((blocker = yardAt(plan, cat, x, y))) return Refusal::Occupied;
          if (d.category == Category::Pool && y < rules.setbackCells) return Refusal::InSetback;
        }
      if (d.category == Category::Porch) {
        bool touch = false;
        for (int y = r.y0; y < r.y1; ++y)
          for (int x = r.x0; x < r.x1; ++x) touch = touch || touchesGroundRoom(plan, cat, x, y);
        if (!touch) return Refusal::NotTouching;
      }
      const Rect sub{r.x0 * kSubPerCell, r.y0 * kSubPerCell, r.x1 * kSubPerCell, r.y1 * kSubPerCell};
      if ((blocker = furnitureOverlapping(plan, cat, sub, 0, 0))) return Refusal::Occupied;
      return Refusal::Ok;
    }
    case Category::Fence: {
      if (a.floor != 0 || a.side == Side::None) return Refusal::NotInYard;
      if (!plan.inLot(a.x, a.y)) return Refusal::OutsideLot;
      const Edge e = edgeOf(a.x, a.y, 0, a.side);
      int ax, ay, bx, by;
      edgeCells(e, ax, ay, bx, by);
      if ((plan.inLot(ax, ay) && roomAt(plan, cat, ax, ay, 0)) || (plan.inLot(bx, by) && roomAt(plan, cat, bx, by, 0)))
        return Refusal::NotInYard;
      if ((blocker = edgePieceAt(plan, cat, e, true))) return Refusal::Occupied;
      return Refusal::Ok;
    }
    case Category::Furniture: {
      const Rect r = furnitureRect(d, a.x, a.y, a.rot);
      for (int cy = floorDiv(r.y0, kSubPerCell); cy <= floorDiv(r.y1 - 1, kSubPerCell); ++cy)
        for (int cx = floorDiv(r.x0, kSubPerCell); cx <= floorDiv(r.x1 - 1, kSubPerCell); ++cx) {
          if (!plan.inLot(cx, cy)) return Refusal::OutsideLot;
          if (d.outdoor) {
            if (a.floor != 0) return Refusal::NotInYard;
            if ((blocker = roomAt(plan, cat, cx, cy, 0))) return Refusal::NotInYard;
            const uint32_t y = yardAt(plan, cat, cx, cy);
            if (y) {
              const int yi = cat.find(plan.pieces[size_t(plan.indexOf(y))].def);
              if (yi >= 0 && (cat.pieces[size_t(yi)].category == Category::Pool ||
                              cat.pieces[size_t(yi)].category == Category::Tree)) { blocker = y; return Refusal::Occupied; }
            }
          } else {
            if (!roomAt(plan, cat, cx, cy, a.floor)) return Refusal::NotInRoom;
            if ((blocker = stairsAt(plan, cat, cx, cy, a.floor))) return Refusal::Occupied;
            if ((blocker = stairsAt(plan, cat, cx, cy, a.floor - 1))) return Refusal::Occupied;
          }
        }
      if ((blocker = furnitureOverlapping(plan, cat, r, a.floor, 0))) return Refusal::Occupied;
      return Refusal::Ok;
    }
    case Category::Surface: {
      if (!plan.inLot(a.x, a.y)) return Refusal::OutsideLot;
      if (!roomAt(plan, cat, a.x, a.y, a.floor)) return Refusal::NotInRoom;
      return Refusal::Ok; // replaces the cell's current surface
    }
    default:
      return Refusal::UnknownPiece;
  }
}

// Pieces that go with a removed room cell: its walls (unless the other side
// is still a room), surface and furniture.
void attachmentsOf(const Plan& plan, const Catalog& cat, const Piece& room, std::vector<uint32_t>& out) {
  for (const Piece& p : plan.pieces) {
    if (p.uid == room.uid || p.remnant) continue;
    const PieceDef* d = defOf(cat, p);
    if (!d || p.floor != room.floor) continue;
    if (d->category == Category::Wall || d->category == Category::Door || d->category == Category::Window) {
      int ax, ay, bx, by;
      edgeCells(edgeOf(p.x, p.y, p.floor, p.side), ax, ay, bx, by);
      const bool onA = ax == room.x && ay == room.y, onB = bx == room.x && by == room.y;
      if (onA && !roomAt(plan, cat, bx, by, p.floor)) out.push_back(p.uid);
      else if (onB && !roomAt(plan, cat, ax, ay, p.floor)) out.push_back(p.uid);
    } else if (d->category == Category::Surface) {
      if (p.x == room.x && p.y == room.y) out.push_back(p.uid);
    } else if (d->category == Category::Furniture && !d->outdoor) {
      const Rect r = furnitureRect(*d, p.x, p.y, p.rot);
      const Rect cell{room.x * kSubPerCell, room.y * kSubPerCell, (room.x + 1) * kSubPerCell, (room.y + 1) * kSubPerCell};
      if (overlaps(r, cell)) out.push_back(p.uid);
    }
  }
}

Verdict checkDemolish(const Plan& plan, const Catalog& cat, const Rules& rules, const Builder& who, const Action& a) {
  Verdict v;
  const int i = plan.indexOf(a.uid);
  if (i < 0) { v.refusal = Refusal::NoSuchPiece; return v; }
  const Piece& p = plan.pieces[size_t(i)];
  const PieceDef* d = defOf(cat, p);
  if (!d) { v.refusal = Refusal::UnknownPiece; return v; }
  // Price and permit first, so a refusal still carries them (refined below
  // once the pieces that go with it are known).
  v.cost = d->category == Category::Furniture ? -double(d->cost) * rules.refundPct / 100.0 * p.condition10 / 1000.0
                                              : double(d->cost) * rules.demolishPct / 100.0;
  v.permit = d->permit && !p.remnant;
  v.permitFee = rules.permitFee;
  v.permitDays = rules.permitDays;
  v.refusal = personCheck(rules, who, *d, allInOwnRoom(plan, cat, who, *d, p.x, p.y, p.floor, p.rot));
  if (!v.ok()) return v;
  if (d->category == Category::Room || d->category == Category::UpperRoom || d->category == Category::Basement) {
    if (!p.remnant) {
      if ((v.blocker = roomAt(plan, cat, p.x, p.y, p.floor + 1)) && p.floor >= 0) { v.refusal = Refusal::HoldsUp; return v; }
      if (p.floor == 0 && (v.blocker = roomAt(plan, cat, p.x, p.y, -1))) { v.refusal = Refusal::HoldsUp; return v; }
      if ((v.blocker = stairsAt(plan, cat, p.x, p.y, p.floor)) || (v.blocker = stairsAt(plan, cat, p.x, p.y, p.floor - 1))) {
        v.refusal = Refusal::HoldsUp;
        return v;
      }
      attachmentsOf(plan, cat, p, v.alsoRemoved);
      int rooms = 0;
      for (const Piece& q : plan.pieces) {
        const PieceDef* qd = defOf(cat, q);
        rooms += (qd && isRoom(qd->category) && !q.remnant) ? 1 : 0;
      }
      if (rooms == 1)
        for (const Piece& q : plan.pieces) {
          const PieceDef* qd = defOf(cat, q);
          if (qd && qd->category == Category::Roof) v.alsoRemoved.push_back(q.uid);
        }
    }
  }
  v.blocker = 0;
  if (d->category == Category::Furniture) {
    v.cost = -double(d->cost) * rules.refundPct / 100.0 * p.condition10 / 1000.0;
  } else {
    v.cost = double(d->cost) * rules.demolishPct / 100.0;
    for (uint32_t u : v.alsoRemoved) {
      const PieceDef* ad = defOf(cat, plan.pieces[size_t(plan.indexOf(u))]);
      if (ad && ad->category == Category::Furniture)
        v.cost -= double(ad->cost) * rules.refundPct / 100.0 * plan.pieces[size_t(plan.indexOf(u))].condition10 / 1000.0;
    }
  }
  v.permit = d->permit && !p.remnant;
  v.permitFee = rules.permitFee;
  v.permitDays = rules.permitDays;
  const double due = v.cost + ((v.permit && !who.permitGranted) ? rules.permitFee : 0);
  if (due > who.wealth) { v.refusal = Refusal::CantAfford; return v; }
  if (v.permit && !who.permitGranted) { v.refusal = Refusal::NeedsPermit; return v; }
  return v;
}

} // namespace

Verdict checkAction(const Plan& plan, const Catalog& cat, const Rules& rules, const Builder& who, const Action& a) {
  if (a.kind == Action::Kind::Demolish) return checkDemolish(plan, cat, rules, who, a);
  Verdict v;
  const int di = cat.find(a.def);
  if (di < 0) { v.refusal = Refusal::UnknownPiece; return v; }
  const PieceDef& d = cat.pieces[size_t(di)];
  // Price, time and permit are filled in even when the action is refused, so
  // the UI can show the real tag next to the reason.
  v.cost = d.signature ? 0.0 : double(d.cost);
  v.buildDays = d.buildDays;
  v.permit = d.permit;
  v.permitFee = rules.permitFee;
  v.permitDays = rules.permitDays;
  v.refusal = personCheck(rules, who, d, allInOwnRoom(plan, cat, who, d, a.x, a.y, a.floor, a.rot));
  if (!v.ok()) return v;
  if (extendsBuilding(d) && who.buildingCondition < rules.minConditionToExtend) { v.refusal = Refusal::NeedsRepair; return v; }
  if (d.signature && who.signatureUsed) { v.refusal = Refusal::SignatureUsed; return v; }
  v.refusal = placeGeometry(plan, cat, rules, d, a, v.blocker);
  if (!v.ok()) return v;
  v.blocker = 0;
  const double due = v.cost + ((v.permit && !who.permitGranted) ? rules.permitFee : 0);
  if (due > who.wealth) { v.refusal = Refusal::CantAfford; return v; }
  if (v.permit && !who.permitGranted) { v.refusal = Refusal::NeedsPermit; return v; }
  return v;
}

namespace {
void removePiece(Plan& plan, uint32_t uid, Gone how, PersonKey by, Day on) {
  const int i = plan.indexOf(uid);
  if (i < 0) return;
  const Piece& p = plan.pieces[size_t(i)];
  Removed r;
  r.uid = p.uid; r.def = p.def; r.builder = p.builder; r.soul = p.soul;
  r.by = by; r.on = on; r.how = how; r.mark = p.mark;
  plan.removed.push_back(r);
  plan.pieces.erase(plan.pieces.begin() + i);
}
} // namespace

Verdict apply(Plan& plan, const Catalog& cat, const Rules& rules, const Builder& who, const Action& a, uint32_t* newUid) {
  if (newUid) *newUid = 0;
  Verdict v = checkAction(plan, cat, rules, who, a);
  if (!v.ok()) return v;
  if (a.kind == Action::Kind::Demolish) {
    for (uint32_t u : v.alsoRemoved) removePiece(plan, u, Gone::Demolished, who.person, who.today);
    removePiece(plan, a.uid, Gone::Demolished, who.person, who.today);
    return v;
  }
  const PieceDef& d = cat.pieces[size_t(cat.find(a.def))];
  // Roof style and room surfaces replace what was there.
  if (d.category == Category::Roof || d.category == Category::Surface) {
    std::vector<uint32_t> old;
    for (const Piece& p : plan.pieces) {
      const PieceDef* pd = defOf(cat, p);
      if (!pd || pd->category != d.category) continue;
      if (d.category == Category::Roof || (p.x == a.x && p.y == a.y && p.floor == a.floor)) old.push_back(p.uid);
    }
    for (uint32_t u : old) removePiece(plan, u, Gone::Replaced, who.person, who.today);
  }
  Piece p;
  p.uid = plan.nextUid++;
  p.def = d.id;
  p.x = a.x; p.y = a.y; p.floor = a.floor;
  p.side = (d.category == Category::Wall || d.category == Category::Door || d.category == Category::Window ||
            d.category == Category::Fence) ? a.side : Side::None;
  p.rot = a.rot & 3;
  p.builder = who.person;
  p.soul = who.soul;
  p.builtOn = who.today;
  p.readyOn = who.today + d.buildDays;
  if (d.signature) p.mark = a.mark;
  plan.pieces.push_back(p);
  if (newUid) *newUid = p.uid;
  return v;
}

Plan startingPlan(const Lot& lot, const Catalog& cat, const Rules& rules, int wide, int deep, int storeys, Day builtOn) {
  Plan p;
  p.lot = lot;
  Builder town;
  town.ageYears = 40;
  town.wealth = 1e12;
  town.owns = true;
  town.permitGranted = true;
  town.today = builtOn;
  if (wide > lot.width) wide = lot.width;
  const int x0 = (lot.width - wide) / 2, y0 = rules.setbackCells;
  for (int y = y0; y < y0 + deep; ++y)
    for (int x = x0; x < x0 + wide; ++x) apply(p, cat, rules, town, Action::place("room", x, y));
  for (int f = 1; f < storeys; ++f)
    for (int y = y0; y < y0 + deep; ++y)
      for (int x = x0; x < x0 + wide; ++x) apply(p, cat, rules, town, Action::place("room_upper", x, y, f));
  if (storeys > 1) apply(p, cat, rules, town, Action::place("stairs", x0 + wide - 1, y0 + deep - 1, 0));
  apply(p, cat, rules, town, Action::place("door", x0, y0, 0, Side::S));
  apply(p, cat, rules, town, Action::place("roof_gable", 0, 0));
  for (Piece& q : p.pieces) q.readyOn = builtOn; // already standing
  return p;
}

std::vector<Refusal> availability(const Plan& plan, const Catalog& cat, const Rules& rules, const Builder& who) {
  std::vector<Refusal> out;
  out.reserve(cat.pieces.size());
  for (const PieceDef& d : cat.pieces) {
    // Own-room pieces are possible for teens and tenants somewhere, so pass
    // "in own room" as true when they have one.
    Refusal r = personCheck(rules, who, d, !who.ownRoom.empty());
    if (r == Refusal::Ok && extendsBuilding(d) && who.buildingCondition < rules.minConditionToExtend) r = Refusal::NeedsRepair;
    if (r == Refusal::Ok && d.signature && who.signatureUsed) r = Refusal::SignatureUsed;
    const double due = (d.signature ? 0.0 : double(d.cost)) + ((d.permit && !who.permitGranted) ? rules.permitFee : 0);
    if (r == Refusal::Ok && due > who.wealth) r = Refusal::CantAfford; // same sum as checkAction()
    if (r == Refusal::Ok && (d.category == Category::UpperRoom || d.category == Category::Basement ||
                             d.category == Category::Roof || d.category == Category::Stairs) &&
        topFloor(plan, cat) < 0)
      r = Refusal::NoSupport;
    out.push_back(r);
  }
  return out;
}

} // namespace ihb
