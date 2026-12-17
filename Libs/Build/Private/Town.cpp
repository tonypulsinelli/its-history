#include "ItsHistoryBuild/Town.h"

#include "ItsHistoryBuild/History.h"

#include "Geometry.h"

namespace ihb {

namespace {

// Salts for the top-level rolls (uid 0): one per decision, so they never correlate.
enum : int { kSaltChance = 1, kSaltRepair = 2, kSaltExtension = 3, kSaltRoom = 4, kSaltCategory = 5,
             kSaltPiece = 6, kSaltSpot = 7, kSaltRoof = 8 };

// A whole number 0..n-1 from the seed (n > 0).
size_t pick(uint64_t seed, int salt, size_t n) {
  return size_t(mix(seed ^ mix(0xC0FFEEULL + uint64_t(uint32_t(salt)))) % uint64_t(n));
}

// Index into `weights` (all >= 1), heavier more likely.
size_t pickWeighted(uint64_t seed, int salt, const std::vector<long long>& weights) {
  long long total = 0;
  for (long long w : weights) total += w;
  long long r = (long long)pick(seed, salt, size_t(total));
  for (size_t i = 0; i < weights.size(); ++i) {
    if (r < weights[i]) return i;
    r -= weights[i];
  }
  return weights.size() - 1;
}

// The owner as the town treats them: permits as town_npc_permits says, never a signature.
Builder townsperson(const Builder& owner, const Rules& rules) {
  Builder who = owner;
  who.permitGranted = rules.townNpcPermits != 0;
  who.signatureUsed = true;
  return who;
}

// The yard categories a household picks from, in a fixed order.
enum class Yard : uint8_t { Porch, Pool, Paving, Fence, Garden, Tree, Outdoor, Count };
bool inYardKind(const PieceDef& d, Yard y) {
  switch (y) {
    case Yard::Porch: return d.category == Category::Porch;
    case Yard::Pool: return d.category == Category::Pool;
    case Yard::Paving: return d.category == Category::Paving;
    case Yard::Fence: return d.category == Category::Fence;
    case Yard::Garden: return d.category == Category::Garden;
    case Yard::Tree: return d.category == Category::Tree;
    case Yard::Outdoor: return d.category == Category::Furniture && d.outdoor;
    default: return false;
  }
}

struct Chooser {
  const Plan& plan;
  const Catalog& cat;
  const Rules& rules;
  Builder who;
  long long budget;

  // Allowed, and the whole bill (piece plus any permit fee) within budget.
  bool fits(const Action& a) const {
    const Verdict v = checkAction(plan, cat, rules, who, a);
    if (!v.ok()) return false;
    const double due = v.cost + (v.permit ? double(rules.permitFee) : 0.0);
    return due <= double(budget);
  }
  // The cheapest a new piece of this def can be.
  bool mightAfford(const PieceDef& d) const {
    return (long long)d.cost + (d.permit ? rules.permitFee : 0) <= budget;
  }

  // Every spot on the lot a new `d` fits.
  void spots(const PieceDef& d, std::vector<Action>& out) const {
    const int W = plan.lot.width, D = plan.lot.depth;
    for (int y = 0; y < D; ++y)
      for (int x = 0; x < W; ++x) {
        if (d.category == Category::Fence) {
          const Side sides[] = {Side::S, Side::E, Side::N, Side::W};
          for (Side s : sides) {
            // Each edge once: N/E of every cell, S/W only on the lot's border.
            if ((s == Side::S && y != 0) || (s == Side::W && x != 0)) continue;
            const Action a = Action::place(d.id, x, y, 0, s);
            if (fits(a)) out.push_back(a);
          }
        } else if (d.category == Category::Furniture) {
          const Action a = Action::place(d.id, x * kSubPerCell, y * kSubPerCell);
          if (fits(a)) out.push_back(a);
        } else {
          const int rots = d.w != d.d ? 2 : 1;
          for (int r = 0; r < rots; ++r) {
            const Action a = Action::place(d.id, x, y, 0, Side::None, r);
            if (fits(a)) out.push_back(a);
          }
        }
      }
  }

