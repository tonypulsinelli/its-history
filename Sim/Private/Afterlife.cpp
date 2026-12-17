// Reincarnation: the gap roll, which birth the soul takes, and causal loops.
#include "Systems.h"
#include "NarrativeText.h"
#include "DetMath.h"

#include <algorithm>
#include <cmath>

namespace ih {
namespace sys {

static bool matchesRelation(const World& w, const std::string& relation, PersonId dead, PersonId mother, PersonId father) {
  if (relation == "parent") return mother == dead || father == dead;
  if (relation == "grandparent") {
    for (PersonId par : {mother, father}) {
      if (par == kNone) continue;
      const Person& p = w.person(par);
      if (p.mother == dead || p.father == dead) return true;
    }
  }
  return false;
}

static bool ruleApplies(const World& w, const CausalRuleDef& rule, const Person& dead) {
  if (!rule.enabled) return false;
  if (rule.deceasedSex == "male" && dead.sex != Sex::Male) return false;
  if (rule.deceasedSex == "female" && dead.sex != Sex::Female) return false;
  for (const auto& c : rule.excludedCauses)
    if (c == dead.causeOfDeath) return false;
  if (rule.excludeSuicide && (dead.suicide || dead.deathKind == DeathKind::Suicide)) return false;
  if (!rule.requiredDeathKind.empty() && rule.requiredDeathKind != toString(dead.deathKind)) return false;
  if (!rule.requiredCause.empty() && dead.causeOfDeath.compare(0, rule.requiredCause.size(), rule.requiredCause) != 0)
    return false;
  if (!rule.requiredPlace.empty() && dead.deathPlace != rule.requiredPlace) return false;
  if (rule.requiresDareWitness && (dead.daredBy == kNone || !w.person(dead.daredBy).alive())) return false;
  if (rule.minAgeYears > 0 && dead.ageYears(w.today) < double(rule.minAgeYears)) return false;
  if (rule.oncePerRun && dead.soul != kNone) {
    const auto& fired = w.soul(dead.soul).loopsFired;
    if (std::binary_search(fired.begin(), fired.end(), rule.id)) return false;
  }
  return true;
}

// Your Own Heir: kin of the deceased (a descendant, the widowed spouse or a
// sibling) live in the house, and it is still a house.
static bool heldByKin(const World& w, PersonId deadId, BuildingId house) {
  const Building& b = w.building(house);
  const BuildingStage st = stageOf(w, b);
  if (b.occupant == kNone || st == BuildingStage::Ruin || st == BuildingStage::EmptyLot) return false;
  const Household& h = w.household(b.occupant);
  if (h.dissolved) return false;
  const Person& d = w.person(deadId);
  for (PersonId m : h.members) {
    const Person& p = w.person(m);
    if (m == deadId || !p.alive()) continue;
    if (w.isDescendantOf(m, deadId, w.cfg.reincarnation.heirKinDepth) || p.latePartner == deadId) return true;
    if ((d.mother != kNone && p.mother == d.mother) || (d.father != kNone && p.father == d.father)) return true;
  }
  return false;
}

void keepHeirHouseInFamily(World& w, PersonId testator, BuildingId house) {
  if (testator == kNone || house == kNone || w.building(house).occupant != kNone) return;
  const BuildingStage st = stageOf(w, w.building(house));
  if (st == BuildingStage::Ruin || st == BuildingStage::EmptyLot) return;
  // Kin, nearest first: children, grandchildren, ... then siblings.
  std::vector<PersonId> kin, frontier = w.person(testator).children;
  for (int depth = 0; depth < w.cfg.reincarnation.heirKinDepth && !frontier.empty(); ++depth) {
    std::vector<PersonId> next;
    for (PersonId c : frontier) {
      kin.push_back(c);
      for (PersonId g : w.person(c).children) next.push_back(g);
    }
    frontier = next;
  }
  const Person& t = w.person(testator);
  for (PersonId par : {t.mother, t.father})
    if (par != kNone)
      for (PersonId sib : w.person(par).children)
        if (sib != testator && std::find(kin.begin(), kin.end(), sib) == kin.end()) kin.push_back(sib);
  HouseholdId pick = kNone, fallback = kNone;
  for (PersonId k : kin) {
    const Person& p = w.person(k);
    if (!p.alive() || p.household == kNone || w.household(p.household).dissolved) continue;
    if (fallback == kNone) fallback = p.household;
    // A family that could still have the child the will waits for.
    for (PersonId m : w.household(p.household).members) {
      const Person& q = w.person(m);
      const double age = q.ageYears(w.today);
      if (q.alive() && q.sex == Sex::Female && age >= w.cfg.romance.fertileMinAge && age <= w.cfg.romance.fertileMaxAge)
        pick = p.household;
    }
    if (pick != kNone) break;
  }
  if (pick == kNone) pick = fallback;
  if (pick != kNone) moveHousehold(w, pick, house);
}

// Haunting: the people the deceased hated (affinity at or below enemyThreshold)
// who are still in town, lowest id first.
static std::vector<PersonId> swornEnemies(const World& w, PersonId deadId) {
  std::vector<PersonId> out;
  for (PersonId c : w.contacts(deadId)) {
    if (c == deadId || !w.person(c).alive()) continue;
    const Opinion* mine = w.opinion(deadId, c);
    if (mine && mine->affinity <= w.cfg.social.enemyThreshold) out.push_back(c);
  }
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

// Return to Sender: the deceased's earliest sealed dead letter to their own soul,
// due between the minimum gap and the cap; kNone if none.
static RecordId sealedLetterFor(const World& w, const Person& dead) {
  const auto& rc = w.cfg.reincarnation;
  const Day from = w.today + Day(rc.minGapYears) * kDaysPerYear, to = w.today + Day(rc.maxGapYears) * kDaysPerYear;
  RecordId best = kNone;
  for (const auto& r : w.records) {
    if (r.kind != RecordKind::DeadLetter || r.author != dead.id || r.addressedSoul != dead.soul) continue;
    if (r.delivered || r.destroyed || r.deliverOn == kNone || r.deliverOn < from || r.deliverOn > to) continue;
    if (best == kNone || r.deliverOn < w.record(best).deliverOn) best = r.id;
  }
  return best;
}

// Family Resemblance: a child of the killer, or of one of the killer's children.
static bool inKillerLine(const World& w, PersonId killer, PersonId mother, PersonId father) {
  for (PersonId par : {mother, father}) {
    if (par == kNone) continue;
    if (par == killer) return true;
    const Person& p = w.person(par);
    if (p.mother == killer || p.father == killer) return true;
  }
  return false;
}

static bool isEnemy(const RebirthPlan& plan, PersonId p) {
  return p != kNone && std::find(plan.enemies.begin(), plan.enemies.end(), p) != plan.enemies.end();
}

// A parent of the enemy's line: an enemy, or an enemy's descendant close enough
// that the child is at most reincarnation.hauntKinDepth generations below them.
static bool inEnemyLine(const World& w, const RebirthPlan& plan, PersonId parent) {
  if (parent == kNone) return false;
  if (isEnemy(plan, parent)) return true;
  const int depth = w.cfg.reincarnation.hauntKinDepth - 1;
  for (PersonId e : plan.enemies)
    if (w.isDescendantOf(parent, e, depth)) return true;
  return false;
}

// A birth into the enemy's family: a parent is of the enemy's line (the enemy,
// a child or grandchild of theirs), or an enemy lives in the child's household.
static bool inEnemyHousehold(const World& w, const RebirthPlan& plan, PersonId child) {
  const Person& c = w.person(child);
  if (inEnemyLine(w, plan, c.mother) || inEnemyLine(w, plan, c.father)) return true;
  if (c.household == kNone) return false;
  for (PersonId m : w.household(c.household).members)
    if (isEnemy(plan, m) && w.person(m).alive()) return true;
  return false;
}

// Wrong Door: the lowest impression an expecting mother, or the child's father,
// holds of any of the soul's past selves (0 when neither remembers one).
static double hatedPastSelf(const World& w, const Soul& s, PersonId mother) {
  double low = 0.0;
  for (PersonId par : {mother, w.person(mother).pregnancyFather}) {
    if (par == kNone) continue;
    for (const Memory& m : w.person(par).memories)
      if (m.impression < low && std::find(s.incarnations.begin(), s.incarnations.end(), m.subject) != s.incarnations.end())
        low = m.impression;
  }
  return low;
}

int rollGapYears(World& w, PersonId deadId) {
  const auto& rc = w.cfg.reincarnation;
  std::vector<double> weights;
  for (const auto& b : rc.gapBuckets) weights.push_back(b.weight);
  const int bi = w.rng.weighted(weights);
  int gap = rc.minGapYears;
  if (bi >= 0) gap = w.rng.range(rc.gapBuckets[size_t(bi)].minYears, rc.gapBuckets[size_t(bi)].maxYears);
  // Unfinished threads pull the gap shorter.
  const Person& dead = w.person(deadId);
  int threads = 0;
  for (PersonId c : dead.children)
    if (w.person(c).alive() && w.person(c).ageYears(w.today) < 18) {
      ++threads;
      break;
    }
  for (PersonId c : w.contacts(deadId)) {
    const Person& o = w.person(c);
    if (!o.alive()) continue;
    const Opinion* mine = w.opinion(deadId, c);
    if (mine && mine->romance >= 0.6) ++threads; // a spouse or great love
    if (mine && mine->affinity <= w.cfg.social.enemyThreshold) ++threads; // a sworn enemy
  }
  threads = std::min(threads, 3);
  gap = int(std::lround(double(gap) * det::powi(rc.unfinishedThreadPull, threads)));
  return std::max(rc.minGapYears, std::min(rc.maxGapYears, gap));
}

// The Same Name: a new parent who loved a past self whose stone still reads names
// the child after them. Most strongly remembered wins; ties go to the latest life.
static void sameName(World& w, SoulId soul, PersonId child) {
  const auto& rc = w.cfg.reincarnation;
  if (!rc.sameNameEnabled) return;
  const Soul& s = w.soul(soul);
  PersonId best = kNone, bestParent = kNone;
  double bestStrength = -1.0;
  size_t bestLife = 0;
  for (size_t i = 0; i < s.incarnations.size(); ++i) {
    const PersonId past = s.incarnations[i];
    if (past == child) continue;
    const Person& pp = w.person(past);
    if (pp.headstone == kNone) continue;
    const Record& stone = w.record(pp.headstone);
    if (stone.destroyed || stone.defaced || stone.condition < w.cfg.knowledge.recordLegibleBelowCondition) continue;
    for (PersonId par : {w.person(child).mother, w.person(child).father}) {
      if (par == kNone) continue;
      for (const auto& m : w.person(par).memories) {
        if (m.subject != past || m.impression < rc.sameNameMinImpression || m.strength < rc.sameNameMinStrength) continue;
        if (m.strength > bestStrength || (m.strength == bestStrength && i > bestLife)) {
          best = past;
          bestParent = par;
          bestStrength = m.strength;
          bestLife = i;
        }
      }
    }
  }
  if (best == kNone) return;
  const std::string oldName = w.nameOf(child);
  Person& c = w.person(child);
  const Person& namesake = w.person(best);
  if (namesake.sex == c.sex) c.firstName = namesake.firstName;
  else c.middleName = namesake.firstName;
  // The birth was written down a moment ago under the old name: the town knows the new one.
  const std::string newName = w.nameOf(child);
  auto rename = [&](std::string& text) {
    const size_t at = text.find(oldName);
    if (at != std::string::npos) text.replace(at, oldName.size(), newName);
  };
  for (auto& f : w.facts)
    if (f.kind == FactKind::Birth && !f.actors.empty() && f.actors[0] == child) rename(f.text);
  for (auto& r : w.records)
    if (r.kind == RecordKind::BirthRecord && r.subject == child) rename(r.text);
  const TextRef namedRef =
      namesake.sex == c.sex
          ? simLine("fact.named_baby_after",
                    {textPerson("name", bestParent), textPerson("namesake", best), textPerson("child", child)})
          : simLine("fact.named_child_after",
                    {textPerson("name", bestParent), textPerson("child", child), textPerson("namesake", best)});
  const FactId f = w.addFact(FactKind::Birth, 0.3, namedRef,
                             w.nameOf(bestParent) + " named " + (namesake.sex == c.sex ? "the baby" : w.nameOf(child)) +
                                 " after " + w.nameOf(best) + (namesake.sex == c.sex ? ": " + w.nameOf(child) : ""),
                             {child, bestParent, best});
  w.witness(f);
  Soul& s2 = w.soul(soul);
  auto at = std::lower_bound(s2.loopsFired.begin(), s2.loopsFired.end(), std::string("the_same_name"));
  if (at == s2.loopsFired.end() || *at != "the_same_name") s2.loopsFired.insert(at, "the_same_name");
  grant(w, soul, "The Same Name");
}

static void incarnate(World& w, PersonId child) {
  RebirthPlan plan = w.rebirth;
  Soul& s = w.soul(plan.soul);
  Person& p = w.person(child);
  p.soul = s.id;
  s.current = child;
  s.incarnations.push_back(child);
  s.lastGapYears = plan.previous == kNone ? 0 : (w.today - plan.deathDay) / kDaysPerYear;
  s.lastCausalRule = plan.causalRule;
  s.lastBirthChosen = plan.chosenByPlayer;
  // Loops: which ones this run has seen, and how many lives in a row began as your own child.
  bool parentLoop = false;
  if (!plan.causalRule.empty()) {
    auto at = std::lower_bound(s.loopsFired.begin(), s.loopsFired.end(), plan.causalRule);
    if (at == s.loopsFired.end() || *at != plan.causalRule) s.loopsFired.insert(at, plan.causalRule);
    for (const auto& r : w.cfg.reincarnation.causalRules)
      if (r.id == plan.causalRule) parentLoop = r.relation == "parent";
  }
  s.loopStreak = parentLoop ? s.loopStreak + 1 : 0;
  s.life = LedgerTotals{};
  s.lifeFriendPairs.clear();
  s.lifeIntroductions.clear();
  s.lifeWrongStories.clear();
  s.lifeFeudPairs.clear();
  w.playerActionsUsed = 0; // SIM-34: a new life starts with a full action budget
  w.endGap(child, plan.causalRule); // reads w.rebirth, so before it is cleared
  w.rebirth = RebirthPlan{};
  w.runState = RunState::Alive;
  sameName(w, s.id, child); // first, so the facts and hooks below use the name
  // A private fact: only the soul knows. Nobody witnesses it.
  w.addFact(FactKind::Reincarnation, 0.0,
            plan.causalRule.empty()
                ? simLine("fact.soul_returned", {textPerson("name", child)})
                : simLine("fact.soul_returned_loop", {textPerson("name", child), textKey("loop", plan.causalRule)}),
            "A soul returned as " + w.nameOf(child) +
                (plan.causalRule.empty() ? "" : " (" + plan.causalRule + ")"),
            {child}, s.id);
  if (w.eventFeed) {
    SimEvent e;
    e.kind = SimEventKind::Rebirth;
    e.subject = child;
    e.other = plan.previous;
    e.id = plan.causalRule;
    e.household = w.person(child).household;
    w.emit(std::move(e));
  }
  onIncarnated(w, child);
  achievementHook(w, "incarnation", child, plan.previous);
  if (!plan.causalRule.empty()) {
    for (const auto& r : w.cfg.reincarnation.causalRules)
      if (r.id == plan.causalRule) grant(w, s.id, r.achievement);
  }
  if (plan.heirHouse != kNone && plan.previous != kNone) {
    // The will is carried out: the house passes to the child it waited for.
    const Building& b = w.building(plan.heirHouse);
    const std::string text = "Under the will of " + w.nameOf(plan.previous) + ", " + b.name + " passed to " +
                             w.nameOf(child) + ", the first child born there since";
    const FactId f = w.addFact(
        FactKind::Building, 0.5,
        simLine("fact.heir_house",
                {textPerson("testator", plan.previous), textBuilding("place", int32_t(b.id)), textPerson("name", child)}),
        text, {child, plan.previous});
    w.witness(f, w.household(b.occupant).members);
    w.addRecord(RecordKind::Deed, child, kNone, w.townHall,
                simLine("record.deed_fact", {textFact("fact", f), textDay("year", w.today)}),
                "Deed: " + text + ", " + w.yearLabel() + ".", {f});
  }
}

// A loop that can no longer hold: back to the normal gap roll, from the death.
static void breakLoop(World& w, RebirthPlan& plan) {
  plan.forcedMother = kNone;
  plan.heirHouse = kNone;
  plan.enemies.clear();
  plan.hauntUntil = kNone;
  plan.letter = kNone;
  plan.killer = kNone;
  plan.causalRule.clear();
  plan.gapYears = plan.previous != kNone ? rollGapYears(w, plan.previous) : 0;
  plan.earliestBirth = plan.deathDay + plan.gapYears * kDaysPerYear;
}

void onPlayerDeath(World& w, PersonId deadId) {
  const Person& dead = w.person(deadId);
  Soul& s = w.soul(dead.soul);
  for (const auto& k : dead.knowledge) s.pastLifeFacts.push_back(k.fact);
  std::sort(s.pastLifeFacts.begin(), s.pastLifeFacts.end());
  s.pastLifeFacts.erase(std::unique(s.pastLifeFacts.begin(), s.pastLifeFacts.end()), s.pastLifeFacts.end());
  s.current = kNone;
  {
    const std::vector<PersonId> enemies = swornEnemies(w, deadId);
    s.pastEnemies.insert(s.pastEnemies.end(), enemies.begin(), enemies.end());
    std::sort(s.pastEnemies.begin(), s.pastEnemies.end());
    s.pastEnemies.erase(std::unique(s.pastEnemies.begin(), s.pastEnemies.end()), s.pastEnemies.end());
  }

  RebirthPlan plan;
  plan.active = true;
  plan.soul = s.id;
  plan.previous = deadId;
  plan.choiceUnlocked = s.rebirthChoiceUnlocked;
  s.rebirthChoiceUnlocked = false;
  plan.deathDay = w.today;
  w.runState = RunState::Afterlife;

  // Causal loops first: conditions fixed and testable, no dice.
  for (const auto& rule : w.cfg.reincarnation.causalRules) {
    if (!ruleApplies(w, rule, dead)) continue;
    // Rarity: rolled once ruleApplies passes (a rule at 1.0 never draws). For family
    // relations this is before the child is matched, so a miss there also draws.
    if (rule.chance < 1.0 && !w.rng.chance(rule.chance)) continue;
    if (rule.relation == "any_birth") { // no family tie: a fixed gap, then the first birth
      if (rule.gapFrom == "dead_letter") { // Return to Sender: the gap ends when your letter is delivered
        const RecordId letter = sealedLetterFor(w, dead);
        if (letter == kNone) continue;
        plan.letter = letter;
      } else if (!rule.gapFrom.empty()) {
        continue; // a gapFrom this sim doesn't know
      }
      plan.causalRule = rule.id;
      break;
    }
    if (rule.relation == "killer_child_or_grandchild") { // Family Resemblance: killed by a sworn enemy
      const PersonId killer = dead.killedBy;
      if (killer == kNone || killer == deadId || !w.person(killer).alive()) continue;
      const Opinion* o = w.opinion(deadId, killer);
      if (!o || o->affinity > w.cfg.social.enemyThreshold) continue;
      plan.causalRule = rule.id;
      plan.killer = killer;
      break;
    }
    if (rule.relation == "born_in_house") { // Your Own Heir: the will's house waits for its first child
      if (dead.homeAtDeath == kNone || willHouse(w, dead, "first_child_born_in_house") != dead.homeAtDeath ||
          !heldByKin(w, deadId, dead.homeAtDeath))
        continue;
      plan.causalRule = rule.id;
      plan.heirHouse = dead.homeAtDeath;
      break;
    }
    if (rule.relation != "parent" && rule.relation != "grandparent") continue;
    // Children born today (e.g. the deceased died in childbirth).
    if (rule.minDaysBeforeBirth <= 0) {
      for (PersonId id : w.living) {
        const Person& c = w.person(id);
        if (c.birthDay != w.today || !c.alive() || c.soul != kNone) continue;
        if (matchesRelation(w, rule.relation, deadId, c.mother, c.father)) {
          plan.causalRule = rule.id;
          plan.forcedNewborn = id;
          break;
        }
      }
    }
    if (plan.forcedNewborn != kNone) break;
    // Unborn children.
    for (PersonId id : w.living) {
      const Person& m = w.person(id);
      if (m.pregnancyDue == kNone) continue;
      // A birth due earlier this week is delivered later in the same tick:
      // count it as dying on the birth day.
      const int daysBefore = std::max(0, m.pregnancyDue - w.today);
      if (daysBefore < rule.minDaysBeforeBirth || daysBefore > rule.maxDaysBeforeBirth) continue;
      if (matchesRelation(w, rule.relation, deadId, id, m.pregnancyFather)) {
        plan.causalRule = rule.id;
        plan.forcedMother = id;
        break;
      }
    }
    if (plan.forcedMother != kNone) break;
  }

  if (plan.causalRule.empty()) {
    plan.gapYears = rollGapYears(w, deadId);
    plan.earliestBirth = w.today + plan.gapYears * kDaysPerYear;
    // Haunting comes after the roll: a short enough gap, and a living sworn enemy.
    for (const auto& rule : w.cfg.reincarnation.causalRules) {
      if (rule.relation != "enemy_household" || !ruleApplies(w, rule, w.person(deadId))) continue;
      if (plan.gapYears > rule.windowYears) continue;
      std::vector<PersonId> enemies = swornEnemies(w, deadId);
      if (enemies.empty()) continue;
      plan.causalRule = rule.id;
      plan.enemies = enemies;
      plan.hauntUntil = w.today + std::min(rule.windowYears, w.cfg.reincarnation.maxGapYears) * kDaysPerYear;
      break;
    }
  } else {
    plan.gapYears = 0;
    for (const auto& r : w.cfg.reincarnation.causalRules)
      if (r.id == plan.causalRule && r.relation == "any_birth")
        plan.gapYears = std::max(0, std::min(r.fixedGapYears, w.cfg.reincarnation.maxGapYears));
    // Your Own Heir and Family Resemblance keep the normal minimum.
    if (plan.heirHouse != kNone || plan.killer != kNone) plan.gapYears = w.cfg.reincarnation.minGapYears;
    plan.earliestBirth = w.today + plan.gapYears * kDaysPerYear;
    if (plan.letter != kNone) { // Return to Sender: the letter's own day
      plan.earliestBirth = w.record(plan.letter).deliverOn;
      plan.gapYears = (plan.earliestBirth - w.today) / kDaysPerYear;
    }
  }
  plan.latestBirth = w.today + w.cfg.reincarnation.maxGapYears * kDaysPerYear;
  w.rebirth = plan;
  w.beginGap();
  if (plan.forcedNewborn != kNone) incarnate(w, plan.forcedNewborn);
}

void onBirth(World& w, PersonId child) {
  const RebirthPlan& plan = w.rebirth;
  if (!plan.active) return;
  const PersonId mother = w.person(child).mother;
  if (plan.forcedMother != kNone) {
    if (mother == plan.forcedMother) incarnate(w, child);
    return;
  }
  if (plan.heirHouse != kNone) { // Your Own Heir: only a birth in the house counts
    const Person& c = w.person(child);
    if (c.household == kNone || w.household(c.household).home != plan.heirHouse) return;
    // Born too soon (inside the minimum gap), or the house left the family: that
    // child inherits, and the soul goes back to the normal roll.
    if (w.today < plan.earliestBirth || !c.alive() || c.soul != kNone || !heldByKin(w, plan.previous, plan.heirHouse))
      breakLoop(w, w.rebirth);
    else
      incarnate(w, child);
    return;
  }
  if (plan.killer != kNone) { // Family Resemblance: the first child of the killer's line after the gap
    const Person& c = w.person(child);
    if (w.today >= plan.earliestBirth && w.today <= plan.latestBirth && c.alive() && c.soul == kNone &&
        inKillerLine(w, plan.killer, c.mother, c.father))
      incarnate(w, child);
    return;
  }
  if (!plan.enemies.empty()) { // Haunting: the first birth under an enemy's roof, in the window
    const Person& c = w.person(child);
    if (w.today >= plan.earliestBirth && w.today <= plan.hauntUntil && c.alive() && c.soul == kNone &&
        inEnemyHousehold(w, plan, child))
      incarnate(w, child);
    return;
  }
  // A loop with no family tie (any_birth): the first child born once the gap is up.
  if (!plan.causalRule.empty() && plan.forcedNewborn == kNone) {
    if (w.today >= plan.earliestBirth && w.person(child).alive() && w.person(child).soul == kNone) incarnate(w, child);
    return;
  }
  if (plan.chosenMother != kNone && mother == plan.chosenMother && w.today >= plan.earliestBirth) incarnate(w, child);
}

static double candidateWeight(const World& w, const Soul& s, PersonId mother) {
  const auto& rc = w.cfg.reincarnation;
  double weight = 1.0;
  const PersonId father = w.person(mother).pregnancyFather;
  bool descendant = false, remembers = false;
  for (PersonId past : s.incarnations) {
    for (PersonId par : {mother, father}) {
      if (par == kNone) continue;
      if (par == past || w.isDescendantOf(par, past, 8)) descendant = true;
      for (const auto& m : w.person(par).memories)
        if (m.subject == past && m.strength >= 0.3) remembers = true;
    }
  }
  if (descendant) weight *= rc.weightDescendant;
  if (remembers) weight *= rc.weightRemembersYou;
  return weight;
}

void weeklyAfterlife(World& w) {
  RebirthPlan& plan = w.rebirth;
  if (!plan.active || w.runState != RunState::Afterlife) return;
  if (plan.forcedMother != kNone) {
    const Person& m = w.person(plan.forcedMother);
    if (m.alive() && m.pregnancyDue != kNone) return; // waiting for the birth
    // The loop broke (miscarriage, mother died): fall back to the normal roll.
    breakLoop(w, plan);
  }
  if (plan.heirHouse != kNone) {
    // Waiting for the house's first child; sold, emptied or out of time breaks it.
    if (w.today <= plan.latestBirth && heldByKin(w, plan.previous, plan.heirHouse)) return;
    breakLoop(w, plan);
  }
  if (plan.letter != kNone && w.record(plan.letter).destroyed) {
    // Return to Sender: the letter was lost before it could be delivered.
    breakLoop(w, plan);
  }
  if (plan.killer != kNone) {
    // Family Resemblance holds while the killer is in town, or a child of their line is on the way.
    bool expecting = false;
    for (PersonId id : w.living) {
      const Person& m = w.person(id);
      expecting = expecting || (m.pregnancyDue != kNone && inKillerLine(w, plan.killer, id, m.pregnancyFather));
    }
    if (w.today > plan.latestBirth || (!w.person(plan.killer).alive() && !expecting)) breakLoop(w, plan);
    else return;
  }
  if (!plan.enemies.empty()) {
    // Haunting holds, until the window closes, while a child is on the way in the
    // enemy's family (a parent of the enemy's line, or an enemy lives with the mother), or, for one
    // birth window after the gap, while an enemy is still in town. Then the
    // ordinary choice resumes, on the gap already rolled.
    bool expecting = false, enemyHere = false;
    for (PersonId e : plan.enemies) enemyHere = enemyHere || w.person(e).alive();
    for (PersonId id : w.living) {
      const Person& m = w.person(id);
      if (m.pregnancyDue == kNone) continue;
      bool roof = inEnemyLine(w, plan, id) || inEnemyLine(w, plan, m.pregnancyFather);
      if (!roof && m.household != kNone)
        for (PersonId x : w.household(m.household).members) roof = roof || (isEnemy(plan, x) && w.person(x).alive());
      expecting = expecting || roof;
    }
    const Day grace = plan.earliestBirth + Day(w.cfg.reincarnation.birthWindowYears * kDaysPerYear);
    if (w.today <= plan.hauntUntil && (expecting || (enemyHere && w.today < grace))) return;
    plan.enemies.clear();
    plan.hauntUntil = kNone;
    plan.causalRule.clear();
  }
  if (w.today < plan.earliestBirth) return;
  if (plan.chosenMother != kNone) {
    const Person& m = w.person(plan.chosenMother);
    if (!m.alive() || m.pregnancyDue == kNone) {
      plan.chosenMother = kNone;
      plan.chosenByPlayer = false;
    }
  }
  if (plan.chosenMother == kNone && w.today > plan.latestBirth) {
    // Nobody to be born as, up to the cap: the run ends. The soul can no longer
    // return, but a dwindling town plays out its last years unseen first, so
    // checkExtinction can still settle whether it died out.
    plan.epilogue = true;
    if (w.population() > 0 && w.today < plan.latestBirth + w.cfg.achievements.extinctionEpilogueYears * kDaysPerYear)
      return;
    w.runState = RunState::Ended;
    w.runEnd = RunEnd::NoBirths;
    w.endGap(kNone, plan.causalRule);
    plan.active = false;
    if (w.eventFeed) {
      SimEvent e;
      e.kind = SimEventKind::RunEnded;
      e.id = "no_births";
      w.emit(std::move(e));
    }
    w.addFact(FactKind::Town, 0.0, simLine("fact.no_child_to_return_as"), "No child was born for the soul to return as", {},
              plan.soul);
    return;
  }
  if (plan.chosenMother == kNone) {
    const Day window = Day(w.cfg.reincarnation.birthWindowYears * kDaysPerYear);
    std::vector<PersonId> candidates;
    std::vector<double> weights;
    const Soul& s = w.soul(plan.soul);
    for (PersonId id : w.living) {
      const Person& m = w.person(id);
      if (m.pregnancyDue == kNone || m.pregnancyDue > w.today + window || m.pregnancyDue > plan.latestBirth) continue;
      candidates.push_back(id);
      weights.push_back(candidateWeight(w, s, id));
    }
    // A loop with no family tie (any_birth) takes the first birth, in onBirth: no dice, no choice.
    if (!plan.causalRule.empty()) return;
    // Omens fulfilled: the player picks among the likeliest few. Wait (up to one
    // birth window past the gap) for a full set of choices to be expecting.
    if (plan.choiceUnlocked && w.agent && int(candidates.size()) < w.cfg.rebirthChoice.choices &&
        w.today < plan.earliestBirth + window && w.today < plan.latestBirth)
      return;
    if (plan.choiceUnlocked && w.agent && !candidates.empty()) {
      std::vector<size_t> order(candidates.size());
      for (size_t i = 0; i < order.size(); ++i) order[i] = i;
      std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return weights[a] > weights[b]; });
      std::vector<PersonId> offered;
      for (size_t i = 0; i < order.size() && int(offered.size()) < w.cfg.rebirthChoice.choices; ++i)
        offered.push_back(candidates[order[i]]);
      // Wrong Door: the Signs always show one family that hated a past self, when
      // one is expecting, in the last place (unless one is already offered).
      if (w.cfg.rebirthChoice.offerWrongDoor && offered.size() >= 2) {
        bool shown = false;
        for (PersonId m : offered) shown = shown || hatedPastSelf(w, s, m) <= w.cfg.legacy.hatedThreshold;
        double low = w.cfg.legacy.hatedThreshold;
        PersonId door = kNone;
        for (size_t i = 0; !shown && i < order.size(); ++i) {
          const PersonId m = candidates[order[i]];
          if (std::find(offered.begin(), offered.end(), m) != offered.end()) continue;
          const double h = hatedPastSelf(w, s, m);
          if (h <= low && (door == kNone || h < low)) { low = h; door = m; }
        }
        if (door != kNone) offered.back() = door;
      }
      const int choice = w.agent->chooseBirth(w, offered);
      if (choice >= 0 && choice < int(offered.size())) {
        plan.chosenMother = offered[size_t(choice)];
        plan.chosenByPlayer = true;
      }
    }
    if (plan.chosenMother == kNone) {
      const int pick = w.rng.weighted(weights);
      if (pick >= 0) plan.chosenMother = candidates[size_t(pick)];
    }
  }
}

} // namespace sys
} // namespace ih
