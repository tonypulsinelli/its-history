// Libs/UI driver: settings, speech bubbles, the time-skip overlay, gameplay
// cards, the day plan, build/buy panels, house kits and the sim view models,
// fed edge inputs (It's History, a game by Apoth/TP).
#include "Common.h"

#include "ItsHistoryBuild/Edit.h"
#include "ItsHistoryUI/BuildViewModels.h"
#include "ItsHistoryUI/ContentSafety.h"
#include "ItsHistoryUI/DayPlan.h"
#include "ItsHistoryUI/GameplayCards.h"
#include "ItsHistoryUI/HouseKit.h"
#include "ItsHistoryUI/LifeLength.h"
#include "ItsHistoryUI/Settings.h"
#include "ItsHistoryUI/SkipOverlay.h"
#include "ItsHistoryUI/SpeechBubbles.h"
#include "ItsHistoryUI/Theme.h"
#include "ItsHistoryUI/ViewModels.h"

#include "ItsHistory/Simulation.h"
#include "Policies.h"

#include <climits>
#include <limits>

namespace qa {

using namespace ih;
using namespace ih::ui;

namespace {

bool clean(const std::string& s) { return !containsIntimateWording(s); }

// bubbleText's limit is in characters (UI-23, #217), not bytes. A character is
// every byte that isn't a UTF-8 continuation byte; a stray run of continuation
// bytes counts one character per byte past the third, so no input hides
// unbounded bytes behind a small count (same rule Libs/UI documents).
size_t charCount(const std::string& s) {
  size_t n = 0, run = 0;
  for (unsigned char b : s) {
    if ((b & 0xC0) == 0x80 && run < 3) { ++run; continue; }
    run = 0;
    ++n;
  }
  return n;
}

bool validUtf8(const std::string& s) {
  for (size_t i = 0; i < s.size();) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
    if (n == 0 || i + n > s.size()) return false;
    for (size_t k = 1; k < n; ++k)
      if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
    i += n;
  }
  return true;
}

std::string quoted(const std::string& s) {
  std::string o = "\"";
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') { o += '\\'; o += char(c); }
    else if (c < 0x20 || c >= 0x7F) { char b[8]; std::snprintf(b, sizeof b, "\\x%02X", c); o += b; }
    else o += char(c);
  }
  return o + "\"";
}

void settingsChecks(Report& r, Mix& m, int scale) {
  for (int i = 0; i < 20000 * scale; ++i) {
    AccessibilitySettings s;
    s.textScale = float(m.edgeDouble(0.0, 3.0));
    s.uiScale = float(m.edgeDouble(0.0, 3.0));
    s.palette = ColorSafePalette(m.range(0, 6));
    s.highContrast = m.chance(0.5);
    s.narration = m.chance(0.5);
    AccessibilitySettings c = s;
    clampSettings(c);
    AccessibilitySettings c2 = c;
    r.check(!clampSettings(c2), "clampSettings is idempotent", "clampSettings(clampSettings(textScale " + fmt(s.textScale) + "))");
    r.check(isValid(c), "clamped settings are valid", "isValid(clampSettings(...))");
    const std::string text = serialise(s);
    AccessibilitySettings back;
    r.check(parse(text, back) && serialise(back) == text, "serialise/parse round trip", "parse(serialise(textScale " + fmt(s.textScale) + "))");
    std::string junk = m.chance(0.5) ? m.mutate(text) : m.randomString(60);
    AccessibilitySettings p;
    std::string err;
    (void)parse(junk, p, &err);
    r.check(isValid(p), "parse() always leaves valid settings", "parse(" + quoted(junk) + ")");
  }
}

