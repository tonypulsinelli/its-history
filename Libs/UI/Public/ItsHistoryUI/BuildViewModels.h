#pragma once
// Build and buy panels (card COL-15): view models for the catalog, the
// placement tag that follows the build cursor, and the inspect card, built
// from the Build studio's `ihb::` library (Libs/Build). Engine-independent,
// under the sim core's rules: plain C++17, no exceptions, no RTTI, no
// randomness, no libm, deterministic. Nothing here changes a plan or spends
// money: the builders only read const references.
//
//   availability()  -> greys catalog entries (BuyEntryVM::available, reason)
//   check()         -> the placement tag's cost, build days, permit, refusal
//   recognise()     -> Echo lines on the inspect card (amber, player-only)
//
// Echoes follow the UI's echo rule (ViewModels.h): they are the player's
// feeling, never something the character knows, says or acts on. Builder
// names are shown only when the caller says the character knows that person
// (BuildKnowledge::knownNames); a past self is never named for being one.
#include "ItsHistoryBuild/Catalog.h"
#include "ItsHistoryBuild/Edit.h"
#include "ItsHistoryBuild/History.h"
#include "ItsHistoryBuild/Plan.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ih {
namespace ui {

// --- shared -------------------------------------------------------------------

// The UI's words for a refusal: our own copy where the library's fallback
// reads poorly in a panel, the library's refusalText() otherwise. Never empty
// for a real refusal; "" for Ok.
std::string buildRefusalCopy(ihb::Refusal r);
// Copy for a catalog entry greyed by availability(): like buildRefusalCopy,
// but phrased for a whole piece rather than one spot ("Needs a house to go on").
std::string buildAvailabilityCopy(ihb::Refusal r, const ihb::PieceDef& def, const ihb::Builder& who);

// Money in sim units, whole cents, no locale: "$60", "$4.50". A negative
// amount is a refund and reads "+$4.50" (money back). Zero is "Free".
std::string formatBuildMoney(double amount);
// "Instant", "1 day", "3 days".
std::string formatBuildDays(int days);
// The piece's name as the panels show it: our copy for a few ids, else the
// catalog's `label`, else the id.
std::string pieceDisplayName(const ihb::PieceDef& def);
// "new" .. "empty_lot" (ihb::wearStage) as words: "New", "Well kept", "Worn", ...
std::string wearStageLabel(const char* stage);

// --- buy catalog ---------------------------------------------------------------

enum class BuyTab : uint8_t {
  Structure, // Room, UpperRoom, Basement, Wall
  Openings,  // Door, Window
  StairsRoofs,
  Yard,      // Porch, Pool, Paving, Fence, Garden, Tree
  Furniture, // indoor and outdoor furniture
  Surfaces,  // paint, wallpaper, floors
  Count
};
const char* buyTabId(BuyTab t);    // "structure", "openings", ... (stable, for UE names)
std::string buyTabLabel(BuyTab t); // "Rooms & structure", ...
BuyTab buyTabOf(ihb::Category c);

struct BuyTabVM {
  BuyTab tab = BuyTab::Structure;
  std::string id;
  std::string label;
  int count = 0;     // entries in this tab
  int available = 0; // of them, not greyed
};

struct BuyEntryVM {
  std::string id;         // PieceDef::id
  std::string name;       // pieceDisplayName
  ihb::Category category = ihb::Category::Furniture;
  BuyTab tab = BuyTab::Furniture;
  int catalogIndex = -1;  // index into Catalog::pieces
  double cost = 0;        // what check() will charge to place it (signature pieces: 0)
  std::string costTag;    // "$60", "Free"
  int buildDays = 0;
  std::string daysTag;    // "Instant", "3 days"
  bool permit = false;    // needs a town permit
  int permitFee = 0;      // Rules::permitFee (what Verdict::permitFee will say)
  int permitDays = 0;
  std::string permitTag;  // "Permit $15, 7 days" or ""
  bool signature = false; // carries the builder's mark, one a life
  bool outdoor = false;
  bool teen = false;      // interior work a teen may do anywhere in the home
  bool artPending = false; // World art's kit module is still "TBD:" or empty (BLD-04)
  std::vector<std::string> hints; // wear / keep / survivor / signature lines
  std::string hintLine;   // hints joined with " "
  // availability(): greyed with a reason when not Ok.
  bool available = true;
  ihb::Refusal refusal = ihb::Refusal::Ok;
  std::string reason;
};

struct BuyCatalogVM {
  std::vector<BuyTabVM> tabs;     // BuyTab order, only tabs the catalog has pieces for
  std::vector<BuyEntryVM> entries; // by tab, then cost, then id (independent of CSV row order)
  int available = 0;
  bool anyAvailable = false;
  // "Build", "Fix up the house" (teens), "Decorate your room" (tenants), or the reason nothing is
  // possible ("You're too young to build.").
  std::string heading;
  std::string subheading; // "You have $900." / the age line
  std::string wealthTag;  // "$900"
};

BuyCatalogVM buildBuyCatalog(const ihb::Catalog& cat, const ihb::Rules& rules, const ihb::Plan& plan,
                             const ihb::Builder& who);

// --- placement tag ---------------------------------------------------------------

struct AlsoRemovedVM {
  uint32_t uid = 0;
  std::string name;
};

// The tag beside the cursor for the hovered action (Slice's build cursor).
struct PlacementTagVM {
  bool visible = false;   // false: nothing hovered
  bool demolish = false;
  bool ok = false;        // check() said Ok: placing / removing will go through
  // Everything else is fine but a permit has to be filed first (NeedsPermit):
  // shown as a warning, not as a hard no.
  bool needsPermitFirst = false;
  ihb::Refusal refusal = ihb::Refusal::Ok;
  std::string title;      // "Small pool", "Remove Room", "Sell Sofa"
  // check() prices every known piece, even a refused spot. Only an unknown
  // piece id or a demolish of nothing is unpriced (priced = false, no tags).
  bool priced = false;
  double cost = 0;        // Verdict::cost (negative = refund)
  std::string costTag;    // "$270", "+$4.50" (refund), "Free"
  bool refund = false;
  int buildDays = 0;      // Verdict::buildDays
  std::string daysTag;
  bool permit = false;
  int permitFee = 0;      // Verdict::permitFee
  int permitDays = 0;     // Verdict::permitDays
  bool permitGranted = false;
  std::string permitTag;  // "Permit $15, 7 days" / "Permit granted" / ""
  double totalDue = 0;    // cost + the permit fee when one must still be filed
  std::string totalTag;   // "$285 with the permit" or ""
  std::string reason;     // refusal copy ("" when ok)
  uint32_t blocker = 0;   // Verdict::blocker
  std::string blockerName; // the piece in the way ("Sofa")
  std::vector<AlsoRemovedVM> alsoRemoved; // demolish: what goes with it, plan order
  std::string alsoRemovedLine; // "Also removes: Wall (2), Sofa"
};

// `hovered` may be null (nothing hovered: an invisible tag).
PlacementTagVM buildPlacementTag(const ihb::Catalog& cat, const ihb::Rules& rules, const ihb::Plan& plan,
                                 const ihb::Builder& who, const ihb::Action* hovered);

// --- inspect ----------------------------------------------------------------------

// What the character knows, and the town's calendar (World::yearLabel).
struct BuildKnowledge {
  ihb::SoulKey playerSoul = ihb::kNobody;
  // People the current character knows by name (the sim's fullName of each
  // person they know). Builders not listed are never named.
  std::map<ihb::PersonKey, std::string> knownNames;
  int startYear = 1;               // TownConfig::startYear
  std::string yearPrefix; // TownConfig::yearPrefix; empty = the UI table's "Year {year}"
  int daysPerYear = 364;           // ih::kDaysPerYear
  // The building is heritage-listed (ihb::GapInput::listed): public record,
  // so the character may know it.
  bool listed = false;
};

// A recognise() hit: the player's feeling, amber, never character knowledge.
struct BuildEchoVM {
  bool present = false;
  bool bPlayerOnly = true; // always true
  uint32_t uid = 0;
  std::string def;
  int strength = 0;        // Echo::strength, 0..100
  bool strong = false;     // strength >= kStrongBuildEcho: "You built this."
  bool missing = false;    // the piece is gone
  std::string text;        // "You built this." / "This feels familiar."
  std::string note;        // "Only you feel this."
};
constexpr int kStrongBuildEcho = 60;

// The player-only line for one recognise() hit (also used by the panels).
BuildEchoVM buildEchoLine(const ihb::Echo& e, const ihb::Catalog& cat);

struct InspectPieceVM {
  uint32_t uid = 0;
  std::string def;
  std::string name;
  ihb::Category category = ihb::Category::Furniture;
  int x = 0, y = 0, floor = 0;
  std::string floorLabel;   // "Ground floor", "Upstairs", "Basement", "Yard"
  std::string builtBy;      // "Built by the town", "Built by Ada Bell", "Built by you", "Built by someone you don't know"
  bool builderKnown = false;
  int builtYear = 0;
  std::string builtYearLabel; // "Year 34"
  int conditionPct = 100;     // condition10 / 10
  std::string conditionLabel; // "Well kept"
  bool underConstruction = false;
  std::string readyLine;      // "Ready in 3 days" / ""
  bool remnant = false;       // a remnant after a ruin
  std::string mark;           // the signature carved into it (visible to anyone)
  std::string restoredBy;     // "Restored by Ada Bell" / "Restored by someone you don't know" / ""
  BuildEchoVM echo;           // player-only
};

struct PlanInspectVM {
  // Basement, ground floor, upstairs (by floor), yard, roof; then y, x, uid.
  std::vector<InspectPieceVM> pieces;
  int selected = -1;                  // index of the selected uid in `pieces`, or -1
  // Echoes of pieces that are gone ("Something is missing here."), strongest first.
  std::vector<BuildEchoVM> traces;
  int echoCount = 0;                  // pieces with an echo + traces
  bool listed = false;                // heritage-listed building
  std::string listedLine;             // "Heritage listed. Later owners will mostly keep what's here."
  int lotWidth = 0, lotDepth = 0;
};

PlanInspectVM buildPlanInspect(const ihb::Catalog& cat, const ihb::Plan& plan, const ihb::Builder& who,
                               const BuildKnowledge& know, uint32_t selectedUid);

// --- everything at once ---------------------------------------------------------------

struct BuildBuyVM {
  BuyCatalogVM catalog;
  PlacementTagVM placement;
  PlanInspectVM inspect;
};

BuildBuyVM buildBuildBuy(const ihb::Catalog& cat, const ihb::Rules& rules, const ihb::Plan& plan,
                         const ihb::Builder& who, const ihb::Action* hovered, const BuildKnowledge& know,
                         uint32_t selectedUid);

// A plan to look at before the sim stores plans (BLD-05): the town's house
// (ihb::startingPlan, 2 x 2 rooms, two storeys) on a 6 x 8 cell lot, plus a
// few pieces built by person 101 / soul 7 years ago (one signed), so every
// panel has something to show. `who` is an adult owner, soul 7's next life,
// who doesn't know person 101. Deterministic.
void buildPreviewContext(const ihb::Catalog& cat, const ihb::Rules& rules, ihb::Plan& plan, ihb::Builder& who,
                         BuildKnowledge& know);

} // namespace ui
} // namespace ih
