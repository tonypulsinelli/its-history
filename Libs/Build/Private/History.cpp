#include "ItsHistoryBuild/History.h"

#include "Geometry.h"

#include <algorithm>

namespace ihb {

const char* fateName(Fate f) {
  switch (f) {
    case Fate::Kept: return "Kept";
    case Fate::Renovated: return "Renovated";
    case Fate::Replaced: return "Replaced";
    case Fate::Demolished: return "Demolished";
    case Fate::Ruined: return "Ruined";
    case Fate::Remnant: return "Remnant";
  }
  return "?";
}

uint64_t mix(uint64_t x) {
  x += 0x9E3779B97F4A7C15ULL;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
  return x ^ (x >> 31);
}

int rollBp(uint64_t seed, uint32_t uid, int salt) {
  const uint64_t k = mix(seed ^ mix((uint64_t(uid) << 20) ^ uint64_t(uint32_t(salt))));
  return int(k % 10000ULL);
}

namespace {

int clampInt(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// Affinity -1..1 to a whole percent, rounded half away from zero (no libm).
int pct(double a) {
  const double s = a * 100.0;
  return s >= 0 ? int(s + 0.5) : -int(-s + 0.5);
}

const Regard* regardFor(const OwnerSpan& o, PersonKey builder) {
  if (builder == kNobody) return nullptr;
  for (const Regard& r : o.regard)
    if (r.builder == builder) return &r;
  return nullptr;
}

bool restsOnIt(const Plan& plan, const Catalog& cat, const Piece& p) {
  return (p.floor >= 0 && roomAt(plan, cat, p.x, p.y, p.floor + 1)) ||
         (p.floor == 0 && roomAt(plan, cat, p.x, p.y, -1)) || stairsAt(plan, cat, p.x, p.y, p.floor) ||
         stairsAt(plan, cat, p.x, p.y, p.floor - 1);
}

// Walls, surfaces and furniture of a room cell (as Edit.cpp does on demolish).
void attachments(const Plan& plan, const Catalog& cat, const Piece& room, std::vector<uint32_t>& out) {
  for (const Piece& p : plan.pieces) {
    if (p.uid == room.uid || p.remnant || p.floor != room.floor) continue;
    const PieceDef* d = defOf(cat, p);
    if (!d) continue;
    if (d->category == Category::Wall || d->category == Category::Door || d->category == Category::Window) {
      int ax, ay, bx, by;
      edgeCells(edgeOf(p.x, p.y, p.floor, p.side), ax, ay, bx, by);
      if ((ax == room.x && ay == room.y && !roomAt(plan, cat, bx, by, p.floor)) ||
          (bx == room.x && by == room.y && !roomAt(plan, cat, ax, ay, p.floor)))
        out.push_back(p.uid);
    } else if (d->category == Category::Surface) {
      if (p.x == room.x && p.y == room.y) out.push_back(p.uid);
    } else if (d->category == Category::Furniture && !d->outdoor) {
      const Rect cell{room.x * kSubPerCell, room.y * kSubPerCell, (room.x + 1) * kSubPerCell, (room.y + 1) * kSubPerCell};
      if (overlaps(furnitureRect(*d, p.x, p.y, p.rot), cell)) out.push_back(p.uid);
    }
  }
}

void drop(Plan& plan, uint32_t uid, Gone how, PersonKey by, Day on, Fate fate, std::vector<FateEvent>& events) {
  const int i = plan.indexOf(uid);
  if (i < 0) return;
  const Piece& p = plan.pieces[size_t(i)];
  Removed r;
  r.uid = p.uid; r.def = p.def; r.builder = p.builder; r.soul = p.soul;
  r.by = by; r.on = on; r.how = how; r.mark = p.mark;
  plan.removed.push_back(r);
  events.push_back(FateEvent{p.uid, p.def, fate, by, on});
  plan.pieces.erase(plan.pieces.begin() + i);
}

// Which pieces fall at Ruin (the building still stands in part) and which
// only at Empty lot.
bool fallsAtRuin(Category c) {
  return c == Category::UpperRoom || c == Category::Roof || c == Category::Porch || c == Category::Fence ||
         c == Category::Furniture || c == Category::Surface || c == Category::Stairs || c == Category::Garden ||
         c == Category::Paving;
}

} // namespace

std::vector<FateEvent> ageThroughGap(Plan& plan, const Catalog& cat, const Rules& rules, const GapInput& gap) {
  std::vector<FateEvent> events;
  std::vector<uint32_t> renovated;

  for (size_t oi = 0; oi < gap.owners.size(); ++oi) {
    const OwnerSpan& o = gap.owners[oi];
    std::vector<uint32_t> uids;
    for (const Piece& p : plan.pieces) uids.push_back(p.uid);
    for (uint32_t uid : uids) {
      const int i = plan.indexOf(uid);
      if (i < 0) continue; // went with a room earlier in this pass
      const Piece p = plan.pieces[size_t(i)];
      const PieceDef* d = defOf(cat, p);
      if (!d || p.remnant) continue;
      if (p.builder != kNobody && p.builder == o.owner) continue; // nobody tears out their own work
      const Durability dur = durabilityOf(d->category);
      int removeBp = dur == Durability::Decor ? rules.replaceDecorBp
                     : dur == Durability::Yard ? rules.demolishYardBp
                                               : rules.demolishStructureBp;
      removeBp = removeBp * (150 - d->keepPct) / 100;
      if (const Regard* rg = regardFor(o, p.builder)) {
        removeBp = removeBp * (100 - rules.affinityEffectPct * clampInt(pct(rg->affinity), -100, 100) / 100) / 100;
        if (rg->kin) removeBp = removeBp * rules.kinKeepPct / 100;
      }
      if (gap.listed) removeBp = removeBp * rules.listedKeepPct / 100;
      const bool holds = isRoom(d->category) && restsOnIt(plan, cat, p);
      // Bare walls stay with their room; a house is never left without a roof.
      bool canRemove = !holds && d->category != Category::Wall && d->category != Category::Roof;
      // Nor without a way in: the last door to the outside stays (QA-LF-BLD-4), and so
      // does a room whose removal would take every outside door with it.
      if (canRemove) {
        const int doors = exteriorDoorCount(plan, cat);
        if (doors > 0 && isExteriorDoor(plan, cat, p) && doors == 1) canRemove = false;
        if (canRemove && doors > 0 && isRoom(d->category)) {
          std::vector<uint32_t> with;
          attachments(plan, cat, p, with);
          int going = 0;
          for (uint32_t u : with) {
            const int at = plan.indexOf(u);
            if (at >= 0 && isExteriorDoor(plan, cat, plan.pieces[size_t(at)])) ++going;
          }
          if (going == doors) canRemove = false;
        }
      }
      if (canRemove && rollBp(gap.seed, uid, int(oi) * 2) < removeBp) {
        if (isRoom(d->category)) {
          std::vector<uint32_t> with;
          attachments(plan, cat, p, with);
          for (uint32_t u : with) drop(plan, u, Gone::Demolished, o.owner, o.from, Fate::Demolished, events);
        }
        const bool decor = dur == Durability::Decor;
        drop(plan, uid, decor ? Gone::Replaced : Gone::Demolished, o.owner, o.from,
             decor ? Fate::Replaced : Fate::Demolished, events);
        continue;
      }
      if (o.wealth >= rules.renovateMinWealth && dur != Durability::Decor && d->wearPct > 0 &&
          rollBp(gap.seed, uid, int(oi) * 2 + 1) < rules.renovateBp) {
        plan.pieces[size_t(i)].renovator = o.owner;
        if (std::find(renovated.begin(), renovated.end(), uid) == renovated.end()) renovated.push_back(uid);
        events.push_back(FateEvent{uid, p.def, Fate::Renovated, o.owner, o.from});
      }
    }
  }

  // Wear: each piece follows the building, at its own rate.
  int b10 = int(gap.conditionAfter * 10.0 + 0.5);
  b10 = clampInt(b10, 0, 1000);
  for (Piece& p : plan.pieces) {
    const PieceDef* d = defOf(cat, p);
    const int rate = d ? d->wearPct : 100;
    int c = clampInt(1000 - (1000 - b10) * rate / 100, 0, 1000);
    if (std::find(renovated.begin(), renovated.end(), p.uid) != renovated.end())
      c = std::max(c, std::min(1000, std::max(b10, rules.renovatedCondition * 10)));
    if (p.remnant) c = std::min(c, p.condition10);
    p.condition10 = c;
  }

  // Ruin and empty lot.
  const bool ruin = gap.conditionAfter < gap.ruinBelow;
  const bool empty = gap.conditionAfter < gap.emptyLotBelow;
  if (ruin) {
    std::vector<uint32_t> uids;
    for (const Piece& p : plan.pieces) uids.push_back(p.uid);
    for (uint32_t uid : uids) {
      const int i = plan.indexOf(uid);
      if (i < 0) continue;
      Piece& p = plan.pieces[size_t(i)];
      const PieceDef* d = defOf(cat, p);
      if (!d || p.remnant) continue;
      if (!empty && !fallsAtRuin(d->category)) continue;
      if (d->survivor) {
        p.remnant = true;
        events.push_back(FateEvent{uid, p.def, Fate::Remnant, kNobody, gap.dayAfter});
      } else {
        if (isRoom(d->category)) {
          std::vector<uint32_t> with;
          attachments(plan, cat, p, with);
          for (uint32_t u : with) {
            const int wi = plan.indexOf(u);
            const PieceDef* wd = wi >= 0 ? defOf(cat, plan.pieces[size_t(wi)]) : nullptr;
            if (wd && wd->survivor) continue; // remnant handled in its own turn
            drop(plan, u, Gone::Ruined, kNobody, gap.dayAfter, Fate::Ruined, events);
          }
        }
        drop(plan, uid, Gone::Ruined, kNobody, gap.dayAfter, Fate::Ruined, events);
      }
    }
  }
  return events;
}

std::vector<Echo> recognise(const Plan& plan, const Catalog& cat, SoulKey soul) {
  std::vector<Echo> out;
  if (soul == kNobody) return out;
  for (const Piece& p : plan.pieces) {
    if (p.soul != soul) continue;
    const PieceDef* d = defOf(cat, p);
    Echo e;
    e.uid = p.uid;
    e.def = p.def;
    e.mark = p.mark;
    e.restoredByOther = p.renovator != kNobody && p.renovator != p.builder;
    int s = 30 + p.condition10 / 50;
    if (d && d->signature) s += 40;
    if (d && durabilityOf(d->category) == Durability::Structure) s += 10;
    if (p.remnant) s += 10;
    e.strength = clampInt(s, 0, 100);
    out.push_back(e);
  }
  for (const Removed& r : plan.removed) {
    if (r.soul != soul || r.how == Gone::Replaced) continue; // swapped decor leaves no trace
    const int di = cat.find(r.def);
    Echo e;
    e.uid = r.uid;
    e.def = r.def;
    e.mark = r.mark;
    e.missing = true;
    e.strength = 20 + ((di >= 0 && cat.pieces[size_t(di)].signature) ? 20 : 0);
    out.push_back(e);
  }
  std::stable_sort(out.begin(), out.end(), [](const Echo& a, const Echo& b) {
    return a.strength != b.strength ? a.strength > b.strength : a.uid < b.uid;
  });
  return out;
}

} // namespace ihb
