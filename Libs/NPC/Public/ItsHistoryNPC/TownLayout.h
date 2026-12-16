// IT'S HISTORY (a game by Apoth/TP) - NPC life library.
// Where things are, from the Town studio's generated plan (Data/Town): lot
// positions for the sim's buildings (lots.json: address == Building::name)
// and the landmarks the sim doesn't model (town_plan.json + levels.json:
// the Undertow, St. Agnes, the Falls...), so walking times are real.
#pragma once

#include "ItsHistoryNPC/Tuning.h"
#include "ItsHistoryNPC/Types.h"

#include <map>
#include <string>
#include <vector>

namespace ihnpc {

// Landmarks get ids from here up, in town_plan.json "landmarks" order.
constexpr Id kLandmarkIdBase = 100000;

struct TownLayout {
  struct Spot { double x = 0, y = 0, z = 0; }; // metres, +X east, +Y north, +Z up
  std::map<std::string, Spot> byName;   // sim building name -> position
  std::vector<Place> landmarks;         // non-sim landmarks that have a role (Tuning::placeNames by landmark id)
};

// Reads the three files' text. Returns false with `error` on malformed input.
bool loadTownLayout(const std::string& lotsJson, const std::string& planJson, const std::string& levelsJson,
                    const Tuning& tuning, TownLayout& out, std::string& error);

// Sets x, y on every place whose name the layout knows; returns how many it placed.
int applyLayout(std::vector<Place>& places, const TownLayout& layout);

} // namespace ihnpc
