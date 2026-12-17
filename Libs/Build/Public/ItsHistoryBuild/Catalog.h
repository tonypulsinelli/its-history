#pragma once
// Build and buy mode for It's History (a game by Apoth/TP).
// The piece catalog and the build rules, read from Data/Build/*.csv.
// Plain C++17: no engine headers, no exceptions, no RTTI, no randomness.
#include <cstdint>
#include <string>
#include <vector>

namespace ihb {

// What a piece is, which decides where it may go and how later owners treat it.
enum class Category : uint8_t {
  Room,       // a 3 m cell of house on the ground floor
  UpperRoom,  // a cell on floor 1 or higher, over a room
  Basement,   // floor -1, under a ground room
  Wall,       // interior or exterior wall on a room cell's edge
  Door,
  Window,
  Stairs,     // links a room to the room above it
  Roof,       // the house's roof style (one per plan)
  Porch,      // yard cell touching the house: porch or deck
  Pool,       // yard footprint (w x d cells)
  Paving,     // path, driveway, patio
  Fence,      // fence, hedge or garden wall on an outdoor edge
  Garden,     // garden bed
  Tree,
  Furniture,  // inside a room on a 50 cm snap (or outdoors if `outdoor`)
  Surface,    // paint, wallpaper, flooring for one room cell
  Count
};
const char* categoryName(Category c);
bool categoryFromName(const std::string& s, Category& out);

// How later owners see a piece in the time-skip.
enum class Durability : uint8_t { Structure, Yard, Decor };
Durability durabilityOf(Category c);

struct PieceDef {
  std::string id;           // stable, saved in plans ("room", "pool_small", "sofa_80s")
  Category category = Category::Furniture;
  int w = 1, d = 1;         // footprint: cells for yard pieces, 50 cm units for furniture
  int cost = 0;             // sim money
  int buildDays = 0;        // sim days until the piece is finished (0 = instant)
  bool permit = false;      // needs a town permit to build or to demolish
  int wearPct = 100;        // how fast it wears relative to its building (100 = same)
  int keepPct = 50;         // 0..100: how much later owners want to keep it
  bool survivor = false;    // can outlast a ruin as a remnant (basement hole, pool outline, tree)
  bool signature = false;   // carries the builder's mark; one free per life
  bool outdoor = false;     // furniture placed in the yard instead of a room
  bool teen = false;        // interior work a teen may do anywhere in the home
  std::string kitModule;    // World art kit module or recipe ("SM_Porch_1x1"); empty = to come (BLD-04)
  std::string label;        // UI fallback label; UI owns the real text
};

struct Catalog {
  std::vector<PieceDef> pieces;
  // Index into `pieces`, or -1.
  int find(const std::string& id) const;
  // Parses catalog.csv (header row, '#' comments). Returns false and fills
  // `error` with "line N: ..." on the first bad row.
  bool parseCsv(const std::string& text, std::string& error);
};

// Every tunable of build mode. Defaults match Data/Build/rules.csv.
struct Rules {
  // Age (years). Under teenAge: nothing. Teens: `teen` pieces (interior work) anywhere in the home.
  int teenAge = 13;
  int adultAge = 18;
  // Lot
  int setbackCells = 1;        // rows of cells at the street kept free of rooms and pools
  int maxCoveragePct = 60;     // ground-floor room cells as a share of the lot
  int maxStoreysHouse = 2;     // floors above ground, counting the ground floor
  int maxStoreysShop = 3;
  // Money and permits
  int permitFee = 225;
  int permitDays = 7;
  int demolishPct = 10;        // demolishing structure costs this share of its price
  int refundPct = 25;          // selling furniture back refunds this share, scaled by condition
  int minConditionToExtend = 40; // building condition below this: repair before adding structure
  int maxPoolDropCm = 120;     // a pool needs a lot flatter than this (lots.json "slope")
  // Empty lots (BLD-06)
  int lotPricePerCell = 90;    // price of an empty lot per 3 m cell (shop and civic lots twice that)
  int kitDiscountPct = 10;     // a starter house kit costs this much less than its pieces one by one
  // Time-skip: later owners (basis points are chances out of 10000 per owner change)
  int replaceDecorBp = 5500;
  int demolishYardBp = 2500;
  int demolishStructureBp = 800;
  int renovateBp = 3500;         // a well-off owner restores a piece
  int renovateMinWealth = 12000; // household wealth for "well-off" (BLD-13: about the top third of homes mid-run)
  int renovatedCondition = 85;   // condition a renovated piece returns to
  int affinityEffectPct = 60;    // how much an owner's feeling for the builder moves removal
  int kinKeepPct = 50;           // a builder's own kin remove this share as often
  int listedKeepPct = 25;        // on a heritage-listed building, owners remove this share as often
  // Town builders (Town.h): townsfolk households fixing up their own homes, a year at a time.
  int townProjectChanceBp = 800;   // chance per lived-in building per year that its household does a project
  int townProjectMaxCostPct = 25;  // a project costs at most this share of the household's wealth
  int townExtensionShareBp = 1000; // of the projects that aren't repairs, this share try an extra room first
  int townWornBelowPct = 50;       // a piece below this condition is worn enough to fix up
  int townNpcPermits = 1;          // 1: the town grants townsfolk permits by itself; 0: no permit pieces for them
  // Visiting `name = value` for the CSV reader and the dump; keep this list complete.
  template <class F> void visit(F&& f) {
    f("teen_age", teenAge); f("adult_age", adultAge);
    f("setback_cells", setbackCells); f("max_coverage_pct", maxCoveragePct);
    f("max_storeys_house", maxStoreysHouse); f("max_storeys_shop", maxStoreysShop);
    f("permit_fee", permitFee); f("permit_days", permitDays);
    f("demolish_pct", demolishPct); f("refund_pct", refundPct);
    f("min_condition_to_extend", minConditionToExtend); f("max_pool_drop_cm", maxPoolDropCm);
    f("lot_price_per_cell", lotPricePerCell); f("kit_discount_pct", kitDiscountPct);
    f("replace_decor_bp", replaceDecorBp); f("demolish_yard_bp", demolishYardBp);
    f("demolish_structure_bp", demolishStructureBp); f("renovate_bp", renovateBp);
    f("renovate_min_wealth", renovateMinWealth); f("renovated_condition", renovatedCondition);
    f("affinity_effect_pct", affinityEffectPct); f("kin_keep_pct", kinKeepPct);
    f("listed_keep_pct", listedKeepPct);
    f("town_project_chance_bp", townProjectChanceBp); f("town_project_max_cost_pct", townProjectMaxCostPct);
    f("town_extension_share_bp", townExtensionShareBp); f("town_worn_below_pct", townWornBelowPct);
    f("town_npc_permits", townNpcPermits);
  }
  // Parses rules.csv (`key,value`). Unknown keys are an error so typos don't hide.
  bool parseCsv(const std::string& text, std::string& error);
  std::string toCsv() const;
};

} // namespace ihb
