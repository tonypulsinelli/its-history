// Tests for the build and buy panels (Libs/UI BuildPanels.cpp, card COL-15),
// on the real Data/Build/catalog.csv and rules.csv read through the Build
// studio's own loaders (ihb::Catalog::parseCsv, ihb::Rules::parseCsv).

#include "ItsHistoryBuild/Catalog.h"
#include "ItsHistoryBuild/Edit.h"
#include "ItsHistoryBuild/History.h"
#include "ItsHistoryBuild/Plan.h"
#include "ItsHistoryUI/BuildViewModels.h"
#include "ItsHistoryUI/ContentSafety.h"
#include "TestFramework.h"

#include <algorithm>
#include <fstream>
#include <set>
#include <sstream>

using namespace ih::ui;

namespace {

std::string buildTestReadFile(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

struct BuildData {
  ihb::Catalog cat;
  ihb::Rules rules;
  bool ok = false;
  std::string error;
  BuildData() {
    const std::string dir = std::string(IH_REPO_DIR) + "/Data/Build/";
    ok = cat.parseCsv(buildTestReadFile(dir + "catalog.csv"), error) &&
         rules.parseCsv(buildTestReadFile(dir + "rules.csv"), error);
  }
};

const BuildData& data() {
  static BuildData d;
  return d;
}

// The town's house on a 6 x 8 lot: rooms at x 2..3, y 1..2, two storeys.
ihb::Plan townHouse() {
  ihb::Lot lot;
  lot.width = 6;
  lot.depth = 8;
  return ihb::startingPlan(lot, data().cat, data().rules, 2, 2, 2, 0);
}

ihb::Builder adultOwner() {
  ihb::Builder b;
  b.person = 50;
  b.soul = 3;
  b.ageYears = 35;
  b.wealth = 9000; // GPL-07 prices (x15)
  b.owns = true;
  b.today = 5000;
  return b;
}

const BuyEntryVM* entryFor(const BuyCatalogVM& vm, const std::string& id) {
  for (const BuyEntryVM& e : vm.entries)
    if (e.id == id) return &e;
  return nullptr;
}

void collect(std::vector<std::string>& out, const BuildBuyVM& vm) {
  out.push_back(vm.catalog.heading);
  out.push_back(vm.catalog.subheading);
  for (const BuyTabVM& t : vm.catalog.tabs) out.push_back(t.label);
  for (const BuyEntryVM& e : vm.catalog.entries) {
    out.push_back(e.name);
    out.push_back(e.costTag);
    out.push_back(e.daysTag);
    out.push_back(e.permitTag);
    out.push_back(e.hintLine);
    out.push_back(e.reason);
  }
  const PlacementTagVM& p = vm.placement;
  for (const std::string* s : {&p.title, &p.costTag, &p.daysTag, &p.permitTag, &p.totalTag, &p.reason,
                               &p.blockerName, &p.alsoRemovedLine})
    out.push_back(*s);
  for (const InspectPieceVM& r : vm.inspect.pieces) {
    for (const std::string* s : {&r.name, &r.floorLabel, &r.builtBy, &r.builtYearLabel, &r.conditionLabel,
                                 &r.readyLine, &r.mark, &r.restoredBy, &r.echo.text, &r.echo.note})
      out.push_back(*s);
  }
  for (const BuildEchoVM& e : vm.inspect.traces) {
    out.push_back(e.text);
    out.push_back(e.note);
  }
}

} // namespace

TEST_CASE(ui_build_loads_the_real_catalog) {
  CHECK_MSG(data().ok, data().error);
  CHECK(data().cat.pieces.size() > 40);
  const BuyCatalogVM vm = buildBuyCatalog(data().cat, data().rules, townHouse(), adultOwner());
  CHECK(vm.entries.size() == data().cat.pieces.size());
  // Tabs come from the catalog's own categories; every entry sits in one listed tab.
  std::set<BuyTab> listed;
  int counted = 0;
  for (const BuyTabVM& t : vm.tabs) {
    listed.insert(t.tab);
    counted += t.count;
    CHECK(!t.label.empty() && !t.id.empty());
  }
  CHECK(counted == int(vm.entries.size()));
  for (const BuyEntryVM& e : vm.entries) {
    CHECK(listed.count(e.tab) == 1);
    CHECK(e.tab == buyTabOf(data().cat.pieces[size_t(e.catalogIndex)].category));
    CHECK(!e.name.empty() && !e.costTag.empty() && !e.daysTag.empty());
  }
  CHECK(vm.tabs.size() == size_t(BuyTab::Count)); // the real catalog fills every tab
  CHECK(vm.heading == "Build");
}

TEST_CASE(ui_build_availability_greys_teen_and_child_entries) {
  const ihb::Plan plan = townHouse();
  // A child: everything greyed, TooYoung, with words.
  ihb::Builder child = adultOwner();
  child.ageYears = 8;
  const BuyCatalogVM kid = buildBuyCatalog(data().cat, data().rules, plan, child);
  CHECK(!kid.anyAvailable && kid.available == 0);
  for (const BuyEntryVM& e : kid.entries) {
    CHECK(!e.available && e.refusal == ihb::Refusal::TooYoung);
    CHECK(!e.reason.empty());
  }
  // A teen with their own room: only teen pieces, the rest TeenOwnRoomOnly.
  ihb::Builder teen = adultOwner();
  teen.ageYears = 15;
  teen.ownRoom = {ihb::cellKey(2, 2, 1)};
  const BuyCatalogVM t = buildBuyCatalog(data().cat, data().rules, plan, teen);
  const std::vector<ihb::Refusal> lib = ihb::availability(plan, data().cat, data().rules, teen);
  int teenPieces = 0;
  for (const BuyEntryVM& e : t.entries) {
    const ihb::PieceDef& d = data().cat.pieces[size_t(e.catalogIndex)];
    CHECK(e.refusal == lib[size_t(e.catalogIndex)]); // exactly availability()'s answer
    if (d.teen) {
      ++teenPieces;
      CHECK(e.available);
    } else {
      CHECK(!e.available && e.refusal == ihb::Refusal::TeenInteriorOnly);
      CHECK(!e.reason.empty());
    }
  }
  CHECK(teenPieces > 0 && t.available == teenPieces);
  CHECK(t.heading == "Fix up the house");
  // Teens (Apoth/TP, 16 Dec): any interior work anywhere in the home, own room or not.
  ihb::Builder roomless = teen;
  roomless.ownRoom.clear();
  const BuyCatalogVM r = buildBuyCatalog(data().cat, data().rules, plan, roomless);
  CHECK(r.anyAvailable && r.available == teenPieces);
  const BuyEntryVM* poster = entryFor(r, "poster");
  CHECK(poster && poster->available);
  // ...but no additions: a room is refused, and the card says teens can do the inside.
  const BuyEntryVM* room = entryFor(r, "room");
  CHECK(room && !room->available && room->refusal == ihb::Refusal::TeenInteriorOnly);
  CHECK(room->reason.find("inside") != std::string::npos);
  // An adult who can't afford the pool sees it greyed with the price.
  ihb::Builder poor = adultOwner();
  poor.wealth = 1500;
  const BuyCatalogVM poorCat = buildBuyCatalog(data().cat, data().rules, plan, poor); // keep it alive: entryFor points into it
  const BuyEntryVM* pool = entryFor(poorCat, "pool_small");
  CHECK(pool && !pool->available && pool->refusal == ihb::Refusal::CantAfford);
  CHECK_MSG(pool && pool->reason.find(formatBuildMoney(4050)) != std::string::npos, pool ? pool->reason : std::string("no pool"));
}

TEST_CASE(ui_build_cost_tags_and_permit_fees_match_check) {
  const ihb::Plan plan = townHouse();
  ihb::Builder who = adultOwner();
  who.permitGranted = true;
  const BuyCatalogVM cat = buildBuyCatalog(data().cat, data().rules, plan, who);
  const ihb::Action actions[] = {
      ihb::Action::place("room", 4, 1),                                         // permit piece
      ihb::Action::place("pool_small", 1, 4),                                   // permit piece
      ihb::Action::place("tree", 0, 7),
      ihb::Action::place("porch", 2, 0),
      ihb::Action::place("sofa", 2 * ihb::kSubPerCell, 1 * ihb::kSubPerCell),  // in a room
      ihb::Action::place("initials_step", 3, 0),                                // signature: free
      ihb::Action::place("window", 2, 2, 0, ihb::Side::W),
      ihb::Action::place("paint", 2, 1),
  };
  for (const ihb::Action& a : actions) {
    const ihb::Verdict v = ihb::checkAction(plan, data().cat, data().rules, who, a);
    CHECK_MSG(v.ok(), a.def + ": " + ihb::refusalName(v.refusal));
    const PlacementTagVM tag = buildPlacementTag(data().cat, data().rules, plan, who, &a);
    CHECK(tag.visible && tag.ok && tag.reason.empty());
    CHECK(tag.cost == v.cost);
    CHECK(tag.costTag == formatBuildMoney(v.cost));
    CHECK(tag.buildDays == v.buildDays);
    CHECK(tag.permit == v.permit);
    CHECK(tag.permitFee == v.permitFee && tag.permitDays == v.permitDays);
    const BuyEntryVM* e = entryFor(cat, a.def);
    CHECK(e != nullptr);
    if (!e) continue;
    CHECK_MSG(e->cost == v.cost, a.def);
    CHECK(e->costTag == tag.costTag);
    CHECK(e->buildDays == v.buildDays);
    CHECK(e->permit == v.permit);
    if (v.permit) CHECK(e->permitFee == v.permitFee && e->permitDays == v.permitDays && !e->permitTag.empty());
  }
  // Without a permit: NeedsPermit is a warning with the fee, and the total adds it.
  ihb::Builder filing = adultOwner();
  const ihb::Action room = ihb::Action::place("room", 4, 1);
  const ihb::Verdict v = ihb::checkAction(plan, data().cat, data().rules, filing, room);
  CHECK(v.refusal == ihb::Refusal::NeedsPermit);
  const PlacementTagVM tag = buildPlacementTag(data().cat, data().rules, plan, filing, &room);
  CHECK(!tag.ok && tag.needsPermitFirst);
  CHECK(tag.permitFee == v.permitFee && tag.permitFee == data().rules.permitFee);
  CHECK(tag.totalDue == v.cost + v.permitFee);
  CHECK(tag.reason.find(formatBuildMoney(double(v.permitFee))) != std::string::npos);
  CHECK(!tag.permitTag.empty() && !tag.totalTag.empty());
  // Nothing hovered: no tag.
  CHECK(!buildPlacementTag(data().cat, data().rules, plan, filing, nullptr).visible);
}

TEST_CASE(ui_build_refunds_blockers_and_demolish_lists) {
  ihb::Plan plan = townHouse();
  ihb::Builder who = adultOwner();
  who.permitGranted = true;
  uint32_t sofa = 0, side = 0, wall = 0;
  CHECK(ihb::apply(plan, data().cat, data().rules, who, ihb::Action::place("sofa", 12, 6), &sofa).ok());
  CHECK(ihb::apply(plan, data().cat, data().rules, who, ihb::Action::place("room", 4, 1), &side).ok());
  CHECK(ihb::apply(plan, data().cat, data().rules, who, ihb::Action::place("wall", 4, 1, 0, ihb::Side::E), &wall).ok());
  CHECK(ihb::apply(plan, data().cat, data().rules, who, ihb::Action::place("armchair", 25, 7)).ok());
  // Selling the sofa: a refund shown as "+$".
  const ihb::Action sell = ihb::Action::demolish(sofa);
  const PlacementTagVM s = buildPlacementTag(data().cat, data().rules, plan, who, &sell);
  CHECK(s.ok && s.demolish && s.refund && s.cost < 0);
  CHECK(s.costTag.compare(0, 2, "+$") == 0);
  CHECK(s.title.find("Sofa") != std::string::npos);
  // Removing the side room takes its wall and the armchair with it.
  const ihb::Action raze = ihb::Action::demolish(side);
  const ihb::Verdict v = ihb::checkAction(plan, data().cat, data().rules, who, raze);
  const PlacementTagVM r = buildPlacementTag(data().cat, data().rules, plan, who, &raze);
  CHECK(r.alsoRemoved.size() == v.alsoRemoved.size() && !r.alsoRemoved.empty());
  for (size_t i = 0; i < r.alsoRemoved.size() && i < v.alsoRemoved.size(); ++i) CHECK(r.alsoRemoved[i].uid == v.alsoRemoved[i]);
  CHECK(r.alsoRemovedLine.find("Wall") != std::string::npos && r.alsoRemovedLine.find("Armchair") != std::string::npos);
  CHECK(r.cost == v.cost);
  // A blocked spot names what's in the way.
  const ihb::Action onSofa = ihb::Action::place("armchair", 12, 6);
  const PlacementTagVM b = buildPlacementTag(data().cat, data().rules, plan, who, &onSofa);
  CHECK(!b.ok && b.refusal == ihb::Refusal::Occupied && b.blocker == sofa);
  CHECK(b.blockerName == "Sofa" && b.reason.find("Sofa") != std::string::npos);
  // check() prices a refused spot too (Build #39): the armchair's own price.
  const double armchair = double(data().cat.pieces[size_t(data().cat.find("armchair"))].cost); // GPL-07 prices live in Data/Build/catalog.csv
  CHECK(b.priced && b.cost == armchair && b.costTag == formatBuildMoney(armchair));
  CHECK(s.priced && r.priced);
  // Formatting.
  CHECK(formatBuildMoney(60) == "$60");
  CHECK(formatBuildMoney(4.5) == "$4.50");
  CHECK(formatBuildMoney(-2.75) == "+$2.75");
  CHECK(formatBuildMoney(0) == "Free");
  CHECK(formatBuildDays(0) == "Instant" && formatBuildDays(1) == "1 day" && formatBuildDays(7) == "7 days");
}

TEST_CASE(ui_build_refusal_copy_for_every_refusal) {
  CHECK(buildRefusalCopy(ihb::Refusal::Ok).empty());
  const ihb::PieceDef& any = data().cat.pieces[0];
  const ihb::Builder who = adultOwner();
  std::set<std::string> seen;
  for (size_t i = 1; i < size_t(ihb::Refusal::Count); ++i) {
    const ihb::Refusal r = ihb::Refusal(i);
    const std::string copy = buildRefusalCopy(r);
    CHECK_MSG(!copy.empty(), ihb::refusalName(r));
    CHECK_MSG(!buildAvailabilityCopy(r, any, who).empty(), ihb::refusalName(r));
    CHECK(!containsIntimateWording(copy));
    CHECK(copy.back() == '.');
    seen.insert(copy);
  }
  CHECK(seen.size() == size_t(ihb::Refusal::Count) - 1); // one line per refusal, no copy-paste
}

TEST_CASE(ui_build_echo_is_for_the_same_soul_only) {
  ihb::Plan plan;
  ihb::Builder who;
  BuildKnowledge know;
  buildPreviewContext(data().cat, data().rules, plan, who, know);
  const PlanInspectVM mine = buildPlanInspect(data().cat, plan, who, know, 0);
  const std::vector<ihb::Echo> lib = ihb::recognise(plan, data().cat, 7);
  CHECK(!lib.empty());
  int present = 0, missing = 0;
  for (const ihb::Echo& e : lib) (e.missing ? missing : present)++;
  int shown = 0;
  for (const InspectPieceVM& p : mine.pieces) {
    if (!p.echo.present) continue;
    ++shown;
    CHECK(p.echo.bPlayerOnly);
    CHECK(p.echo.strong == (p.echo.strength >= kStrongBuildEcho));
    if (p.echo.strong) CHECK(p.echo.text.compare(0, 15, "You built this.") == 0);
    else CHECK(p.echo.text == "This feels familiar.");
    // The character never learns who built it from the echo: person 101 is a stranger to them.
    CHECK(p.builtBy == "Built by someone you don't know");
    CHECK(!p.builderKnown);
  }
  CHECK(shown == present && present > 0);
  CHECK(int(mine.traces.size()) == missing && missing > 0);
  for (const BuildEchoVM& t : mine.traces) CHECK(t.missing && t.bPlayerOnly && !t.text.empty());
  CHECK(mine.echoCount == present + missing);
  // The signed step is strong and says the mark is still there.
  bool sawMark = false;
  for (const InspectPieceVM& p : mine.pieces)
    if (p.def == "initials_step") {
      sawMark = p.echo.strong && p.mark == "T.P. 1987" && p.echo.text.find("mark") != std::string::npos;
    }
  CHECK(sawMark);
  // Another soul, or nobody, sees no echo at all.
  for (ihb::SoulKey other : {ihb::SoulKey(8), ihb::kNobody}) {
    BuildKnowledge k = know;
    k.playerSoul = other;
    const PlanInspectVM theirs = buildPlanInspect(data().cat, plan, who, k, 0);
    CHECK(theirs.echoCount == 0 && theirs.traces.empty());
    for (const InspectPieceVM& p : theirs.pieces) CHECK(!p.echo.present);
  }
  // Town-built pieces never echo, and say the town built them.
  for (const InspectPieceVM& p : mine.pieces)
    if (p.builtBy == "Built by the town") CHECK(!p.echo.present);
  // A known person is named; the restorer of the porch is known (Ada Bell).
  bool restored = false;
  for (const InspectPieceVM& p : mine.pieces)
    if (p.def == "porch") restored = p.restoredBy == "Restored by Ada Bell";
  CHECK(restored);
  // Selection.
  const uint32_t pick = plan.pieces.back().uid;
  const PlanInspectVM sel = buildPlanInspect(data().cat, plan, who, know, pick);
  CHECK(sel.selected >= 0 && sel.pieces[size_t(sel.selected)].uid == pick);
  CHECK(buildPlanInspect(data().cat, plan, who, know, 999999).selected == -1);
}

TEST_CASE(ui_build_ordering_is_deterministic) {
  ihb::Plan plan;
  ihb::Builder who;
  BuildKnowledge know;
  buildPreviewContext(data().cat, data().rules, plan, who, know);
  const ihb::Action hover = ihb::Action::place("pool_large", 1, 4);
  const BuildBuyVM a = buildBuildBuy(data().cat, data().rules, plan, who, &hover, know, plan.pieces[3].uid);
  const BuildBuyVM b = buildBuildBuy(data().cat, data().rules, plan, who, &hover, know, plan.pieces[3].uid);
  std::vector<std::string> sa, sb;
  collect(sa, a);
  collect(sb, b);
  CHECK(sa == sb);
  // The catalog order doesn't depend on the CSV's row order.
  ihb::Catalog reversed = data().cat;
  std::reverse(reversed.pieces.begin(), reversed.pieces.end());
  const BuyCatalogVM r = buildBuyCatalog(reversed, data().rules, plan, who);
  CHECK(r.entries.size() == a.catalog.entries.size());
  for (size_t i = 0; i < r.entries.size() && i < a.catalog.entries.size(); ++i) {
    CHECK(r.entries[i].id == a.catalog.entries[i].id);
    CHECK(r.entries[i].available == a.catalog.entries[i].available);
  }
  // Sorted by tab, then cost, then id.
  for (size_t i = 1; i < a.catalog.entries.size(); ++i) {
    const BuyEntryVM& p = a.catalog.entries[i - 1];
    const BuyEntryVM& q = a.catalog.entries[i];
    CHECK(uint8_t(p.tab) < uint8_t(q.tab) || (p.tab == q.tab && (p.cost < q.cost || (p.cost == q.cost && p.id < q.id))));
  }
  // Inspect rows come in groups (basement, ground floor, upstairs, yard, roof): a group never comes back.
  std::vector<std::string> groups;
  for (const InspectPieceVM& p : a.inspect.pieces)
    if (groups.empty() || groups.back() != p.floorLabel) groups.push_back(p.floorLabel);
  std::set<std::string> distinct(groups.begin(), groups.end());
  CHECK(distinct.size() == groups.size());
  CHECK(!groups.empty() && groups.back() == "Roof");
  // The preview plan itself is the same every time.
  ihb::Plan again;
  ihb::Builder who2;
  BuildKnowledge know2;
  buildPreviewContext(data().cat, data().rules, again, who2, know2);
  CHECK(ihb::planHash(again) == ihb::planHash(plan));
}

TEST_CASE(ui_build_panels_have_no_intimate_wording) {
  ihb::Plan plan;
  ihb::Builder who;
  BuildKnowledge know;
  buildPreviewContext(data().cat, data().rules, plan, who, know);
  std::vector<std::string> all;
  const double ages[] = {6, 15, 34};
  for (double age : ages) {
    ihb::Builder b = who;
    b.ageYears = age;
    b.ownRoom = {ihb::cellKey(2, 2, 1)};
    for (const ihb::PieceDef& d : data().cat.pieces) {
      const ihb::Action a = ihb::Action::place(d.id, 2, 2, 1);
      collect(all, buildBuildBuy(data().cat, data().rules, plan, b, &a, know, 0));
    }
    for (const ihb::Piece& p : plan.pieces) {
      const ihb::Action a = ihb::Action::demolish(p.uid);
      collect(all, buildBuildBuy(data().cat, data().rules, plan, b, &a, know, p.uid));
    }
  }
  CHECK(all.size() > 1000);
  for (const std::string& s : all) CHECK_MSG(!containsIntimateWording(s), s);
  // A mark someone carved is shown through the content filter.
  ihb::Plan marked = plan;
  for (ihb::Piece& p : marked.pieces)
    if (p.def == "initials_step") p.mark = "slept with A.";
  const PlanInspectVM v = buildPlanInspect(data().cat, marked, who, know, 0);
  for (const InspectPieceVM& p : v.pieces) CHECK(!containsIntimateWording(p.mark));
}

TEST_CASE(ui_build_money_lines_never_say_free_for_a_cost) {
  ihb::Plan plan = townHouse();
  ihb::Builder broke = adultOwner();
  broke.permitGranted = true;
  // Broke: the refusal says "$0", never "you have Free". In debt: says the debt.
  for (double w : {0.0, -40.0}) {
    broke.wealth = w;
    const ihb::Action buy = ihb::Action::place("sofa", 12, 6);
    const PlacementTagVM t = buildPlacementTag(data().cat, data().rules, plan, broke, &buy);
    CHECK(!t.ok && t.refusal == ihb::Refusal::CantAfford);
    if (w == 0.0) CHECK_MSG(t.reason.find("you have $0.") != std::string::npos, t.reason);
    else CHECK_MSG(t.reason.find("$40 in debt") != std::string::npos, t.reason);
    CHECK(t.reason.find("Free") == std::string::npos);
    const BuildBuyVM all = buildBuildBuy(data().cat, data().rules, plan, broke, &buy, BuildKnowledge{}, 0);
    CHECK(all.catalog.wealthTag == "$0");
  }
  // A free signature piece refused in debt never reads "can't afford: Free".
  for (const ihb::PieceDef& d : data().cat.pieces) {
    if (!d.signature) continue;
    for (int y = 0; y < 8; ++y)
      for (int x = 0; x < 6; ++x) {
        const ihb::Action a = ihb::Action::place(d.id, x, y);
        const PlacementTagVM t = buildPlacementTag(data().cat, data().rules, plan, broke, &a);
        if (t.refusal == ihb::Refusal::CantAfford) CHECK_MSG(t.reason.find("Free") == std::string::npos, t.reason);
      }
  }
  // A demolish that can't be priced (nothing there) shows no cost, not "Free".
  const ihb::Action gone = ihb::Action::demolish(999999);
  const PlacementTagVM g = buildPlacementTag(data().cat, data().rules, plan, adultOwner(), &gone);
  CHECK(!g.ok && !g.priced && g.costTag.empty());
}

TEST_CASE(ui_build_missing_echo_reads_mid_sentence) {
  struct Case { const char* def; const char* want; };
  for (const Case& c : {Case{"room_upper", "You built an upstairs room here once. It's gone."},
                        Case{"pool_small", "You built a small pool here once. It's gone."}}) {
    ihb::Echo e;
    e.uid = 9;
    e.def = c.def;
    e.strength = kStrongBuildEcho + 10;
    e.missing = true;
    const BuildEchoVM v = buildEchoLine(e, data().cat);
    CHECK(v.present && v.bPlayerOnly && v.strong && v.missing);
    CHECK_MSG(v.text == c.want, v.text);
  }
  ihb::Echo faint;
  faint.def = "pool_small";
  faint.strength = kStrongBuildEcho - 1;
  faint.missing = true;
  CHECK(buildEchoLine(faint, data().cat).text == "Something is missing here.");
}

TEST_CASE(ui_build_heritage_listing_shows_in_the_inspector) {
  ihb::Plan plan;
  ihb::Builder who;
  BuildKnowledge know;
  buildPreviewContext(data().cat, data().rules, plan, who, know);
  CHECK(!buildPlanInspect(data().cat, plan, who, know, 0).listed);
  CHECK(buildPlanInspect(data().cat, plan, who, know, 0).listedLine.empty());
  know.listed = true;
  const PlanInspectVM l = buildPlanInspect(data().cat, plan, who, know, 0);
  CHECK(l.listed && l.listedLine.find("Heritage listed") != std::string::npos);
  CHECK(!containsIntimateWording(l.listedLine));
}