void speechChecks(Report& r, Mix& m, int scale) {
  for (int i = 0; i < 20000 * scale; ++i) {
    std::string line;
    if (m.chance(0.1)) {
      line = std::string(size_t(m.range(100, 400)), 'a') + " ";
      line += m.randomString(80);
    } else {
      line = m.randomString(200);
    }
    const size_t maxChars = m.chance(0.8) ? size_t(m.range(0, 200)) : size_t(m.range(0, 30));
    const std::string out = bubbleText(line, maxChars);
    const size_t cap = maxChars < 8 ? 8 : maxChars;
    const std::string rp = "bubbleText(" + quoted(line) + ", " + std::to_string(maxChars) + ")";
    const size_t chars = charCount(out);
    r.check(chars <= cap, "a bubble fits maxChars (" + std::to_string(chars) + " > " + std::to_string(cap) + " characters)", rp,
            out == "Something private happened." || out == "Something private happened...." ? "UI-Q1 bubbleText's safeText fallback (27 bytes) ignores maxChars" : nullptr);
    // Up to 3 uncounted continuation bytes may lead and follow each character: 4n+3.
    r.check(out.size() <= 4 * cap + 3, "a bubble's bytes stay within 4 per allowed character (+3)", rp);
    r.check(clean(out), "a bubble never shows intimate wording", rp);
    if (validUtf8(line)) r.check(validUtf8(out), "a bubble never splits a UTF-8 character", rp);
    r.check(bubbleText(line, maxChars) == out, "bubbleText deterministic", rp);
  }
  for (int i = 0; i < 3000 * scale; ++i) {
    std::vector<SpeechInput> in(size_t(m.range(0, 12)));
    for (SpeechInput& s : in) {
      s.personId = m.range(-2, 30);
      s.line = m.chance(0.1) ? "" : m.randomString(40);
      s.toPlayer = m.chance(0.3);
      s.onScreen = m.chance(0.8);
      s.distanceCm = m.edgeDouble(0.0, 4000.0);
    }
    SpeechBubbleRules rules;
    if (m.chance(0.2)) rules.maxBubbles = m.range(-2, 20);
    if (m.chance(0.1)) { rules.fadeFromCm = m.uniform(0, 4000); rules.hideFromCm = m.uniform(0, 4000); }
    const std::vector<SpeechBubbleVM> out = pickSpeechBubbles(in, rules);
    r.check(int(out.size()) <= (rules.maxBubbles < 0 ? 0 : rules.maxBubbles), "at most maxBubbles", "pickSpeechBubbles");
    bool seenOther = false;
    for (const SpeechBubbleVM& b : out) {
      r.check(b.personId >= 0 && !b.text.empty(), "bubbles name a person and say something", "pickSpeechBubbles");
      double dist = 0.0; // a NaN distance among this person's lines explains a NaN alpha
      for (const SpeechInput& s : in)
        if (s.personId == b.personId && (s.distanceCm != s.distanceCm || dist == 0.0)) dist = s.distanceCm;
      r.check(b.alpha >= 0.35f && b.alpha <= 1.0f, "bubble alpha 0.35..1 (" + fmt(b.alpha) + ")",
              "pickSpeechBubbles({personId " + std::to_string(b.personId) + ", onScreen, distanceCm " + fmt(dist) + ", line \"hi\"}, rules{fade " +
                  fmt(rules.fadeFromCm) + ", hide " + fmt(rules.hideFromCm) + "})",
              dist == dist ? nullptr : "UI-Q4 a NaN distance gives a speech bubble alpha of NaN");
      if (!b.toPlayer) seenOther = true;
      else r.check(!seenOther, "lines to the player come first", "pickSpeechBubbles");
    }
  }
}

