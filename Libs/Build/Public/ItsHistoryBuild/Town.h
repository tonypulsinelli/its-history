#pragma once
// Town builders: townsfolk households fixing up their own homes, a year at a
// time, so a later life finds the street changed (a porch here, a new pool
// there, a room built on) and some of its own past work restored by others.
//
// The library still never draws random numbers or moves money. The caller
// passes one seed per building and year and charges the household what
// applyTownProject() says it cost.
#include "ItsHistoryBuild/Edit.h"

#include <cstdint>
#include <vector>

namespace ihb {

// At most one project (an empty list most years) for the household that owns
// and lives in this plan's building. `owner` is the household's eldest adult:
// person, ageYears, wealth (the household's), owns, buildingCondition, today.
// The owner's soul should be kNobody (a townsperson, not a player incarnation);
// owner.permitGranted and owner.signatureUsed are ignored.
//
// - Nothing for a child or teen, a household that doesn't own the building,
//   or one with no money. Otherwise a project happens with
//   town_project_chance_bp, and costs at most town_project_max_cost_pct of
//   the household's wealth (whole units), permit fee included.
// - Need first: a remnant rebuilt (Restore: a pool outline becomes a pool
//   again) or a structure or yard piece below town_worn_below_pct restored,
//   picked with the most worn most likely. A worn roof the town or a
//   townsperson built is replaced by a new roof style (restored instead when
//   the house is too run down for new structure); a player's roof is only
//   ever restored. Decor (furniture, paint) is left alone.
// - Otherwise, town_extension_share_bp of the time an extra room (ground or
//   upper floor), else a yard thing: porch or deck, pool, paving, fence or
//   hedge, garden bed, tree, outdoor furniture. A category is picked first,
//   then a piece in it, then a spot; if nothing fits, the next category.
//   An extension that doesn't fit falls back to the yard.
// - Never demolishes, never places a signature piece, and never replaces a
//   piece with a builder's soul on it (a player's past-life work) other than
//   by restoring it, which keeps its builder, soul and mark and sets
//   Piece::renovator (recognise() then says restoredByOther).
// - Permits: with town_npc_permits 1 (default) the town grants a
//   townsperson's permit by itself, the fee is part of the cost and the
//   piece is built at once (no permit_days wait: the household filed it
//   during the year). With 0, permit pieces are never chosen.
// Every action returned passes checkAction() for that owner with permits granted.
std::vector<Action> townProject(const Plan& plan, const Catalog& cat, const Rules& rules, const Builder& owner,
                                uint64_t seed);

// The first roll townProject() makes: whether this building's household does
// anything this year (town_project_chance_bp). A caller can check it before
// loading a plan; when false, townProject() returns nothing for that seed.
bool townProjectRolls(const Rules& rules, uint64_t seed);

// Applies a townProject() list as `owner`, all or nothing, with the permits
// the town grants townspeople (town_npc_permits). Verdict::cost is everything
// the household pays: the pieces plus one permit fee if any piece needed a
// permit. Refused as checkAction() refuses, or CantAfford if the total is
// more than owner.wealth; the plan is unchanged then.
Verdict applyTownProject(Plan& plan, const Catalog& cat, const Rules& rules, const Builder& owner,
                         const std::vector<Action>& project);

} // namespace ihb
