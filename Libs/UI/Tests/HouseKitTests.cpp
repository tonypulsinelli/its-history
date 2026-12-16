// Tests for the "Build a house" card (Libs/UI HouseKit.cpp, card UI-13).
#include "ItsHistoryBuild/Edit.h"
#include "ItsHistoryUI/ContentSafety.h"
#include "ItsHistoryUI/HouseKit.h"
#include "TestFramework.h"

using namespace ih::ui;

namespace {
HouseKitQuote quote(const char* refusal, bool ok) {
  HouseKitQuote q;
  q.known = true;
  q.ok = ok;
  q.refusal = refusal;
  q.cost = 12400;
  q.buildDays = 21;
  return q;
}
void checkClean(const HouseKitOfferVM& v) {
  for (const std::string& s : houseKitStrings(v)) {
    CHECK_MSG(!containsIntimateWording(s), s);
    CHECK_MSG(s == safeText(s), s);
  }
}
} // namespace

TEST_CASE(ui_housekit_ok_builds) {
  const HouseKitOfferVM v = buildHouseKitOffer(3, 2, quote("Ok", true));
  CHECK(v.action == HouseKitAction::Build);
  CHECK(v.buttonLabel == "Build it");
  CHECK(v.costTag == "$12400" && v.daysTag == "21 days");
  CHECK(v.roomsLine == "3 rooms" && v.storeysLine == "2 storeys");
  CHECK(v.reason.empty() && v.permitTag.empty());
  checkClean(v);
}

TEST_CASE(ui_housekit_permit_first_then_waits) {
  HouseKitQuote q = quote("NeedsPermit", false);
  q.needsPermit = true;
  q.permitFee = 15;
  q.permitDays = 7;
  HouseKitOfferVM v = buildHouseKitOffer(1, 1, q);
  CHECK(v.action == HouseKitAction::FilePermit);
  CHECK(v.buttonLabel == "File the permit ($15)");
  CHECK(v.permitTag == "Permit $15, 7 days");
  CHECK(v.reasonIsWarning && !v.reason.empty());
  CHECK(v.roomsLine == "1 room" && v.storeysLine == "1 storey");
  checkClean(v);
  q.permitPending = true;
  v = buildHouseKitOffer(1, 1, q);
  CHECK(v.action == HouseKitAction::None);
  CHECK(v.buttonLabel == "Waiting for the permit");
  checkClean(v);
}

TEST_CASE(ui_housekit_refusals_have_words_and_no_button) {
  for (const char* r : {"CantAfford", "NotOwner", "TooYoung", "NoRoom", "NotInBuildMode", "SomethingNew"}) {
    HouseKitQuote q = quote(r, false);
    q.reason = "fallback";
    const HouseKitOfferVM v = buildHouseKitOffer(2, 1, q);
    CHECK_MSG(v.action == HouseKitAction::None, r);
    CHECK_MSG(!v.reason.empty() && !v.reasonIsWarning, r);
    checkClean(v);
  }
  CHECK(buildHouseKitOffer(2, 1, quote("NoRoom", false)).costTag.empty());
  CHECK(buildHouseKitOffer(2, 1, quote("CantAfford", false)).costTag == "$12400");
  // Unpriced: nothing to press.
  CHECK(buildHouseKitOffer(2, 1, HouseKitQuote{}).action == HouseKitAction::None);
  CHECK(clampKitRooms(0) == kHouseKitMinRooms && clampKitRooms(99) == kHouseKitMaxRooms);
  CHECK(clampKitStoreys(0) == 1 && clampKitStoreys(9) == kHouseKitMaxStoreys);
}

TEST_CASE(ui_housekit_empty_lot_ignores_remnants) {
  ihb::Catalog cat;
  ihb::PieceDef room;
  room.id = "room";
  room.category = ihb::Category::Room;
  ihb::PieceDef pool;
  pool.id = "pool_small";
  pool.category = ihb::Category::Pool;
  cat.pieces = {room, pool};
  ihb::Plan plan;
  CHECK(isEmptyLot(plan, cat));
  ihb::Piece p;
  p.def = "pool_small";
  plan.pieces.push_back(p);
  CHECK(isEmptyLot(plan, cat));
  p.def = "room";
  p.remnant = true;
  plan.pieces.push_back(p);
  CHECK(isEmptyLot(plan, cat));
  plan.pieces.back().remnant = false;
  CHECK(!isEmptyLot(plan, cat));
}

TEST_CASE(ui_housekit_limits_follow_the_lot_rules) {
  ihb::Rules rules;
  rules.maxStoreysHouse = 2;
  rules.maxStoreysShop = 3;
  rules.maxCoveragePct = 60;
  rules.setbackCells = 1;
  ihb::Plan plan;
  plan.lot.width = 6;
  plan.lot.depth = 8;
  plan.lot.kind = ihb::LotKind::House;
  HouseKitLimits l = houseKitLimits(plan, rules);
  CHECK(l.maxStoreys == 2);
  CHECK(l.maxRooms == kHouseKitMaxRooms); // 60% of 48 = 28, 6 x 7 = 42: the card's own cap
  plan.lot.kind = ihb::LotKind::Shop;
  CHECK(houseKitLimits(plan, rules).maxStoreys == 3);
  plan.lot.width = 2;
  plan.lot.depth = 3; // 60% of 6 = 3, 2 x 2 = 4
  CHECK(houseKitLimits(plan, rules).maxRooms == 3);
  plan.lot.width = 0; // no lot data: still at least one room
  CHECK(houseKitLimits(plan, rules).maxRooms == kHouseKitMinRooms);
}