void formatChecks(Report& r, Mix& m, int scale) {
  for (int i = 0; i < 20000 * scale; ++i) {
    const int n = m.chance(0.01) ? (m.chance(0.5) ? INT_MIN : INT_MAX) : int(int64_t(m.next() % 4000000001ull) - 2000000000);
    std::string g = groupedNumber(n), digits;
    for (char c : g)
      if (c != ',') digits += c;
    r.check(digits == std::to_string(n), "groupedNumber keeps the digits", "groupedNumber(" + std::to_string(n) + ")");
    r.check(g.empty() || (g[0] != ',' && g.back() != ',' && g.find("-,") == std::string::npos), "groupedNumber commas well placed",
            "groupedNumber(" + std::to_string(n) + ") = " + g);
    (void)yearsLaterTitle(n);
    const double hours = m.chance(0.95) ? m.uniform(-2.0, 1000.0) : std::numeric_limits<double>::quiet_NaN();
    const std::string dw = durationWords(hours);
    if (hours >= 0.25 && hours < 1e6) r.check(!dw.empty(), "a duration of a quarter hour or more has words", "durationWords(" + fmt(hours) + ")");
    if (!(hours >= 0.25)) r.check(dw.empty(), "no words for nothing", "durationWords(" + fmt(hours) + ")");
    const double chance = m.chance(0.9) ? m.uniform(1e-9, 1.0) : m.uniform(-1.0, 0.0);
    const std::string dc = formatDeathChance(chance);
    if (chance > 0) r.check(!dc.empty(), "a real chance is shown", "formatDeathChance(" + fmt(chance) + ")");
    if (chance >= 0.5) r.check(dc == "More likely than not", "half or more reads 'More likely than not'", "formatDeathChance(" + fmt(chance) + ")");
    const double money = m.chance(0.9) ? m.uniform(-1e6, 1e6) : m.uniform(-0.01, 0.01);
    const std::string mt = formatBuildMoney(money);
    r.check(!mt.empty(), "money always formats", "formatBuildMoney(" + fmt(money) + ")");
    if (money <= -0.005) r.check(mt.compare(0, 2, "+$") == 0, "a refund reads +$", "formatBuildMoney(" + fmt(money) + ") = " + mt);
    if (money >= 0.005) r.check(mt[0] == '$', "a cost reads $", "formatBuildMoney(" + fmt(money) + ") = " + mt);
    (void)formatBuildDays(m.range(-5, 100000));
  }
  r.check(formatDeathChance(std::numeric_limits<double>::quiet_NaN()).empty(), "NaN chance shows nothing", "formatDeathChance(NAN)");
  r.check(formatDeathChance(1e-12) == "About 1 in 1000000000000", "a tiny chance is a big '1 in N'", "formatDeathChance(1e-12)");
  // A NaN need never reaches the HUD bar as NaN (checked in worldChecks).
  for (int p = 0; p < 6; ++p) {
    const Palette pal = paletteFor(ColorSafePalette(p), p % 2 == 1);
    const double cr = contrastRatio(pal.ink, pal.paper);
    r.check(cr >= 1.0 && cr <= 21.0, "contrast ratio 1..21", "contrastRatio(paletteFor(" + std::to_string(p) + "))");
  }
}

void cardChecks(Report& r, Mix& m, int scale) {
  for (int i = 0; i < 5000 * scale; ++i) {
    SeasonInput s;
    s.playedDay = m.range(-10, 1000);
    s.obligation = GplObligation(m.range(0, 2));
    s.performance = m.edgeDouble(0.0, 1.0);
    s.grade = m.chance(0.8) ? std::string(1, "ABCDF"[m.next() % 5]) : m.randomString(4);
    const char* outcomes[] = {"none", "promoted", "demoted", "let_go", "??"};
    s.careerOutcome = outcomes[m.next() % 5];
    s.jobTitle = m.randomString(12);
    s.healthDelta = m.edgeDouble(-10.0, 10.0);
    s.miserableShare = m.edgeDouble(0.0, 1.0);
    for (const std::string& t : cardStrings(buildDawnCard(s))) r.check(clean(t), "dawn card text is clean", "buildDawnCard");
    DareInput d;
    d.label = m.randomString(20);
    d.tier = GplDareTier(m.range(0, 2));
    d.available = m.chance(0.7);
    d.deathChance = m.edgeDouble(0.0, 0.6);
    d.cooldownSeasonsLeft = m.range(-2, 3);
    const GameplayCardVM c = buildDareCard(d);
    if (d.deathChance > 0 || d.tier == GplDareTier::Deadly) r.check(c.warning, "a dare that can kill says so", "buildDareCard");
    for (const std::string& t : cardStrings(c)) r.check(clean(t), "dare card text is clean", "buildDareCard");
    // Day plan.
    std::vector<DayActivityInput> q(size_t(m.range(0, 6))), acts(size_t(m.range(0, 6)));
    for (DayActivityInput& a : q) { a.id = m.randomString(5); a.label = m.randomString(20); a.hours = m.edgeDouble(0, 24); a.place = m.randomString(6); }
    for (DayActivityInput& a : acts) { a.id = m.randomString(5); a.label = m.randomString(20); a.hours = m.edgeDouble(0, 24); a.place = "diner"; }
    std::vector<DayHabitInput> hs(size_t(m.range(0, 4)));
    for (DayHabitInput& h : hs) { h.id = m.randomString(5); h.label = m.randomString(10); h.on = m.chance(0.5); h.healthPerSeason = m.edgeDouble(-5, 5); }
    for (const std::string& t : dayPlanStrings(buildDayPlan(q, acts, m.chance(0.5), hs))) r.check(clean(t), "day plan text is clean", "buildDayPlan");
    // Time-skip overlay.
    SkipFrameIn f;
    f.kind = SkipKind(m.range(0, 2));
    f.beat = SkipBeat(m.range(0, 6));
    f.gapYears = m.range(-5, 400);
    f.yearShown = m.range(-100, 3000);
    f.populationShown = m.chance(0.95) ? m.range(-5, 100000) : INT_MIN;
    f.headlineFact = m.range(-2, 5);
    f.headlineAlpha = float(m.edgeDouble(0, 1));
    f.titleVisible = m.chance(0.5);
    f.planned = m.chance(0.8);
    std::vector<SkipHeadline> heads(size_t(m.range(0, 5)));
    for (size_t k = 0; k < heads.size(); ++k) { heads[k].factId = int(k); heads[k].year = m.range(0, 400); heads[k].text = m.randomString(60); }
    const SkipOverlayVM o = buildSkipOverlay(f, heads, m.randomString(12));
    r.check(clean(o.headline) && clean(o.title), "overlay text is clean", "buildSkipOverlay");
    // House kit card.
    HouseKitQuote hq;
    hq.known = m.chance(0.8);
    hq.ok = m.chance(0.5);
    const char* refs[] = {"Ok", "CantAfford", "NeedsPermit", "NoRoom", "NotInBuildMode", "TooYoung", "??"};
    hq.refusal = refs[m.next() % 7];
    hq.reason = m.randomString(20);
    hq.cost = m.edgeDouble(0.0, 1e5);
    hq.buildDays = m.range(-1, 200);
    hq.needsPermit = m.chance(0.5);
    hq.permitFee = m.range(-5, 100);
    hq.permitPending = m.chance(0.3);
    const int rooms = m.range(-5, 20), storeys = m.range(-3, 9);
    const HouseKitOfferVM hv = buildHouseKitOffer(rooms, storeys, hq);
    r.check(clampKitRooms(rooms) >= kHouseKitMinRooms && clampKitRooms(rooms) <= kHouseKitMaxRooms, "kit rooms clamped", "clampKitRooms");
    r.check(clampKitStoreys(storeys) >= kHouseKitMinStoreys && clampKitStoreys(storeys) <= kHouseKitMaxStoreys, "kit storeys clamped", "clampKitStoreys");
    if (hv.action == HouseKitAction::Build) r.check(hq.known && hq.ok, "Build only for an ok quote", "buildHouseKitOffer(refusal " + hq.refusal + ")");
    for (const std::string& t : houseKitStrings(hv)) r.check(clean(t), "house kit text is clean", "buildHouseKitOffer");
  }
}