  // Repairs: remnants rebuilt, worn structure and yard pieces restored, worn town roofs replaced.
  bool repair(uint64_t seed, Action& out) const {
    std::vector<Action> cands;
    std::vector<long long> need;
    bool roofIsTowns = true; // every roof piece is the town's or a townsperson's, unmarked
    for (const Piece& p : plan.pieces) {
      const PieceDef* d = defOf(cat, p);
      if (d && d->category == Category::Roof && !p.remnant && (p.soul != kNobody || d->signature || !p.mark.empty()))
        roofIsTowns = false;
    }
    for (const Piece& p : plan.pieces) {
      const PieceDef* d = defOf(cat, p);
      if (!d || p.readyOn > who.today) continue;
      if (p.remnant) {
        const Action a = Action::restore(p.uid);
        if (fits(a)) { cands.push_back(a); need.push_back(1000); }
        continue;
      }
      if (durabilityOf(d->category) == Durability::Decor || d->wearPct <= 0) continue;
      if (p.condition10 >= rules.townWornBelowPct * 10) continue;
      const long long n = 1000 - p.condition10;
      if (d->category == Category::Roof && roofIsTowns) {
        // A new roof style, any that fits (the same style again is fine).
        std::vector<Action> roofs;
        for (const PieceDef& r : cat.pieces)
          if (r.category == Category::Roof && !r.signature) {
            const Action a = Action::place(r.id, 0, 0);
            if (fits(a)) roofs.push_back(a);
          }
        if (!roofs.empty()) {
          cands.push_back(roofs[pick(seed, kSaltRoof, roofs.size())]);
          need.push_back(n);
          continue;
        }
        // No new roof allowed (a run-down house can't take new structure): mend this one.
      }
      const Action a = Action::restore(p.uid);
      if (fits(a)) { cands.push_back(a); need.push_back(n); }
    }
    if (cands.empty()) return false;
    out = cands[pickWeighted(seed, kSaltRepair, need)];
    return true;
  }

  bool extension(uint64_t seed, Action& out) const {
    const int maxStoreys = plan.lot.kind == LotKind::House ? rules.maxStoreysHouse : rules.maxStoreysShop;
    std::vector<Action> cands;
    for (int f = 0; f < maxStoreys; ++f)
      for (int y = 0; y < plan.lot.depth; ++y)
        for (int x = 0; x < plan.lot.width; ++x) {
          const Action a = Action::place(f == 0 ? "room" : "room_upper", x, y, f);
          if (fits(a)) cands.push_back(a);
        }
    if (cands.empty()) return false;
    out = cands[pick(seed, kSaltRoom, cands.size())];
    return true;
  }

  bool yard(uint64_t seed, Action& out) const {
    const size_t n = size_t(Yard::Count);
    const size_t start = pick(seed, kSaltCategory, n);
    for (size_t k = 0; k < n; ++k) {
      const Yard y = Yard((start + k) % n);
      std::vector<const PieceDef*> defs;
      for (const PieceDef& d : cat.pieces)
        if (inYardKind(d, y) && !d.signature && mightAfford(d)) defs.push_back(&d);
      if (defs.empty()) continue;
      // A piece in the category, then a spot; the next piece if it fits nowhere.
      const size_t first = pick(seed, kSaltPiece, defs.size());
      for (size_t j = 0; j < defs.size(); ++j) {
        std::vector<Action> where;
        spots(*defs[(first + j) % defs.size()], where);
        if (where.empty()) continue;
        out = where[pick(seed, kSaltSpot, where.size())];
        return true;
      }
    }
    return false;
  }
};

} // namespace

bool townProjectRolls(const Rules& rules, uint64_t seed) {
  return rollBp(seed, 0, kSaltChance) < rules.townProjectChanceBp;
}

std::vector<Action> townProject(const Plan& plan, const Catalog& cat, const Rules& rules, const Builder& owner,
                                uint64_t seed) {
  std::vector<Action> out;
  if (!(owner.ageYears >= rules.adultAge) || !owner.owns || !(owner.wealth >= 1.0)) return out;
  if (!townProjectRolls(rules, seed)) return out;
  // Whole units: no float rounding can move a choice.
  const long long wealth = owner.wealth > 1e15 ? (long long)1e15 : (long long)owner.wealth;
  const Chooser c{plan, cat, rules, townsperson(owner, rules), wealth * rules.townProjectMaxCostPct / 100};
  if (c.budget <= 0) return out;
  Action a;
  if (c.repair(seed, a)) { out.push_back(a); return out; }
  const bool room = rollBp(seed, 0, kSaltExtension) < rules.townExtensionShareBp;
  if ((room && c.extension(seed, a)) || c.yard(seed, a)) out.push_back(a);
  return out;
}

Verdict applyTownProject(Plan& plan, const Catalog& cat, const Rules& rules, const Builder& owner,
                         const std::vector<Action>& project) {
  const Builder who = townsperson(owner, rules);
  Builder probe = who;
  probe.wealth = 1e15; // summed below, against the household's real wealth
  Plan work = plan;
  Verdict total;
  bool permit = false;
  for (const Action& a : project) {
    const Verdict v = apply(work, cat, rules, probe, a);
    if (!v.ok()) return v;
    total.cost += v.cost;
    if (v.buildDays > total.buildDays) total.buildDays = v.buildDays;
    permit = permit || v.permit;
  }
  total.permit = permit;
  total.permitFee = permit ? rules.permitFee : 0;
  total.permitDays = 0; // granted with the project
  total.cost += total.permitFee;
  if (total.cost > owner.wealth) {
    total.refusal = Refusal::CantAfford;
    return total;
  }
  plan = work;
  return total;
}

} // namespace ihb
