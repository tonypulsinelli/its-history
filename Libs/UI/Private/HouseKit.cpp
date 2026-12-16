#include "ItsHistoryUI/HouseKit.h"

#include "ItsHistoryBuild/Edit.h"
#include "ItsHistoryUI/BuildViewModels.h"
#include "ItsHistoryUI/ContentSafety.h"

namespace ih {
namespace ui {

namespace {

bool houseKitRefusalFromName(const std::string& name, ihb::Refusal& out) {
  for (int i = 0; i < int(ihb::Refusal::Count); ++i) {
    const ihb::Refusal r = ihb::Refusal(i);
    if (name == ihb::refusalName(r)) {
      out = r;
      return true;
    }
  }
  return false;
}

std::string houseKitReason(const HouseKitQuote& q) {
  if (q.refusal == "NoRoom") return "A house won't fit on this lot.";
  if (q.refusal == "NotInBuildMode") return "You're not building right now.";
  ihb::Refusal r = ihb::Refusal::Ok;
  if (houseKitRefusalFromName(q.refusal, r)) {
    if (r == ihb::Refusal::CantAfford) return "You can't afford this house yet.";
    if (r == ihb::Refusal::NotOwner) return "You don't own this lot.";
    const std::string copy = buildRefusalCopy(r);
    if (!copy.empty()) return copy;
  }
  return q.reason.empty() ? std::string("You can't build a house here.") : q.reason;
}

} // namespace

int clampKitRooms(int rooms) {
  return rooms < kHouseKitMinRooms ? kHouseKitMinRooms : (rooms > kHouseKitMaxRooms ? kHouseKitMaxRooms : rooms);
}

int clampKitStoreys(int storeys) {
  return storeys < kHouseKitMinStoreys ? kHouseKitMinStoreys
                                       : (storeys > kHouseKitMaxStoreys ? kHouseKitMaxStoreys : storeys);
}

HouseKitLimits houseKitLimits(const ihb::Plan& plan, const ihb::Rules& rules) {
  HouseKitLimits l;
  const ihb::Lot& lot = plan.lot;
  const int storeys = lot.kind == ihb::LotKind::House ? rules.maxStoreysHouse : rules.maxStoreysShop;
  if (storeys < l.maxStoreys) l.maxStoreys = storeys;
  const int w = lot.width > 0 ? lot.width : 0;
  const int d = lot.depth > 0 ? lot.depth : 0;
  const int cover = rules.maxCoveragePct * w * d / 100;
  const int depthFree = d - rules.setbackCells;
  const int fit = w * (depthFree > 0 ? depthFree : 0);
  if (cover < l.maxRooms) l.maxRooms = cover;
  if (fit < l.maxRooms) l.maxRooms = fit;
  if (l.maxRooms < kHouseKitMinRooms) l.maxRooms = kHouseKitMinRooms;
  if (l.maxStoreys < kHouseKitMinStoreys) l.maxStoreys = kHouseKitMinStoreys;
  return l;
}

bool isEmptyLot(const ihb::Plan& plan, const ihb::Catalog& cat) {
  for (const ihb::Piece& p : plan.pieces) {
    if (p.remnant) continue;
    const int i = cat.find(p.def);
    if (i < 0) continue;
    const ihb::Category c = cat.pieces[size_t(i)].category;
    if (c == ihb::Category::Room || c == ihb::Category::UpperRoom) return false;
  }
  return true;
}

HouseKitOfferVM buildHouseKitOffer(int rooms, int storeys, const HouseKitQuote& q) {
  rooms = clampKitRooms(rooms);
  storeys = clampKitStoreys(storeys);
  HouseKitOfferVM v;
  v.kicker = "Empty lot";
  v.title = "Build a house";
  v.body = "Rooms, stairs, a front door, windows and a roof, built as one job. "
           "If the lot is too small, you get as much house as fits.";
  v.roomsLine = rooms == 1 ? "1 room" : std::to_string(rooms) + " rooms";
  v.storeysLine = storeys == 1 ? "1 storey" : std::to_string(storeys) + " storeys";
  if (q.known && q.refusal != "NoRoom" && q.refusal != "NotInBuildMode") {
    v.costTag = formatBuildMoney(q.cost);
    v.daysTag = formatBuildDays(q.buildDays);
  }
  if (q.known && q.needsPermit) {
    v.permitTag = q.permitPending ? "Permit filed, waiting for the town"
                                  : "Permit " + formatBuildMoney(double(q.permitFee)) + ", " +
                                        formatBuildDays(q.permitDays);
  }
  if (!q.known) {
    v.buttonLabel = "Build it";
    v.action = HouseKitAction::None;
  } else if (q.ok) {
    v.buttonLabel = "Build it";
    v.action = HouseKitAction::Build;
  } else if (q.refusal == "NeedsPermit") {
    v.reasonIsWarning = true;
    if (q.permitPending) {
      v.reason = "The town is looking at your permit. You can build once it's granted.";
      v.buttonLabel = "Waiting for the permit";
      v.action = HouseKitAction::None;
    } else {
      v.reason = "A new house needs a permit first. One permit covers the whole house.";
      v.buttonLabel = "File the permit (" + formatBuildMoney(double(q.permitFee)) + ")";
      v.action = HouseKitAction::FilePermit;
    }
  } else {
    v.reason = houseKitReason(q);
    v.buttonLabel = "Build it";
    v.action = HouseKitAction::None;
  }
  for (std::string* s : {&v.kicker, &v.title, &v.body, &v.roomsLine, &v.storeysLine, &v.costTag, &v.daysTag,
                         &v.permitTag, &v.reason, &v.buttonLabel})
    *s = safeText(*s);
  return v;
}

std::vector<std::string> houseKitStrings(const HouseKitOfferVM& v) {
  return {v.kicker, v.title, v.body, v.roomsLine, v.storeysLine, v.costTag, v.daysTag, v.permitTag, v.reason,
          v.buttonLabel};
}

} // namespace ui
} // namespace ih
