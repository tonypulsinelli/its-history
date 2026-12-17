#include "ItsHistoryBuild/Edit.h"

#include "Geometry.h"

#include <algorithm>

namespace ihb {

const char* refusalName(Refusal r) {
  static const char* const k[] = {"Ok", "TooYoung", "TeenInteriorOnly", "NotOwner", "TenantOwnRoomOnly",
                                  "UnknownPiece", "OutsideLot", "InSetback", "Occupied", "NoSupport",
                                  "NotTouching", "NotInRoom", "NotInYard", "TooTall", "TooMuchCover",
                                  "NeedsRepair", "NeedsPermit", "CantAfford", "NoSuchPiece", "HoldsUp",
                                  "SignatureUsed", "TooSteep", "CantMove"};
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
    case Refusal::CantMove: return "That can't be picked up and moved.";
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

Action Action::restore(uint32_t uid) {
  Action a;
  a.kind = Kind::Restore;
  a.uid = uid;
  return a;
}

Action Action::move(uint32_t uid, int x, int y, int floor, Side side, int rot) {
  Action a;
  a.kind = Kind::Move;
  a.uid = uid;
  a.x = x; a.y = y; a.floor = floor; a.side = side; a.rot = rot & 3;
  return a;
}

bool movable(const PieceDef& d) { return d.category == Category::Furniture || d.category == Category::Garden; }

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
  if (!(who.ageYears >= rules.teenAge)) return Refusal::TooYoung; // NaN age is too young
  // Teens (Apoth/TP, 16 Dec 2026): any interior work anywhere in the home, no additions.
  if (!(who.ageYears >= rules.adultAge) && !d.teen) return Refusal::TeenInteriorOnly;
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
      // Same bounds as load() checks, so an edit never makes an unloadable save (QA-LF-BLD-3).
      if (!plan.inLot(a.x, a.y) || a.floor < -10 || a.floor > 10) return Refusal::OutsideLot;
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
  if (!(due <= who.wealth)) { v.refusal = Refusal::CantAfford; return v; }
  if (v.permit && !who.permitGranted) { v.refusal = Refusal::NeedsPermit; return v; }
  return v;
}

Verdict checkRestore(const Plan& plan, const Catalog& cat, const Rules& rules, const Builder& who, const Action& a) {
  Verdict v;
  const int i = plan.indexOf(a.uid);
  if (i < 0) { v.refusal = Refusal::NoSuchPiece; return v; }
  const Piece& p = plan.pieces[size_t(i)];
  const PieceDef* d = defOf(cat, p);
  if (!d) { v.refusal = Refusal::UnknownPiece; return v; }
  v.permitFee = rules.permitFee;
  v.permitDays = rules.permitDays;
  if (p.remnant) {
    // Rebuilt where it stood: a new piece's price, days and permit.
    v.cost = double(d->cost);
    v.buildDays = d->buildDays;
    v.permit = d->permit;
  } else {
    // The worn share of its price, whole units, rounded up.
    const int worn = 1000 - (p.condition10 < 0 ? 0 : p.condition10 > 1000 ? 1000 : p.condition10);
    v.cost = double((d->cost * worn + 999) / 1000);
  }
  v.refusal = personCheck(rules, who, *d, allInOwnRoom(plan, cat, who, *d, p.x, p.y, p.floor, p.rot));
  if (!v.ok()) return v;
  if (p.remnant) {
    if (extendsBuilding(*d) && !(who.buildingCondition >= rules.minConditionToExtend)) { v.refusal = Refusal::NeedsRepair; return v; }
    // The spot must still be free: check it as a new piece on the plan without the remnant.
    Plan without = plan;
    without.pieces.erase(without.pieces.begin() + i);
    v.refusal = placeGeometry(without, cat, rules, *d, Action::place(p.def, p.x, p.y, p.floor, p.side, p.rot), v.blocker);
    if (!v.ok()) return v;
    v.blocker = 0;
  }
  const double due = v.cost + ((v.permit && !who.permitGranted) ? rules.permitFee : 0);
  if (!(due <= who.wealth)) { v.refusal = Refusal::CantAfford; return v; }
  if (v.permit && !who.permitGranted) { v.refusal = Refusal::NeedsPermit; return v; }
  return v;
}

// Move: free and instant, so only who may touch it and where it goes can refuse it.
Verdict checkMove(const Plan& plan, const Catalog& cat, const Rules& rules, const Builder& who, const Action& a) {
  Verdict v;
  const int i = plan.indexOf(a.uid);
  if (i < 0) { v.refusal = Refusal::NoSuchPiece; return v; }
  const Piece& p = plan.pieces[size_t(i)];
  const PieceDef* d = defOf(cat, p);
  if (!d) { v.refusal = Refusal::UnknownPiece; return v; }
  if (!movable(*d) || p.remnant || p.readyOn > who.today) { v.refusal = Refusal::CantMove; return v; }
  // Person rules at both ends: as demolishing it where it is, and as placing it where it goes.
  v.refusal = personCheck(rules, who, *d, allInOwnRoom(plan, cat, who, *d, p.x, p.y, p.floor, p.rot));
  if (!v.ok()) return v;
  v.refusal = personCheck(rules, who, *d, allInOwnRoom(plan, cat, who, *d, a.x, a.y, a.floor, a.rot));
  if (!v.ok()) return v;
  Plan without = plan;
  without.pieces.erase(without.pieces.begin() + i);
  v.refusal = placeGeometry(without, cat, rules, *d, Action::place(p.def, a.x, a.y, a.floor, a.side, a.rot), v.blocker);
  if (!v.ok()) return v;
  v.blocker = 0;
  return v;
}

} // namespace