void buildPanelChecks(Report& r, Mix& m, int scale) {
  ihb::Catalog cat;
  ihb::Rules rules;
  std::string text, err;
  readFile(std::string(QA_REPO_DIR) + "/Data/Build/catalog.csv", text);
  if (const bool qaOk = (cat.parseCsv(text, err)); true) r.check(qaOk, "catalog parses: " + err, "Catalog::parseCsv");
  readFile(std::string(QA_REPO_DIR) + "/Data/Build/rules.csv", text);
  if (const bool qaOk = (rules.parseCsv(text, err)); true) r.check(qaOk, "rules parse: " + err, "Rules::parseCsv");
  if (cat.pieces.empty()) return;
  ihb::Plan plan;
  ihb::Builder who;
  BuildKnowledge know;
  buildPreviewContext(cat, rules, plan, who, know);
  for (int i = 0; i < 1500 * scale; ++i) {
    ihb::Builder w2 = who;
    w2.wealth = m.edgeDouble(0.0, 5000.0);
    w2.ageYears = m.edgeDouble(0.0, 90.0);
    w2.owns = m.chance(0.8);
    w2.tenant = !w2.owns && m.chance(0.5);
    w2.permitGranted = m.chance(0.5);
    ihb::Action a;
    if (!plan.pieces.empty() && m.chance(0.3)) {
      a = ihb::Action::demolish(m.chance(0.9) ? plan.pieces[size_t(m.next() % plan.pieces.size())].uid : uint32_t(m.next()));
    } else {
      const std::string& def = cat.pieces[size_t(m.next() % cat.pieces.size())].id;
      const int x = m.range(-2, 9);
      const int y = m.range(-2, 9);
      const int floor = m.range(-1, 2);
      const ihb::Side side = ihb::Side(m.range(0, 4));
      const int rot = m.range(0, 3);
      a = ihb::Action::place(def, x, y, floor, side, rot);
    }
    const uint32_t sel = m.chance(0.7) && !plan.pieces.empty() ? plan.pieces[size_t(m.next() % plan.pieces.size())].uid : uint32_t(m.next());
    const BuildBuyVM vm = buildBuildBuy(cat, rules, plan, w2, m.chance(0.9) ? &a : nullptr, know, sel);
    const std::string rp = "buildBuildBuy(preview, wealth " + fmt(w2.wealth) + ", age " + fmt(w2.ageYears) + ")";
    r.check(vm.catalog.entries.size() == cat.pieces.size(), "every catalog piece listed", rp);
    if (vm.placement.visible) {
      const ihb::Verdict v = ihb::checkAction(plan, cat, rules, w2, a);
      r.check(vm.placement.ok == v.ok() && vm.placement.cost == v.cost, "placement tag agrees with checkAction", rp);
      r.check(clean(vm.placement.reason) && clean(vm.placement.title), "placement text clean", rp);
    }
    r.check(vm.catalog.wealthTag.empty() || vm.catalog.wealthTag[0] == '$', "wealth tag reads $ (never negative)",
            rp + " wealthTag " + vm.catalog.wealthTag);
    for (const BuyEntryVM& e : vm.catalog.entries) r.check(e.catalogIndex >= 0 && size_t(e.catalogIndex) < cat.pieces.size(), "entry index valid", rp);
    const HouseKitLimits lim = houseKitLimits(plan, rules);
    r.check(lim.maxRooms >= kHouseKitMinRooms && lim.maxStoreys >= kHouseKitMinStoreys, "kit limits never below minimums", "houseKitLimits");
  }
  // The steppers stop at houseKitLimits "so the card never offers a size the
  // kit would quietly shrink": every size inside the limits builds as asked.
  {
    int bad = 0, total = 0;
    std::string firstBad;
    for (int w = 0; w <= 14; ++w)
      for (int d = 0; d <= 14; ++d)
        for (int k = 0; k < 3; ++k) {
          ihb::Plan p;
          p.lot.width = w;
          p.lot.depth = d;
          p.lot.kind = ihb::LotKind(k);
          const HouseKitLimits L = houseKitLimits(p, rules);
          if (ihb::houseKit(p, cat, rules, 1, 1).empty()) continue; // no house fits at all: the card says so elsewhere
          for (int rooms = 1; rooms <= L.maxRooms; ++rooms)
            for (int st = 1; st <= L.maxStoreys; ++st) {
              const std::vector<ihb::Action> kit = ihb::houseKit(p, cat, rules, rooms, st);
              int ground = 0, top = -1;
              for (const ihb::Action& a : kit) {
                const int di = cat.find(a.def);
                if (di < 0) continue;
                const ihb::Category c = cat.pieces[size_t(di)].category;
                if (c == ihb::Category::Room) ++ground;
                if ((c == ihb::Category::Room || c == ihb::Category::UpperRoom) && a.floor > top) top = a.floor;
              }
              ++total;
              if (ground != rooms || top + 1 != st) {
                if (!bad++)
                  firstBad = "lot " + std::to_string(w) + "x" + std::to_string(d) + " kind " + std::to_string(k) + ": houseKitLimits = {" +
                             std::to_string(L.maxRooms) + " rooms, " + std::to_string(L.maxStoreys) + " storeys} but houseKit(" +
                             std::to_string(rooms) + ", " + std::to_string(st) + ") builds " + std::to_string(ground) + " rooms, " +
                             std::to_string(top + 1) + " storeys";
              }
            }
        }
    r.check(bad == 0, std::to_string(bad) + " of " + std::to_string(total) + " sizes inside houseKitLimits are quietly shrunk by houseKit",
            firstBad);
  }
  ihb::Plan emptyLot;
  emptyLot.lot.width = m.range(0, 3);
  emptyLot.lot.depth = 0;
  const HouseKitLimits lim = houseKitLimits(emptyLot, rules);
  r.check(lim.maxRooms >= kHouseKitMinRooms && lim.maxStoreys >= kHouseKitMinStoreys, "kit limits never below minimums on a 0-deep lot",
          "houseKitLimits(lot " + std::to_string(emptyLot.lot.width) + "x0)");
  r.check(isEmptyLot(emptyLot, cat), "a plan with nothing is an empty lot", "isEmptyLot(Plan{})");
}

