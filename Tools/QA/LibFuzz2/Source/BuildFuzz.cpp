// Libs/Build driver: build/buy actions, house kits on empty lots, plan saves
// and plan aging through the time-skip, fed edge inputs (It's History, Apoth/TP).
#include "Common.h"

#include "ItsHistoryBuild/Catalog.h"
#include "ItsHistoryBuild/Edit.h"
#include "ItsHistoryBuild/History.h"
#include "ItsHistoryBuild/Plan.h"

#include <limits>

namespace qa {

using namespace ihb;

namespace {

bool soundUids(const Plan& p, std::string& why) {
  for (size_t i = 0; i < p.pieces.size(); ++i) {
    if (p.pieces[i].uid == 0) { why = "a piece has uid 0"; return false; }
    if (p.pieces[i].uid >= p.nextUid) { why = "a piece uid >= nextUid"; return false; }
    if (p.pieces[i].condition10 < 0 || p.pieces[i].condition10 > 1000) { why = "condition10 out of 0..1000"; return false; }
    for (size_t j = 0; j < i; ++j)
      if (p.pieces[j].uid == p.pieces[i].uid) { why = "duplicate uid"; return false; }
  }
  return true;
}

Action randomAction(Mix& m, const Plan& plan, const Catalog& cat) {
  if (!plan.pieces.empty() && m.chance(0.2)) {
    if (m.chance(0.9)) return Action::demolish(plan.pieces[size_t(m.next() % plan.pieces.size())].uid);
    return Action::demolish(uint32_t(m.next()));
  }
  Action a;
  a.def = m.chance(0.97) ? cat.pieces[size_t(m.next() % cat.pieces.size())].id : m.randomString(6);
  const int w = plan.lot.width, d = plan.lot.depth;
  a.x = m.chance(0.95) ? m.range(-1, w) : m.range(-100000, 100000);
  a.y = m.chance(0.95) ? m.range(-1, d) : m.range(-100000, 100000);
  a.floor = m.chance(0.9) ? m.range(-1, 2) : m.range(-20, 20);
  a.side = Side(m.range(0, 4));
  a.rot = m.chance(0.9) ? m.range(0, 3) : m.range(-9, 9);
  const int di = cat.find(a.def);
  if (di >= 0 && cat.pieces[size_t(di)].category == Category::Furniture && m.chance(0.8)) {
    a.x = m.range(-2, w * kSubPerCell + 1);
    a.y = m.range(-2, d * kSubPerCell + 1);
  }
  if (m.chance(0.2)) a.mark = m.randomString(20);
  a.kind = Action::Kind::Place;
  return a;
}

std::string describe(const Action& a) {
  if (a.kind == Action::Kind::Demolish) return "demolish(" + std::to_string(a.uid) + ")";
  return "place(\"" + a.def + "\", " + std::to_string(a.x) + ", " + std::to_string(a.y) + ", " + std::to_string(a.floor) +
         ", side " + std::to_string(int(a.side)) + ", rot " + std::to_string(a.rot) + ")";
}

void loadData(Report& r, Catalog& cat, Rules& rules, std::string& catText, std::string& rulesText) {
  std::string err;
  r.check(readFile(std::string(QA_REPO_DIR) + "/Data/Build/catalog.csv", catText), "read Data/Build/catalog.csv", "");
  r.check(readFile(std::string(QA_REPO_DIR) + "/Data/Build/rules.csv", rulesText), "read Data/Build/rules.csv", "");
  if (const bool qaOk = (cat.parseCsv(catText, err)); true) r.check(qaOk, "shipped catalog parses: " + err, "Catalog::parseCsv(catalog.csv)");
  if (const bool qaOk = (rules.parseCsv(rulesText, err)); true) r.check(qaOk, "shipped rules parse: " + err, "Rules::parseCsv(rules.csv)");
  Rules defaults;
  r.check(rules.toCsv() == defaults.toCsv(), "rules.csv matches Rules defaults", "Rules{}.toCsv() vs rules.csv");
}

void csvChecks(Report& r, Mix& m, int scale, const std::string& catText, const std::string& rulesText) {
  std::string err;
  for (int i = 0; i < 300 * scale; ++i) {
    Catalog c;
    if (c.parseCsv(m.mutate(catText), err))
      for (const PieceDef& p : c.pieces) r.check(int(p.category) < int(Category::Count), "category in range", "Catalog::parseCsv(mutated)");
    Rules rl;
    if (rl.parseCsv(m.mutate(rulesText), err)) {
      Rules back;
      r.check(back.parseCsv(rl.toCsv(), err) && back.toCsv() == rl.toCsv(), "Rules toCsv/parseCsv round trip", "Rules::parseCsv(mutated)");
    }
  }
  Catalog c;
  (void)c.parseCsv("", err);
  (void)c.parseCsv("\n\n#\n", err);
  (void)c.parseCsv(std::string(4000, ','), err);
  (void)c.parseCsv("\"unterminated", err);
}

void actionChecks(Report& r, Mix& m, int scale, const Catalog& cat, const Rules& rules) {
  const int runs = 800 * scale;
  for (int run = 0; run < runs; ++run) {
    Lot lot;
    lot.width = m.chance(0.9) ? m.range(1, 12) : m.range(0, 40);
    lot.depth = m.chance(0.9) ? m.range(1, 12) : m.range(0, 40);
    lot.kind = LotKind(m.range(0, 2));
    lot.dropCm = m.range(0, 300);
    Plan plan;
    if (m.chance(0.6)) {
      const int wide = m.range(1, 4);
      const int deep = m.range(1, 3);
      const int storeys = m.range(1, 3);
      plan = startingPlan(lot, cat, rules, wide, deep, storeys, 0);
    }
    plan.lot = lot;
    std::string why;
    if (const bool qaOk = (soundUids(plan, why)); true) r.check(qaOk, "startingPlan is sound: " + why, "startingPlan(lot)");
    Builder who;
    who.person = m.range(0, 50);
    who.soul = m.chance(0.5) ? m.range(0, 5) : kNobody;
    who.ageYears = m.chance(0.95) ? m.uniform(0.0, 90.0) : m.nastyDouble();
    who.wealth = m.chance(0.95) ? m.uniform(0.0, 5000.0) : m.nastyDouble();
    who.owns = m.chance(0.8);
    who.tenant = !who.owns && m.chance(0.5);
    if (who.tenant) {
      const int rx = m.range(0, lot.width);
      const int ry = m.range(0, lot.depth);
      who.ownRoom.push_back(cellKey(rx, ry, 0));
    }
    who.buildingCondition = m.edgeDouble(0.0, 100.0);
    who.permitGranted = m.chance(0.5);
    who.signatureUsed = m.chance(0.3);
    who.today = m.range(0, 10000);
    const std::string rpBase = "lot " + std::to_string(lot.width) + "x" + std::to_string(lot.depth) + " kind " +
                               std::to_string(int(lot.kind)) + ", builder age " + fmt(who.ageYears) + " wealth " + fmt(who.wealth) +
                               " owns " + std::to_string(who.owns) + " permit " + std::to_string(who.permitGranted);
    for (int step = 0; step < 60; ++step) {
      const Action a = randomAction(m, plan, cat);
      const std::string rp = rpBase + "; " + describe(a);
      const std::string before = save(plan);
      const Verdict c = checkAction(plan, cat, rules, who, a);
      uint32_t uid = 12345;
      const Verdict v = apply(plan, cat, rules, who, a, &uid);
      r.check(c.refusal == v.refusal && c.cost == v.cost, "apply() gives checkAction()'s verdict", rp);
      if (!v.ok()) {
        r.check(save(plan) == before, "a refused action leaves the plan untouched", rp);
        r.check(uid == 0, "a refused action reports newUid 0", rp);
        continue;
      }
      // Money: the library never moves it, but an Ok must be affordable.
      const double due = v.cost + ((v.permit && !who.permitGranted) ? rules.permitFee : 0);
      const char* nanKnown = (who.wealth == who.wealth && who.ageYears == who.ageYears) ? nullptr
                                                                                       : "BLD-Q2 NaN wealth or age passes every money and age check";
      r.check(due <= who.wealth, "an allowed action is affordable (due " + fmt(due) + ", wealth " + fmt(who.wealth) + ")", rp, nanKnown);
      r.check(who.ageYears >= rules.teenAge, "a child (age < teen_age) can't build (age " + fmt(who.ageYears) + ")", rp, nanKnown);
      if (v.permit) r.check(who.permitGranted, "a permit piece needs the permit granted", rp);
      if (const bool qaOk = (soundUids(plan, why)); true) r.check(qaOk, "plan sound after apply: " + why, rp);
      if (a.kind == Action::Kind::Place) {
        r.check(uid != 0 && plan.indexOf(uid) >= 0, "a placed piece is in the plan", rp);
        // The same place again is refused (never applied twice).
        const Verdict again = checkAction(plan, cat, rules, who, a);
        const Category cg = cat.pieces[size_t(cat.find(a.def))].category;
        if (cg != Category::Roof && cg != Category::Surface)
          r.check(!again.ok(), "placing the same piece on the same spot twice is refused", rp + " twice");
      } else {
        r.check(plan.indexOf(a.uid) < 0, "a demolished piece is gone", rp);
        for (uint32_t u : v.alsoRemoved) r.check(plan.indexOf(u) < 0, "pieces that go with it are gone", rp);
        r.check(!apply(plan, cat, rules, who, a).ok(), "demolishing twice is refused", rp + " twice");
      }
      // Save round trip.
      Plan back;
      std::string err;
      const std::string text = save(plan);
      bool outOfLoadRange = false;
      for (const Piece& q : plan.pieces)
        outOfLoadRange = outOfLoadRange || q.floor < -10 || q.floor > 10 || q.x < -100000 || q.x > 100000 || q.y < -100000 || q.y > 100000;
      if (const bool qaOk = (load(text, back, err) && save(back) == text && planHash(back) == planHash(plan)); true) r.check(qaOk, "save/load round trip: " + err, rp,
              outOfLoadRange ? "BLD-Q3 apply() places a roof at any x/y/floor; load() then refuses the whole saved plan" : nullptr);
    }
    const std::vector<Refusal> av = availability(plan, cat, rules, who);
    r.check(av.size() == cat.pieces.size(), "availability has one entry per catalog piece", rpBase);
  }
}

void kitChecks(Report& r, Mix& m, int scale, const Catalog& cat, const Rules& rules) {
  for (int i = 0; i < 600 * scale; ++i) {
    Lot lot;
    lot.width = m.range(0, 14);
    lot.depth = m.range(0, 14);
    lot.kind = LotKind(m.range(0, 2));
    lot.dropCm = m.range(0, 200);
    Plan plan;
    plan.lot = lot;
    const int rooms = m.chance(0.9) ? m.range(1, 8) : m.range(-3, 60);
    const int storeys = m.chance(0.9) ? m.range(1, 3) : m.range(-2, 9);
    Builder who;
    who.person = 7;
    who.soul = 1;
    who.ageYears = 35;
    who.wealth = m.chance(0.8) ? 1e7 : m.uniform(0, 3000);
    who.owns = true;
    who.buildingCondition = m.chance(0.5) ? 100 : 0; // an empty lot has nothing to repair
    who.permitGranted = m.chance(0.7);
    who.today = 100;
    const std::string rp = "lot " + std::to_string(lot.width) + "x" + std::to_string(lot.depth) + " kind " + std::to_string(int(lot.kind)) +
                           "; houseKit(rooms " + std::to_string(rooms) + ", storeys " + std::to_string(storeys) + "), wealth " +
                           fmt(who.wealth) + " condition " + fmt(who.buildingCondition) + " permit " + std::to_string(who.permitGranted);
    const std::vector<Action> kit = houseKit(plan, cat, rules, rooms, storeys);
    if (kit.empty()) continue;
    const Verdict price = priceKit(plan, cat, rules, who, kit);
    r.check(price.cost >= 0.0, "a kit costs >= 0", rp);
    const std::string before = save(plan);
    const Verdict v = applyKit(plan, cat, rules, who, kit);
    if (!v.ok()) {
      r.check(save(plan) == before, "a refused kit changes nothing", rp);
      continue;
    }
    r.check(price.ok(), "priceKit agrees with applyKit", rp);
    r.check(price.cost == v.cost, "priceKit and applyKit charge the same", rp);
    const double due = v.cost + ((v.permit && !who.permitGranted) ? v.permitFee : 0);
    r.check(due <= who.wealth, "an applied kit is affordable", rp);
    std::string why;
    if (const bool qaOk = (soundUids(plan, why)); true) r.check(qaOk, "plan sound after the kit: " + why, rp);
    // Built and finished, the starter house is a home.
    const Day done = who.today + v.buildDays + 1;
    std::string reason;
    if (const bool qaOk = (habitable(plan, cat, done, &reason)); true) r.check(qaOk, "a finished starter house kit is habitable: " + reason, rp);
    // A plan is never built twice.
    const std::string after = save(plan);
    const Verdict twice = applyKit(plan, cat, rules, who, kit);
    r.check(!twice.ok() && save(plan) == after, "the same kit applied twice is refused and changes nothing", rp + "; applyKit twice");
    // Plan aging through a time-skip.
    for (int k = 0; k < 4; ++k) {
      Plan aged = plan;
      GapInput gap;
      gap.seed = m.next();
      gap.conditionAfter = m.chance(0.9) ? m.uniform(0.0, 100.0) : m.range(-50, 200);
      gap.dayAfter = done + m.range(0, 20000);
      gap.listed = m.chance(0.1);
      for (int o = m.range(0, 4); o > 0; --o) {
        OwnerSpan s;
        s.owner = m.range(0, 100);
        s.wealth = m.uniform(0.0, 2000.0);
        s.from = done + m.range(0, 9000);
        Regard rg;
        rg.builder = who.person;
        rg.affinity = m.chance(0.9) ? m.uniform(-1.0, 1.0) : m.uniform(-5.0, 5.0);
        rg.kin = m.chance(0.2);
        s.regard.push_back(rg);
        gap.owners.push_back(s);
      }
      const std::string grp = rp + "; ageThroughGap(seed " + std::to_string(gap.seed) + ", conditionAfter " + fmt(gap.conditionAfter) +
                              ", owners " + std::to_string(gap.owners.size()) + ")";
      Plan aged2 = plan;
      const std::vector<FateEvent> ev = ageThroughGap(aged, cat, rules, gap);
      const std::vector<FateEvent> ev2 = ageThroughGap(aged2, cat, rules, gap);
      r.check(save(aged) == save(aged2) && ev.size() == ev2.size(), "ageThroughGap deterministic", grp);
      if (const bool qaOk = (soundUids(aged, why)); true) r.check(qaOk, "aged plan sound: " + why, grp);
      Plan back;
      std::string err;
      if (const bool qaOk = (load(save(aged), back, err) && save(back) == save(aged)); true) r.check(qaOk, "aged plan save round trip: " + err, grp);
      if (!(gap.conditionAfter < gap.ruinBelow)) {
        std::string whyNot;
        const bool home = habitable(aged, cat, gap.dayAfter + 1, &whyNot);
        r.check(home,
                "a standing house (no ruin) that was a home is still a home after later owners: " + whyNot, grp,
                "BLD-Q4 later owners tear out the only front door (ageThroughGap protects walls and roof, not the door)");
      }
      const std::vector<Echo> echoes = recognise(aged, cat, who.soul);
      for (size_t e = 0; e < echoes.size(); ++e) {
        r.check(echoes[e].strength >= 0 && echoes[e].strength <= 100, "echo strength 0..100", grp);
        if (e) r.check(echoes[e - 1].strength >= echoes[e].strength, "echoes strongest first", grp);
      }
    }
  }
}

void townHouseGapChecks(Report& r, const Catalog& cat, const Rules& rules) {
  // The town's own houses (startingPlan), three ordinary owners, no ruin.
  int homes = 0, lost = 0;
  uint64_t first = 0;
  for (uint64_t seed = 1; seed <= 400; ++seed) {
    Lot lot;
    lot.width = 8;
    lot.depth = 8;
    Plan p = startingPlan(lot, cat, rules, 2, 2, 1 + int(seed % 2), 0);
    if (!habitable(p, cat, 1000)) continue;
    GapInput g;
    g.seed = seed * 7919;
    g.conditionAfter = 60;
    g.dayAfter = 20000;
    for (int o = 0; o < 3; ++o) {
      OwnerSpan s;
      s.owner = 100 + o;
      s.wealth = 50;
      s.from = 1000 * o;
      g.owners.push_back(s);
    }
    ageThroughGap(p, cat, rules, g);
    ++homes;
    if (!habitable(p, cat, 30000)) {
      ++lost;
      if (!first) first = seed;
    }
  }
  r.check(lost == 0, std::to_string(lost) + " of " + std::to_string(homes) + " town houses lose their only door to the outside in one gap (condition 60, no ruin)",
          "startingPlan(8x8, 2x2 rooms, " + std::to_string(1 + int(first % 2)) + " storeys); ageThroughGap(seed " + std::to_string(first * 7919) +
              ", conditionAfter 60, owners 100..102 wealth 50); habitable() == false",
          "BLD-Q4 later owners tear out the only front door (ageThroughGap protects walls and roof, not the door)");
}

void loadChecks(Report& r, Mix& m, int scale, const Catalog& cat, const Rules& rules) {
  // A small real plan to mutate.
  Lot lot;
  lot.width = 6;
  lot.depth = 6;
  Plan plan = startingPlan(lot, cat, rules, 2, 2, 2, 5);
  const std::string text = save(plan);
  std::string err;
  for (int i = 0; i < 3000 * scale; ++i) {
    const std::string t = m.mutate(text);
    Plan p;
    if (!load(t, p, err)) continue;
    const std::string s = save(p);
    Plan q;
    r.check(load(s, q, err) && save(q) == s, "a loaded plan re-saves identically", "load(mutated save)");
    std::string why;
    if (const bool qaOk = (soundUids(p, why)); true) r.check(qaOk, "load() accepts an unsound plan: " + why, "load(mutated save)");
  }
  // A plan whose `next` is 0 or wraps: the next piece gets uid 0 or a used uid.
  const char* const nexts[] = {"0", "-1", "4294967295"};
  for (const char* nx : nexts) {
    const std::string t = std::string("ihb-plan 1\nlot 6 6 house 0\nnext ") + nx + "\nend\n";
    Plan p;
    if (!load(t, p, err)) continue;
    Builder b;
    b.wealth = 1e6;
    b.owns = true;
    uint32_t uid = 0;
    const Verdict v = apply(p, cat, rules, b, Action::place("room", 2, 2, 0), &uid);
    uint32_t uid2 = 0;
    const Verdict v2 = apply(p, cat, rules, b, Action::place("room", 3, 2, 0), &uid2);
    Plan back;
    std::string lerr;
    const bool reloads = load(save(p), back, lerr);
    r.check(!v.ok() || !v2.ok() || (uid != 0 && uid2 != 0 && uid != uid2 && reloads),
            std::string("load() accepts `next ") + nx + "`; the next pieces get uids " + std::to_string(uid) + ", " +
                std::to_string(uid2) + " and the plan " + (reloads ? "re-loads" : "no longer loads (" + lerr + ")"),
            std::string("load(\"ihb-plan 1\\nlot 6 6 house 0\\nnext ") + nx +
                "\\nend\\n\"); apply(place room 2,2); apply(place room 3,2); load(save(p))",
            "BLD-Q1 load() doesn't range-check `next` (uid 0 or wrapped uids, then the save won't load)");
  }
  const char* const junk[] = {"", "ihb-plan 1\n", "ihb-plan 1\nend\n", "ihb-plan 2\nlot 1 1 house 0\nend\n",
                              "ihb-plan 1\nlot 1001 1 house 0\nend\n", "ihb-plan 1\nlot 3 3 villa 0\nend\n",
                              "ihb-plan 1\nlot 3 3 house 0\nnext 9\npiece 1 room 0 0 0 - 0 1000 -1 -1 0 0 -1 0 -\npiece 1 room 1 0 0 - 0 1000 -1 -1 0 0 -1 0 -\nend\n",
                              "ihb-plan 1\nlot 3 3 house 0\nnext 9\npiece 2 room 0 0 0 Q 0 1000 -1 -1 0 0 -1 0 -\nend\n",
                              "ihb-plan 1\nlot 3 3 house 999999999999999999999\nend\n",
                              "ihb-plan 1\nlot  3 3 house 0\nend\n", "ihb-plan 1\r\nlot 3 3 house 0\r\nend\r\n"};
  for (const char* j : junk) {
    Plan p;
    (void)load(j, p, err);
  }
  // lotFromParcel with odd parcels (finite: int casts of inf/NaN are UB by design of the caller contract).
  for (int i = 0; i < 200; ++i) {
    const double f = m.uniform(-1000.0, 10000.0), d = m.uniform(-1000.0, 10000.0), s = m.uniform(-500.0, 500.0);
    const Lot l = lotFromParcel(f, d, s, m.chance(0.5) ? "shop" : m.randomString(4));
    r.check(l.width >= 0 && l.depth >= 0 && l.dropCm >= 0, "parcel lot sizes >= 0", "lotFromParcel(" + fmt(f) + "," + fmt(d) + "," + fmt(s) + ")");
    r.check(lotPrice(l, rules) >= 0, "lot price >= 0", "lotPrice(lotFromParcel(...))");
  }
  for (int c = -10; c <= 1010; c += 7) {
    const char* w = wearStage(c);
    r.check(w && *w, "wearStage names every condition", "wearStage(" + std::to_string(c) + ")");
  }
}

} // namespace

int runBuild(uint64_t seed, int scale) {
  Report r("build");
  Mix m(seed ^ 0x3C6EF372FE94F82Bull);
  Catalog cat;
  Rules rules;
  std::string catText, rulesText;
  loadData(r, cat, rules, catText, rulesText);
  if (cat.pieces.empty()) {
    r.summary();
    return r.fails() + 1;
  }
  csvChecks(r, m, scale, catText, rulesText);
  actionChecks(r, m, scale, cat, rules);
  kitChecks(r, m, scale, cat, rules);
  townHouseGapChecks(r, cat, rules);
  loadChecks(r, m, scale, cat, rules);
  r.summary();
  return r.fails();
}

} // namespace qa
