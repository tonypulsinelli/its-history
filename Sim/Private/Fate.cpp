// Town fate: slow culture values, achievements and the end of the town.
#include "Systems.h"
#include "NarrativeText.h"

#include <algorithm>
#include <cmath>

namespace ih {
namespace sys {

bool isPastSelf(const World& w, SoulId s, PersonId p) {
  if (s == kNone || p == kNone) return false;
  return w.person(p).soul == s && w.soul(s).current != p;
}

void grant(World& w, SoulId s, const std::string& achievement) {
  if (s == kNone) return;
  Soul& soul = w.soul(s);
  if (soul.hasAchievement(achievement)) return;
  soul.achievements.push_back(achievement);
  // During the time-skip the soul has no body (current == kNone): the fact names
  // nobody rather than an invalid id (QA-15: such a fact made the save unloadable).
  std::vector<PersonId> actors;
  if (soul.current != kNone) actors.push_back(soul.current);
  w.addFact(FactKind::Achievement, 0.0, simLine("fact.achievement", {textKey("achievement", achievement)}),
            "Achievement: " + achievement, actors, s);
  if (w.onAchievement) w.onAchievement(s, achievement);
  if (w.eventFeed) {
    SimEvent e;
    e.kind = SimEventKind::Achievement;
    e.subject = soul.current;
    e.id = achievement;
    w.emit(std::move(e));
  }
}

void yearlyCulture(World& w) {
  const auto& cc = w.cfg.culture;
  TownCulture& c = w.culture;
  const YearCounters& y = w.thisYear;
  const double perCapita = 50.0 / std::max(10, w.population()); // scale effects to town size
  auto drift = [&](double& v, double target) { v += (target - v) * cc.driftToBaselinePerYear; };
  drift(c.trust, cc.baseline);
  drift(c.romance, cc.baseline);
  drift(c.fear, 0.2);
  drift(c.memory, cc.baseline);

  int sabotages = 0, playerFailed = 0;
  for (const auto& fb : w.failedBonds)
    if (fb.day > w.today - kDaysPerYear && fb.causedBySoul != kNone) ++playerFailed;
  for (size_t i = w.facts.size(); i-- > 0;) {
    if (w.facts[i].day <= w.today - kDaysPerYear) break;
    if (w.facts[i].kind == FactKind::Sabotage || (w.facts[i].kind == FactKind::Breakup && w.facts[i].causedBySoul != kNone))
      ++sabotages;
  }
  auto limit = [&](double d) { return std::max(-cc.maxChangePerYear, std::min(cc.maxChangePerYear, d)); };
  c.romance += limit(perCapita * (cc.romancePerWedding * y.weddings - cc.romancePerFailedBond * (y.failedBonds + playerFailed)));
  c.fear += limit(perCapita * (cc.fearPerSabotage * (sabotages + playerFailed) + cc.fearPerFeud * y.feuds));
  c.trust += limit(perCapita * (cc.trustPerFriendship * y.friendships - cc.fearPerSabotage * sabotages));
  c.memory += limit(perCapita * cc.memoryPerRecord * y.recordsWritten);

  int adults = 0, employed = 0;
  for (PersonId id : w.living) {
    const Person& p = w.person(id);
    const double a = p.ageYears(w.today);
    if (a >= w.cfg.population.adultAge && a < w.cfg.population.retireAge) {
      ++adults;
      if (p.workplace != kNone) ++employed;
    }
  }
  double cond = 0;
  int standing = 0, ruined = 0, houses = 0;
  for (const auto& b : w.buildings) {
    const BuildingStage st = stageOf(w, b);
    if (st == BuildingStage::EmptyLot) {
      ++ruined;
      continue;
    }
    cond += b.condition;
    ++standing;
    if (st == BuildingStage::Ruin) ++ruined;
    else if (b.kind == BuildingKind::House) ++houses;
  }
  const double employment = adults ? double(employed) / adults : 0;
  const double target = employment * 0.6 + (standing ? cond / standing / 100.0 : 0) * 0.4;
  c.prosperity += (target - c.prosperity) * 0.3;

  c.trust = clamp01(c.trust);
  c.romance = clamp01(c.romance);
  c.fear = clamp01(c.fear);
  c.memory = clamp01(c.memory);
  c.prosperity = clamp01(c.prosperity);

  YearSnapshot snap;
  snap.year = w.year() - 1;
  snap.population = w.population();
  snap.counters = w.thisYear;
  snap.culture = c;
  snap.standingHouses = houses;
  snap.ruinedBuildings = ruined;
  w.history.push_back(snap);
  w.thisYear = YearCounters{};
}

bool livesInPastHome(const World& w, SoulId sid) {
  const Soul& s = w.soul(sid);
  if (s.current == kNone) return false;
  const Person& p = w.person(s.current);
  if (p.household == kNone) return false;
  const BuildingId home = w.households[size_t(p.household)].home;
  if (home == kNone) return false;
  for (const auto& h : s.homes)
    if (h.building == home && h.generation == w.building(home).generation && h.incarnation != s.current) return true;
  return false;
}

static void checkHomeAgain(World& w, SoulId sid) {
  if (sys::livesInPastHome(w, sid)) grant(w, sid, "Home Again");
}

// Can this omen still come to pass in the life just starting? Signs about past
// lives are only dealt when there is something left to find (never in life 1).
static bool omenPossible(const World& w, const Soul& s, const OmenDef& o) {
  if (o.kind == "past_headstone" || o.kind == "past_record") {
    for (const auto& r : w.records) {
      if (r.destroyed || r.condition < w.cfg.knowledge.recordLegibleBelowCondition) continue;
      if (o.kind == "past_headstone" && r.kind == RecordKind::Headstone && isPastSelf(w, s.id, r.subject)) return true;
      if (o.kind == "past_record" && isPastSelf(w, s.id, r.author)) return true;
    }
    return false;
  }
  if (o.kind == "past_story") {
    for (PersonId id : w.living)
      for (const auto& m : w.person(id).memories)
        if (isPastSelf(w, s.id, m.subject)) return true;
    return false;
  }
  if (o.kind == "home_again") {
    for (const auto& h : s.homes) {
      const Building& b = w.building(h.building);
      if (h.incarnation != s.current && h.generation == b.generation && stageOf(w, b) < BuildingStage::EmptyLot) return true;
    }
    return false;
  }
  return true;
}

// An omen's Almanac line in Narrative's string table (rare_events.json almanacOmens).
static std::string omenLineId(const OmenDef& o) { return "Narrative_RareEvents/almanacOmens.omens." + o.id + ".almanac"; }

void drawOmens(World& w, PersonId child) {
  const auto& rc = w.cfg.rebirthChoice;
  Soul& s = w.soul(w.person(child).soul);
  s.omens.clear();
  s.almanac = kNone;
  if (!rc.enabled || rc.omenPool.empty() || rc.omensPerLife <= 0) return;
  std::vector<int> pool;
  for (size_t i = 0; i < rc.omenPool.size(); ++i)
    if (omenPossible(w, s, rc.omenPool[i])) pool.push_back(int(i));
  std::vector<FactId> facts;
  std::vector<std::string> omenLines; // string-table rows for the record's ref
  std::string text = "THE ALMANAC, " + w.yearLabel() + "\nSigns for the year:";
  for (int k = 0; k < rc.omensPerLife && !pool.empty(); ++k) {
    const int pick = w.rng.range(0, int(pool.size()) - 1);
    const int def = pool[size_t(pick)];
    pool.erase(pool.begin() + pick);
    s.omens.push_back(OmenState{def, false, false});
    const std::string& omen = rc.omenPool[size_t(def)].text;
    text += "\n- " + omen;
    omenLines.push_back(omenLineId(rc.omenPool[size_t(def)]));
    facts.push_back(w.addFact(FactKind::Omen, 0.1, simLine("fact.almanac_sign", {textTemplate("omen", omenLines.back())}),
                              "The Almanac's sign: " + omen, {}, s.id));
  }
  text += "\nShould every Sign come to pass, the next door is yours to choose. All of them, mind. Not most.";
  TextRef ref = simLine("record.almanac", {textDay("year", w.today)});
  for (size_t i = 0; i < omenLines.size(); ++i)
    ref.args.push_back(TextArg{"omens." + std::to_string(i), TextArgKind::Template, -1, 0, omenLines[i]});
  ref.args.push_back(textNumber("omens_count", int64_t(omenLines.size())));
  s.almanac = w.addRecord(RecordKind::Almanac, kNone, kNone, w.townHall, ref, text, facts);
  w.record(s.almanac).permanent = true; // the one sure place to find the signs
}

static bool omenMet(const World& w, const Soul& s, const OmenDef& o) {
  const Person& p = w.person(s.current);
  const auto& sc = w.cfg.social;
  if (o.kind == "friends" || o.kind == "enemy") {
    int friends = 0;
    for (PersonId c : w.contacts(p.id)) {
      if (!w.person(c).alive()) continue;
      const Opinion* mine = w.opinion(p.id, c);
      const Opinion* theirs = w.opinion(c, p.id);
      if (!mine || !theirs) continue;
      if (o.kind == "enemy" && mine->affinity <= sc.enemyThreshold && theirs->affinity <= sc.enemyThreshold) return true;
      if (mine->affinity >= sc.friendThreshold && theirs->affinity >= sc.friendThreshold) ++friends;
    }
    return o.kind == "friends" && friends >= o.param;
  }
  if (o.kind == "married") return p.married;
  if (o.kind == "child") return int(p.children.size()) >= std::max(1, o.param);
  if (o.kind == "age") return p.ageYears(w.today) >= o.param;
  if (o.kind == "diaries") return s.life.diariesWritten >= o.param;
  if (o.kind == "past_headstone") return s.life.pastHeadstonesVisited > 0;
  if (o.kind == "past_record") return s.life.pastRecordsRead > 0;
  if (o.kind == "past_story") return s.life.pastStoriesHeard > 0;
  if (o.kind == "home_again") return sys::livesInPastHome(w, s.id);
  return false;
}

void weeklyOmens(World& w) {
  if (w.playerSoul == kNone || w.runState != RunState::Alive) return;
  Soul& s = w.soul(w.playerSoul);
  if (s.current == kNone || s.omens.empty() || s.rebirthChoiceUnlocked) return;
  bool all = true;
  for (auto& o : s.omens) {
    if (!o.met && omenMet(w, s, w.cfg.rebirthChoice.omenPool[size_t(o.def)])) {
      o.met = true;
      const OmenDef& od = w.cfg.rebirthChoice.omenPool[size_t(o.def)];
      w.addFact(FactKind::Omen, 0.0, simLine("fact.sign_came_to_pass", {textTemplate("omen", omenLineId(od))}),
                "A sign came to pass: " + od.text,
                {s.current}, s.id);
    }
    all = all && o.met;
  }
  if (all) {
    s.rebirthChoiceUnlocked = true;
    s.life.choicesUnlocked++;
    s.ledger.choicesUnlocked++;
    w.addFact(FactKind::Omen, 0.0, simLine("fact.all_signs_met"), kAllOmensMetFactText, {s.current}, s.id);
  }
}

void onIncarnated(World& w, PersonId child) {
  const Person& p = w.person(child);
  Soul& s = w.soul(p.soul);
  if (p.household != kNone && w.household(p.household).home != kNone) {
    const BuildingId home = w.household(p.household).home;
    s.homes.push_back(HomeRef{home, w.building(home).generation, child});
  }
  drawOmens(w, child);
  checkHomeAgain(w, p.soul);
}

void onPlayerLifeEnded(World& w, PersonId deadId, int knewThem) {
  const Person& dead = w.person(deadId);
  const SoulId sid = dead.soul;
  // Unmarked: an adult with no stone, and nobody left who really knew them (QA-21).
  if (dead.ageYears(w.today) >= w.cfg.population.adultAge && dead.headstone == kNone && knewThem == 0)
    grant(w, sid, "Unmarked");
  // Ordinary Life: old age, no enemies, no scandals.
  const Soul& s = w.soul(sid);
  if (dead.ageYears(w.today) >= w.cfg.achievements.ordinaryLifeAge && s.life.sabotages == 0 && s.life.slips == 0 &&
      s.life.bondsBroken == 0) {
    bool enemies = false;
    for (PersonId c : w.contacts(deadId)) {
      const Opinion* theirs = w.opinion(c, deadId);
      const Opinion* mine = w.opinion(deadId, c);
      if ((theirs && theirs->affinity <= w.cfg.social.enemyThreshold) ||
          (mine && mine->affinity <= w.cfg.social.enemyThreshold))
        enemies = true;
    }
    if (!enemies) grant(w, sid, "Ordinary Life");
  }
}

// Yearly: the player's household's rank by wealth (1 = richest), kept at its best.
void updateWealthRank(World& w) {
  if (w.playerSoul == kNone) return;
  Soul& s = w.soul(w.playerSoul);
  if (s.current == kNone || !w.person(s.current).alive()) return;
  const HouseholdId mine = w.person(s.current).household;
  if (mine == kNone) return;
  const double wealth = w.households[size_t(mine)].wealth;
  int rank = 1;
  for (const Household& h : w.households)
    if (!h.dissolved && !h.members.empty() && h.id != mine && h.wealth > wealth) ++rank;
  if (s.life.peakWealthRank == 0 || rank < s.life.peakWealthRank) s.life.peakWealthRank = rank;
  if (s.ledger.peakWealthRank == 0 || rank < s.ledger.peakWealthRank) s.ledger.peakWealthRank = rank;
}

void yearlyAchievements(World& w) {
  const SoulId sid = w.playerSoul;
  if (sid == kNone) return;
  const auto& ac = w.cfg.achievements;
  const Soul& s = w.soul(sid);
  const int pop = w.population();
  // Dynasty: your descendants, born or adopted (Tony, 17 Dec), are half the town.
  if (pop >= 10) {
    int desc = 0;
    for (PersonId id : w.living) {
      for (PersonId past : s.incarnations)
        if (past != s.current && w.isFamilyDescendantOf(id, past, 10)) {
          ++desc;
          break;
        }
    }
    if (desc >= ac.dynastyShare * pop) grant(w, sid, "Dynasty");
  }
  // Legend: a story about a past self survives four generations of telling.
  for (PersonId id : w.living)
    for (const auto& m : w.person(id).memories)
      if (m.hops >= ac.legendHops && isPastSelf(w, sid, m.subject)) grant(w, sid, "Legend");
  // Ghost Town: shrinking through people leaving, not dying out.
  if (pop > 0 && pop < ac.ghostTownPopulation && w.history.size() >= 10) {
    int left = 0, died = 0;
    for (size_t i = w.history.size() - 10; i < w.history.size(); ++i) {
      left += w.history[i].counters.emigrants;
      died += w.history[i].counters.deaths;
    }
    if (left > died) grant(w, sid, "Ghost Town");
  }
  checkHomeAgain(w, sid);
  if (s.current != kNone && w.person(s.current).uncanny >= 1.0) grant(w, sid, "Old Soul");
}

void checkExtinction(World& w) {
  if (w.extinct || w.runState == RunState::NotStarted || w.population() > 0) return;
  w.extinct = true;
  w.addFact(FactKind::Town, 1.0, simLine("fact.last_resident_gone"), "The last resident of the town is gone", {});
  w.runState = RunState::Ended;
  w.runEnd = RunEnd::Extinction;
  if (w.rebirth.active) w.endGap(kNone, w.rebirth.causalRule);
  if (w.eventFeed) {
    SimEvent e;
    e.kind = SimEventKind::RunEnded;
    e.id = "extinction";
    w.emit(std::move(e));
  }
  w.rebirth.active = false;
  const SoulId sid = w.playerSoul;
  if (sid == kNone) return;
  // Extinction: you caused at least half the failed bonds in the town's final
  // generations (the years leading up to its last birth), and the lives that
  // did it stayed celibate.
  const auto& ac = w.cfg.achievements;
  const Day windowStart = w.stats.lastBirth - ac.extinctionWindowYears * kDaysPerYear;
  int total = 0, yours = 0;
  for (const auto& fb : w.failedBonds) {
    if (fb.day < windowStart || fb.day > w.stats.lastBirth) continue;
    ++total;
    if (fb.causedBySoul == sid) ++yours;
  }
  bool celibate = true;
  for (PersonId inc : w.soul(sid).incarnations) {
    const Person& p = w.person(inc);
    const Day end = p.deathDay == kNone ? w.today : p.deathDay;
    if (end >= windowStart && p.birthDay <= w.stats.lastBirth && !p.children.empty()) celibate = false;
  }
  if (yours >= ac.extinctionMinFailedBonds && total > 0 && double(yours) / total >= ac.extinctionMinPlayerShare && celibate)
    grant(w, sid, "Extinction");
}

} // namespace sys
} // namespace ih