void worldChecks(Report& r, Mix& m, int scale) {
  Simulation sim(SimConfig{}, 1);
  sim.generateTown();
  FamilyPolicy policy;
  const SoulId soul = sim.startRun(&policy);
  for (int w = 0; w < 52 * 12 && sim.state() == RunState::Alive; ++w) sim.step();
  const World& world = sim.world();
  const int people = int(world.people.size());
  for (int i = 0; i < 400 * scale; ++i) {
    HudInput in;
    in.needs.hunger = float(m.edgeDouble(0.0, 1.0));
    in.needs.energy = float(m.edgeDouble(0.0, 1.0));
    in.needs.fun = m.chance(0.02) ? std::numeric_limits<float>::quiet_NaN() : float(m.uniform(-1.0, 2.0));
    in.clock.weekday = m.range(-10, 20);
    in.clock.minuteOfDay = m.chance(0.95) ? m.range(-3000, 3000) : (m.chance(0.5) ? INT_MIN : INT_MAX);
    in.speed = TimeSpeed(m.range(0, 3));
    in.activity = Activity(m.range(0, 2));
    for (int k = m.range(0, 6); k > 0; --k) in.nearby.push_back(m.range(-3, people + 5));
    in.omenFact = m.range(-3, int(world.facts.size()) + 5);
    in.townName = m.randomString(20);
    const HudVM h = buildHud(world, soul, in);
    for (const NeedVM& n : h.needs)
      r.check(n.value >= 0.0f && n.value <= 1.0f, "HUD need bar 0..1 (" + fmt(n.value) + ")",
              "buildHud(sim seed 1, needs {hunger " + fmt(in.needs.hunger) + ", energy " + fmt(in.needs.energy) + ", fun " + fmt(in.needs.fun) + "})", n.value == n.value ? nullptr : "UI-Q2 a NaN need reaches the HUD bar (hudClamp01 lets NaN through)");
    r.check(clean(h.name) && clean(h.townName), "HUD text clean", "buildHud");
    const PersonId target = m.range(-3, people + 5);
    const WheelVM wv = buildWheel(world, soul, target, m.range(-3, 10));
    (void)wv;
    const PersonId ra = m.range(-3, people + 5);
    const PersonId rb = m.range(-3, people + 5);
    (void)relationLabel(world, ra, rb);
  }
  (void)buildPeople(world, soul);
  (void)buildNotebook(world, soul);
  (void)buildOmens(world, soul);
  (void)buildDeath(world, soul);
  (void)expectingMothers(world, m.range(-10, 400));
  // A soul id that isn't the player's: the view models must not index out of range.
  for (SoulId bad : {SoulId(-1), SoulId(world.souls.size()), SoulId(999999)}) {
    const World* wp = &world;
    const ProbeResult pr = probe([wp, bad] {
      HudInput in;
      (void)buildHud(*wp, bad, in);
      (void)buildPeople(*wp, bad);
      (void)buildNotebook(*wp, bad);
      (void)buildWheel(*wp, bad, 0);
      (void)buildOmens(*wp, bad);
      (void)buildOmenMeter(*wp, bad);
      (void)buildDeath(*wp, bad);
      (void)buildRebirth(*wp, bad);
      (void)lastIncarnation(*wp, bad);
    }, 20000);
    r.check(pr == ProbeResult::Ok || pr == ProbeResult::Skipped,
            "view models with soul id " + std::to_string(bad) + ": " + toString(pr),
            "buildHud/People/Notebook/Wheel/Omens/Death/Rebirth(world, soul " + std::to_string(bad) + ")");
  }
  // performVerb: the only mutating entry point re-validates; junk must be refused, never crash.
  for (int i = 0; i < 300 * scale && sim.state() == RunState::Alive; ++i) {
    VerbRequest req;
    req.verb = Verb(m.range(0, kVerbCount - 1));
    req.target = m.range(-3, people + 5);
    req.topic = m.range(-3, int(world.facts.size()) + 5);
    const VerbOutcome o = performVerb(sim, req);
    r.check(clean(o.message), "verb message clean", "performVerb");
    if (o.ok()) r.check(req.target >= 0 && req.target < PersonId(sim.world().people.size()), "a done verb had a real target", "performVerb");
    if (i % 20 == 0) sim.step();
  }
}

} // namespace

int runUi(uint64_t seed, int scale) {
  Report r("ui");
  Mix m(seed ^ 0x510E527FADE682D1ull);
  settingsChecks(r, m, scale);
  speechChecks(r, m, scale);
  formatChecks(r, m, scale);
  cardChecks(r, m, scale);
  buildPanelChecks(r, m, scale);
  worldChecks(r, m, scale);
  r.summary();
  return r.fails();
}

} // namespace qa
