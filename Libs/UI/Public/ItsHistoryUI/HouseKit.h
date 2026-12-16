#pragma once
// "Build a house" on an empty lot (BLD-06, UI side; card UI-13). The Build
// studio prices and builds a starter house kit (UIHBuildSubsystem::
// CheckHouseKit / BuildHouseKit); this turns its verdict into the words and
// button state of the build-buy screen's house card. Plain C++17, no engine
// types: the UE screen fills HouseKitQuote from FIHBuildVerdict.
#include "ItsHistoryBuild/Catalog.h"
#include "ItsHistoryBuild/Plan.h"

#include <string>
#include <vector>

namespace ih {
namespace ui {

constexpr int kHouseKitMinRooms = 1, kHouseKitMaxRooms = 8;
constexpr int kHouseKitMinStoreys = 1, kHouseKitMaxStoreys = 3; // the lot's rules may allow fewer

// True when the lot has no house: no standing ground or upper room (remnants
// such as an old pool outline or a basement hole don't count).
bool isEmptyLot(const ihb::Plan& plan, const ihb::Catalog& cat);

// FIHBuildVerdict, field for field (refusal by ihb::refusalName, or the
// subsystem's own "NotInBuildMode" / "NoRoom").
struct HouseKitQuote {
  bool known = false;       // false: no price yet (nothing to show)
  bool ok = false;
  std::string refusal;      // "Ok", "CantAfford", "NeedsPermit", "NoRoom", ...
  std::string reason;       // the Build studio's plain-English fallback
  double cost = 0;
  int buildDays = 0;
  bool needsPermit = false;
  int permitFee = 0;
  int permitDays = 0;
  bool permitPending = false; // filed, not yet granted
};

enum class HouseKitAction : uint8_t {
  None,       // the button is dimmed
  Build,      // BuildHouseKit builds it
  FilePermit, // BuildHouseKit files the permit (pays the fee) and waits
};

struct HouseKitOfferVM {
  std::string kicker;      // "Empty lot"
  std::string title;       // "Build a house"
  std::string body;        // what the kit is
  std::string roomsLine;   // "3 rooms"
  std::string storeysLine; // "1 storey" / "2 storeys"
  std::string costTag;     // "$12400" ("" when unpriced)
  std::string daysTag;     // "21 days"
  std::string permitTag;   // "Permit $15, 7 days" / "Permit filed, waiting" / ""
  std::string reason;      // why not ("" when it can go ahead)
  bool reasonIsWarning = false; // the permit (amber), not a hard no (red)
  std::string buttonLabel; // "Build it" / "File the permit ($15)" / "Waiting for the permit"
  HouseKitAction action = HouseKitAction::None;
};

HouseKitOfferVM buildHouseKitOffer(int rooms, int storeys, const HouseKitQuote& quote);
int clampKitRooms(int rooms);
int clampKitStoreys(int storeys);

// What ihb::houseKit can actually build on this lot: storeys by the lot kind
// (rules max_storeys_house / _shop), rooms by coverage and the depth behind
// the setback. The steppers stop here, so the card never offers a size the
// kit would quietly shrink (and a permit filed for 3 storeys isn't asked for
// again at 2). Never below the minimums.
struct HouseKitLimits {
  int maxRooms = kHouseKitMaxRooms;
  int maxStoreys = kHouseKitMaxStoreys;
};
HouseKitLimits houseKitLimits(const ihb::Plan& plan, const ihb::Rules& rules);

std::vector<std::string> houseKitStrings(const HouseKitOfferVM& v);

} // namespace ui
} // namespace ih
