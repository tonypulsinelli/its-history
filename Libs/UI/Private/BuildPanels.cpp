// Build and buy panels (COL-15): see ItsHistoryUI/BuildViewModels.h.
#include "ItsHistoryUI/BuildViewModels.h"

#include "ItsHistoryUI/ContentSafety.h"
#include "ItsHistoryUI/UIText.h"

#include <algorithm>

namespace ih {
namespace ui {

namespace {

// Our copy for refusals whose library fallback reads poorly in a panel.
// Empty means "use ihb::refusalText()".
std::string buildOwnRefusalCopy(ihb::Refusal r) {
  switch (r) {
    case ihb::Refusal::TooYoung: return tr("ui.build.refuse_too_young");
    case ihb::Refusal::TeenInteriorOnly: return tr("ui.build.refuse_teen_interior");
    case ihb::Refusal::TenantOwnRoomOnly: return tr("ui.build.refuse_tenant");
    case ihb::Refusal::UnknownPiece: return tr("ui.build.refuse_unknown_piece");
    case ihb::Refusal::Occupied: return tr("ui.build.refuse_occupied");
    case ihb::Refusal::NeedsPermit: return tr("ui.build.refuse_needs_permit");
    case ihb::Refusal::HoldsUp: return tr("ui.build.refuse_holds_up");
    case ihb::Refusal::TooSteep: return tr("ui.build.refuse_too_steep");
    case ihb::Refusal::NoSupport: return tr("ui.build.refuse_no_support");
    default: return std::string();
  }
}

std::string buildJoin(const std::vector<std::string>& parts, const char* sep) {
  std::string out;
  for (size_t i = 0; i < parts.size(); ++i) {
    if (i) out += sep;
    out += parts[i];
  }
  return out;
}

const ihb::PieceDef* buildDefOf(const ihb::Catalog& cat, const std::string& id) {
  const int i = cat.find(id);
  return i >= 0 ? &cat.pieces[size_t(i)] : nullptr;
}

std::string buildNameOfId(const ihb::Catalog& cat, const std::string& id) {
  const ihb::PieceDef* d = buildDefOf(cat, id);
  return d ? pieceDisplayName(*d) : id;
}

// Money the player holds: never "Free", and never below zero.
std::string buildWealthMoney(double wealth) {
  const double w = wealth < 0 ? 0.0 : wealth;
  // formatBuildMoney says "Free" for nothing; money held reads $0 then.
  // Written as !(>=) so a NaN wealth also reads $0.
  return !(w * 100.0 + 0.5 >= 1.0) ? std::string("$0") : formatBuildMoney(w);
}

// "a small pool" / "an upstairs room": the name mid-sentence. The article is a
// table row per sound (English a/an); piece names are still the catalog's English.
std::string buildWithArticle(const std::string& name) {
  if (name.empty()) return tr("ui.build.something");
  std::string n = name;
  if (n.size() > 1 && n[0] >= 'A' && n[0] <= 'Z' && !(n[1] >= 'A' && n[1] <= 'Z')) n[0] = char(n[0] - 'A' + 'a');
  const char c = n[0];
  const bool vowel = c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u';
  return tr(vowel ? "ui.build.article_vowel" : "ui.build.article", {{"name", n}});
}

std::string buildPermitTag(int fee, int days) {
  return tr("ui.house_kit.permit_tag", {{"cost", formatBuildMoney(double(fee))}, {"days", formatBuildDays(days)}});
}

bool buildIsYardPiece(const ihb::PieceDef* d) {
  if (!d) return false;
  if (d->category == ihb::Category::Furniture) return d->outdoor;
  return ihb::durabilityOf(d->category) == ihb::Durability::Yard;
}

int buildFloorDiv(int64_t a, int64_t b) {
  return int(a >= 0 ? a / b : -((-a + b - 1) / b));
}

std::string buildFloorLabel(const ihb::PieceDef* d, int floor) {
  if (d && d->category == ihb::Category::Roof) return tr("ui.build.floor_roof");
  if (buildIsYardPiece(d)) return tr("ui.build.floor_yard");
  if (floor < 0) return tr("ui.build.floor_basement");
  if (floor == 0) return tr("ui.build.floor_ground");
  if (floor == 1) return tr("ui.build.floor_upstairs");
  return tr("ui.build.floor_n", {{"floor", floor + 1}});
}

// "Built by ..." without naming anyone the character doesn't know.
// restored: "Restored by ..." instead.
std::string buildPersonLine(bool restored, ihb::PersonKey person, const ihb::Builder& who,
                            const BuildKnowledge& know, bool* known) {
  if (known) *known = false;
  if (person == ihb::kNobody) return tr(restored ? "ui.build.restored_by_town" : "ui.build.built_by_town");
  if (person == who.person) {
    if (known) *known = true;
    return tr(restored ? "ui.build.restored_by_you" : "ui.build.built_by_you");
  }
  const auto it = know.knownNames.find(person);
  if (it != know.knownNames.end() && !it->second.empty()) {
    if (known) *known = true;
    return tr(restored ? "ui.build.restored_by" : "ui.build.built_by", {{"name", safeText(it->second)}});
  }
  return tr(restored ? "ui.build.restored_by_stranger" : "ui.build.built_by_stranger");
}

BuildEchoVM buildEchoFor(const ihb::Echo& e, const ihb::Catalog& cat) {
  BuildEchoVM v;
  v.present = true;
  v.bPlayerOnly = true;
  v.uid = e.uid;
  v.def = e.def;
  v.strength = e.strength;
  v.strong = e.strength >= kStrongBuildEcho;
  v.missing = e.missing;
  v.note = tr("ui.build.echo_note");
  if (e.missing) {
    v.text = v.strong ? tr("ui.build.echo_gone", {{"thing", buildWithArticle(buildNameOfId(cat, e.def))}})
                      : tr("ui.build.echo_missing");
  } else if (v.strong) {
    v.text = tr(!e.mark.empty()        ? "ui.build.echo_built_marked"
                : e.restoredByOther ? "ui.build.echo_built_kept"
                                    : "ui.build.echo_built");
  } else {
    v.text = tr("ui.build.echo_familiar");
  }
  return v;
}

} // namespace

BuildEchoVM buildEchoLine(const ihb::Echo& e, const ihb::Catalog& cat) { return buildEchoFor(e, cat); }

// --- shared ---------------------------------------------------------------------

std::string buildRefusalCopy(ihb::Refusal r) {
  if (r == ihb::Refusal::Ok) return "";
  const std::string own = buildOwnRefusalCopy(r);
  if (!own.empty()) return own;
  const char* lib = ihb::refusalText(r);
  if (lib && lib[0]) return lib;
  return tr("ui.build.refuse_other");
}

std::string buildAvailabilityCopy(ihb::Refusal r, const ihb::PieceDef& def, const ihb::Builder& who) {
  (void)who; // kept in the signature for tenant and age copy
  switch (r) {
    case ihb::Refusal::Ok: return "";
    case ihb::Refusal::TeenInteriorOnly:
      return tr("ui.build.avail_teen");
    case ihb::Refusal::TenantOwnRoomOnly:
      return tr("ui.build.avail_tenant");
    case ihb::Refusal::NoSupport: return tr("ui.build.avail_no_support");
    case ihb::Refusal::CantAfford:
      return tr("ui.build.avail_cant_afford", {{"price", formatBuildMoney(double(def.cost))}});
    default: return buildRefusalCopy(r);
  }
}

std::string formatBuildMoney(double amount) {
  const bool refund = amount < 0;
  double a = refund ? -amount : amount;
  // NaN shows as free and absurd sums are capped, so the cast below can't overflow (QA fuzz).
  if (!(a > 0)) a = 0;
  if (a > 1e15) a = 1e15;
  const long long cents = (long long)(a * 100.0 + 0.5);
  if (cents == 0) return tr("ui.build.free");
  std::string out = refund ? "+$" : "$";
  out += std::to_string(cents / 100);
  const long long rest = cents % 100;
  if (rest != 0) {
    out += '.';
    out += char('0' + rest / 10);
    out += char('0' + rest % 10);
  }
  return out;
}

std::string formatBuildDays(int days) {
  if (days <= 0) return tr("ui.build.instant");
  return tr("ui.build.days", {{"days", days}});
}

std::string pieceDisplayName(const ihb::PieceDef& def) {
  // Our names where the catalog's working label is a description.
  static const char* const kNames[][2] = {
      {"treehouse", "ui.build.piece_treehouse"},
      {"initials_step", "ui.build.piece_initials_step"},
      {"height_chart", "ui.build.piece_height_chart"},
      {"pool_large", "ui.build.piece_pool_large"},
      {"room_upper", "ui.build.piece_room_upper"},
      {"tv_crt", "ui.build.piece_tv_crt"},
  };
  for (const auto& n : kNames)
    if (def.id == n[0]) return tr(n[1]);
  if (!def.label.empty()) return safeText(def.label);
  return def.id;
}

std::string wearStageLabel(const char* stage) {
  const std::string s = stage ? stage : "";
  if (s == "new") return tr("ui.build.wear_new");
  if (s == "kept") return tr("ui.build.wear_kept");
  if (s == "worn") return tr("ui.build.wear_worn");
  if (s == "shabby") return tr("ui.build.wear_shabby");
  if (s == "derelict") return tr("ui.build.wear_derelict");
  if (s == "ruin") return tr("ui.build.wear_ruin");
  if (s == "empty_lot") return tr("ui.build.wear_empty_lot");
  return tr("ui.build.wear_unknown");
}

// --- tabs -----------------------------------------------------------------------

const char* buyTabId(BuyTab t) {
  switch (t) {
    case BuyTab::Structure: return "structure";
    case BuyTab::Openings: return "openings";
    case BuyTab::StairsRoofs: return "stairs_roofs";
    case BuyTab::Yard: return "yard";
    case BuyTab::Furniture: return "furniture";
    case BuyTab::Surfaces: return "surfaces";
    default: return "other";
  }
}

std::string buyTabLabel(BuyTab t) {
  switch (t) {
    case BuyTab::Structure: return tr("ui.build.tab_structure");
    case BuyTab::Openings: return tr("ui.build.tab_openings");
    case BuyTab::StairsRoofs: return tr("ui.build.tab_stairs_roofs");
    case BuyTab::Yard: return tr("ui.build.tab_yard");
    case BuyTab::Furniture: return tr("ui.build.tab_furniture");
    case BuyTab::Surfaces: return tr("ui.build.tab_surfaces");
    default: return tr("ui.build.tab_other");
  }
}

BuyTab buyTabOf(ihb::Category c) {
  switch (c) {
    case ihb::Category::Room: case ihb::Category::UpperRoom: case ihb::Category::Basement:
    case ihb::Category::Wall:
      return BuyTab::Structure;
    case ihb::Category::Door: case ihb::Category::Window:
      return BuyTab::Openings;
    case ihb::Category::Stairs: case ihb::Category::Roof:
      return BuyTab::StairsRoofs;
    case ihb::Category::Porch: case ihb::Category::Pool: case ihb::Category::Paving:
    case ihb::Category::Fence: case ihb::Category::Garden: case ihb::Category::Tree:
      return BuyTab::Yard;
    case ihb::Category::Surface:
      return BuyTab::Surfaces;
    default:
      return BuyTab::Furniture;
  }
}

// --- buy catalog -------------------------------------------------------------------

BuyCatalogVM buildBuyCatalog(const ihb::Catalog& cat, const ihb::Rules& rules, const ihb::Plan& plan,
                             const ihb::Builder& who) {
  BuyCatalogVM vm;
  const std::vector<ihb::Refusal> avail = ihb::availability(plan, cat, rules, who);
  vm.entries.reserve(cat.pieces.size());
  for (size_t i = 0; i < cat.pieces.size(); ++i) {
    const ihb::PieceDef& d = cat.pieces[i];
    BuyEntryVM e;
    e.id = d.id;
    e.name = pieceDisplayName(d);
    e.category = d.category;
    e.tab = buyTabOf(d.category);
    e.catalogIndex = int(i);
    e.cost = d.signature ? 0.0 : double(d.cost); // check(): signature pieces are free
    e.costTag = formatBuildMoney(e.cost);
    e.buildDays = d.buildDays;
    e.daysTag = formatBuildDays(d.buildDays);
    e.permit = d.permit;
    e.permitFee = d.permit ? rules.permitFee : 0;
    e.permitDays = d.permit ? rules.permitDays : 0;
    e.permitTag = d.permit ? buildPermitTag(rules.permitFee, rules.permitDays) : "";
    e.signature = d.signature;
    e.outdoor = d.outdoor;
    e.teen = d.teen;
    e.artPending = d.kitModule.empty() || d.kitModule.compare(0, 4, "TBD:") == 0;
    if (d.signature) e.hints.push_back(tr("ui.build.hint_signature"));
    if (d.survivor) e.hints.push_back(tr("ui.build.hint_survivor"));
    if (d.wearPct == 0) e.hints.push_back(tr("ui.build.hint_grows"));
    else if (d.wearPct >= 140) e.hints.push_back(tr("ui.build.hint_wears_fast"));
    else if (d.wearPct <= 60) e.hints.push_back(tr("ui.build.hint_wears_slow"));
    if (d.keepPct >= 80) e.hints.push_back(tr("ui.build.hint_kept"));
    else if (d.keepPct <= 25) e.hints.push_back(tr("ui.build.hint_replaced"));
    if (d.category == ihb::Category::Furniture && d.outdoor) e.hints.push_back(tr("ui.build.hint_yard"));
    if (d.teen) e.hints.push_back(tr("ui.build.hint_teen"));
    e.hintLine = buildJoin(e.hints, " ");
    e.refusal = i < avail.size() ? avail[i] : ihb::Refusal::UnknownPiece;
    e.available = e.refusal == ihb::Refusal::Ok;
    e.reason = buildAvailabilityCopy(e.refusal, d, who);
    vm.entries.push_back(e);
  }
  // Tab, then cost, then id: the same order whatever order the CSV lists pieces in.
  std::sort(vm.entries.begin(), vm.entries.end(), [](const BuyEntryVM& a, const BuyEntryVM& b) {
    if (a.tab != b.tab) return uint8_t(a.tab) < uint8_t(b.tab);
    if (a.cost != b.cost) return a.cost < b.cost;
    return a.id < b.id;
  });
  for (size_t t = 0; t < size_t(BuyTab::Count); ++t) {
    BuyTabVM tab;
    tab.tab = BuyTab(t);
    tab.id = buyTabId(tab.tab);
    tab.label = buyTabLabel(tab.tab);
    for (const BuyEntryVM& e : vm.entries)
      if (e.tab == tab.tab) {
        ++tab.count;
        tab.available += e.available ? 1 : 0;
      }
    if (tab.count > 0) vm.tabs.push_back(tab);
    vm.available += tab.available;
  }
  vm.anyAvailable = vm.available > 0;
  vm.wealthTag = buildWealthMoney(who.wealth);
  const std::vector<TextArg> money = {{"money", vm.wealthTag}};
  if (who.ageYears < rules.teenAge) {
    vm.heading = tr("ui.build.heading");
    vm.subheading = buildRefusalCopy(ihb::Refusal::TooYoung);
  } else if (who.ageYears < rules.adultAge) {
    vm.heading = tr("ui.build.heading_teen");
    vm.subheading = tr("ui.build.sub_teen", money);
  } else if (!who.owns && who.tenant) {
    vm.heading = tr("ui.build.heading_tenant");
    vm.subheading = tr("ui.build.sub_tenant", money);
  } else if (!who.owns) {
    vm.heading = tr("ui.build.heading");
    vm.subheading = buildRefusalCopy(ihb::Refusal::NotOwner);
  } else {
    vm.heading = tr("ui.build.heading");
    vm.subheading = tr("ui.build.sub_owner", money);
  }
  return vm;
}

// --- placement tag -----------------------------------------------------------------

PlacementTagVM buildPlacementTag(const ihb::Catalog& cat, const ihb::Rules& rules, const ihb::Plan& plan,
                                 const ihb::Builder& who, const ihb::Action* hovered) {
  PlacementTagVM vm;
  if (!hovered) return vm;
  const ihb::Action& act = *hovered;
  const ihb::Verdict v = ihb::checkAction(plan, cat, rules, who, act);
  vm.visible = true;
  vm.demolish = act.kind == ihb::Action::Kind::Demolish;
  vm.refusal = v.refusal;
  vm.ok = v.ok();
  vm.needsPermitFirst = v.refusal == ihb::Refusal::NeedsPermit;
  if (vm.demolish) {
    const int pi = plan.indexOf(act.uid);
    const ihb::PieceDef* d = pi >= 0 ? buildDefOf(cat, plan.pieces[size_t(pi)].def) : nullptr;
    const std::string name = pi >= 0 ? buildNameOfId(cat, plan.pieces[size_t(pi)].def) : tr("ui.build.it");
    vm.title = tr(d && d->category == ihb::Category::Furniture ? "ui.build.sell" : "ui.build.remove", {{"name", name}});
  } else {
    const ihb::PieceDef* d = buildDefOf(cat, act.def);
    vm.title = d ? pieceDisplayName(*d) : act.def;
  }
  // check() prices every known piece, refused or not (Build PR #39).
  vm.priced = v.refusal != ihb::Refusal::UnknownPiece && v.refusal != ihb::Refusal::NoSuchPiece;
  vm.cost = v.cost;
  vm.refund = v.cost < 0;
  vm.buildDays = v.buildDays;
  if (vm.priced) {
    vm.costTag = formatBuildMoney(v.cost);
    vm.daysTag = vm.demolish ? tr("ui.build.instant") : formatBuildDays(v.buildDays);
  } else {
    // Nothing there, or not in the catalog: no price to show (never "Free").
    vm.costTag.clear();
    vm.daysTag.clear();
  }
  vm.permit = v.permit;
  vm.permitFee = v.permitFee;
  vm.permitDays = v.permitDays;
  vm.permitGranted = who.permitGranted;
  if (v.permit) vm.permitTag = who.permitGranted ? tr("ui.build.permit_granted") : buildPermitTag(v.permitFee, v.permitDays);
  vm.totalDue = v.cost + ((v.permit && !who.permitGranted) ? double(v.permitFee) : 0.0);
  if (v.permit && !who.permitGranted && v.permitFee > 0) vm.totalTag = tr("ui.build.total_with_permit", {{"total", formatBuildMoney(vm.totalDue)}});
  vm.blocker = v.blocker;
  if (v.blocker) {
    const int bi = plan.indexOf(v.blocker);
    if (bi >= 0) vm.blockerName = buildNameOfId(cat, plan.pieces[size_t(bi)].def);
  }
  if (!vm.ok) {
    vm.reason = buildRefusalCopy(v.refusal);
    if (v.refusal == ihb::Refusal::NeedsPermit)
      vm.reason = tr("ui.build.reason_permit",
                     {{"fee", formatBuildMoney(double(v.permitFee))}, {"days", formatBuildDays(v.permitDays)}});
    else if (v.refusal == ihb::Refusal::CantAfford) {
      if (who.wealth < 0)
        vm.reason = tr("ui.build.reason_debt", {{"debt", formatBuildMoney(-who.wealth)}});
      else if (vm.totalDue <= 0)
        vm.reason = buildRefusalCopy(v.refusal);
      else
        vm.reason = tr("ui.build.reason_cant_afford",
                       {{"total", formatBuildMoney(vm.totalDue)}, {"money", buildWealthMoney(who.wealth)}});
    }
    else if (!vm.blockerName.empty() &&
             (v.refusal == ihb::Refusal::Occupied || v.refusal == ihb::Refusal::HoldsUp ||
              v.refusal == ihb::Refusal::NotInYard))
      vm.reason = tr("ui.build.reason_with_blocker", {{"reason", vm.reason}, {"blocker", vm.blockerName}});
  }
  // What goes with a demolished piece: names in plan order, then a counted line.
  std::vector<std::string> order;
  std::map<std::string, int> counts;
  for (uint32_t uid : v.alsoRemoved) {
    const int i = plan.indexOf(uid);
    AlsoRemovedVM r;
    r.uid = uid;
    r.name = i >= 0 ? buildNameOfId(cat, plan.pieces[size_t(i)].def) : std::string("?");
    if (counts[r.name]++ == 0) order.push_back(r.name);
    vm.alsoRemoved.push_back(r);
  }
  if (!order.empty()) {
    std::vector<std::string> parts;
    for (const std::string& n : order)
      parts.push_back(counts[n] > 1 ? tr("ui.build.name_count", {{"name", n}, {"count", counts[n]}}) : n);
    vm.alsoRemovedLine = tr("ui.build.also_removes", {{"list", buildJoin(parts, ", ")}});
  }
  return vm;
}

// --- inspect ---------------------------------------------------------------------------

PlanInspectVM buildPlanInspect(const ihb::Catalog& cat, const ihb::Plan& plan, const ihb::Builder& who,
                               const BuildKnowledge& know, uint32_t selectedUid) {
  PlanInspectVM vm;
  vm.listed = know.listed;
  if (know.listed) vm.listedLine = tr("ui.build.heritage_listed");
  vm.lotWidth = plan.lot.width;
  vm.lotDepth = plan.lot.depth;
  // recognise() only ever looks at the player's own soul.
  const std::vector<ihb::Echo> echoes =
      know.playerSoul == ihb::kNobody ? std::vector<ihb::Echo>() : ihb::recognise(plan, cat, know.playerSoul);
  const int daysPerYear = know.daysPerYear > 0 ? know.daysPerYear : 364;

  struct Keyed {
    int floor, cy, cx;
    uint32_t uid;
    InspectPieceVM vm;
  };
  std::vector<Keyed> rows;
  rows.reserve(plan.pieces.size());
  for (const ihb::Piece& p : plan.pieces) {
    const ihb::PieceDef* d = buildDefOf(cat, p.def);
    InspectPieceVM row;
    row.uid = p.uid;
    row.def = p.def;
    row.name = d ? pieceDisplayName(*d) : p.def;
    row.category = d ? d->category : ihb::Category::Furniture;
    row.x = p.x;
    row.y = p.y;
    row.floor = p.floor;
    row.floorLabel = buildFloorLabel(d, p.floor);
    row.builtBy = buildPersonLine(false, p.builder, who, know, &row.builderKnown);
    row.builtYear = know.startYear + buildFloorDiv(p.builtOn, daysPerYear);
    row.builtYearLabel = know.yearPrefix.empty() ? tr("ui.skip.year", {{"year", row.builtYear}})
                                                 : know.yearPrefix + std::to_string(row.builtYear);
    row.conditionPct = p.condition10 / 10;
    row.conditionLabel = wearStageLabel(ihb::wearStage(p.condition10));
    row.underConstruction = p.readyOn > who.today;
    if (row.underConstruction) row.readyLine = tr("ui.build.ready_in", {{"days", formatBuildDays(int(p.readyOn - who.today))}});
    row.remnant = p.remnant;
    if (p.remnant) row.conditionLabel = tr("ui.build.remnant");
    row.mark = safeText(p.mark);
    if (p.renovator != ihb::kNobody && p.renovator != p.builder)
      row.restoredBy = buildPersonLine(true, p.renovator, who, know, nullptr);
    for (const ihb::Echo& e : echoes)
      if (!e.missing && e.uid == p.uid) {
        row.echo = buildEchoFor(e, cat);
        break;
      }
    const bool sub = d && d->category == ihb::Category::Furniture; // 50 cm units
    // Indoors by floor first, then the yard, then the roof.
    const int group = (d && d->category == ihb::Category::Roof) ? 2000 : buildIsYardPiece(d) ? 1000 : p.floor;
    Keyed k{group, sub ? buildFloorDiv(p.y, ihb::kSubPerCell) : p.y, sub ? buildFloorDiv(p.x, ihb::kSubPerCell) : p.x,
            p.uid, row};
    rows.push_back(k);
  }
  std::sort(rows.begin(), rows.end(), [](const Keyed& a, const Keyed& b) {
    if (a.floor != b.floor) return a.floor < b.floor;
    if (a.cy != b.cy) return a.cy < b.cy;
    if (a.cx != b.cx) return a.cx < b.cx;
    return a.uid < b.uid;
  });
  for (Keyed& k : rows) {
    if (k.uid == selectedUid && selectedUid != 0) vm.selected = int(vm.pieces.size());
    vm.echoCount += k.vm.echo.present ? 1 : 0;
    vm.pieces.push_back(k.vm);
  }
  for (const ihb::Echo& e : echoes)
    if (e.missing) vm.traces.push_back(buildEchoFor(e, cat)); // recognise(): strongest first
  vm.echoCount += int(vm.traces.size());
  return vm;
}

// --- all ------------------------------------------------------------------------------

BuildBuyVM buildBuildBuy(const ihb::Catalog& cat, const ihb::Rules& rules, const ihb::Plan& plan,
                         const ihb::Builder& who, const ihb::Action* hovered, const BuildKnowledge& know,
                         uint32_t selectedUid) {
  BuildBuyVM vm;
  vm.catalog = buildBuyCatalog(cat, rules, plan, who);
  vm.placement = buildPlacementTag(cat, rules, plan, who, hovered);
  vm.inspect = buildPlanInspect(cat, plan, who, know, selectedUid);
  return vm;
}

void buildPreviewContext(const ihb::Catalog& cat, const ihb::Rules& rules, ihb::Plan& plan, ihb::Builder& who,
                         BuildKnowledge& know) {
  ihb::Lot lot;
  lot.width = 6;
  lot.depth = 8;
  plan = ihb::startingPlan(lot, cat, rules, 2, 2, 2, 0);

  // A past life (person 101, soul 7) built onto it thirty years ago.
  ihb::Builder past;
  past.person = 101;
  past.soul = 7;
  past.ageYears = 36;
  past.wealth = 5000;
  past.owns = true;
  past.permitGranted = true;
  past.today = 3000;
  uint32_t room = 0, porch = 0, pool = 0, sofa = 0, step = 0, bed = 0;
  ihb::apply(plan, cat, rules, past, ihb::Action::place("room", 4, 1), &room);
  ihb::apply(plan, cat, rules, past, ihb::Action::place("porch", 2, 0), &porch);
  ihb::apply(plan, cat, rules, past, ihb::Action::place("pool_small", 1, 4), &pool);
  ihb::apply(plan, cat, rules, past, ihb::Action::place("tree", 0, 7));
  ihb::apply(plan, cat, rules, past, ihb::Action::place("sofa", 2 * ihb::kSubPerCell, 1 * ihb::kSubPerCell), &sofa);
  ihb::apply(plan, cat, rules, past, ihb::Action::place("garden_bed", 5, 6), &bed);
  ihb::Action sig = ihb::Action::place("initials_step", 3, 0);
  sig.mark = "T.P. 1987";
  ihb::apply(plan, cat, rules, past, sig, &step);
  for (ihb::Piece& p : plan.pieces) {
    p.readyOn = p.builtOn; // long finished
    if (p.uid == room) p.condition10 = 780;
    if (p.uid == porch) { p.condition10 = 450; p.renovator = 300; }
    if (p.uid == pool) p.condition10 = 300;
    if (p.uid == sofa) p.condition10 = 610;
    if (p.uid == step) p.condition10 = 700;
  }
  // A later owner (person 300) dug up the garden bed.
  ihb::Builder later = past;
  later.person = 300;
  later.soul = ihb::kNobody;
  later.today = 9000;
  ihb::apply(plan, cat, rules, later, ihb::Action::demolish(bed));

  // Soul 7 again, an adult who owns the house now and has never met person 101.
  who = ihb::Builder();
  who.person = 202;
  who.soul = 7;
  who.ageYears = 34;
  who.wealth = 400;
  who.owns = true;
  who.buildingCondition = 72;
  who.today = 3000 + 30 * 364;

  know = BuildKnowledge();
  know.playerSoul = 7;
  know.knownNames[300] = "Ada Bell";
}

} // namespace ui
} // namespace ih