Verdict checkAction(const Plan& plan, const Catalog& cat, const Rules& rules, const Builder& who, const Action& a) {
  if (a.kind == Action::Kind::Demolish) return checkDemolish(plan, cat, rules, who, a);
  if (a.kind == Action::Kind::Restore) return checkRestore(plan, cat, rules, who, a);
  if (a.kind == Action::Kind::Move) return checkMove(plan, cat, rules, who, a);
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
  if (extendsBuilding(d) && !(who.buildingCondition >= rules.minConditionToExtend)) { v.refusal = Refusal::NeedsRepair; return v; }
  if (d.signature && who.signatureUsed) { v.refusal = Refusal::SignatureUsed; return v; }
  v.refusal = placeGeometry(plan, cat, rules, d, a, v.blocker);
  if (!v.ok()) return v;
  v.blocker = 0;
  const double due = v.cost + ((v.permit && !who.permitGranted) ? rules.permitFee : 0);
  if (!(due <= who.wealth)) { v.refusal = Refusal::CantAfford; return v; }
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
  if (a.kind == Action::Kind::Restore) {
    Piece& p = plan.pieces[size_t(plan.indexOf(a.uid))];
    if (p.remnant) {
      p.remnant = false;
      p.readyOn = who.today + v.buildDays;
    }
    p.condition10 = 1000;
    p.renovator = who.person; // builder, soul and mark stay
    return v;
  }
  if (a.kind == Action::Kind::Move) {
    Piece& p = plan.pieces[size_t(plan.indexOf(a.uid))];
    p.x = a.x; p.y = a.y; p.floor = a.floor;
    p.side = Side::None; // movable pieces sit on cells, not edges
    p.rot = a.rot & 3;
    return v; // uid, builder, soul, mark, condition, renovator, builtOn and place in build order stay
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

namespace {

// The town, or a probe: an adult owner with money and permits, so only where
// a piece goes can refuse it.
Builder townBuilder(Day today) {
  Builder b;
  b.ageYears = 40;
  b.wealth = 1e12;
  b.owns = true;
  b.permitGranted = true;
  b.today = today;
  return b;
}

// A house's footprint: `cells` ground rooms filled row by row from (x0, y0),
// `wide` to a row, so only the back row can be short.
struct HouseShape {
  int x0 = 0, y0 = 0, wide = 1, cells = 0, storeys = 1;
  int doorX = 0;        // the front door, on the street (S) side of the front row
  bool windows = false; // starter kits add windows; the town's starting house has none
};

// The actions that build a shape, in an order that always has support:
// rooms, upper rooms, stairs (on the last room), door, windows, roof.
std::vector<Action> houseActions(const HouseShape& s) {
  std::vector<Action> out;
  const int w = s.wide < 1 ? 1 : s.wide;
  for (int i = 0; i < s.cells; ++i) out.push_back(Action::place("room", s.x0 + i % w, s.y0 + i / w));
  for (int f = 1; f < s.storeys; ++f)
    for (int i = 0; i < s.cells; ++i) out.push_back(Action::place("room_upper", s.x0 + i % w, s.y0 + i / w, f));
  if (s.storeys > 1 && s.cells > 0)
    out.push_back(Action::place("stairs", s.x0 + (s.cells - 1) % w, s.y0 + (s.cells - 1) / w, 0));
  out.push_back(Action::place("door", s.doorX, s.y0, 0, Side::S));
  if (s.windows && s.cells > 0) {
    const int front = s.cells < w ? s.cells : w; // cells in the front row
    const int right = s.x0 + front - 1;
    if (front > 1) out.push_back(Action::place("window", right != s.doorX ? right : s.x0, s.y0, 0, Side::S));
    out.push_back(Action::place("window", right, s.y0, 0, Side::E));
    for (int f = 1; f < s.storeys; ++f) out.push_back(Action::place("window", s.doorX, s.y0, f, Side::S));
  }
  out.push_back(Action::place("roof_gable", 0, 0));
  return out;
}

} // namespace

Plan startingPlan(const Lot& lot, const Catalog& cat, const Rules& rules, int wide, int deep, int storeys, Day builtOn) {
  Plan p;
  p.lot = lot;
  const Builder town = townBuilder(builtOn);
  if (wide > lot.width) wide = lot.width;
  HouseShape s;
  s.wide = wide;
  s.cells = wide > 0 && deep > 0 ? wide * deep : 0;
  s.storeys = storeys;
  s.x0 = (lot.width - wide) / 2;
  s.y0 = rules.setbackCells;
  s.doorX = s.x0;
  for (const Action& a : houseActions(s)) apply(p, cat, rules, town, a); // as much as the lot allows
  for (Piece& q : p.pieces) q.readyOn = builtOn; // already standing
  return p;
}

// ---------------------------------------------------------------- empty lots (BLD-06)

bool habitable(const Plan& plan, const Catalog& cat, Day today, std::string* why) {
  // Whether a finished ground room stands at (x, y).
  auto finishedRoom = [&](int x, int y) -> bool {
    for (const Piece& p : plan.pieces) {
      if (p.remnant || p.floor != 0 || p.x != x || p.y != y || p.readyOn > today) continue;
      const PieceDef* d = defOf(cat, p);
      if (d && d->category == Category::Room) return true;
    }
    return false;
  };
  bool anyRoom = false, room = false, anyDoor = false, door = false, doorReady = false, anyRoof = false, roof = false;
  for (const Piece& p : plan.pieces) {
    if (p.remnant) continue;
    const PieceDef* d = defOf(cat, p);
    if (!d) continue;
    const bool ready = p.readyOn <= today;
    if (d->category == Category::Room && p.floor == 0) {
      anyRoom = true;
      room = room || ready;
    } else if (d->category == Category::Roof) {
      anyRoof = true;
      roof = roof || ready;
    } else if (d->category == Category::Door && p.floor == 0 && p.side != Side::None) {
      // Its own cell is (x, y); the edge's other cell must not be a room.
      int ax, ay, bx, by;
      edgeCells(edgeOf(p.x, p.y, 0, p.side), ax, ay, bx, by);
      const bool mineIsA = ax == p.x && ay == p.y;
      const int ox = mineIsA ? bx : ax, oy = mineIsA ? by : ay;
      if (roomAt(plan, cat, ox, oy, 0) || !roomAt(plan, cat, p.x, p.y, 0)) continue; // not a way in
      anyDoor = true;
      doorReady = doorReady || ready;
      door = door || (ready && finishedRoom(p.x, p.y));
    }
  }
  const char* reason = nullptr;
  if (!anyRoom) reason = "There's no house here yet.";
  else if (!room) reason = "The rooms aren't finished yet.";
  else if (!anyDoor) reason = "There's no door to the outside.";
  else if (!door) reason = doorReady ? "The room by the front door isn't finished yet." : "The front door isn't finished yet.";
  else if (!anyRoof) reason = "There's no roof.";
  else if (!roof) reason = "The roof isn't finished yet.";
  if (why) *why = reason ? reason : "";
  return reason == nullptr;
}

int lotPrice(const Lot& lot, const Rules& rules) {
  const int cells = (lot.width > 0 ? lot.width : 0) * (lot.depth > 0 ? lot.depth : 0);
  return cells * rules.lotPricePerCell * (lot.kind == LotKind::House ? 1 : 2);
}

std::vector<Action> houseKit(const Plan& plan, const Catalog& cat, const Rules& rules, int rooms, int storeys) {
  const Lot& lot = plan.lot;
  const int maxStoreys = lot.kind == LotKind::House ? rules.maxStoreysHouse : rules.maxStoreysShop;
  if (storeys > maxStoreys) storeys = maxStoreys;
  if (storeys < 1) storeys = 1;
  const int area = (lot.width > 0 ? lot.width : 0) * (lot.depth > 0 ? lot.depth : 0);
  const int cover = rules.maxCoveragePct * area / 100 - groundRoomCells(plan, cat);
  const int depthFree = lot.depth - rules.setbackCells;
  if (rooms > cover) rooms = cover;
  if (rooms > lot.width * depthFree) rooms = lot.width * depthFree;
  const Builder probe = townBuilder(0);
  // Largest house first; per size the squarest footprint (wider on ties),
  // then the spot nearest the front and the middle of the frontage.
  for (int n = rooms; n >= 1; --n) {
    std::vector<int> widths;
    for (int w = 1; w <= n && w <= lot.width; ++w)
      if ((n + w - 1) / w <= depthFree) widths.push_back(w);
    std::stable_sort(widths.begin(), widths.end(), [n](int a, int b) {
      const int da = (n + a - 1) / a, db = (n + b - 1) / b;
      const int sa = a > da ? a - da : da - a, sb = b > db ? b - db : db - b;
      return sa != sb ? sa < sb : a > b;
    });
    for (int w : widths) {
      const int deep = (n + w - 1) / w;
      for (int y0 = rules.setbackCells; y0 + deep <= lot.depth; ++y0) {
        const int mid = (lot.width - w) / 2;
        for (int k = 0; k <= 2 * lot.width; ++k) {
          // mid, mid - 1, mid + 1, mid - 2, ...
          const int x0 = k == 0 ? mid : (k % 2 ? mid - (k + 1) / 2 : mid + k / 2);
          if (x0 < 0 || x0 + w > lot.width) continue;
          HouseShape s;
          s.x0 = x0; s.y0 = y0; s.wide = w; s.cells = n; s.storeys = storeys;
          s.doorX = x0 + ((n < w ? n : w) - 1) / 2;
          s.windows = true;
          std::vector<Action> kit = houseActions(s);
          Plan trial = plan;
          bool fits = true;
          for (size_t i = 0; i < kit.size() && fits; ++i) fits = apply(trial, cat, rules, probe, kit[i]).ok();
          if (fits) return kit;
        }
      }
    }
  }
  return std::vector<Action>();
}

namespace {

// Checks and applies a kit on `work` (a copy the caller may keep), pricing
// every action even after the first refusal.
Verdict runKit(Plan& work, const Catalog& cat, const Rules& rules, const Builder& who, const std::vector<Action>& kit) {
  Verdict total;
  total.permitFee = 0;
  total.permitDays = 0;
  Builder probe = who; // the real person; money and permits are summed here instead
  probe.wealth = 1e15;
  probe.permitGranted = true;
  if (topFloor(work, cat) == -2) probe.buildingCondition = 100; // an empty lot: nothing to repair
  long long placeCost = 0;
  double otherCost = 0;
  int permits = 0;
  for (const Action& a : kit) {
    const Verdict v = total.ok() ? apply(work, cat, rules, probe, a) : checkAction(work, cat, rules, probe, a);
    if (a.kind == Action::Kind::Place) placeCost += (long long)v.cost; // whole catalog prices
    else otherCost += v.cost;
    if (v.buildDays > total.buildDays) total.buildDays = v.buildDays;
    permits += v.permit ? 1 : 0;
    if (!v.ok() && total.ok()) {
      total.refusal = v.refusal;
      total.blocker = v.blocker;
    }
  }
  const long long discount = placeCost * rules.kitDiscountPct / 100;
  total.cost = double(placeCost - discount) + otherCost;
  total.permit = permits > 0;
  total.permitFee = total.permit ? rules.permitFee : 0; // one application covers the whole house
  total.permitDays = total.permit ? rules.permitDays : 0;
  if (total.ok()) {
    const double due = total.cost + ((total.permit && !who.permitGranted) ? total.permitFee : 0);
    if (!(due <= who.wealth)) total.refusal = Refusal::CantAfford;
  }
  return total;
}

} // namespace

Verdict priceKit(const Plan& plan, const Catalog& cat, const Rules& rules, const Builder& who,
                 const std::vector<Action>& kit) {
  Plan work = plan;
  return runKit(work, cat, rules, who, kit);
}

Verdict applyKit(Plan& plan, const Catalog& cat, const Rules& rules, const Builder& who,
                 const std::vector<Action>& kit) {
  Plan work = plan;
  Verdict v = runKit(work, cat, rules, who, kit);
  if (v.ok() && v.permit && !who.permitGranted) v.refusal = Refusal::NeedsPermit;
  if (v.ok()) plan = work;
  return v;
}

std::vector<Refusal> availability(const Plan& plan, const Catalog& cat, const Rules& rules, const Builder& who) {
  std::vector<Refusal> out;
  out.reserve(cat.pieces.size());
  for (const PieceDef& d : cat.pieces) {
    // A tenant can place own-room pieces somewhere when they have a room, so
    // pass "in own room" as true then.
    Refusal r = personCheck(rules, who, d, !who.ownRoom.empty());
    if (r == Refusal::Ok && extendsBuilding(d) && !(who.buildingCondition >= rules.minConditionToExtend)) r = Refusal::NeedsRepair;
    if (r == Refusal::Ok && d.signature && who.signatureUsed) r = Refusal::SignatureUsed;
    const double due = (d.signature ? 0.0 : double(d.cost)) + ((d.permit && !who.permitGranted) ? rules.permitFee : 0);
    if (r == Refusal::Ok && !(due <= who.wealth)) r = Refusal::CantAfford; // same sum as checkAction()
    if (r == Refusal::Ok && (d.category == Category::UpperRoom || d.category == Category::Basement ||
                             d.category == Category::Roof || d.category == Category::Stairs) &&
        topFloor(plan, cat) < 0)
      r = Refusal::NoSupport;
    out.push_back(r);
  }
  return out;
}

} // namespace ihb
