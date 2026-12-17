#include "ItsHistoryUI/HouseKit.h"

#include "ItsHistoryBuild/Edit.h"
#include "ItsHistoryUI/BuildViewModels.h"
#include "ItsHistoryUI/ContentSafety.h"
#include "ItsHistoryUI/UIText.h"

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
  if (q.refusal == "NoRoom") return tr("ui.house_kit.refuse_no_room");
  if (q.refusal == "NotInBuildMode") return tr("ui.house_kit.refuse_not_building");
  ihb::Refusal r = ihb::Refusal::Ok;
  if (houseKitRefusalFromName(q.refusal, r)) {
    if (r == ihb::Refusal::CantAfford) return tr("ui.house_kit.refuse_cant_afford");
    if (r == ihb::Refusal::NotOwner) return tr("ui.house_kit.refuse_not_owner");
    const std::string copy = buildRefusalCopy(r);
    if (!copy.empty()) return copy;
  }
  return q.reason.empty() ? tr("ui.house_kit.refuse_other") : q.reason;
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
  v.kicker = tr("ui.house_kit.kicker");
  v.title = tr("ui.house_kit.title");
  v.body = tr("ui.house_kit.body");
  v.roomsLine = tr("ui.house_kit.rooms", {{"rooms", rooms}});
  v.storeysLine = tr("ui.house_kit.storeys", {{"storeys", storeys}});
  if (q.known && q.refusal != "NoRoom" && q.refusal != "NotInBuildMode") {
    v.costTag = formatBuildMoney(q.cost);
    v.daysTag = formatBuildDays(q.buildDays);
  }
  if (q.known && q.needsPermit) {
    v.permitTag = q.permitPending ? tr("ui.house_kit.permit_pending")
                                  : tr("ui.house_kit.permit_tag", {{"cost", formatBuildMoney(double(q.permitFee))},
                                                                   {"days", formatBuildDays(q.permitDays)}});
  }
  if (!q.known) {
    v.buttonLabel = tr("ui.house_kit.build_it");
    v.action = HouseKitAction::None;
  } else if (q.ok) {
    v.buttonLabel = tr("ui.house_kit.build_it");
    v.action = HouseKitAction::Build;
  } else if (q.refusal == "NeedsPermit") {
    v.reasonIsWarning = true;
    if (q.permitPending) {
      v.reason = tr("ui.house_kit.permit_waiting_reason");
      v.buttonLabel = tr("ui.house_kit.permit_waiting_button");
      v.action = HouseKitAction::None;
    } else {
      v.reason = tr("ui.house_kit.permit_needed_reason");
      v.buttonLabel = tr("ui.house_kit.permit_file_button", {{"cost", formatBuildMoney(double(q.permitFee))}});
      v.action = HouseKitAction::FilePermit;
    }
  } else {
    v.reason = houseKitReason(q);
    v.buttonLabel = tr("ui.house_kit.build_it");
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
