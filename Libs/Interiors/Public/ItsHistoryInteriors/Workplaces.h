#pragma once
// Which recipe dresses which sim building, and how a workplace is tagged and lit (a game by
// Apoth/TP). Owner: Interiors (INT), INT-06.
//
// Engine-free so the Unreal module (Game/Source/ItsHistoryInteriors) and the tests agree.
// Reads Data/Interiors/recipes.csv (Data::recipes). Same rules as Interiors.h: plain C++17,
// no engine headers, no libm transcendentals.
#include "ItsHistoryInteriors/Interiors.h"

#include <string>
#include <vector>

namespace ihi {

// The sim's BuildingKind names recipes.csv uses (ih::BuildingKind's enumerators).
// Anything but "House" is a workplace in the dresser's sense (staff or pupils, no family).
bool isWorkplaceKind(const std::string& kind);

// The recipes.csv row for a sim building: kind = BuildingKind name, name = Building::name.
// The row naming that workplace first, then the kind's '*' row; null if neither.
const RecipeRow* recipeRow(const Data& data, const std::string& kind, const std::string& name);

// The recipe to dress the building with, or "" for none: no row, recipe '-', or a recipe
// rooms.csv has no rooms for.
std::string recipeFor(const Data& data, const std::string& kind, const std::string& name);

// House::extraTags for a workplace (Interiors.md, "Workplaces"): "workplace", and for a
// BuildingKind "Workplace" its job tag, open or shut, so a closed clinic still looks like
// a clinic. The job tag comes from the staff when one of them has a job (Occupant::job),
// else from the row's job_tag, else from the building's name. {} for a house.
std::vector<std::string> workplaceTags(const RecipeRow* row, const std::string& kind, const std::string& name,
                                       const std::vector<Occupant>& staff);

// Whether the row's work floors are open (lit) at this hour of the day, 0..24.
// No hours: always. opens > closes runs past midnight; opens == closes: always.
bool openAt(const RecipeRow& row, double hour);

// Whether a floor is a work floor (the opening hours turn its lamps off). '*' = every floor,
// '-' = none (a flat upstairs keeps its own lamps).
bool workFloor(const RecipeRow& row, int floor);

} // namespace ihi
