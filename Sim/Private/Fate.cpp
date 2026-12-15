// Town fate: slow culture values, achievements and the end of the town.
#include "Systems.h"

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
  w.addFact(FactKind::Achievement, 0.0, "Achievement: " + achievement, {soul.current}, s);
  if (w.onAchievement) w.onAchievement(s, achievement);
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

static void checkHomeAgain(World& w, SoulId sid) {
  const Soul& s = w.soul(sid);
  if (s.current == kNone) return;
  const Person& p = w.person(s.current);
  if (p.household == kNone) return;
  const BuildingId home = w.household(p.household).home;
  if (home == kNone) return;
  for (const auto& h : s.homes)
    if (h.building == home && h.generation == w.building(home).generation && h.incarnation != s.current) {
      grant(w, sid, "Home Again");
      return;
    }
}

void onIncarnated(World& w, PersonId child) {
  const Person& p = w.person(child);
  Soul& s = w.soul(p.soul);
  if (p.household != kNone && w.household(p.household).home != kNone) {
    const BuildingId home = w.household(p.household).home;
    s.homes.push_back(HomeRef{home, w.building(home).generation, child});
  }
  checkHomeAgain(w, p.soul);
}

void onPlayerLifeEnded(World& w, PersonId deadId) {
  const Person& dead = w.person(deadId);
  const SoulId sid = dead.soul;
  // Unmarked: no stone, and nobody carries a memory of you.
  bool remembered = false;
  for (PersonId id : w.living)
    for (const auto& m : w.person(id).memories)
      if (m.subject == deadId) remembered = true;
  if (dead.headstone == kNone && !remembered) grant(w, sid, "Unmarked");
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

void yearlyAchievements(World& w) {
  const SoulId sid = w.playerSoul;
  if (sid == kNone) return;
  const auto& ac = w.cfg.achievements;
  const Soul& s = w.soul(sid);
  const int pop = w.population();
  // Dynasty: your descendants are half the town.
  if (pop >= 10) {
    int desc = 0;
    for (PersonId id : w.living) {
      for (PersonId past : s.incarnations)
        if (past != s.current && w.isDescendantOf(id, past, 10)) {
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
  w.addFact(FactKind::Town, 1.0, "The last resident of the town is gone", {});
  w.runState = RunState::Ended;
  w.runEnd = RunEnd::Extinction;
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
