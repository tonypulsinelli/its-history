#include "ItsHistory/Simulation.h"
#include "NarrativeText.h"
#include "Policies.h"
#include "NarrativeText.h"
#include "Systems.h"
#include "TestFramework.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <chrono>
#include <fstream>
#include <set>
#include <limits>
#include <sstream>

using namespace ih;

namespace {

// A player who does nothing on their own; tests drive them directly.
struct TestAgent : PlayerAgent {
  bool bond = false, child = false;
  bool acceptsBond(const World&, const Person&, const Person&) override { return bond; }
  bool wantsChild(const World&, const Person&) override { return child; }
  // Life events: pick the choice with this id (else let the sim pick).
  std::string wantChoice;
  int offers = 0;
  int chooseLifeEvent(const World&, const LifeEventOffer& o) override {
    ++offers;
    for (size_t i = 0; i < o.choiceIds.size(); ++i)
      if (o.choiceIds[i] == wantChoice) return int(i);
    return -1;
  }
};

struct Fixture {
  explicit Fixture(uint64_t seed = 42, SimConfig cfg = SimConfig{}) : sim(cfg, seed) {
    sim.generateTown();
    sim.startRun(&agent);
  }
  World& w() { return sim.world(); }
  Person& me() { return sim.player().self(); }
  // Ages the player's character to `years` without simulating (test shortcut).
  void makeAdult(Sex sex, double years) {
    me().sex = sex;
    me().birthDay = w().today - yearsToDays(years);
  }
  PersonId findSingle(Sex sex, double minAge, double maxAge) {
    for (PersonId id : w().living) {
      const Person& p = w().person(id);
      const double a = p.ageYears(w().today);
      if (p.sex == sex && p.partner == kNone && a >= minAge && a <= maxAge && p.soul == kNone &&
          p.pregnancyDue == kNone)
        return id;
    }
    return kNone;
  }
  TestAgent agent;
  Simulation sim;
};

} // namespace

TEST_CASE(rng_is_deterministic_and_in_range) {
  Rng a(7), b(7), c(8);
  bool differs = false;
  for (int i = 0; i < 1000; ++i) {
    const uint64_t x = a.next();
    CHECK(x == b.next());
    differs = differs || x != c.next();
  }
  CHECK(differs);
  for (int i = 0; i < 10000; ++i) {
    const int r = a.range(2, 80);
    CHECK(r >= 2 && r <= 80);
    const double u = a.uniform();
    CHECK(u >= 0.0 && u < 1.0);
  }
  CHECK(a.weighted({0, 0, 0}) == -1);
  CHECK(a.weighted({0, 5, 0}) == 1);
}

TEST_CASE(same_seed_same_history) {
  auto run = [](uint64_t seed) {
    Simulation sim(SimConfig{}, seed);
    sim.generateTown();
    FamilyPolicy policy;
    sim.startRun(&policy);
    sim.stepYears(60);
    return sim.stateHash();
  };
  const uint64_t a = run(11), b = run(11), c = run(12);
  CHECK(a == b);
  CHECK(a != c);
}

TEST_CASE(config_json_round_trips_and_rejects_typos) {
  SimConfig cfg;
  const std::string json = configToJson(cfg);
  SimConfig back;
  back.romance.bondThreshold = 0.1; // overwritten by the round trip
  std::string err;
  CHECK_MSG(applyConfigJson(json, back, err), err);
  CHECK(configToJson(back) == json);

  SimConfig tuned;
  CHECK(applyConfigJson(R"({"romance": {"bondThreshold": 0.65},
      "reincarnation": {"causalRules": [{"id": "own_father", "maxDaysBeforeBirth": 120}]}})",
                        tuned, err));
  CHECK(tuned.romance.bondThreshold == 0.65);
  CHECK(tuned.reincarnation.causalRules.size() == 1);
  CHECK(tuned.reincarnation.causalRules[0].maxDaysBeforeBirth == 120);
  CHECK(tuned.reincarnation.causalRules[0].deceasedSex == "male"); // default kept

  SimConfig bad;
  CHECK(!applyConfigJson(R"({"romance": {"bondTreshold": 0.65}})", bad, err));
  CHECK(err.find("bondTreshold") != std::string::npos);
  CHECK(bad.romance.bondThreshold == SimConfig{}.romance.bondThreshold); // untouched on error
  CHECK(!applyConfigJson("{\"romance\": ", bad, err));
}

TEST_CASE(gap_roll_stays_between_2_and_80_years) {
  Fixture f;
  int lo = 1000, hi = 0, mid = 0;
  for (int i = 0; i < 2000; ++i) {
    const int g = sys::rollGapYears(f.w(), f.me().id);
    lo = std::min(lo, g);
    hi = std::max(hi, g);
    mid += g >= 15 && g <= 40;
  }
  CHECK(lo >= 2);
  CHECK(hi <= 80);
  CHECK(mid > 1000); // weighted toward the middle
}

TEST_CASE(death_starts_time_skip_and_rebirth_elsewhere_in_time) {
  Fixture f(5);
  f.makeAdult(Sex::Female, 30);
  const PersonId first = f.me().id;
  const Day died = f.w().today;
  f.sim.player().die("Accident", false);
  CHECK(f.sim.state() == RunState::Afterlife);
  CHECK(f.sim.resolveAfterlife());
  const Person& next = f.me();
  CHECK(next.id != first);
  CHECK(next.birthDay - died >= 2 * kDaysPerYear);
  CHECK(next.birthDay - died <= 81 * kDaysPerYear);
  CHECK(next.birthDay == f.w().today);
  CHECK(f.w().soul(f.sim.playerSoul()).incarnations.size() == 2);
}

TEST_CASE(new_life_cannot_talk_about_past_life_until_it_relearns) {
  Fixture f(9);
  f.makeAdult(Sex::Male, 30);
  // Something only the first life lived.
  const PersonId witness = f.findSingle(Sex::Female, 20, 60);
  CHECK(witness != kNone);
  const FactId secret = f.w().addFact(FactKind::Town, 0.9, "The mill fire was no accident", {f.me().id, witness});
  f.w().witness(secret);
  CHECK(f.sim.player().canDiscuss(secret));
  const RecordId diary = f.sim.player().writeDiary("I started the fire.");
  CHECK(diary != kNone);
  CHECK(std::find(f.w().record(diary).facts.begin(), f.w().record(diary).facts.end(), secret) !=
        f.w().record(diary).facts.end());

  f.sim.player().die("Accident", false);
  CHECK(f.sim.resolveAfterlife());
  PlayerApi& api = f.sim.player();
  // The player remembers (pencil), the character does not (no ink).
  CHECK(!api.canDiscuss(secret));
  const PersonId listener = f.w().living[0] == f.me().id ? f.w().living[1] : f.w().living[0];
  CHECK(!api.tellFact(listener, secret));
  bool pencil = false;
  for (const auto& e : api.notebook())
    if (e.fact == secret) pencil = !e.ink;
  CHECK(pencil);
  // Acting on it anyway is a slip.
  CHECK(api.actOnPastLife(secret, {listener}));
  CHECK(f.me().uncanny > 0);
  // Asking a stranger about your past self fails: this life never heard of them.
  CHECK(!api.hearStory(listener, f.w().soul(f.sim.playerSoul()).incarnations[0]).exists);
  // Another family's papers are off limits...
  World& w = f.w();
  Record& r = w.record(diary);
  r.destroyed = false;
  r.condition = 100;
  const HouseholdId stranger = w.addHousehold("Stranger", kNone, 0);
  const BuildingId oldHouse = r.location;
  const HouseholdId realOccupant = w.building(oldHouse).occupant;
  w.building(oldHouse).occupant = stranger;
  if (f.me().household != stranger) CHECK(!api.readRecord(diary));
  // ...but once the old house stands empty, the diary can be found and read.
  w.building(oldHouse).occupant = kNone;
  CHECK(api.readRecord(diary));
  w.building(oldHouse).occupant = realOccupant;
  CHECK(api.canDiscuss(secret));
  const KnownFact* k = w.knowledgeOf(f.me().id, secret);
  CHECK(k && k->source == KnowledgeSource::Read);
  CHECK(!api.actOnPastLife(secret, {listener})); // no longer uncanny
}

TEST_CASE(memories_of_the_dead_pass_to_children_and_fade) {
  SimConfig cfg;
  cfg.knowledge.storyChancePerYear = 10.0; // always tell
  Simulation sim(cfg, 3);
  sim.generateTown();
  World& w = sim.world();
  // A parent with a child at home, and a friend who dies.
  PersonId parent = kNone, child = kNone;
  for (PersonId id : w.living) {
    const Person& p = w.person(id);
    if (p.ageYears(w.today) < 30) continue;
    for (PersonId c : p.children)
      if (w.person(c).household == p.household && w.person(c).ageYears(w.today) > 5) {
        parent = id;
        child = c;
      }
    if (parent != kNone) break;
  }
  CHECK(parent != kNone);
  PersonId friendId = kNone;
  for (PersonId id : w.living)
    if (id != parent && id != child && !w.closeKin(id, parent) && w.person(id).household != w.person(parent).household) {
      friendId = id;
      break;
    }
  Opinion& o = w.touch(parent, friendId);
  o.affinity = 0.9;
  o.familiarity = 0.9;
  w.touch(friendId, parent);
  sys::kill(w, friendId, "Accident");
  const Memory* pm = nullptr;
  for (const auto& m : w.person(parent).memories)
    if (m.subject == friendId) pm = &m;
  CHECK(pm != nullptr);
  CHECK(pm && pm->hops == 0 && pm->impression > 0.5);
  w.refreshLiving();
  sys::yearlyLegacy(w);
  const Memory* cm = nullptr;
  for (const auto& m : w.person(child).memories)
    if (m.subject == friendId) cm = &m;
  CHECK_MSG(cm != nullptr, "child heard the story");
  if (cm && pm) {
    CHECK(cm->hops == 1);
    CHECK(cm->toldBy == parent);
    CHECK(cm->strength < pm->strength);
    CHECK(cm->impression > 0); // warps toward the teller's feeling, keeps its sign
  }
}

TEST_CASE(headstone_depends_on_the_path) {
  SimConfig cfg;
  cfg.legacy.headstoneBaseChance = 1.0;
  Simulation sim(cfg, 4);
  sim.generateTown();
  World& w = sim.world();
  // Alone and broke: no stone, whatever the base chance.
  const PersonId loner = sys::spawnPerson(w, Sex::Male, w.today - yearsToDays(50), "Nobody", kNone);
  w.refreshLiving();
  sys::kill(w, loner, "Illness");
  CHECK(w.person(loner).headstone == kNone);
  // A parent with family: a stone with an epitaph.
  PersonId parent = kNone;
  for (PersonId id : w.living)
    if (!w.person(id).children.empty()) {
      parent = id;
      break;
    }
  sys::kill(w, parent, "Old age");
  CHECK(w.person(parent).headstone != kNone);
  if (w.person(parent).headstone != kNone) {
    const Record& r = w.record(w.person(parent).headstone);
    CHECK(r.kind == RecordKind::Headstone);
    CHECK(r.location == w.cemetery);
    CHECK(r.text.find("HERE LIES " + w.person(parent).fullName()) == 0);
  }
}

static void setUpPregnancy(Fixture& f, int daysToBirth, PersonId& mother) {
  f.makeAdult(Sex::Male, 28);
  mother = f.findSingle(Sex::Female, 20, 38);
  CHECK(mother != kNone);
  f.me().partner = mother;
  f.w().person(mother).partner = f.me().id;
  f.w().person(mother).pregnancyDue = f.w().today + daysToBirth;
  f.w().person(mother).pregnancyFather = f.me().id;
}

TEST_CASE(your_own_father_loop_is_guaranteed_on_the_birth_day) {
  SimConfig cfg;
  cfg.health.deathChanceAtFullDanger = 1.0; // the risk always goes wrong, for the test
  cfg.health.plainRiskDanger = 1.0;
  Fixture f(21, cfg);
  PersonId mother;
  setUpPregnancy(f, 1, mother);
  const PersonId father = f.me().id;
  f.sim.stepDay(); // the child is born this morning
  CHECK(!f.w().person(mother).children.empty());
  CHECK(f.sim.player().takeRisk("Fell from the mill roof")); // and the father dies the same day
  CHECK(f.w().person(father).deathKind == DeathKind::Accident);
  CHECK(f.w().soul(f.sim.playerSoul()).lastCausalRule == "own_father");
  CHECK(f.sim.state() == RunState::Alive);
  const Person& me = f.me();
  CHECK(me.father == father);
  CHECK(me.mother == mother);
  CHECK(me.birthDay == f.w().person(father).deathDay); // no gap at all
  CHECK(f.w().soul(f.sim.playerSoul()).hasAchievement("Your Own Father"));
}

TEST_CASE(your_own_father_also_holds_dying_on_the_due_day_before_the_birth) {
  Fixture f(21);
  PersonId mother;
  setUpPregnancy(f, 0, mother); // due today, not yet delivered
  f.sim.player().die("Accident", false);
  CHECK(f.w().rebirth.causalRule == "own_father");
  CHECK(f.sim.resolveAfterlife());
  CHECK(f.me().mother == mother);
}

TEST_CASE(your_own_father_fails_a_day_late) {
  Fixture f(21);
  PersonId mother;
  setUpPregnancy(f, 1, mother);
  f.sim.stepDay(); // born
  f.sim.stepDay(); // a day passes
  f.sim.player().die("Accident", false);
  CHECK(f.w().rebirth.causalRule.empty());
  CHECK(f.w().rebirth.gapYears >= 2);
}

TEST_CASE(your_own_father_needs_the_window_and_no_suicide) {
  {
    Fixture f(21);
    PersonId mother;
    setUpPregnancy(f, 200, mother); // too early
    f.sim.player().die("Accident", false);
    CHECK(f.w().rebirth.causalRule.empty());
    CHECK(f.w().rebirth.gapYears >= 2);
  }
  {
    Fixture f(21);
    PersonId mother;
    setUpPregnancy(f, 0, mother);
    f.sim.player().die("Jumped from the bridge", true);
    CHECK(f.w().rebirth.causalRule.empty());
    // In-world records say "by suicide" and never the method.
    bool sawRecord = false;
    for (const auto& r : f.w().records) {
      CHECK(r.text.find("bridge") == std::string::npos);
      if (r.kind == RecordKind::DeathRecord && r.text.find("by suicide") != std::string::npos) sawRecord = true;
    }
    CHECK(sawRecord);
    for (const auto& fact : f.w().facts) CHECK(fact.text.find("bridge") == std::string::npos);
  }
  {
    SimConfig cfg; // designers can switch a loop off from data
    for (auto& r : cfg.reincarnation.causalRules) r.enabled = r.id != "own_father";
    Fixture f(21, cfg);
    PersonId mother;
    setUpPregnancy(f, 0, mother);
    f.sim.player().die("Accident", false);
    CHECK(f.w().rebirth.causalRule.empty());
  }
}

TEST_CASE(dead_letter_reaches_the_next_self) {
  Fixture f(8);
  f.makeAdult(Sex::Female, 40);
  const FactId f1 = f.w().addFact(FactKind::Town, 0.8, "The deed is under the floorboards", {f.me().id});
  f.w().witness(f1);
  const RecordId letter = f.sim.player().writeDeadLetter("Look under the floor.", f.w().year() + 1);
  CHECK(letter != kNone);
  f.sim.player().die("Accident", false);
  CHECK(f.sim.resolveAfterlife());
  f.sim.step();
  CHECK(!f.w().record(letter).delivered); // a newborn can't read it: it waits until school age
  for (int i = 0; i < 6 * 52 && !f.w().record(letter).delivered; ++i) f.sim.step();
  CHECK(f.w().record(letter).delivered);
  CHECK(f.me().ageYears(f.w().today) >= f.w().cfg.population.schoolStartAge);
  CHECK(f.sim.player().canDiscuss(f1));
  CHECK(f.w().soul(f.sim.playerSoul()).hasAchievement("Dead Letter"));
}

TEST_CASE(extinction_requires_your_hand_and_celibacy) {
  auto scenario = [](bool hadChild) {
    Fixture f(13);
    f.makeAdult(Sex::Male, 40);
    World& w = f.w();
    const SoulId sid = f.sim.playerSoul();
    if (hadChild) f.me().children.push_back(w.living[0]);
    for (int i = 0; i < 5; ++i) sys::recordFailedBond(w, w.living[size_t(i)], w.living[size_t(i + 10)], sid);
    w.stats.lastBirth = w.today;
    while (!w.living.empty()) { // near-term mothers deliver as they die; keep going
      for (PersonId id : std::vector<PersonId>(w.living)) sys::kill(w, id, "Plague");
      w.refreshLiving();
    }
    sys::checkExtinction(w);
    CHECK(w.runEnd == RunEnd::Extinction);
    CHECK(f.sim.state() == RunState::Ended);
    return w.soul(sid).hasAchievement("Extinction");
  };
  CHECK(scenario(false));
  CHECK(!scenario(true));
}

TEST_CASE(saboteur_can_end_the_town_across_lives) {
  Simulation sim(SimConfig{}, 3);
  sim.generateTown();
  SaboteurPolicy policy;
  sim.startRun(&policy);
  for (int i = 0; i < 6 && sim.state() != RunState::Ended; ++i) {
    while (sim.state() == RunState::Alive) sim.step();
    sim.resolveAfterlife();
  }
  CHECK(sim.world().runEnd == RunEnd::Extinction);
  CHECK(sim.world().soul(sim.playerSoul()).hasAchievement("Extinction"));
}

TEST_CASE(town_without_meddling_stays_alive_for_two_centuries) {
  Simulation sim(SimConfig{}, 6);
  sim.generateTown();
  sim.world().runState = RunState::Afterlife; // no player: the gap sim on its own
  int lo = 100000, hi = 0;
  for (int y = 0; y < 200; ++y) {
    sim.stepYears(1);
    lo = std::min(lo, sim.world().population());
    hi = std::max(hi, sim.world().population());
  }
  CHECK_MSG(lo >= 60, std::to_string(lo));
  CHECK_MSG(hi <= 400, std::to_string(hi));
  CHECK(!sim.world().extinct);
}

TEST_CASE(empty_houses_decay_and_kept_houses_last) {
  Simulation sim(SimConfig{}, 10);
  sim.generateTown();
  World& w = sim.world();
  w.runState = RunState::Afterlife;
  BuildingId empty = kNone, kept = kNone;
  for (const auto& b : w.buildings) {
    if (b.kind != BuildingKind::House) continue;
    if (b.occupant == kNone && empty == kNone) empty = b.id;
    if (b.occupant != kNone && kept == kNone) kept = b.id;
  }
  CHECK(empty != kNone && kept != kNone);
  // Nobody may move in: occupy the empty house's slot with a phantom household.
  const HouseholdId phantom = w.addHousehold("Phantom", kNone, 0);
  w.building(empty).occupant = phantom;
  w.household(phantom).dissolved = true;
  for (int y = 0; y < 30; ++y) {
    sim.stepYears(1);
    w.building(empty).occupant = phantom;
  }
  const BuildingStage st = sys::stageOf(w, w.building(empty));
  // A dissolved household doesn't maintain: the house rots.
  CHECK_MSG(st >= BuildingStage::Derelict, toString(st));
  if (w.building(kept).occupant != kNone && !w.household(w.building(kept).occupant).dissolved)
    CHECK(w.building(kept).condition >= 40);
}

TEST_CASE(eighty_year_gap_is_fast) {
  Simulation sim(SimConfig{}, 1);
  sim.generateTown();
  sim.world().runState = RunState::Afterlife;
  const auto t0 = std::chrono::steady_clock::now();
  sim.stepYears(80);
  const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
#if defined(__SANITIZE_ADDRESS__)
  (void)s; // sanitizer builds are ~50x slower; timing only means something in release
#else
  CHECK_MSG(s < 10.0, std::to_string(s) + " s"); // design budget is 30 s on target hardware
#endif
}

TEST_CASE(stories_can_be_wrong_and_heard) {
  Fixture f(17);
  f.makeAdult(Sex::Female, 30);
  World& w = f.w();
  const PersonId past = f.me().id;
  f.sim.player().die("Accident", false);
  CHECK(f.sim.resolveAfterlife());
  // Plant a story that contradicts the truth.
  PersonId teller = kNone;
  for (PersonId id : w.living)
    if (id != f.me().id) teller = id;
  Memory m;
  m.subject = past;
  m.impression = w.reputation(past) >= 0 ? -0.9 : 0.9;
  m.strength = 0.8;
  m.hops = 2;
  w.person(teller).memories.assign(1, m);
  const Story s = f.sim.player().hearStoryFrom(teller); // volunteered: you'd never heard of them
  CHECK(f.sim.player().hearStory(teller, past).exists);  // now you have, so you can ask
  CHECK(s.exists);
  CHECK(s.wrong);
  CHECK(w.soul(f.sim.playerSoul()).hasAchievement("Wrong About Me"));
}

TEST_CASE(your_own_mother_needs_death_in_childbirth) {
  Fixture f(23);
  f.makeAdult(Sex::Female, 28);
  PersonId dad = f.findSingle(Sex::Male, 20, 45);
  f.me().partner = dad;
  f.w().person(dad).partner = f.me().id;
  f.me().pregnancyDue = f.w().today + 5;
  f.me().pregnancyFather = dad;
  f.sim.player().die("Illness", false); // near term: the baby is delivered, but not "in childbirth"
  CHECK(f.w().rebirth.causalRule.empty());
}

TEST_CASE(your_own_mother_cannot_be_faked_by_the_cause_text) {
  Fixture f(23);
  f.makeAdult(Sex::Female, 28);
  PersonId dad = f.findSingle(Sex::Male, 20, 45);
  f.me().partner = dad;
  f.w().person(dad).partner = f.me().id;
  f.me().pregnancyDue = f.w().today + 10;
  f.me().pregnancyFather = dad;
  f.sim.player().die("Childbirth", false); // only the sim decides a death in childbirth
  CHECK(f.w().rebirth.causalRule.empty());
}

TEST_CASE(your_own_mother_holds_for_a_real_death_in_childbirth) {
  SimConfig cfg;
  cfg.population.maternalMortality = 1.0;
  Fixture f(23, cfg);
  f.makeAdult(Sex::Female, 28);
  PersonId dad = f.findSingle(Sex::Male, 20, 45);
  f.me().partner = dad;
  f.w().person(dad).partner = f.me().id;
  f.me().pregnancyDue = f.w().today + 1;
  f.me().pregnancyFather = dad;
  const PersonId mum = f.me().id;
  f.sim.stepDay();
  CHECK(f.w().person(mum).deathKind == DeathKind::Childbirth);
  CHECK(f.w().soul(f.sim.playerSoul()).lastCausalRule == "own_mother");
  CHECK(f.me().mother == mum);
}

TEST_CASE(taking_a_risk_has_a_seasons_cooldown_and_is_the_sims_call) {
  SimConfig cfg;
  cfg.health.plainRiskDanger = 0.0; // harmless
  Fixture f(5, cfg);
  f.makeAdult(Sex::Male, 20);
  PlayerApi& api = f.sim.player();
  CHECK(api.riskCooldownDaysLeft() == 0);
  CHECK(!api.takeRisk("Swam the quarry"));
  CHECK(api.riskCooldownDaysLeft() == cfg.health.riskCooldownDays);
  f.w().cfg.health.plainRiskDanger = 1.0;
  f.w().cfg.health.deathChanceAtFullDanger = 1.0;
  CHECK(!api.takeRisk("Swam the quarry")); // cooling down
  CHECK(!api.takeRisk("Swam the quarry", 1.0)); // either overload
  for (int d = 0; d < cfg.health.riskCooldownDays - 1; ++d) f.sim.stepDay();
  CHECK(api.riskCooldownDaysLeft() == 1);
  CHECK(!api.takeRisk("Swam the quarry"));
  CHECK(f.sim.player().alive());
  f.sim.stepDay();
  CHECK(api.riskCooldownDaysLeft() == 0);
  CHECK(api.takeRisk("Swam the quarry"));
  CHECK(!f.sim.player().alive());
}

TEST_CASE(orphans_are_taken_in) {
  Simulation sim(SimConfig{}, 31);
  sim.generateTown();
  World& w = sim.world();
  // Find a household of two parents and young children, then lose both parents.
  for (const auto& h : std::vector<Household>(w.households)) {
    std::vector<PersonId> adults, kids;
    for (PersonId m : h.members) (w.person(m).ageYears(w.today) >= 18 ? adults : kids).push_back(m);
    if (adults.size() != 2 || kids.empty()) continue;
    sys::kill(w, adults[0], "Accident");
    sys::kill(w, adults[1], "Accident");
    for (PersonId k : kids) {
      const HouseholdId hh = w.person(k).household;
      CHECK(hh != kNone);
      bool hasAdult = false;
      for (PersonId m : w.household(hh).members) hasAdult = hasAdult || w.person(m).ageYears(w.today) >= 18;
      CHECK(hasAdult);
    }
    return;
  }
  CHECK(false); // no suitable household found
}

// Picks the last candidate it is offered, so a test can tell choice from fate.
struct ChoosyAgent : TestAgent {
  std::vector<PersonId> offered;
  int chooseBirth(const World&, const std::vector<PersonId>& mothers) override {
    offered = mothers;
    return int(mothers.size()) - 1;
  }
};

TEST_CASE(meeting_every_omen_lets_you_choose_the_next_birth) {
  SimConfig cfg;
  cfg.rebirthChoice.omensPerLife = 1;
  cfg.rebirthChoice.omenPool = {{"vows", "married", 0, "Take vows before the whole town."}};
  Simulation sim(cfg, 44);
  sim.generateTown();
  ChoosyAgent agent;
  sim.startRun(&agent);
  World& w = sim.world();
  Soul& s = w.soul(sim.playerSoul());
  CHECK(s.omens.size() == 1);
  CHECK(s.almanac != kNone);
  // The Almanac is a public record anyone can read; it names the omen.
  CHECK(w.record(s.almanac).text.find("Take vows") != std::string::npos);
  // SIM-26: the town's record never names a reincarnation.
  CHECK(w.record(s.almanac).text.find("Signs for the year:") != std::string::npos);
  CHECK(w.record(s.almanac).text.find("came back") == std::string::npos);
  CHECK(!s.omens[0].readInAlmanac);
  const RecordId other = w.addRecord(RecordKind::Newspaper, kNone, kNone, kNone, "News", {});
  CHECK(sim.player().readRecord(other));
  CHECK(!s.omens[0].readInAlmanac); // only the Almanac itself counts
  CHECK(sim.player().readRecord(s.almanac));
  CHECK(s.omens[0].readInAlmanac);
  sim.player().self().married = true;
  sim.step();
  CHECK(s.omens[0].met);
  CHECK(s.rebirthChoiceUnlocked);
  sim.player().die("Accident", false);
  CHECK(w.rebirth.choiceUnlocked);
  CHECK(sim.resolveAfterlife());
  const Soul& after = w.soul(sim.playerSoul());
  CHECK(after.lastBirthChosen);
  CHECK(!agent.offered.empty());
  if (!agent.offered.empty()) CHECK(sim.player().self().mother == agent.offered.back());
}

TEST_CASE(first_life_omens_can_all_come_true_and_the_almanac_lasts) {
  for (uint64_t seed = 1; seed <= 12; ++seed) {
    Simulation sim(SimConfig{}, seed);
    sim.generateTown();
    TestAgent agent;
    sim.startRun(&agent);
    World& w = sim.world();
    const Soul& s = w.soul(sim.playerSoul());
    CHECK(int(s.omens.size()) == w.cfg.rebirthChoice.omensPerLife);
    for (const auto& o : s.omens) {
      const std::string& kind = w.cfg.rebirthChoice.omenPool[size_t(o.def)].kind;
      CHECK(kind.compare(0, 5, "past_") != 0 && kind != "home_again"); // no past life yet
    }
    CHECK(w.record(s.almanac).permanent);
  }
  // The Almanac outlasts a ruined town hall.
  Simulation sim(SimConfig{}, 3);
  sim.generateTown();
  TestAgent agent;
  sim.startRun(&agent);
  World& w = sim.world();
  const RecordId alm = w.soul(sim.playerSoul()).almanac;
  w.building(w.townHall).condition = 0;
  for (int i = 0; i < 60 * kWeeksPerYear && sim.player().alive(); ++i) sim.step();
  CHECK(!w.record(alm).destroyed);
  CHECK(w.record(alm).condition == 100.0);
}

TEST_CASE(without_the_omens_birth_is_fate) {
  Simulation sim(SimConfig{}, 44);
  sim.generateTown();
  ChoosyAgent agent;
  sim.startRun(&agent);
  sim.player().die("Accident", false);
  CHECK(sim.resolveAfterlife());
  CHECK(agent.offered.empty());
  CHECK(!sim.world().soul(sim.playerSoul()).lastBirthChosen);
}

TEST_CASE(medicine_and_frailty_change_how_long_you_live) {
  Fixture f(50);
  f.makeAdult(Sex::Female, 60);
  World& w = f.w();
  f.me().traits.frailty = 0.9;
  const double frail = sys::annualIllnessRisk(w, f.me());
  f.me().traits.frailty = 0.1;
  const double hardy = sys::annualIllnessRisk(w, f.me());
  CHECK(frail > hardy);
  f.me().medicineUntil = w.today - 1; // stopped
  const double off = sys::annualIllnessRisk(w, f.me());
  CHECK(f.sim.player().takeMedicine());
  const double on = sys::annualIllnessRisk(w, f.me());
  CHECK(on < off);
}

TEST_CASE(medicine_costs_an_action_and_money_and_cannot_be_stacked) {
  Fixture f(50);
  f.makeAdult(Sex::Female, 60);
  World& w = f.w();
  PlayerApi& api = f.sim.player();
  Household& hh = w.household(f.me().household);
  w.clinicOpen = true;
  hh.wealth = 1000;
  w.playerActionsUsed = 0;
  const int actions = api.actionsLeft();
  CHECK(api.medicineCost() == w.cfg.health.medicineCourseCost);
  CHECK(api.takeMedicine());
  CHECK(api.actionsLeft() == actions - 1);
  CHECK(hh.wealth == 1000 - w.cfg.health.medicineCourseCost);
  CHECK(f.me().medicineUntil == w.today + w.cfg.health.playerMedicineDays);
  CHECK(!api.takeMedicine()); // still on a course: nothing spent
  CHECK(api.actionsLeft() == actions - 1);
  f.me().medicineUntil = w.today + w.cfg.health.medicineRenewDays + 1;
  CHECK(!api.takeMedicine()); // one day too early to renew
  CHECK(hh.wealth == 1000 - w.cfg.health.medicineCourseCost);
  // Near the end of a course it can be renewed; dearer with the clinic shut.
  f.me().medicineUntil = w.today + w.cfg.health.medicineRenewDays;
  w.clinicOpen = false;
  const double before = hh.wealth;
  CHECK(api.takeMedicine());
  CHECK(hh.wealth == before - w.cfg.health.medicineCourseCost * w.cfg.health.noClinicMedicineCostFactor);
  // Can't pay, can't have it.
  f.me().medicineUntil = w.today - 1;
  hh.wealth = 1;
  w.playerActionsUsed = 0;
  CHECK(!api.takeMedicine());
  CHECK(hh.wealth == 1 && api.actionsLeft() == w.cfg.player.actionsPerWeek);
  // No actions left this week: refused, nothing taken.
  hh.wealth = 1000;
  w.playerActionsUsed = w.cfg.player.actionsPerWeek;
  CHECK(!api.takeMedicine());
  CHECK(hh.wealth == 1000);
  // A broken config never pays the player.
  w.playerActionsUsed = 0;
  w.cfg.health.medicineCourseCost = -50;
  CHECK(!api.takeMedicine());
  w.cfg.health.medicineCourseCost = std::numeric_limits<double>::quiet_NaN();
  CHECK(!api.takeMedicine());
  CHECK(hh.wealth == 1000);
}

TEST_CASE(feuds_can_turn_deadly_and_the_town_learns_who_did_it) {
  SimConfig cfg;
  cfg.health.violencePerEnemyPerYear = 52.0; // certain, for the test
  Simulation sim(cfg, 52);
  sim.generateTown();
  World& w = sim.world();
  w.runState = RunState::Afterlife;
  const PersonId a = w.living[2], b = w.living[30];
  w.person(a).birthDay = w.person(b).birthDay = w.today - yearsToDays(40);
  for (auto pr : {std::make_pair(a, b), std::make_pair(b, a)}) {
    w.touch(pr.first, pr.second).affinity = -0.95;
    w.touch(pr.first, pr.second).familiarity = 0.9;
  }
  w.feuds[World::pairKey(a, b)] = w.today;
  sys::weeklyViolence(w);
  const bool aDead = !w.person(a).alive(), bDead = !w.person(b).alive();
  CHECK(aDead != bDead);
  const PersonId victim = aDead ? a : b, killer = aDead ? b : a;
  CHECK(w.person(victim).killedBy == killer);
  CHECK(w.person(victim).causeOfDeath == "Killed by " + w.nameOf(killer));
  CHECK(w.person(victim).causeId == "killed_by"); // SIM-28: compared as an id
  bool known = false;
  for (const auto& f : w.facts) known = known || (f.kind == FactKind::Killing && f.actors[0] == killer);
  CHECK(known);
}

TEST_CASE(life_length_presets_set_the_real_time_pace) {
  SimConfig cfg;
  const double day12 = realSecondsPerSimDay(cfg, "Brisk");
  const double day24 = realSecondsPerSimDay(cfg, "Unhurried");
  const double fallback = realSecondsPerSimDay(cfg, "no such preset");
  CHECK(day24 > day12 * 1.99 && day24 < day12 * 2.01);
  CHECK(fallback == realSecondsPerSimDay(cfg, "Standard"));
  // A reference 80-year life at "Brisk" takes 12 real hours.
  const double hours = day12 * cfg.pacing.referenceLifeYears * kDaysPerYear / 3600.0;
  CHECK(hours > 11.99 && hours < 12.01);
  // SIM-05: at the demo pace the sim clock runs an 80-year life in 37.5 real minutes.
  const double demo = realSecondsPerSimDay(cfg, "Demo") * cfg.pacing.referenceLifeYears * kDaysPerYear / 60.0;
  CHECK(demo > 37.49 && demo < 37.51);
}

TEST_CASE(years_are_counted_from_the_founding_not_a_calendar) {
  Simulation sim(SimConfig{}, 1);
  sim.generateTown();
  CHECK(sim.world().yearLabel() == "Year 1");
  sim.world().runState = RunState::Afterlife;
  sim.stepYears(33);
  CHECK(sim.world().yearLabel() == "Year 34");
}

// ---- Narrative text banks and the life-event director ----------------------

namespace {

std::string readData(const char* name) {
  std::ifstream in(std::string(IH_SOURCE_DIR) + "/Data/Narrative/" + name);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

NarrativeSources realTextBanks() {
  NarrativeSources src;
  src.legacyTemplates = readData("legacy_templates.json");
  src.gossip = readData("gossip.json");
  src.simFallbacks = readData("sim_fallbacks.json");
  return src;
}

// One test event: any adult, fires once per life, a safe and a risky choice.
const char* kTestEvents = R"({
  "schema": "its-history/narrative/life_events@1",
  "events": [
    { "id": "test_offer", "stage": "Adult", "ageRange": [18, 120], "weight": 1, "cooldownYears": 99,
      "trigger": { "when": ["self.present"], "cast": { "other": "neighbor" } },
      "text": "{name} is offered a dare by {other}.",
      "effectsOnFire": { "familiarity": 0.3 },
      "choices": [
        { "id": "test_offer_safe", "label": "Say no", "resultText": "Sensible.", "effects": { "wealth": 100 },
          "setsFlag": "said_no" },
        { "id": "test_offer_risky", "label": "Climb the tower", "resultText": "Up you go.",
          "risk": { "cause": "Fall", "chancePerUse": 1.0 } } ] },
    { "id": "test_last_words", "stage": "Death", "ageRange": [0, 200], "weight": 1, "cooldownYears": 99,
      "text": "{name} has last words." } ]
})";

SimConfig everyWeekForThePlayer() {
  SimConfig cfg;
  cfg.narrative.playerEventChancePerWeek = 1.0;
  cfg.narrative.eventChancePerWeek = 0.0;
  return cfg;
}

} // namespace

TEST_CASE(text_banks_change_the_words_but_never_the_history) {
  auto run = [](bool withText) {
    Simulation sim(SimConfig{}, 31);
    std::string err;
    if (withText) CHECK(sim.loadNarrative(realTextBanks(), err));
    sim.generateTown();
    FamilyPolicy policy;
    sim.startRun(&policy);
    sim.stepYears(40);
    std::string deaths;
    for (const Record& r : sim.world().records)
      if (r.kind == RecordKind::DeathRecord) deaths += r.text;
    return std::make_pair(sim.stateHash(), deaths);
  };
  const auto plain = run(false), told = run(true);
  CHECK(plain.first == told.first);
  CHECK(!plain.second.empty());
  CHECK(plain.second != told.second); // the banks really were used
}

TEST_CASE(text_banks_never_name_a_suicide_method) {
  Fixture f(8);
  std::string err;
  CHECK(f.sim.loadNarrative(realTextBanks(), err));
  f.makeAdult(Sex::Male, 40);
  const PersonId me = f.me().id;
  f.sim.player().die("Drowning", true);
  World& w = f.w();
  auto lower = [](std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
  };
  int seen = 0;
  for (const Record& r : w.records)
    if (r.subject == me) {
      ++seen;
      CHECK(lower(r.text).find("drown") == std::string::npos);
    }
  for (const Fact& fact : w.facts)
    if (!fact.actors.empty() && fact.actors[0] == me && fact.kind == FactKind::Death) {
      ++seen;
      CHECK(lower(f.sim.gossipLine(fact.id)).find("drown") == std::string::npos);
    }
  CHECK(seen >= 2);
}

TEST_CASE(life_events_fire_apply_effects_and_honor_the_players_choice) {
  Fixture f(9, everyWeekForThePlayer());
  f.agent.wantChoice = "test_offer_safe";
  NarrativeSources src;
  src.lifeEvents = kTestEvents;
  std::string err;
  CHECK(f.sim.loadNarrative(src, err));
  CHECK(f.sim.lifeEventCount() == 2);
  CHECK(f.sim.lifeEventGaps().empty());
  f.makeAdult(Sex::Female, 30);
  World& w = f.w();
  std::vector<LifeEventReport> seen;
  w.onLifeEvent = [&](const LifeEventReport& r) {
    if (w.person(r.subject).soul == f.sim.playerSoul()) seen.push_back(r);
  };
  for (int d = 0; d < 7 * 20; ++d) f.sim.stepDay();
  CHECK(seen.size() == 1); // cooldown 99 years: once per life
  if (seen.size() != 1) return;
  CHECK(f.agent.offers == 1);
  CHECK(seen[0].choiceId == "test_offer_safe");
  CHECK(seen[0].text.find("{") == std::string::npos);
  CHECK(f.me().hasFlag("said_no"));
  CHECK(f.me().alive());
}

TEST_CASE(a_chosen_life_event_risk_is_rolled_by_the_sim_as_an_accident) {
  Fixture f(9, everyWeekForThePlayer());
  f.agent.wantChoice = "test_offer_risky";
  NarrativeSources src;
  src.lifeEvents = kTestEvents;
  std::string err;
  CHECK(f.sim.loadNarrative(src, err));
  f.makeAdult(Sex::Male, 30);
  const PersonId me = f.me().id;
  for (int d = 0; d < 7 * 10 && f.w().person(me).alive(); ++d) f.sim.stepDay();
  const Person& p = f.w().person(me);
  CHECK(!p.alive());
  CHECK(p.deathKind == DeathKind::Accident);
  CHECK(p.causeOfDeath == "Fall");
  CHECK(p.causeId == "fall");
}

// NAR-11: town.json landmarks the sim keeps (bar, church, drive-in, falls, ...).
TEST_CASE(landmarks_open_close_wear_and_answer_landmark_conditions) {
  SimConfig cfg = everyWeekForThePlayer();
  Fixture f(9, cfg);
  World& w = f.w();
  CHECK(w.landmarks.size() == cfg.town.landmarks.size());
  int bar = -1, falls = -1;
  for (size_t i = 0; i < w.landmarks.size(); ++i) {
    if (w.landmarks[i].name == "The Undertow") bar = int(i);
    if (w.landmarks[i].name == "The Falls") falls = int(i);
  }
  CHECK(bar >= 0 && falls >= 0);
  if (bar < 0 || falls < 0) return;
  NarrativeSources src;
  src.town = readData("town.json");
  src.lifeEvents = R"({ "schema": "its-history/narrative/life_events@1", "events": [
    { "id": "t_bar", "stage": "Adult", "ageRange": [18, 120], "cooldownYears": 0.01,
      "trigger": { "when": ["landmark(tavern).open", "landmark(the_falls).exists", "landmark(rivoli_drive_in).stage <= Worn"] },
      "text": "x" } ] })";
  std::string err;
  CHECK(f.sim.loadNarrative(src, err));
  CHECK(f.sim.lifeEventGaps().empty());
  f.makeAdult(Sex::Female, 30);
  int fired = 0;
  w.onLifeEvent = [&](const LifeEventReport& r) { fired += r.eventId == "t_bar"; };
  w.landmarks[size_t(bar)].open = false;
  for (int d = 0; d < 7 * 4; ++d) f.sim.stepDay();
  CHECK(fired == 0);
  w.landmarks[size_t(bar)].open = true;
  for (int d = 0; d < 7 * 4; ++d) f.sim.stepDay();
  CHECK(fired >= 2);

  // A founding town too small for a place opens without it, and says nothing.
  {
    SimConfig tiny;
    tiny.town.landmarks[size_t(bar)].minPopulationToOpen = 100000;
    Simulation s(tiny, 4);
    s.generateTown();
    CHECK(!s.world().landmarks[size_t(bar)].open);
    CHECK(s.world().landmarks[size_t(falls) + 1].open); // St. Agnes needs only a handful
  }
  // A town that shrinks below its bar closes it, with a fact; the falls never wear;
  // a kept-up place holds its condition while a closed one goes to ruin.
  Simulation small(SimConfig{}, 4);
  small.generateTown();
  CHECK(small.world().landmarks[size_t(bar)].open);
  small.world().cfg.town.landmarks[size_t(bar)].minPopulationToOpen = 100000;
  small.stepYears(40);
  World& sw = small.world();
  CHECK(!sw.landmarks[size_t(bar)].open);
  CHECK(sw.landmarks[size_t(falls)].condition == 100.0);
  CHECK(sw.landmarks[size_t(falls)].open);
  bool closedFact = false;
  for (const Fact& fact : sw.facts) closedFact = closedFact || fact.text == "The Undertow closed down";
  CHECK(closedFact);
  const Landmark& church = sw.landmarks[size_t(falls) + 1];
  CHECK(church.open && church.condition >= sw.cfg.buildings.maintainTarget - 5); // the treasury kept it up
  CHECK(church.condition < 100.0);
  CHECK(sys::landmarkStage(sw, sw.landmarks[size_t(bar)]) >= BuildingStage::Derelict);
  // The town grows back into it: rebuilt from the treasury, then open again.
  sw.landmarks[size_t(bar)].condition = 0.0;
  sw.cfg.town.landmarks[size_t(bar)].minPopulationToOpen = 0;
  sw.treasury = sw.cfg.economy.rebuildLandmarkCost + 1.0;
  small.stepYears(1);
  CHECK(sw.landmarks[size_t(bar)].open);
  CHECK(sw.landmarks[size_t(bar)].condition > 60.0);
  bool rebuilt = false;
  for (const Fact& fact : sw.facts) rebuilt = rebuilt || fact.text == "The Undertow was rebuilt";
  CHECK(rebuilt);
}

TEST_CASE(home_on_street_matches_house_addresses) {
  Fixture f(9, everyWeekForThePlayer());
  World& w = f.w();
  NarrativeSources src;
  src.town = readData("town.json");
  src.lifeEvents = R"({ "schema": "its-history/narrative/life_events@1", "events": [
    { "id": "t_street", "stage": "Adult", "ageRange": [18, 120], "cooldownYears": 0.01,
      "trigger": { "when": ["self.household.home on mill_road or river_street"] }, "text": "x" } ] })";
  std::string err;
  CHECK(f.sim.loadNarrative(src, err));
  CHECK(f.sim.lifeEventGaps().empty());
  f.makeAdult(Sex::Male, 30);
  const BuildingId home = w.household(f.me().household).home;
  CHECK(home != kNone);
  if (home == kNone) return;
  int fired = 0;
  w.onLifeEvent = [&](const LifeEventReport& r) { fired += r.eventId == "t_street"; };
  w.building(home).name = "14 Oak Avenue";
  for (int d = 0; d < 7 * 4; ++d) f.sim.stepDay();
  CHECK(fired == 0);
  w.building(home).name = "14 River Street";
  for (int d = 0; d < 7 * 4; ++d) f.sim.stepDay();
  CHECK(fired >= 2);
  // A street the sim names no houses on can't be asked about.
  NarrativeBank bank;
  CHECK(sys::loadLandmarks(bank, readData("town.json"), err));
  CHECK(sys::loadLifeEvents(bank, R"({ "schema": "its-history/narrative/life_events@1", "events": [
    { "id": "t_trail", "stage": "Adult", "trigger": { "when": ["self.household.home on falls_trail"] }, "text": "x" } ] })",
                            SimConfig{}, err));
  CHECK(bank.events.size() == 1 && !bank.events[0].live);
  // Other's street needs someone cast as other; the form also works after an "or".
  NarrativeBank bank2;
  CHECK(sys::loadLandmarks(bank2, readData("town.json"), err));
  CHECK(sys::loadLifeEvents(bank2, R"({ "schema": "its-history/narrative/life_events@1", "events": [
    { "id": "t_other_street", "stage": "Adult", "trigger": { "when": ["other.household.home on elm_street"] }, "text": "x" },
    { "id": "t_or_street", "stage": "Adult", "trigger": { "when": ["school.open or self.household.home on elm_street"] }, "text": "x" } ] })",
                            SimConfig{}, err));
  CHECK(bank2.events.size() == 2);
  if (bank2.events.size() != 2) return;
  CHECK(!bank2.events[0].live);
  CHECK(bank2.events[1].live);
}

TEST_CASE(the_new_neighbor_is_a_recent_arrival_next_door) {
  Fixture f(9, everyWeekForThePlayer());
  World& w = f.w();
  NarrativeSources src;
  src.lifeEvents = R"({ "schema": "its-history/narrative/life_events@1", "events": [
    { "id": "t_nb", "stage": "Adult", "ageRange": [18, 120], "cooldownYears": 0.01,
      "trigger": { "when": ["fact.MovedIn of other within 60 days"], "cast": { "other": "the new neighbor" } },
      "text": "x" },
    { "id": "t_nd", "stage": "Adult", "ageRange": [18, 120], "cooldownYears": 0.01,
      "trigger": { "when": ["fact.MovedIn next door within 60 days"] }, "text": "x" } ] })";
  std::string err;
  CHECK(f.sim.loadNarrative(src, err));
  CHECK(f.sim.lifeEventGaps().empty());
  f.makeAdult(Sex::Female, 30);
  const BuildingId home = w.household(f.me().household).home;
  HouseholdId them = kNone;
  for (const Household& h : w.households)
    if (!h.dissolved && h.home != kNone && h.id != f.me().household && h.members.size() >= 1) {
      bool grown = false;
      for (PersonId m : h.members) grown = grown || w.person(m).ageYears(w.today) >= 18;
      if (grown) {
        them = h.id;
        break;
      }
    }
  CHECK(home != kNone && them != kNone);
  if (home == kNone || them == kNone) return;
  w.building(home).name = "10 Testing Lane";
  w.building(w.household(them).home).name = "40 Testing Lane"; // same street, too far along
  w.addFact(FactKind::MovedIn, 0.3, "They moved in", w.household(them).members);
  const BuildingId nextHome = w.household(them).home;
  std::vector<PersonId> others;
  int nextDoor = 0;
  w.onLifeEvent = [&](const LifeEventReport& r) {
    if (r.eventId == "t_nb") others.push_back(r.other);
    nextDoor += r.eventId == "t_nd";
  };
  for (int d = 0; d < 7 * 3; ++d) f.sim.stepDay();
  CHECK(others.empty());
  CHECK(nextDoor == 0);
  w.building(w.household(them).home).name = "12 Testing Lane";
  for (int d = 0; d < 7 * 3; ++d) f.sim.stepDay();
  CHECK(!others.empty());
  CHECK(nextDoor > 0);
  for (PersonId o : others) {
    // Someone living at the house next door (a made-up street: no real house is near).
    CHECK(o != kNone && w.person(o).household != kNone && w.household(w.person(o).household).home == nextHome);
    CHECK(w.person(o).ageYears(w.today) >= 18);
  }
  // Past the window nobody is new any more.
  for (int d = 0; d < 70; ++d) f.sim.stepDay();
  others.clear();
  nextDoor = 0;
  for (int d = 0; d < 7 * 3; ++d) f.sim.stepDay();
  CHECK(others.empty());
  CHECK(nextDoor == 0);
}

// opinion(mother->father) names no "other": "mother->" only ends in "other->".
TEST_CASE(opinion_roles_are_compared_whole_not_by_substring) {
  const char* events = R"({
  "schema": "its-history/narrative/life_events@1",
  "events": [
    { "id": "t_parents", "stage": "Child", "ageRange": [3, 12],
      "trigger": { "when": ["opinion(mother->father).affinity < 0.1"] }, "text": "x" },
    { "id": "t_other_uncast", "stage": "Child", "ageRange": [3, 12],
      "trigger": { "when": ["opinion(other->self).affinity < 0"] }, "text": "x" },
    { "id": "t_self_other_uncast", "stage": "Child", "ageRange": [3, 12],
      "trigger": { "when": ["opinion(self->other).affinity < 0"] }, "text": "x" } ]
})";
  NarrativeBank bank;
  std::string err;
  CHECK(sys::loadLifeEvents(bank, events, SimConfig{}, err));
  CHECK(bank.events.size() == 3);
  if (bank.events.size() != 3) return;
  CHECK(bank.events[0].live);
  CHECK(bank.events[0].notLiveWhy.empty());
  CHECK(!bank.events[1].live);
  CHECK(!bank.events[2].live);
  CHECK(bank.events[2].notLiveWhy == "conditions on other, but no cast for other");
}

// NAR-11 / QA-18: a dead letter's moment fires when the letter arrives, never weekly.
TEST_CASE(a_dead_letter_moment_fires_on_delivery_with_the_archivist) {
  Fixture f(9, everyWeekForThePlayer());
  World& w = f.w();
  NarrativeSources src;
  src.lifeEvents = R"({ "schema": "its-history/narrative/life_events@1", "events": [
    { "id": "t_letter", "stage": "Adult", "ageRange": [2, 105], "cooldownYears": 0,
      "trigger": { "when": ["record.kind == DeadLetter", "record.addressedSoul == soul", "today >= record.deliverOn"],
                   "cast": { "other": "the archivist" } }, "text": "{other} hands {first} an envelope." } ] })";
  std::string err;
  CHECK(f.sim.loadNarrative(src, err));
  CHECK(f.sim.lifeEventGaps().empty());
  f.makeAdult(Sex::Female, 30);
  std::vector<LifeEventReport> seen;
  w.onLifeEvent = [&](const LifeEventReport& r) {
    if (r.eventId == "t_letter") seen.push_back(r);
  };
  PersonId author = kNone;
  for (PersonId id : w.living)
    if (id != f.me().id) author = id;
  const RecordId letter = w.addRecord(RecordKind::DeadLetter, author, author, w.townHall, "Dear me", {});
  w.records[size_t(letter)].addressedSoul = f.sim.playerSoul();
  w.records[size_t(letter)].deliverOn = w.today + 21;
  for (int d = 0; d < 14; ++d) f.sim.stepDay();
  CHECK(seen.empty()); // weekly rolls never pick it: no record in hand
  for (int d = 0; d < 21; ++d) f.sim.stepDay();
  CHECK(w.records[size_t(letter)].delivered);
  CHECK(seen.size() == 1);
  if (seen.size() == 1) {
    CHECK(seen[0].other != kNone && seen[0].other != f.me().id);
    CHECK(seen[0].text.find("{") == std::string::npos);
  }
  for (int d = 0; d < 28; ++d) f.sim.stepDay();
  CHECK(seen.size() == 1);
}

BuildingId homeOfForTest(const World& w, PersonId id) {
  return w.person(id).household != kNone ? w.household(w.person(id).household).home : kNone;
}

// Past-life finds and Narrative's heir scenes: a fake past self made by hand.
TEST_CASE(past_life_conditions_and_casts_read_the_last_life) {
  Fixture f(9, everyWeekForThePlayer());
  World& w = f.w();
  f.makeAdult(Sex::Male, 30);
  const SoulId soul = f.sim.playerSoul();
  const PersonId me = f.me().id;
  PersonId prev = kNone, teller = kNone;
  for (PersonId id : w.living) {
    if (id == me || w.person(id).household == f.me().household) continue;
    if (prev == kNone) prev = id;
    else if (teller == kNone && w.person(id).ageYears(w.today) >= 18) teller = id;
  }
  CHECK(prev != kNone && teller != kNone);
  if (prev == kNone || teller == kNone) return;
  w.person(prev).soul = soul;
  w.soul(soul).incarnations.insert(w.soul(soul).incarnations.begin(), prev);
  w.soul(soul).lastCausalRule = "your_own_heir";
  // The teller remembers your last life the opposite way to how the town does.
  const double truth = w.reputation(prev);
  for (Memory& m : w.person(teller).memories)
    if (m.subject == prev) m.subject = kNone;
  Memory m;
  m.subject = prev;
  m.impression = truth >= 0 ? -0.9 : 0.9;
  m.strength = 1.0;
  w.person(teller).memories.push_back(m);
  w.person(prev).will.push_back(WillClause{"to_enemy_nothing", teller, kNone});
  w.person(prev).willRecord = w.addRecord(RecordKind::Will, prev, prev, w.townHall, "Will", {});

  NarrativeSources src;
  src.lifeEvents = R"J({ "schema": "its-history/narrative/life_events@1", "events": [
    { "id": "t_story", "stage": "Adult", "ageRange": [8, 105], "cooldownYears": 0.01,
      "trigger": { "when": ["soul.lives >= 2", "other.memoryOf(soul.previous).wrong",
                            "soul.lastCausalRule == your_own_heir", "soul.previous.will.legible",
                            "soul.previous.will.has(to_enemy_nothing, other)"],
                   "cast": { "teller": "an NPC holding a memory of a past incarnation", "other": "the teller" } },
      "text": "{teller} tells it wrong." },
    { "id": "t_wrong_rule", "stage": "Adult", "ageRange": [8, 105], "cooldownYears": 0.01,
      "trigger": { "when": ["soul.lastCausalRule == own_father"] }, "text": "x" },
    { "id": "t_uncast_will", "stage": "Adult", "trigger": { "when": ["soul.previous.will.has(keepsake, other)"] }, "text": "x" } ] })J";
  std::string err;
  CHECK(f.sim.loadNarrative(src, err));
  const auto gaps = f.sim.lifeEventGaps();
  CHECK(gaps.size() == 1); // only the will clause about an uncast other
  std::vector<LifeEventReport> seen;
  int wrongRule = 0;
  w.onLifeEvent = [&](const LifeEventReport& r) {
    if (r.eventId == "t_story") seen.push_back(r);
    wrongRule += r.eventId == "t_wrong_rule";
  };
  for (int d = 0; d < 7 * 6; ++d) f.sim.stepDay();
  CHECK(!seen.empty());
  for (const auto& r : seen) {
    CHECK(r.other == teller);
    CHECK(r.text.find("{") == std::string::npos);
  }
  CHECK(wrongRule == 0);

  // The old house (someone else lives there now) and a legible stone.
  const BuildingId old = w.household(w.person(teller).household).home;
  CHECK(old != kNone);
  if (old == kNone) return;
  w.soul(soul).homes.push_back(HomeRef{old, w.building(old).generation, prev});
  w.addRecord(RecordKind::Headstone, prev, prev, w.cemetery, "Here lies", {});
  Simulation& sim = f.sim;
  src.lifeEvents = R"({ "schema": "its-history/narrative/life_events@1", "events": [
    { "id": "t_house", "stage": "Adult", "ageRange": [8, 105], "cooldownYears": 0.01,
      "trigger": { "when": ["soul.homes.standingElsewhere >= 1", "soul.pastHeadstones.legible >= 1"],
                   "cast": { "other": "the current occupant" } }, "text": "x" } ] })";
  CHECK(sim.loadNarrative(src, err));
  CHECK(sim.lifeEventGaps().empty());
  std::vector<PersonId> occupants;
  w.onLifeEvent = [&](const LifeEventReport& r) {
    if (r.eventId == "t_house") occupants.push_back(r.other);
  };
  for (int d = 0; d < 7 * 4; ++d) sim.stepDay();
  CHECK(!occupants.empty());
  for (PersonId o : occupants) CHECK(o != kNone && homeOfForTest(w, o) == old);
}

TEST_CASE(death_stage_life_events_skip_a_suicide) {
  auto lastWords = [](bool bySuicide) {
    Fixture f(10);
    NarrativeSources src;
    src.lifeEvents = kTestEvents;
    std::string err;
    CHECK(f.sim.loadNarrative(src, err));
    f.makeAdult(Sex::Female, 50);
    int fired = 0;
    f.w().onLifeEvent = [&](const LifeEventReport& r) { fired += r.eventId == "test_last_words"; };
    f.sim.player().die("Fall", bySuicide);
    return fired;
  };
  CHECK(lastWords(false) == 1);
  CHECK(lastWords(true) == 0);
}

// ---- Likeness hook (the game layer plugs the character library in) ---------

TEST_CASE(newborns_are_said_to_have_an_ancestors_face_when_the_hook_says_so) {
  SimConfig cfg;
  cfg.likeness.birthRemarkChance = 1.0;
  Simulation sim(cfg, 12);
  sim.generateTown();
  FamilyPolicy policy;
  sim.startRun(&policy);
  World& w = sim.world();
  int asked = 0;
  w.likeness = [&](PersonId, PersonId, std::vector<std::string>& f) {
    ++asked;
    f = {"eyes", "jaw"};
  };
  sim.stepYears(60);
  CHECK(asked > 0);
  int remarks = 0;
  for (const Fact& f : w.facts) {
    if (f.kind != FactKind::Resemblance) continue;
    ++remarks;
    CHECK(f.actors.size() == 2);
    // The face belongs to a grandparent or great-grandparent, never a parent.
    const Person& baby = w.person(f.actors[0]);
    CHECK(f.actors[1] != baby.mother && f.actors[1] != baby.father);
    CHECK(f.text.find("grand") != std::string::npos);
    CHECK(f.text.find("eyes and jaw") != std::string::npos);
  }
  CHECK(remarks > 0);
}

TEST_CASE(someone_who_knew_a_past_self_can_recognize_the_face) {
  SimConfig cfg;
  cfg.likeness.recognitionChancePerYear = 1.0;
  Fixture f(17, cfg);
  f.makeAdult(Sex::Female, 30);
  World& w = f.w();
  const PersonId past = f.me().id;
  f.sim.player().die("Accident", false);
  CHECK(f.sim.resolveAfterlife());
  f.makeAdult(Sex::Male, 20);
  const PersonId me = f.me().id;
  PersonId friendOfOld = kNone;
  for (PersonId id : w.living)
    if (id != me) friendOfOld = id;
  Memory m;
  m.subject = past;
  m.impression = 0.6;
  m.strength = 0.8;
  w.person(friendOfOld).memories.assign(1, m);
  w.touch(friendOfOld, me).familiarity = 0.5;

  sys::yearlyRecognition(w); // no hook: nobody sees anything
  CHECK(f.me().recognizedBy.empty());

  w.likeness = [&](PersonId a, PersonId b, std::vector<std::string>& out) {
    if ((a == me && b == past) || (a == past && b == me)) out = {"eyes", "mouth"};
  };
  const double uncanny0 = f.me().uncanny;
  const size_t facts0 = w.facts.size();
  sys::yearlyRecognition(w);
  CHECK(f.me().recognizedBy.size() == 1);
  CHECK(f.me().recognizedBy[0] == friendOfOld);
  CHECK(f.me().uncanny > uncanny0);
  CHECK(w.facts.size() > facts0);
  CHECK(w.facts[facts0].kind == FactKind::Resemblance);
  sys::yearlyRecognition(w); // each person says it once
  CHECK(f.me().recognizedBy.size() == 1);
}

// ---- Checker follow-ups ------------------------------------------------------

namespace {
const char* kMoreEvents = R"({
  "schema": "its-history/narrative/life_events@1",
  "events": [
    { "id": "test_stone", "stage": "Adult", "ageRange": [18, 120], "weight": 1, "cooldownYears": 99,
      "text": "The stonecutter needs words.",
      "choices": [ { "id": "test_stone_back", "label": "BACK SOON",
        "effects": { "record": { "recordKind": "Headstone", "template": "{name}. BACK SOON." } } } ] },
    { "id": "test_date", "stage": "Adult", "ageRange": [18, 120], "weight": 1, "cooldownYears": 0,
      "trigger": { "cast": { "other": "a single adult you like" } },
      "text": "{name} asks {other} to the lantern walk." } ]
})";
} // namespace

TEST_CASE(a_chosen_epitaph_is_carved_on_the_stone) {
  Fixture f(9, everyWeekForThePlayer());
  f.agent.wantChoice = "test_stone_back";
  NarrativeSources src;
  src.lifeEvents = kMoreEvents;
  std::string err;
  CHECK(f.sim.loadNarrative(src, err));
  f.makeAdult(Sex::Female, 60);
  const PersonId me = f.me().id;
  for (int d = 0; d < 7 * 30 && f.me().epitaph.empty(); ++d) f.sim.stepDay();
  CHECK(f.w().person(me).epitaph.find("BACK SOON.") != std::string::npos);
  f.sim.player().die("Heart failure", false);
  bool carved = false;
  for (const Record& r : f.w().records)
    if (r.kind == RecordKind::Headstone && r.subject == me) carved = r.text.find("BACK SOON.") != std::string::npos;
  CHECK(carved); // paid for in life: the stone is guaranteed
}

TEST_CASE(a_date_is_never_offered_to_the_married_or_to_kin) {
  SimConfig cfg;
  cfg.narrative.eventChancePerWeek = 0.5;
  Simulation sim(cfg, 21);
  NarrativeSources src;
  src.lifeEvents = kMoreEvents;
  std::string err;
  CHECK(sim.loadNarrative(src, err));
  sim.generateTown();
  FamilyPolicy policy;
  sim.startRun(&policy);
  World& w = sim.world();
  int dates = 0, bad = 0;
  w.onLifeEvent = [&](const LifeEventReport& r) {
    if (r.eventId != "test_date") return;
    ++dates;
    const Person& a = w.person(r.subject);
    const Person& b = w.person(r.other);
    const bool kin = a.mother == r.other || a.father == r.other || b.mother == r.subject || b.father == r.subject ||
                     (a.mother != kNone && a.mother == b.mother);
    if (a.partner != kNone || b.partner != kNone || kin) ++bad;
  };
  sim.stepYears(30);
  CHECK(dates > 0);
  CHECK(bad == 0);
}

TEST_CASE(a_past_self_in_your_own_family_is_not_a_recognition) {
  SimConfig cfg;
  cfg.likeness.recognitionChancePerYear = 1.0;
  Fixture f(17, cfg);
  f.makeAdult(Sex::Male, 30);
  World& w = f.w();
  const PersonId past = f.me().id;
  f.sim.player().die("Accident", false);
  CHECK(f.sim.resolveAfterlife());
  f.makeAdult(Sex::Male, 20);
  const PersonId me = f.me().id;
  f.me().father = past; // Your Own Father: of course you have his face
  PersonId friendOfOld = kNone;
  for (PersonId id : w.living)
    if (id != me) friendOfOld = id;
  Memory m;
  m.subject = past;
  m.strength = 0.8;
  w.person(friendOfOld).memories.assign(1, m);
  w.touch(friendOfOld, me).familiarity = 0.5;
  w.likeness = [](PersonId, PersonId, std::vector<std::string>& out) { out = {"eyes", "mouth"}; };
  sys::yearlyRecognition(w);
  CHECK(f.me().recognizedBy.empty());
}

TEST_CASE(deeply_nested_json_is_rejected_not_a_crash) {
  Simulation sim(SimConfig{}, 1);
  NarrativeSources src;
  src.gossip = "{\"schema\":\"its-history/narrative/gossip@1\",\"x\":" + std::string(100000, '[');
  std::string err;
  CHECK(!sim.loadNarrative(src, err));
  CHECK(!err.empty());
}

// ---- Save and load (SIM-03) ---------------------------------------------------

namespace {
// No memory of its own, so a loaded game gets an identical player.
struct StatelessPlayer : PlayerAgent {
  bool acceptsBond(const World&, const Person&, const Person&) override { return true; }
  bool wantsChild(const World&, const Person&) override { return true; }
};

void fakeFaces(PersonId a, PersonId b, std::vector<std::string>& out) {
  // Pure function of the two ids, like the real library is of their genomes.
  if ((uint32_t(a) * 2654435761u ^ uint32_t(b) * 40503u) % 7 == 0) out = {"eyes", "chin"};
}

NarrativeSources allNarrative() {
  NarrativeSources src = realTextBanks();
  src.lifeEvents = readData("life_events.json");
  return src;
}
} // namespace

TEST_CASE(a_loaded_game_continues_bit_for_bit) {
  StatelessPlayer player;
  std::string err;
  Simulation a(SimConfig{}, 77);
  CHECK(a.loadNarrative(allNarrative(), err));
  a.world().likeness = fakeFaces;
  a.generateTown();
  a.startRun(&player);
  a.stepYears(35);
  const std::string snapshot = a.save();
  CHECK(snapshot.size() > 1000);

  // A different seed and an empty town: everything must come from the file.
  Simulation b(SimConfig{}, 1);
  CHECK(b.loadNarrative(allNarrative(), err));
  b.world().likeness = fakeFaces;
  b.setAgent(&player);
  CHECK(b.load(snapshot, err));
  CHECK(b.save() == snapshot); // the round trip is exact
  CHECK(b.stateHash() == a.stateHash());

  a.stepYears(40);
  b.stepYears(40);
  CHECK(a.stateHash() == b.stateHash());
  CHECK(a.save() == b.save()); // every field, not just what the hash samples
  CHECK(b.world().agent == &player);
}

TEST_CASE(a_broken_save_is_refused_and_changes_nothing) {
  Simulation a(SimConfig{}, 5);
  a.generateTown();
  StatelessPlayer player;
  a.startRun(&player);
  a.stepYears(10);
  const std::string good = a.save();
  const uint64_t before = a.stateHash();
  std::string err;
  // Every truncation fails cleanly.
  for (size_t cut = 0; cut < good.size(); cut += 1 + good.size() / 300) {
    err.clear();
    CHECK(!a.load(good.substr(0, cut), err));
    CHECK(!err.empty());
  }
  CHECK(!a.load(good + "x", err));
  std::string wrongVersion = good;
  wrongVersion[6] = char(99);
  CHECK(!a.load(wrongVersion, err));
  CHECK(err.find("not supported") != std::string::npos);
  // Flipped bytes either load (a changed number) or are refused, never crash.
  Rng r(3);
  for (int i = 0; i < 200; ++i) {
    std::string bad = good;
    bad[size_t(r.range(10, int(bad.size()) - 1))] ^= char(1 << r.range(0, 7));
    Simulation c(SimConfig{}, 5);
    if (c.load(bad, err)) c.stepYears(1); // a loaded file must also run
  }
  CHECK(a.stateHash() == before);
  CHECK(a.load(good, err));
}

TEST_CASE(loading_keeps_the_world_object_and_its_hooks) {
  StatelessPlayer player;
  Simulation a(SimConfig{}, 6);
  a.generateTown();
  a.startRun(&player);
  a.stepYears(8);
  const std::string snap = a.save();
  Simulation b(SimConfig{}, 2);
  b.generateTown();
  b.startRun(&player);
  World* before = &b.world();
  int asked = 0;
  // A hook that holds the world by reference, like the likeness adapter does.
  b.world().likeness = [&b, before, &asked](PersonId x, PersonId y, std::vector<std::string>&) {
    CHECK(&b.world() == before);
    if (x >= 0 && y >= 0 && size_t(x) < before->people.size()) ++asked;
  };
  std::string err;
  CHECK(b.load(snap, err));
  CHECK(&b.world() == before);
  CHECK(b.world().likeness != nullptr);
  b.stepYears(10);
  CHECK(asked > 0);
}

TEST_CASE(a_save_with_impossible_ids_is_refused) {
  StatelessPlayer player;
  Simulation a(SimConfig{}, 5);
  a.generateTown();
  a.startRun(&player);
  a.stepYears(5);
  World& w = a.world();
  const PersonId someone = w.living.front();
  w.feuds[World::pairKey(someone, PersonId(w.people.size()) + 7)] = w.today;
  std::string err;
  Simulation b(SimConfig{}, 1);
  CHECK(!b.load(a.save(), err));
  w.feuds.clear();
  w.person(someone).children.push_back(kNone);
  CHECK(!b.load(a.save(), err));
  w.person(someone).children.pop_back();
  w.person(someone).birthDay = -2000000000;
  CHECK(!b.load(a.save(), err));
}

// ---- Gameplay levers (SIM-10..13) ----------------------------------------------

namespace {
// Give the player a job directly (the yearly job market is slow and full).
void hirePlayer(Fixture& f) {
  f.me().education = 0.7;
  for (const Building& b : f.w().buildings)
    if (b.kind == BuildingKind::Workplace && b.open) {
      f.me().workplace = b.id;
      return;
    }
}
} // namespace

TEST_CASE(dare_danger_sets_a_small_shown_chance) {
  Fixture f(9);
  f.makeAdult(Sex::Male, 20);
  PlayerApi& api = f.sim.player();
  CHECK(api.riskDeathChance(0.0) == 0.0);
  CHECK(std::fabs(api.riskDeathChance(1.0) - 0.25) < 1e-12);
  CHECK(api.riskDeathChance(0.2) < 0.003); // a low dare is rarely fatal
  CHECK(api.riskDeathChance(2.0) == api.riskDeathChance(1.0)); // clamped
  // Harmless dares never kill; a second dare inside the cooldown is refused.
  CHECK(!api.takeRisk("Jump the creek", 0.0));
  CHECK(!api.takeRisk("Jump the creek", 1.0));
  CHECK(f.me().alive());
}

TEST_CASE(lifestyle_scales_illness_between_worst_and_best) {
  Fixture f(9);
  f.makeAdult(Sex::Female, 50);
  World& w = f.w();
  PlayerApi& api = f.sim.player();
  const double base = sys::annualIllnessRisk(w, f.me());
  api.setLifestyle(0.5);
  CHECK(sys::annualIllnessRisk(w, f.me()) == base); // neutral is exactly neutral
  api.setLifestyle(1.0);
  CHECK(std::fabs(sys::annualIllnessRisk(w, f.me()) - base * w.cfg.health.lifestyleBest) < 1e-12);
  api.setLifestyle(-5.0); // clamped to 0
  CHECK(std::fabs(sys::annualIllnessRisk(w, f.me()) - base * w.cfg.health.lifestyleWorst) < 1e-12);
}

TEST_CASE(work_performance_drives_promotions_and_firings) {
  // Follows one working life for `years`; tries seeds until that life lasts.
  auto careerAfter = [](double perf, int years, bool& fired) {
    for (uint64_t seed = 13; seed < 40; ++seed) {
      Fixture f(seed);
      f.makeAdult(Sex::Male, 25);
      hirePlayer(f);
      f.sim.player().setWorkPerformance(perf);
      const PersonId me = f.me().id;
      fired = false;
      int level = 0;
      for (int y = 0; y < years && f.w().person(me).alive(); ++y) {
        f.sim.stepYears(1);
        const Person& p = f.w().person(me);
        fired = fired || p.jobBarredUntil != kNone;
        if (p.alive()) level = sys::careerLevelOf(f.w(), p);
      }
      if (f.w().person(me).alive()) return level;
    }
    return -1;
  };
  bool fired = false;
  CHECK(careerAfter(1.0, 15, fired) >= 3);
  CHECK(!fired);
  careerAfter(0.0, 15, fired);
  CHECK(fired);
}

TEST_CASE(quitting_a_job_bars_work_for_a_season) {
  Fixture f(13);
  f.makeAdult(Sex::Male, 25);
  hirePlayer(f);
  CHECK(f.me().workplace != kNone);
  f.w().playerActionsUsed = 0;
  CHECK(f.sim.player().quitJob());
  CHECK(f.me().workplace == kNone);
  CHECK(f.sim.player().careerLevel() == 0);
  CHECK(f.me().jobBarredUntil == f.w().today + f.w().cfg.career.jobBarDays);
  CHECK(!f.sim.player().quitJob()); // nothing left to quit
}

TEST_CASE(the_player_sees_their_unborn_children) {
  Fixture f(31);
  PersonId mother = kNone;
  setUpPregnancy(f, 40, mother);
  const auto kids = f.sim.player().unbornChildren();
  CHECK(kids.size() == 1);
  if (kids.empty()) return;
  CHECK(kids[0].mother == mother);
  CHECK(kids[0].father == f.me().id);
  CHECK(kids[0].dueDay == f.w().today + 40);
}

TEST_CASE(education_effort_is_clamped) {
  Fixture f(9);
  f.makeAdult(Sex::Male, 10);
  f.sim.player().setEducationEffort(10.0);
  CHECK(f.me().educationEffort == f.w().cfg.career.educationEffortMax);
  f.sim.player().setEducationEffort(0.0);
  CHECK(f.me().educationEffort == f.w().cfg.career.educationEffortMin);
}

// ---- QA-01..04: player verbs hold against bad input ---------------------------

TEST_CASE(player_verbs_refuse_any_negative_id) {
  Fixture f(9);
  f.makeAdult(Sex::Male, 30);
  PlayerApi& api = f.sim.player();
  for (PersonId bad : {PersonId(-2), PersonId(-1000), PersonId(-2147483647)}) {
    CHECK(!api.befriend(bad));
    CHECK(!api.insult(bad));
    CHECK(!api.flirt(bad));
    CHECK(!api.sabotage(bad, f.w().living[0]));
    CHECK(!api.tellFact(bad, 0));
  }
}

TEST_CASE(a_slip_counts_each_witness_once_and_costs_an_action) {
  Fixture f(9);
  f.makeAdult(Sex::Male, 30);
  const PersonId witness = f.findSingle(Sex::Female, 20, 60);
  const FactId secret = f.w().addFact(FactKind::Town, 0.9, "A secret", {f.me().id, witness});
  f.w().witness(secret);
  f.sim.player().die("Accident", false);
  CHECK(f.sim.resolveAfterlife());
  f.makeAdult(Sex::Female, 20);
  PlayerApi& api = f.sim.player();
  const PersonId v = f.w().living[0] == f.me().id ? f.w().living[1] : f.w().living[0];
  const int before = api.actionsLeft();
  const double u0 = f.me().uncanny;
  CHECK(api.actOnPastLife(secret, std::vector<PersonId>(10, v)));
  CHECK(f.me().uncanny - u0 < f.w().cfg.knowledge.slipWitnessSuspicion * 1.5); // one witness, once
  CHECK(api.actionsLeft() == before - 1);
  while (api.actionsLeft() > 0) api.actOnPastLife(secret, {v});
  CHECK(!api.actOnPastLife(secret, {v})); // out of actions this week
  CHECK(!f.w().soul(f.sim.playerSoul()).hasAchievement("Old Soul"));
}

TEST_CASE(a_dead_letter_year_is_clamped) {
  Fixture f(9);
  f.makeAdult(Sex::Male, 30);
  World& w = f.w();
  const RecordId far = f.sim.player().writeDeadLetter("hello", 2147483000);
  CHECK(far != kNone);
  CHECK(w.record(far).deliverOn == w.cfg.knowledge.deadLetterMaxYears * kDaysPerYear);
  f.w().playerActionsUsed = 0;
  const RecordId past = f.sim.player().writeDeadLetter("hello", -2147483000);
  CHECK(past != kNone);
  CHECK(w.record(past).deliverOn == 0);
}

TEST_CASE(nan_inputs_to_the_levers_count_as_neutral) {
  Fixture f(9);
  f.makeAdult(Sex::Female, 30);
  PlayerApi& api = f.sim.player();
  const double nan = std::numeric_limits<double>::quiet_NaN();
  api.setLifestyle(nan);
  api.setEducationEffort(nan);
  api.setWorkPerformance(nan);
  CHECK(f.me().lifestyle == 0.5);
  CHECK(f.me().educationEffort == 1.0);
  CHECK(f.me().workPerformance < 0.0);
  CHECK(api.riskDeathChance(nan) == 0.0);
  CHECK(!api.takeRisk("Nothing", nan));
}

TEST_CASE(build_mode_plans_live_in_the_save_and_spending_is_guarded) {
  Fixture f(9);
  f.makeAdult(Sex::Female, 30);
  World& w = f.w();
  const BuildingId home = w.households[size_t(f.me().household)].home;
  CHECK(home != kNone);
  CHECK(f.sim.buildingPlanText(home).empty());
  f.sim.setBuildingPlanText(home, "plan v1\nroom 0 0");
  f.sim.setBuildingPlanText(BuildingId(w.buildings.size()), "ignored");
  f.sim.setBuildingPlanText(-1, "ignored");
  CHECK(f.sim.buildingPlanText(home) == "plan v1\nroom 0 0");
  CHECK(f.sim.buildingPlanText(-5).empty());
  CHECK(f.sim.buildingPlanText(BuildingId(w.buildings.size())).empty());
  // Spending: only what the household has; refunds come back; nonsense is refused.
  PlayerApi& api = f.sim.player();
  double& wealth = w.households[size_t(f.me().household)].wealth;
  wealth = 100.0;
  CHECK(api.spendOnBuilding(60.0));
  CHECK(wealth == 40.0);
  CHECK(!api.spendOnBuilding(60.0));
  CHECK(wealth == 40.0);
  CHECK(api.spendOnBuilding(-15.0));
  CHECK(wealth == 55.0);
  CHECK(!api.spendOnBuilding(std::numeric_limits<double>::quiet_NaN()));
  CHECK(!api.spendOnBuilding(std::numeric_limits<double>::infinity()));
  CHECK(wealth == 55.0);
  CHECK(api.spendOnBuilding(-1e308));
  CHECK(!api.spendOnBuilding(-1e308)); // would overflow: refused
  wealth = 55.0;
  // The plan comes back from a save, byte for byte.
  const std::string bytes = f.sim.save();
  Fixture g(77);
  std::string err;
  CHECK(g.sim.load(bytes, err));
  CHECK(g.sim.buildingPlanText(home) == "plan v1\nroom 0 0");
  CHECK(g.sim.save() == bytes);
  api.die("Accident", false);
  CHECK(!api.spendOnBuilding(1.0));
}

TEST_CASE(town_lots_name_the_houses) {
  std::string lots = R"({"schema": "its-history/town/lots@1", "lots": [
    {"address": "Town Hall", "kind": "TownHall", "sim": true},
    {"address": "Lumber Mill", "kind": "Workplace", "sim": true},
    {"address": "9 Nowhere", "kind": "House", "sim": false})";
  for (int i = 0; i < 34; ++i)
    lots += ",{\"address\": \"" + std::to_string(i + 1) + " Plan Street\", \"kind\": \"House\", \"sim\": true, \"simPhase\": \"founding\"}";
  lots += R"(,{"address": "1 Growth Way", "kind": "House", "sim": true, "simPhase": "growth"}]})";
  SimConfig cfg;
  std::string err;
  CHECK(applyTownLots(lots, cfg, err));
  CHECK(cfg.town.houses == 34);
  CHECK(cfg.town.maxHouses == 35);
  Fixture f(5, cfg);
  int named = 0;
  for (const auto& b : f.w().buildings) named += b.name.find("Plan Street") != std::string::npos;
  CHECK(named == 34);
  CHECK(f.w().buildings[3].kind == BuildingKind::Workplace);
  // Workplaces must be ones the sim has; a typo is an error, not a silent new building.
  SimConfig bad;
  std::string broken = lots;
  broken.replace(broken.find("Lumber Mill"), 11, "Lumbr Mill");
  CHECK(!applyTownLots(broken, bad, err));
  CHECK(err.find("Lumbr Mill") != std::string::npos);
  CHECK(bad.town.houseAddresses.empty()); // nothing applied on error
}

TEST_CASE(the_real_town_plan_fits_the_sim) {
  std::ifstream in(std::string(IH_SOURCE_DIR) + "/Data/Town/lots.json");
  CHECK(bool(in));
  std::stringstream ss;
  ss << in.rdbuf();
  SimConfig cfg;
  std::string err;
  CHECK(applyTownLots(ss.str(), cfg, err));
  CHECK(err.empty());
  CHECK(cfg.town.houses == 46 && cfg.town.maxHouses == 120);
}

TEST_CASE(town_lots_never_give_two_buildings_one_name) {
  std::string lots = R"({"schema": "its-history/town/lots@1", "lots": [
    {"address": "Lumber Mill", "kind": "Workplace", "sim": true})";
  for (int i = 0; i < 34; ++i)
    lots += ",{\"address\": \"" + std::to_string(i + 1) + " Plan Street\", \"kind\": \"House\", \"sim\": true, \"simPhase\": \"founding\"}";
  SimConfig cfg;
  std::string err;
  CHECK(!applyTownLots(lots + R"(,{"address": "Lumber Mill", "kind": "House", "sim": true, "simPhase": "founding"}]})", cfg, err));
  CHECK(!applyTownLots(lots + R"(,{"address": "x", "kind": "House", "sim": "true", "simPhase": "founding"}]})", cfg, err));
  CHECK(!applyTownLots(lots + R"(,{"address": "  ", "kind": "House", "sim": true, "simPhase": "founding"}]})", cfg, err));
  // A hand-edited config with a short list: the built-in names fill in without repeating it.
  SimConfig shortList;
  shortList.town.houseAddresses = {"6 Mill Road", "2 Elm Street"};
  shortList.town.newHouseAddresses = {"96 New Road"};
  Fixture f(5, shortList);
  for (int y = 0; y < 60; ++y)
    for (int d = 0; d < kDaysPerYear; ++d) f.sim.stepDay();
  std::vector<std::string> names;
  for (const auto& b : f.w().buildings) names.push_back(b.name);
  std::sort(names.begin(), names.end());
  CHECK(std::adjacent_find(names.begin(), names.end()) == names.end());
}

// ---- Achievement grant rules (narrative's A) and per-life counters (B) -------

namespace {
const char* kTestAchievements = R"({
  "schema": "its-history/narrative/achievements@1",
  "achievements": [
    { "name": "Test Talker", "grant": [ { "hook": "yearly", "when": ["soul.life.factsTold >= 2"] } ] },
    { "name": "Test Last Word", "grant": [ { "hook": "death", "when": ["self.age >= 18"] } ] },
    { "name": "Test New Parent", "grant": [ { "hook": "birth", "when": ["other.age < 1"] } ] },
    { "name": "Test Rich", "grant": [ { "hook": "yearly", "when": ["soul.life.peakWealthRank >= 1"] } ] },
    { "name": "Test Unknown", "grant": [ { "hook": "yearly", "when": ["self.horoscope == leo"] } ] },
    { "name": "Test Bad Hook", "grant": [ { "hook": "onTuesday", "when": [] } ] } ]
})";

void loadTestRules(Fixture& f) {
  NarrativeSources src;
  src.achievements = kTestAchievements;
  std::string err;
  CHECK(f.sim.loadNarrative(src, err));
}
} // namespace

TEST_CASE(achievement_rules_load_and_report_what_they_cannot_run) {
  Fixture f(9);
  loadTestRules(f);
  CHECK(f.sim.achievementRuleCount() == 6);
  const auto gaps = f.sim.achievementRuleGaps();
  CHECK(gaps.size() == 2);
  if (gaps.size() == 2) {
    CHECK(gaps[0].first == "Test Unknown");
    CHECK(gaps[1].second.find("hook") != std::string::npos);
  }
}

TEST_CASE(achievement_rules_grant_at_their_hooks) {
  Fixture f(9);
  loadTestRules(f);
  f.makeAdult(Sex::Female, 30);
  World& w = f.w();
  PlayerApi& api = f.sim.player();
  // Two facts told, then the yearly hook grants.
  const PersonId v = w.living[0] == f.me().id ? w.living[1] : w.living[0];
  int told = 0;
  for (const auto& k : f.me().knowledge) {
    if (told == 2) break;
    w.playerActionsUsed = 0;
    if (api.tellFact(v, k.fact)) ++told;
  }
  CHECK(w.soul(f.sim.playerSoul()).life.factsTold == told);
  for (int d = 0; d < kDaysPerYear + 7; ++d) f.sim.stepDay();
  const Soul& s = w.soul(f.sim.playerSoul());
  CHECK(s.hasAchievement("Test Talker") == (told >= 2));
  CHECK(s.life.peakWealthRank >= 1);
  CHECK(s.hasAchievement("Test Rich"));
  CHECK(!s.hasAchievement("Test Unknown"));
  CHECK(!s.hasAchievement("Test Last Word"));
  f.sim.player().die("Accident", false);
  CHECK(w.soul(f.sim.playerSoul()).hasAchievement("Test Last Word"));
}

TEST_CASE(achievement_birth_hook_sees_the_newborn) {
  Fixture f(31);
  loadTestRules(f);
  PersonId mother = kNone;
  setUpPregnancy(f, 3, mother);
  for (int d = 0; d < 5; ++d) f.sim.stepDay();
  CHECK(f.w().soul(f.sim.playerSoul()).hasAchievement("Test New Parent"));
}

TEST_CASE(a_past_life_fact_learned_for_real_is_inked) {
  Fixture f(9);
  f.makeAdult(Sex::Male, 30);
  const PersonId witness = f.findSingle(Sex::Female, 20, 60);
  const FactId secret = f.w().addFact(FactKind::Town, 0.9, "A secret", {f.me().id, witness});
  f.w().witness(secret);
  f.sim.player().die("Accident", false);
  CHECK(f.sim.resolveAfterlife());
  const Soul& s = f.w().soul(f.sim.playerSoul());
  CHECK(s.life.factsInked == 0);
  f.w().learn(f.me().id, secret, KnowledgeSource::Told);
  CHECK(s.life.factsInked == 1);
  CHECK(s.ledger.factsInked == 1);
}

namespace {
const char* kHookRules = R"({
  "schema": "its-history/narrative/achievements@1",
  "achievements": [
    { "name": "Test Family", "grant": [ { "hook": "incarnation", "when": ["self in soul.pastSelves.descendants"] } ] },
    { "name": "Test Streak", "grant": [ { "hook": "incarnation", "when": ["soul.loopStreak >= 1", "soul.loopsFired.count == 1"] } ] },
    { "name": "Test Dear Me", "grant": [ { "hook": "readRecord", "when": ["record.kind == Diary", "record.author in soul.pastSelves", "record.defaced"] } ] },
    { "name": "Test Front Page", "grant": [ { "hook": "readRecord", "when": ["record.kind == Newspaper"] } ] },
    { "name": "Test Town", "grant": [ { "hook": "death", "when": ["town.population >= 1", "self.friends.count >= 0", "soul.homes.lost == 0"] } ] },
    { "name": "Test Misplaced", "grant": [ { "hook": "yearly", "when": ["record.defaced"] } ] },
    { "name": "Test Bad Kind", "grant": [ { "hook": "readRecord", "when": ["record.kind == Horoscope"] } ] } ]
})";

void loadHookRules(Fixture& f) {
  NarrativeSources src;
  src.achievements = kHookRules;
  std::string err;
  CHECK(f.sim.loadNarrative(src, err));
}
} // namespace

TEST_CASE(achievement_rules_only_read_records_where_a_record_is_read) {
  Fixture f(9);
  loadHookRules(f);
  const auto gaps = f.sim.achievementRuleGaps();
  CHECK(gaps.size() == 2);
  if (gaps.size() == 2) {
    CHECK(gaps[0].first == "Test Misplaced");
    CHECK(gaps[0].second.find("another hook") != std::string::npos);
    CHECK(gaps[1].first == "Test Bad Kind");
  }
}

TEST_CASE(a_loop_birth_counts_its_streak_and_its_family) {
  SimConfig cfg;
  cfg.health.deathChanceAtFullDanger = 1.0;
  cfg.health.plainRiskDanger = 1.0;
  Fixture f(21, cfg);
  loadHookRules(f);
  PersonId mother;
  setUpPregnancy(f, 1, mother);
  f.sim.stepDay();
  CHECK(f.sim.player().takeRisk("Fell from the mill roof"));
  const Soul& s = f.w().soul(f.sim.playerSoul());
  CHECK(s.lastCausalRule == "own_father");
  CHECK(s.loopStreak == 1);
  CHECK(s.loopsFired.size() == 1 && s.loopsFired[0] == "own_father");
  CHECK(s.hasAchievement("Test Family")); // your own father's child is his descendant
  CHECK(s.hasAchievement("Test Streak"));
  CHECK(s.hasAchievement("Test Town"));   // the death hook ran too
}

TEST_CASE(reading_your_own_old_diary_is_seen_by_the_record_hook) {
  Fixture f(9);
  loadHookRules(f);
  f.makeAdult(Sex::Male, 30);
  const PersonId old = f.me().id;
  f.sim.player().die("Accident", false);
  CHECK(f.sim.resolveAfterlife());
  World& w = f.w();
  const RecordId paper = w.addRecord(RecordKind::Newspaper, kNone, kNone, kNone, "News", {});
  CHECK(f.sim.player().readRecord(paper));
  CHECK(w.soul(f.sim.playerSoul()).hasAchievement("Test Front Page"));
  const RecordId diary = w.addRecord(RecordKind::Diary, old, old, kNone, "Dear diary", {});
  CHECK(f.sim.player().readRecord(diary));
  CHECK(!w.soul(f.sim.playerSoul()).hasAchievement("Test Dear Me")); // not defaced yet
  w.record(diary).defaced = true;
  CHECK(f.sim.player().readRecord(diary));
  CHECK(w.soul(f.sim.playerSoul()).hasAchievement("Test Dear Me"));
}

TEST_CASE(death_rules_read_omens_negated_sets_and_unranked_wealth) {
  Fixture f(9);
  NarrativeSources src;
  src.achievements = R"({ "schema": "its-history/narrative/achievements@1", "achievements": [
    { "name": "Test No Omens", "grant": [ { "hook": "death", "when": ["soul.life.omensMet == 0"] } ] },
    { "name": "Test Not Past", "grant": [ { "hook": "death", "when": ["!self in soul.pastSelves"] } ] },
    { "name": "Test Top Five", "grant": [ { "hook": "death", "when": ["soul.life.peakWealthRank <= 5"] } ] } ] })";
  std::string err;
  CHECK(f.sim.loadNarrative(src, err));
  CHECK(f.sim.achievementRuleGaps().empty());
  f.makeAdult(Sex::Female, 30);
  const Soul& s = f.w().soul(f.sim.playerSoul());
  int met = 0;
  for (const auto& o : s.omens) met += o.met ? 1 : 0;
  CHECK(s.life.peakWealthRank == 0); // no new year yet: never ranked
  f.sim.player().die("Accident", false);
  const Soul& after = f.w().soul(f.sim.playerSoul());
  CHECK(after.hasAchievement("Test No Omens") == (met == 0));
  CHECK(after.hasAchievement("Test Not Past"));
  CHECK(!after.hasAchievement("Test Top Five")); // never ranked is not a top-five rank
}

TEST_CASE(a_hundredth_birthday_is_found_anywhere_in_the_season) {
  Fixture f(9);
  NarrativeSources src;
  src.achievements = R"({ "schema": "its-history/narrative/achievements@1", "achievements": [
    { "name": "Test Centenary", "grant": [ { "hook": "readRecord", "when": ["record.subject.birthdayThisSeason == 100"] } ] } ] })";
  std::string err;
  CHECK(f.sim.loadNarrative(src, err));
  CHECK(f.sim.achievementRuleGaps().empty());
  f.makeAdult(Sex::Female, 30);
  World& w = f.w();
  const PersonId old = w.living[0] == f.me().id ? w.living[1] : w.living[0];
  const RecordId rec = w.addRecord(RecordKind::Newspaper, old, kNone, kNone, "Profile", {});
  const Day quarter = kDaysPerYear / 4;
  const Day start = w.today - (((w.today % kDaysPerYear) + kDaysPerYear) % kDaysPerYear) % quarter;
  w.person(old).birthDay = start - 1 - 100 * kDaysPerYear; // the 100th fell just before this season
  CHECK(f.sim.player().readRecord(rec));
  CHECK(!w.soul(f.sim.playerSoul()).hasAchievement("Test Centenary"));
  w.person(old).birthDay = start + quarter - 1 - 100 * kDaysPerYear; // the season's last day
  CHECK(f.sim.player().readRecord(rec));
  CHECK(w.soul(f.sim.playerSoul()).hasAchievement("Test Centenary"));
}

namespace {
PersonId makeFriend(Fixture& f) {
  World& w = f.w();
  const PersonId me = f.me().id;
  const double myAge = f.me().ageYears(w.today);
  for (PersonId id : w.living) {
    if (id == me || std::fabs(w.person(id).ageYears(w.today) - myAge) > 5) continue;
    w.touch(me, id).affinity = 0.9;
    w.touch(id, me).affinity = 0.9;
    return id;
  }
  return kNone;
}
CausalRuleDef& laughingRule(SimConfig& cfg) {
  for (auto& r : cfg.reincarnation.causalRules)
    if (r.id == "marrows_bet") return r;
  return cfg.reincarnation.causalRules.front();
}
// The loop's conditions, without its rarity (age, once a run, the roll).
SimConfig sureLaughing() {
  SimConfig cfg;
  cfg.health.deathChanceAtFullDanger = 1.0;
  laughingRule(cfg).minAgeYears = 0;
  laughingRule(cfg).chance = 1.0;
  return cfg;
}
} // namespace

TEST_CASE(came_up_laughing_drowning_on_a_dare_at_the_falls_returns_in_26_years) {
  SimConfig cfg = sureLaughing();
  Fixture f(9, cfg);
  f.makeAdult(Sex::Male, 25);
  const PersonId friendId = makeFriend(f);
  CHECK(friendId != kNone);
  const PersonId me = f.me().id;
  CHECK(f.sim.player().takeRisk("Drowning, over the Falls on a dare", 1.0, "the_falls"));
  World& w = f.w();
  CHECK(w.person(me).deathPlace == "the_falls");
  CHECK(w.person(me).daredBy == friendId);
  CHECK(w.rebirth.causalRule == "marrows_bet");
  CHECK(w.rebirth.gapYears == 26);
  const Day died = w.person(me).deathDay;
  CHECK(f.sim.resolveAfterlife());
  const Soul& s = w.soul(f.sim.playerSoul());
  CHECK(s.lastCausalRule == "marrows_bet");
  CHECK(s.hasAchievement("Came Up Laughing"));
  CHECK(f.me().birthDay >= died + 26 * kDaysPerYear);
  for (const Person& p : w.people) // nobody was born in between: it was the first birth
    CHECK(!(p.birthDay >= died + 26 * kDaysPerYear && p.birthDay < f.me().birthDay));
  CHECK(f.me().birthDay < died + 28 * kDaysPerYear);
}

TEST_CASE(came_up_laughing_needs_the_place_and_a_living_darer) {
  SimConfig cfg = sureLaughing();
  {
    Fixture f(9, cfg); // nobody dared you: an ordinary gap
    f.makeAdult(Sex::Male, 25);
    for (PersonId c : f.w().contacts(f.me().id)) {
      f.w().touch(f.me().id, c).affinity = 0.0;
      f.w().touch(c, f.me().id).affinity = 0.0;
    }
    CHECK(f.sim.player().takeRisk("Drowning", 1.0, "the_falls"));
    CHECK(f.w().rebirth.causalRule.empty());
  }
  {
    Fixture f(9, cfg); // the wrong place
    f.makeAdult(Sex::Male, 25);
    makeFriend(f);
    CHECK(f.sim.player().takeRisk("Drowning", 1.0, "quarry_lake"));
    CHECK(f.w().rebirth.causalRule.empty());
  }
  {
    Fixture f(9, cfg); // at the Falls the dare's label doesn't matter: the place decides
    f.makeAdult(Sex::Male, 25);
    makeFriend(f);
    CHECK(f.sim.player().takeRisk("Jumped from the ledge", 1.0, "the_falls"));
    CHECK(f.w().rebirth.causalRule == "marrows_bet");
  }
  {
    SimConfig safe;
    safe.health.deathChanceAtFullDanger = 0.0;
    Fixture f(9, safe); // survived: the dare is a fact, nothing on the person
    f.makeAdult(Sex::Male, 25);
    const PersonId friendId = makeFriend(f);
    const size_t facts = f.w().facts.size();
    CHECK(!f.sim.player().takeRisk("Drowning", 1.0, "the_falls")); // nobody named: the sim names the friend
    CHECK(f.w().facts.size() == facts + 1);
    const Fact& fact = f.w().facts.back();
    CHECK(fact.text.find("the falls") != std::string::npos);
    CHECK(std::find(fact.actors.begin(), fact.actors.end(), friendId) != fact.actors.end());
    CHECK(f.me().deathPlace.empty() && f.me().daredBy == kNone);
    f.w().playerRiskDay = kNone; // past the cooldown, for the test
    CHECK(!f.sim.player().takeRisk("Drowning", 1.0, "the_falls", f.me().id)); // yourself: nobody, not a stand-in
    CHECK(f.w().facts.back().actors.size() == 1);
  }
  {
    Fixture f(9, cfg); // a darer the game names who is gone: no witness, no loop
    f.makeAdult(Sex::Male, 25);
    const PersonId friendId = makeFriend(f);
    f.w().person(friendId).emigrated = true; // gone from town
    CHECK(f.sim.player().takeRisk("Drowning", 1.0, "the_falls", friendId));
    CHECK(f.w().rebirth.causalRule.empty());
  }
  CHECK(std::string(kAllOmensMetFactText).compare(0, 25, "Every sign of this life h") == 0);
}

TEST_CASE(came_up_laughing_is_rare_an_elder_once_a_run_and_one_time_in_four) {
  {
    SimConfig cfg; // the shipped rule
    const CausalRuleDef& r = laughingRule(cfg);
    CHECK(r.minAgeYears == 61 && r.oncePerRun && r.chance == 0.25);
  }
  {
    SimConfig cfg = sureLaughing(); // too young: an ordinary drowning
    laughingRule(cfg).minAgeYears = 61;
    Fixture f(9, cfg);
    f.makeAdult(Sex::Male, 25);
    CHECK(makeFriend(f) != kNone);
    CHECK(f.sim.player().takeRisk("Drowning", 1.0, "the_falls"));
    CHECK(f.w().rebirth.causalRule.empty());
  }
  {
    SimConfig cfg = sureLaughing(); // an Elder: it comes back
    laughingRule(cfg).minAgeYears = 61;
    Fixture f(9, cfg);
    f.makeAdult(Sex::Male, 61.05);
    PersonId friendId = makeFriend(f);
    if (friendId == kNone) { // nobody that age: make one
      friendId = f.w().living[0] == f.me().id ? f.w().living[1] : f.w().living[0];
      f.w().person(friendId).birthDay = f.me().birthDay;
      f.w().touch(f.me().id, friendId).affinity = 0.9;
      f.w().touch(friendId, f.me().id).affinity = 0.9;
    }
    CHECK(f.sim.player().takeRisk("Drowning", 1.0, "the_falls", friendId));
    CHECK(f.w().rebirth.causalRule == "marrows_bet");
  }
  {
    SimConfig cfg = sureLaughing(); // once a run: the second time it's a drowning
    Fixture f(9, cfg);
    f.makeAdult(Sex::Male, 25);
    CHECK(makeFriend(f) != kNone);
    f.w().soul(f.sim.playerSoul()).loopsFired.push_back("marrows_bet");
    CHECK(f.sim.player().takeRisk("Drowning", 1.0, "the_falls"));
    CHECK(f.w().rebirth.causalRule.empty());
  }
  { // the roll: over many falls about one in four comes back
    int fired = 0, tries = 0;
    for (uint64_t seed = 1; seed <= 40; ++seed) {
      SimConfig cfg = sureLaughing();
      laughingRule(cfg).chance = 0.25;
      Fixture f(seed, cfg);
      f.makeAdult(Sex::Male, 25);
      if (makeFriend(f) == kNone) continue;
      if (!f.sim.player().takeRisk("Drowning", 1.0, "the_falls")) continue;
      ++tries;
      fired += f.w().rebirth.causalRule == "marrows_bet";
    }
    CHECK(tries >= 30);
    CHECK(fired >= 3 && fired <= 18);
  }
}

namespace {
const char* kTownLandmarks = R"({"landmarks": [
  {"id": "sawmill", "simName": "Lumber Mill"}, {"id": "tavern", "simName": null}]})";
} // namespace

TEST_CASE(conditions_name_places_by_landmark_and_remember_your_last_life) {
  SimConfig cfg;
  cfg.health.deathChanceAtFullDanger = 1.0;
  cfg.health.plainRiskDanger = 1.0;
  Fixture f(9, cfg);
  NarrativeSources src;
  src.town = kTownLandmarks;
  src.achievements = R"J({ "schema": "its-history/narrative/achievements@1", "achievements": [
    { "name": "Mill Hand", "grant": [ { "hook": "readRecord", "when": ["self.workplace == sawmill", "workplace(sawmill).open", "landmark(sawmill).stage <= Ruin"] } ] },
    { "name": "Laid Off", "grant": [ { "hook": "readRecord", "when": ["fact.Layoff of self within 30 days"] } ] },
    { "name": "Tavern", "grant": [ { "hook": "readRecord", "when": ["landmark(tavern).open"] } ] },
    { "name": "Daredevil", "grant": [ { "hook": "death", "when": ["self.flag.riskDeath"] } ] },
    { "name": "Remembered", "grant": [ { "hook": "readRecord", "when": ["any(self.parents, p => p.memoryOf(soul.previous).impression >= 0.5)"] } ] },
    { "name": "New Baby", "grant": [ { "hook": "birth", "when": ["fact.Birth of self.child within 30 days"] } ] } ] })J";
  std::string err;
  CHECK(f.sim.loadNarrative(src, err));
  const auto gaps = f.sim.achievementRuleGaps();
  CHECK(gaps.size() == 1 && gaps[0].first == "Tavern"); // no sim building for the tavern yet
  f.makeAdult(Sex::Male, 30);
  World& w = f.w();
  BuildingId mill = kNone;
  for (const auto& b : w.buildings)
    if (b.name == "Lumber Mill") mill = b.id;
  CHECK(mill != kNone);
  f.me().workplace = mill;
  const RecordId rec = w.addRecord(RecordKind::Newspaper, kNone, kNone, kNone, "News", {});
  CHECK(f.sim.player().readRecord(rec));
  const SoulId soul = f.sim.playerSoul();
  CHECK(w.soul(soul).hasAchievement("Mill Hand"));
  CHECK(!w.soul(soul).hasAchievement("Laid Off"));
  f.me().laidOffOn = w.today - 10;
  CHECK(f.sim.player().readRecord(rec));
  CHECK(w.soul(soul).hasAchievement("Laid Off"));
  f.me().laidOffOn = kNone;
  // A dare that kills marks the death as the player's own risk.
  const PersonId old = f.me().id;
  CHECK(f.sim.player().takeRisk("Jumped the quarry"));
  CHECK(w.person(old).hasFlag("riskDeath"));
  CHECK(w.soul(soul).hasAchievement("Daredevil"));
  CHECK(f.sim.resolveAfterlife());
  // A parent who remembers your last life fondly.
  CHECK(!w.soul(soul).hasAchievement("Remembered"));
  const PersonId mum = f.me().mother;
  CHECK(mum != kNone);
  Memory m;
  m.subject = old;
  m.impression = 0.8;
  m.strength = 1.0;
  w.person(mum).memories.push_back(m);
  CHECK(f.sim.player().readRecord(rec));
  CHECK(w.soul(soul).hasAchievement("Remembered"));
}

TEST_CASE(a_closed_workplace_lays_its_workers_off_and_says_when) {
  Fixture f(9);
  f.makeAdult(Sex::Male, 30);
  World& w = f.w();
  BuildingId mill = kNone;
  for (const auto& b : w.buildings)
    if (b.name == "Lumber Mill") mill = b.id;
  f.me().workplace = mill;
  const PersonId me = f.me().id;
  for (int d = 0; d < kDaysPerYear * 2 && w.person(me).alive(); ++d) {
    w.building(mill).open = false; // keep it shut until the job market runs
    w.building(mill).condition = 0;
    f.sim.stepDay();
    if (w.person(me).workplace != mill) break;
  }
  if (w.person(me).alive()) {
    CHECK(w.person(me).workplace != mill);
    CHECK(w.person(me).laidOffOn != kNone);
  }
}

// ---- SIM-07: wills, epitaphs and Your Own Heir ------------------------------

namespace {
// Another living adult who isn't in the player's household.
PersonId outsider(Fixture& f) {
  World& w = f.w();
  for (PersonId id : w.living) {
    const Person& p = w.person(id);
    if (id == f.me().id || p.household == kNone || p.household == f.me().household) continue;
    if (p.ageYears(w.today) >= 25) return id;
  }
  return kNone;
}

// The player (an Elder) and one grown daughter, alone in a free house. The
// daughter is expecting, due in `dueInDays`. Returns the daughter.
PersonId heirHousehold(Fixture& f, int dueInDays, BuildingId& house) {
  World& w = f.w();
  f.makeAdult(Sex::Female, 66);
  const PersonId me = f.me().id;
  const PersonId girl = f.findSingle(Sex::Female, 20, 40);
  if (girl == kNone) return kNone;
  w.person(girl).mother = me;
  w.person(me).children.push_back(girl);
  const HouseholdId hh = sys::newHouseholdFor(w, me, w.person(me).lastName);
  house = sys::findFreeHouse(w);
  if (house == kNone) return kNone;
  sys::moveHousehold(w, hh, house);
  sys::joinHousehold(w, girl, hh);
  w.person(girl).pregnancyDue = w.today + dueInDays;
  w.person(girl).pregnancyFather = kNone;
  return girl;
}
} // namespace

TEST_CASE(a_will_is_checked_filed_and_read_at_death) {
  Fixture f(21);
  f.makeAdult(Sex::Female, 45);
  World& w = f.w();
  PlayerApi& api = f.sim.player();
  const PersonId me = f.me().id;
  const PersonId b = outsider(f);
  CHECK(b != kNone);
  const int actions = api.actionsLeft();
  // Refused, and no action spent.
  CHECK(api.writeWill({}) == kNone);
  CHECK(api.writeWill({{"burn_it_all", kNone}}) == kNone);
  CHECK(api.writeWill({{"keepsake", kNone}}) == kNone);               // names nobody
  CHECK(api.writeWill({{"keepsake", me}}) == kNone);                  // yourself
  CHECK(api.writeWill({{"keepsake", -7}}) == kNone);
  CHECK(api.writeWill({{"no_fuss", kNone}, {"no_fuss", kNone}}) == kNone);
  CHECK(api.writeWill({{"epitaph_request", kNone}}) == kNone);       // not an Elder
  if (f.me().children.empty()) CHECK(api.writeWill({{"savings_split", kNone}}) == kNone);
  CHECK(api.writeWill({{"savings_to_person", b}, {"savings_split", kNone}}) == kNone);
  CHECK(api.actionsLeft() == actions);
  // Filed at Town Hall; a clause that names nobody drops the name it was given.
  const RecordId r = api.writeWill({{"savings_to_person", b}, {"keepsake", b}, {"town_bequest", kNone}, {"no_fuss", b}});
  CHECK(r != kNone);
  CHECK(api.actionsLeft() == actions - 1);
  CHECK(w.record(r).kind == RecordKind::Will && w.record(r).location == w.townHall);
  CHECK(w.record(r).text.compare(0, 16, "THE LAST WILL OF") == 0);
  CHECK(f.me().willRecord == r && f.me().will.size() == 4);
  CHECK(f.me().will[3].beneficiary == kNone);
  CHECK(std::string(toString(RecordKind::Will)) == "will");
  // Saved and loaded.
  {
    const std::string bytes = f.sim.save();
    std::string err;
    CHECK_MSG(f.sim.load(bytes, err), err);
    CHECK(f.sim.world().person(me).will.size() == 4 && f.sim.world().person(me).will[0].beneficiary == b);
    CHECK(f.sim.world().person(me).willRecord == r);
  }
  // At death: read aloud, and the estate follows it.
  World& w2 = f.w();
  const HouseholdId hh = w2.person(me).household;
  const HouseholdId to = w2.person(b).household;
  w2.household(hh).wealth = 1000;
  const double share = 1000.0 / double(w2.household(hh).members.size());
  const double toBefore = w2.household(to).wealth, townBefore = w2.treasury;
  api.die("Fell from a ladder", false);
  CHECK(std::fabs(w2.household(to).wealth - (toBefore + share * 0.9)) < 1e-6);
  CHECK(w2.treasury >= townBefore + share * 0.1 - 1e-6);
  const Fact& reading = w2.facts[w2.record(r).facts.back()];
  CHECK(reading.text.find("will of") != std::string::npos);
  CHECK(std::find(reading.actors.begin(), reading.actors.end(), b) != reading.actors.end());
  bool remembers = false;
  for (const auto& m : w2.person(b).memories)
    if (m.subject == me && m.strength >= 0.6 - 1e-9) remembers = true;
  CHECK(remembers);                       // the keepsake
  CHECK(w2.person(me).homeAtDeath != kNone);
}

TEST_CASE(a_will_in_narrative_words_names_each_clause_beneficiary) {
  Fixture f(21);
  std::string err;
  CHECK_MSG(f.sim.loadNarrative(realTextBanks(), err), err);
  f.makeAdult(Sex::Male, 70);
  PlayerApi& api = f.sim.player();
  const PersonId b = outsider(f);
  CHECK(!api.writeEpitaph("   "));
  CHECK(!api.writeEpitaph(std::string(400, 'x')));
  CHECK(api.writeEpitaph("He {name} fixed the gutter"));
  CHECK(f.me().epitaph == "He {name} fixed the gutter");
  const RecordId r = api.writeWill({{"to_enemy_nothing", b}, {"epitaph_request", kNone}});
  CHECK(r != kNone);
  const std::string& text = f.w().record(r).text;
  CHECK(text.find(f.w().person(b).fullName()) != std::string::npos);
  CHECK(text.find("He {name} fixed the gutter") != std::string::npos); // player words, not tokens
  CHECK(text.find("[[") == std::string::npos);
  const PersonId me = f.me().id;
  api.die("Old age", false);
  const World& w = f.w();
  CHECK(w.person(me).headstone != kNone);
  CHECK(w.records[size_t(w.person(me).headstone)].text.compare(0, 26, "He {name} fixed the gutter") == 0);
}

TEST_CASE(a_young_character_cannot_write_an_epitaph_or_a_will) {
  Fixture f(21);
  f.makeAdult(Sex::Female, 40);
  CHECK(!f.sim.player().writeEpitaph("Not yet"));
  f.makeAdult(Sex::Female, 12);
  CHECK(f.sim.player().writeWill({{"no_fuss", kNone}}) == kNone);
}

TEST_CASE(your_own_heir_is_born_in_the_house_the_will_left) {
  SimConfig cfg;
  cfg.romance.bondThreshold = 2.0; // the daughter stays home (a bond would take her elsewhere)
  Fixture f(23, cfg);
  BuildingId house = kNone;
  const PersonId girl = heirHousehold(f, 3 * kDaysPerYear, house);
  CHECK(girl != kNone);
  PlayerApi& api = f.sim.player();
  CHECK(api.writeWill({{"first_child_born_in_house", kNone}}) != kNone);
  const PersonId me = f.me().id;
  api.die("Heart failure", false);
  World& w = f.w();
  CHECK(w.rebirth.causalRule == "your_own_heir");
  CHECK(w.rebirth.heirHouse == house);
  CHECK(w.rebirth.earliestBirth == w.person(me).deathDay + w.cfg.reincarnation.minGapYears * kDaysPerYear);
  {
    const std::string bytes = f.sim.save(); // the waiting loop survives a save
    std::string err;
    CHECK_MSG(f.sim.load(bytes, err), err);
    CHECK(f.w().rebirth.heirHouse == house);
  }
  CHECK(f.sim.resolveAfterlife());
  const Soul& s = f.w().soul(f.sim.playerSoul());
  CHECK(s.lastCausalRule == "your_own_heir");
  CHECK(s.hasAchievement("Your Own Heir"));
  CHECK(f.me().mother == girl);
  CHECK(f.w().household(f.me().household).home == house);
  CHECK(f.w().records.back().kind == RecordKind::Deed);
  CHECK(f.w().records.back().subject == f.me().id);
}

TEST_CASE(your_own_heir_breaks_on_an_early_birth_an_empty_house_or_suicide) {
  {
    Fixture f(23); // born inside the two-year minimum: that child inherits, the soul rolls
    BuildingId house = kNone;
    const PersonId girl = heirHousehold(f, 200, house);
    CHECK(girl != kNone);
    // She stays home to give birth there (no courting her away meanwhile: SIM-06 shifted who courts whom).
    f.w().person(girl).traits.romanticism = 0;
    CHECK(f.sim.player().writeWill({{"first_child_born_in_house", kNone}}) != kNone);
    f.sim.player().die("Heart failure", false);
    CHECK(f.w().rebirth.causalRule == "your_own_heir");
    const Day died = f.w().rebirth.deathDay;
    for (int i = 0; i < 40 && f.w().person(girl).pregnancyDue != kNone; ++i) f.sim.step();
    CHECK(f.w().rebirth.causalRule.empty() && f.w().rebirth.heirHouse == kNone);
    CHECK(f.w().rebirth.gapYears >= f.w().cfg.reincarnation.minGapYears);
    CHECK(f.w().rebirth.earliestBirth == died + f.w().rebirth.gapYears * kDaysPerYear);
    const PersonId early = f.w().person(girl).children.back(); // that child inherits, as itself
    CHECK(f.w().person(early).soul == kNone);
  }
  {
    Fixture f(23); // the family moves out: broken at the next week
    BuildingId house = kNone;
    const PersonId girl = heirHousehold(f, 3 * kDaysPerYear, house);
    CHECK(f.sim.player().writeWill({{"first_child_born_in_house", kNone}}) != kNone);
    f.sim.player().die("Heart failure", false);
    sys::moveHousehold(f.w(), f.w().person(girl).household, kNone);
    f.sim.step();
    CHECK(f.w().rebirth.causalRule.empty() && f.w().rebirth.heirHouse == kNone);
  }
  {
    Fixture f(23); // suicide never counts
    BuildingId house = kNone;
    heirHousehold(f, 3 * kDaysPerYear, house);
    CHECK(f.sim.player().writeWill({{"first_child_born_in_house", kNone}}) != kNone);
    f.sim.player().die("Chosen", true);
    CHECK(f.w().rebirth.causalRule.empty());
  }
  {
    Fixture f(23); // lived alone: the family moves in to keep the house, and the loop holds
    BuildingId house = kNone;
    const PersonId girl = heirHousehold(f, 3 * kDaysPerYear, house);
    CHECK(f.sim.player().writeWill({{"first_child_born_in_house", kNone}}) != kNone);
    const HouseholdId away = sys::newHouseholdFor(f.w(), girl, "Elsewhere");
    f.sim.player().die("Heart failure", false);
    CHECK(f.w().building(house).occupant == away);
    CHECK(f.w().rebirth.causalRule == "your_own_heir");
  }
  {
    Fixture f(23); // a will-held house the last kin resident leaves: other kin move in
    BuildingId house = kNone;
    const PersonId girl = heirHousehold(f, 3 * kDaysPerYear, house);
    const PersonId me = f.me().id;
    PersonId sister = kNone; // a second daughter, living elsewhere with a home
    for (PersonId id : f.w().living) {
      const Person& p = f.w().person(id);
      if (id != girl && id != me && p.sex == Sex::Female && p.household != kNone &&
          f.w().household(p.household).home != kNone && f.w().household(p.household).home != house &&
          p.ageYears(f.w().today) >= 20 && p.ageYears(f.w().today) <= 40) {
        sister = id;
        break;
      }
    }
    CHECK(sister != kNone);
    f.w().person(sister).mother = me;
    f.w().person(me).children.push_back(sister);
    CHECK(f.sim.player().writeWill({{"first_child_born_in_house", kNone}}) != kNone);
    f.sim.player().die("Heart failure", false);
    CHECK(f.w().rebirth.heirHouse == house);
    sys::leaveHousehold(f.w(), girl); // the last one there goes
    CHECK(f.w().building(house).occupant == f.w().person(sister).household);
    f.sim.step();
    CHECK(f.w().rebirth.causalRule == "your_own_heir");
  }
  {
    Fixture f(23); // no will, no loop
    BuildingId house = kNone;
    heirHousehold(f, 3 * kDaysPerYear, house);
    f.sim.player().die("Heart failure", false);
    CHECK(f.w().rebirth.causalRule.empty());
  }
}

TEST_CASE(a_will_moves_money_and_the_house_and_holds_only_while_it_is_true) {
  { // an epitaph that quotes the slot is written once, not forever
    Fixture f(21);
    std::string err;
    CHECK_MSG(f.sim.loadNarrative(realTextBanks(), err), err);
    f.makeAdult(Sex::Female, 70);
    CHECK(f.sim.player().writeEpitaph("x [[epitaph]] y"));
    const RecordId r = f.sim.player().writeWill({{"epitaph_request", kNone}});
    CHECK(r != kNone);
    CHECK(f.w().record(r).text.find("x [[epitaph]] y") != std::string::npos);
  }
  { // savings_split: children elsewhere get equal shares, a child at home keeps theirs there
    Fixture f(23);
    BuildingId house = kNone;
    const PersonId girl = heirHousehold(f, 3 * kDaysPerYear, house);
    World& w = f.w();
    const PersonId me = f.me().id;
    const PersonId son = outsider(f);
    CHECK(son != kNone && son != girl);
    w.person(son).mother = me;
    w.person(me).children.push_back(son);
    CHECK(f.sim.player().writeWill({{"savings_split", kNone}}) != kNone);
    const HouseholdId hh = w.person(me).household, away = w.person(son).household;
    w.household(hh).wealth = 900; // two members: the estate is 450
    const double awayBefore = w.household(away).wealth;
    f.sim.player().die("Old age", false);
    CHECK(std::fabs(w.household(away).wealth - (awayBefore + 225)) < 1e-6);
    CHECK(std::fabs(w.household(hh).wealth - 675) < 1e-6);
  }
  { // house_to_person: living alone, the heir's household moves in; to_enemy_nothing cools a memory
    Fixture f(23);
    BuildingId house = kNone;
    const PersonId girl = heirHousehold(f, 3 * kDaysPerYear, house);
    World& w = f.w();
    const PersonId me = f.me().id;
    const PersonId heir = outsider(f), snub = f.findSingle(Sex::Male, 20, 60);
    CHECK(heir != kNone && snub != kNone && heir != snub && heir != girl);
    sys::newHouseholdFor(w, girl, "Elsewhere");
    Memory m;
    m.subject = me;
    m.impression = 0.1;
    m.strength = 0.5;
    w.person(snub).memories.push_back(m);
    CHECK(f.sim.player().writeWill({{"house_to_person", heir}, {"to_enemy_nothing", snub}}) != kNone);
    f.sim.player().die("Old age", false);
    CHECK(w.building(house).occupant == w.person(heir).household);
    bool cooled = false;
    for (const auto& x : w.person(snub).memories)
      if (x.subject == me && x.impression < 0.1) cooled = true;
    CHECK(cooled);
  }
  { // a will at Town Hall that has burned is never read: no loop, no transfer
    Fixture f(23);
    BuildingId house = kNone;
    heirHousehold(f, 3 * kDaysPerYear, house);
    const RecordId r = f.sim.player().writeWill({{"first_child_born_in_house", kNone}, {"town_bequest", kNone}});
    f.w().record(r).destroyed = true;
    const double town = f.w().treasury;
    f.sim.player().die("Old age", false);
    CHECK(f.w().rebirth.causalRule.empty());
    CHECK(f.w().treasury == town);
  }
  { // the will names the house it was written in: dying somewhere else voids the loop
    Fixture f(23);
    BuildingId house = kNone;
    const PersonId girl = heirHousehold(f, 3 * kDaysPerYear, house);
    CHECK(f.sim.player().writeWill({{"first_child_born_in_house", kNone}}) != kNone);
    const BuildingId other = sys::findFreeHouse(f.w());
    CHECK(other != kNone);
    sys::moveHousehold(f.w(), f.w().person(girl).household, other);
    f.sim.player().die("Old age", false);
    CHECK(f.w().rebirth.causalRule.empty());
  }
  { // a beneficiary who died first gets nothing; the money stays home
    Fixture f(21);
    f.makeAdult(Sex::Female, 45);
    const PersonId b = outsider(f);
    CHECK(f.sim.player().writeWill({{"savings_to_person", b}}) != kNone);
    const HouseholdId to = f.w().person(b).household;
    sys::kill(f.w(), b, "Illness", DeathKind::Illness);
    f.w().household(f.me().household).wealth = 500;
    const double toBefore = f.w().household(to).wealth;
    const HouseholdId hh = f.me().household;
    f.sim.player().die("Old age", false);
    CHECK(f.w().household(to).wealth == toBefore);
    CHECK(f.w().household(hh).dissolved || f.w().household(hh).wealth == 500);
  }
}

// ---- NAR-11 part 4: the town's calendar, weather, weddings, pets, rumors, classmates ----

namespace {
std::string oneStageEvents(const std::string& body) {
  return std::string(R"({ "schema": "its-history/narrative/life_events@1", "events": [)") + body + "] }";
}
int dayOfYear(Day d) { return int(((d % kDaysPerYear) + kDaysPerYear) % kDaysPerYear); }
} // namespace

TEST_CASE(town_calendar_events_hold_in_their_window_and_skip_a_small_town) {
  auto run = [](int derbyMinPopulation, int& derby, int& founders, bool& inWindows, bool& derbyFact) {
    SimConfig cfg = everyWeekForThePlayer();
    cfg.calendar.events[0].minPopulation = derbyMinPopulation;
    Fixture f(9, cfg);
    NarrativeSources src;
    src.lifeEvents = oneStageEvents(R"(
      { "id": "t_derby", "stage": "Adult", "ageRange": [18, 120], "cooldownYears": 0.01,
        "trigger": { "when": ["season.spring", "town.event == 'pike_derby'"] }, "text": "x" },
      { "id": "t_founders", "stage": "Adult", "ageRange": [18, 120], "cooldownYears": 0.01,
        "trigger": { "when": ["season.summer", "town.event == 'founders_day'"] }, "text": "x" })");
    std::string err;
    CHECK(f.sim.loadNarrative(src, err));
    CHECK(f.sim.lifeEventGaps().empty());
    f.makeAdult(Sex::Female, 30);
    World& w = f.w();
    derby = founders = 0;
    inWindows = true;
    w.onLifeEvent = [&](const LifeEventReport& r) {
      const int doy = dayOfYear(r.day);
      if (r.eventId == "t_derby") {
        ++derby;
        inWindows = inWindows && doy >= 42 && doy < 56;
      } else if (r.eventId == "t_founders") {
        ++founders;
        inWindows = inWindows && doy >= 140 && doy < 154;
      }
    };
    for (int d = 0; d < kDaysPerYear * 2 && f.me().alive(); ++d) f.sim.stepDay();
    derbyFact = false;
    for (const Fact& fact : w.facts) derbyFact = derbyFact || (fact.kind == FactKind::Town && fact.text == "The Pike Derby was held");
  };
  int derby = 0, founders = 0;
  bool inWindows = false, derbyFact = false;
  run(0, derby, founders, inWindows, derbyFact);
  CHECK(derby >= 2);
  CHECK(founders >= 2);
  CHECK(inWindows);
  CHECK(derbyFact);
  // A town too small for the Derby doesn't hold it (Founders' Day still happens).
  run(100000, derby, founders, inWindows, derbyFact);
  CHECK(derby == 0);
  CHECK(!derbyFact);
  CHECK(founders >= 2);
  // An event the sim doesn't hold parks the life event.
  NarrativeBank bank;
  std::string err;
  CHECK(sys::loadLifeEvents(bank, oneStageEvents(R"({ "id": "t_x", "stage": "Adult",
    "trigger": { "when": ["town.event == 'graduation'"] }, "text": "x" })"), SimConfig{}, err));
  CHECK(bank.events.size() == 1 && !bank.events[0].live);
}

TEST_CASE(storms_take_one_draw_a_week_and_floods_hit_the_river_streets) {
  // Exactly one weather draw a week, storm or not: calm and stormy towns stay in step.
  SimConfig calm, stormy;
  calm.calendar.stormChanceSpring = calm.calendar.stormChanceSummer = 0.0;
  calm.calendar.stormChanceAutumn = calm.calendar.stormChanceWinter = 0.0;
  stormy.calendar.stormChanceSpring = stormy.calendar.stormChanceSummer = 1.0;
  stormy.calendar.stormChanceAutumn = stormy.calendar.stormChanceWinter = 1.0;
  stormy.calendar.floodShareOfStorms = 0.0;
  Simulation a(calm, 5), b(stormy, 5);
  a.generateTown();
  b.generateTown();
  a.stepYears(1);
  b.stepYears(1);
  for (int i = 0; i < 4; ++i) CHECK(a.world().rng.state[i] == b.world().rng.state[i]);
  CHECK(a.world().stormUntil == kNone);
  CHECK(b.world().stormUntil > b.world().today);
  CHECK(b.world().floodUntil == kNone);

  SimConfig wet = everyWeekForThePlayer();
  wet.calendar = stormy.calendar;
  Fixture f(9, wet);
  NarrativeSources src;
  src.town = readData("town.json");
  src.lifeEvents = oneStageEvents(R"(
    { "id": "t_storm", "stage": "Adult", "ageRange": [18, 120], "cooldownYears": 0.01,
      "trigger": { "when": ["weather.storm", "self.household.home != none"] }, "text": "x" },
    { "id": "t_flood", "stage": "Adult", "ageRange": [18, 120], "cooldownYears": 0.01, "weight": 1000,
      "trigger": { "when": ["self.household.home on mill_road or river_street", "town.flood"] }, "text": "x" })");
  std::string err;
  CHECK(f.sim.loadNarrative(src, err));
  CHECK(f.sim.lifeEventGaps().empty());
  f.makeAdult(Sex::Male, 30);
  World& w = f.w();
  const BuildingId home = w.household(f.me().household).home;
  CHECK(home != kNone);
  if (home == kNone) return;
  w.building(home).name = "14 River Street";
  int storm = 0, flooded = 0;
  w.onLifeEvent = [&](const LifeEventReport& r) {
    storm += r.eventId == "t_storm";
    flooded += r.eventId == "t_flood";
  };
  for (int d = 0; d < 7 * 3; ++d) f.sim.stepDay();
  CHECK(storm >= 2);
  CHECK(flooded == 0);
  const double before = w.building(home).condition;
  const size_t factsBefore = w.facts.size();
  w.cfg.calendar.floodShareOfStorms = 1.0;
  for (int d = 0; d < 7 * 3; ++d) f.sim.stepDay();
  CHECK(flooded >= 2);
  CHECK(w.building(home).condition < before);
  bool fact = false, lived = false;
  for (size_t i = factsBefore; i < w.facts.size(); ++i)
    if (w.facts[i].text == "The river flooded River Street and Mill Road") {
      fact = true;
      for (PersonId p : w.facts[i].actors) lived = lived || p == f.me().id;
    }
  CHECK(fact);
  CHECK(lived);
  CHECK(w.floodUntil > w.today);
  // Weather lives in the save.
  Simulation copy(wet, 1);
  CHECK(copy.load(f.sim.save(), err));
  CHECK(copy.world().stormUntil == w.stormUntil);
  CHECK(copy.world().floodUntil == w.floodUntil);
}

TEST_CASE(a_wedding_is_set_weeks_ahead_and_its_guests_can_be_cast) {
  Fixture f(9, everyWeekForThePlayer());
  World& w = f.w();
  f.makeAdult(Sex::Female, 30);
  const PersonId me = f.me().id;
  const PersonId groom = f.findSingle(Sex::Male, 20, 45);
  CHECK(groom != kNone);
  if (groom == kNone) return;
  w.person(groom).partner = me;
  w.person(me).partner = groom;
  const PersonId a = f.findSingle(Sex::Male, 18, 60);
  const PersonId b = f.findSingle(Sex::Female, 18, 60);
  CHECK(a != kNone && b != kNone);
  if (a == kNone || b == kNone) return;
  w.person(a).partner = b;
  w.person(b).partner = a;
  w.person(a).lastName = "Ives";
  w.person(b).lastName = "Calloway";
  w.touch(me, a).familiarity = 0.9; // the guest knows the groom best...
  w.touch(me, b).familiarity = 0.1; // ...but the cast prefers the Calloway
  NarrativeSources src;
  src.lifeEvents = oneStageEvents(R"(
    { "id": "t_sched", "stage": "Adult", "ageRange": [18, 120], "cooldownYears": 0.01,
      "trigger": { "when": ["self.partner != none", "!self.married", "wedding.scheduled"] }, "text": "x" },
    { "id": "t_attend", "stage": "Adult", "ageRange": [18, 120], "cooldownYears": 0.01, "weight": 1000,
      "trigger": { "when": ["wedding.attending", "wedding.family == 'Calloway'"], "cast": { "other": "a person being married" } },
      "text": "x" })");
  std::string err;
  CHECK(f.sim.loadNarrative(src, err));
  CHECK(f.sim.lifeEventGaps().empty());
  int sched = 0, attend = 0;
  bool schedBefore = true, attendInWeek = true, castCalloway = true;
  Day day = kNone;
  w.onLifeEvent = [&](const LifeEventReport& r) {
    if (r.eventId == "t_sched") {
      ++sched;
      schedBefore = schedBefore && day != kNone && r.day <= day;
    } else if (r.eventId == "t_attend") {
      ++attend;
      attendInWeek = attendInWeek && day != kNone && r.day >= day && r.day < day + kDaysPerWeek;
      castCalloway = castCalloway && r.other == b;
    }
  };
  // The yearly roll decides; the wedding is held weddingDelayWeeks later.
  w.cfg.romance.weddingChancePerYear = 100.0;
  sys::yearlySocial(w);
  CHECK(!w.person(me).married);
  CHECK(!w.person(a).married);
  for (const Wedding& wd : w.weddings)
    if (wd.a == a || wd.b == a) day = wd.day;
  CHECK(day == w.today + w.cfg.romance.weddingDelayWeeks * kDaysPerWeek);
  // The weddings live in the save.
  Simulation copy(everyWeekForThePlayer(), 1);
  CHECK(copy.load(f.sim.save(), err));
  CHECK(copy.world().weddings.size() == w.weddings.size());
  while (w.today < day + kDaysPerWeek) f.sim.stepDay();
  CHECK(sched >= 3);
  CHECK(schedBefore);
  CHECK(attend == 1);
  CHECK(attendInWeek);
  CHECK(castCalloway);
  CHECK(w.person(me).married && w.person(groom).married);
  CHECK(w.person(a).married && w.person(b).married);
  // A couple who part before the day aren't married.
  const PersonId c = f.findSingle(Sex::Male, 18, 70);
  const PersonId d = f.findSingle(Sex::Female, 18, 70);
  if (c != kNone && d != kNone) {
    w.person(c).partner = d;
    w.person(d).partner = c;
    sys::yearlySocial(w);
    w.person(c).partner = w.person(d).partner = kNone;
    for (int i = 0; i < 7 * 10; ++i) f.sim.stepDay();
    CHECK(!w.person(c).married && !w.person(d).married);
  }
  CHECK(w.weddings.empty());
}

TEST_CASE(a_rumor_about_you_is_cast_with_its_author) {
  Fixture f(9, everyWeekForThePlayer());
  World& w = f.w();
  f.makeAdult(Sex::Female, 30);
  const PersonId me = f.me().id;
  NarrativeSources src;
  src.lifeEvents = oneStageEvents(R"J(
    { "id": "t_rumor", "stage": "Adult", "ageRange": [18, 120], "cooldownYears": 0.01,
      "trigger": { "when": ["any(fact in last 30 days, kind in [Sabotage, Insult], actors contains self)"],
                   "cast": { "other": "the author of the rumor fact" } }, "text": "x" })J");
  std::string err;
  CHECK(f.sim.loadNarrative(src, err));
  CHECK(f.sim.lifeEventGaps().empty());
  std::vector<PersonId> others;
  w.onLifeEvent = [&](const LifeEventReport& r) {
    if (r.eventId == "t_rumor") others.push_back(r.other);
  };
  for (int i = 0; i < 7 * 5; ++i) f.sim.stepDay();
  CHECK(others.empty());
  PersonId author = kNone, bystander = kNone;
  for (PersonId id : w.living)
    if (id != me && w.person(id).present() && w.person(id).ageYears(w.today) >= 18 && w.person(id).ageYears(w.today) < 50) {
      if (author == kNone) author = id;
      else if (bystander == kNone) bystander = id;
    }
  CHECK(author != kNone && bystander != kNone);
  if (author == kNone || bystander == kNone) return;
  w.addFact(FactKind::Insult, 0.3, "insult", {author, me});
  w.addFact(FactKind::Insult, 0.3, "insult back", {me, bystander}); // newer, but self wrote it
  w.addFact(FactKind::Sabotage, 0.6, "about others", {bystander, author}); // not about self
  for (int i = 0; i < 7 * 2; ++i) f.sim.stepDay();
  CHECK(!others.empty());
  for (PersonId o : others) CHECK(o == author);
  for (int i = 0; i < 35; ++i) f.sim.stepDay();
  others.clear();
  for (int i = 0; i < 7 * 2; ++i) f.sim.stepDay();
  CHECK(others.empty());
  // The cast needs the condition it reads.
  NarrativeBank bank;
  CHECK(sys::loadLifeEvents(bank, oneStageEvents(R"({ "id": "t_x", "stage": "Adult",
    "trigger": { "when": ["self.present"], "cast": { "other": "the author of the rumor fact" } }, "text": "x" })"),
                            SimConfig{}, err));
  CHECK(bank.events.size() == 1 && !bank.events[0].live);
}

TEST_CASE(pets_die_of_age_and_households_keep_flags) {
  // The sim gives households pets (pets.chancePerYear) and they die of age.
  {
    SimConfig cfg;
    cfg.pets.chancePerYear = 1.0;
    cfg.pets.lifespanYearsMin = cfg.pets.lifespanYearsMax = 1.0;
    Simulation s(cfg, 3);
    s.generateTown();
    s.stepYears(2);
    int withPets = 0, mourned = 0;
    for (const Household& h : s.world().households) {
      withPets += h.hasFlag("pet") ? 1 : 0;
      mourned += h.petDiedOn != kNone ? 1 : 0;
      if (h.petDiedOn != kNone) CHECK(h.hasFlag("pet"));
    }
    CHECK(withPets >= 10);
    CHECK(mourned >= 10);
    SimConfig none;
    none.pets.chancePerYear = 0.0;
    Simulation t(none, 3);
    t.generateTown();
    t.stepYears(2);
    for (const Household& h : t.world().households) CHECK(!h.hasFlag("pet"));
  }
  SimConfig cfg = everyWeekForThePlayer();
  cfg.pets.chancePerYear = 0.0;
  Fixture f(9, cfg);
  World& w = f.w();
  NarrativeSources src;
  src.lifeEvents = oneStageEvents(R"(
    { "id": "t_pet", "stage": "Adult", "ageRange": [18, 120], "cooldownYears": 0.01, "weight": 1000,
      "trigger": { "when": ["self.household.flag.pet", "pet.died"] }, "text": "x" },
    { "id": "t_church", "stage": "Adult", "ageRange": [18, 120], "cooldownYears": 0.01,
      "trigger": { "when": ["self.household.flag.churchgoing"] }, "text": "x" },
    { "id": "t_join", "stage": "Adult", "ageRange": [18, 120], "cooldownYears": 99,
      "trigger": { "when": ["self.household.flag.churchgoing"] }, "text": "x",
      "choices": [ { "id": "t_join_yes", "label": "Join", "resultText": "x", "setsFlag": "household.quiet" } ] })");
  std::string err;
  CHECK(f.sim.loadNarrative(src, err));
  CHECK(f.sim.lifeEventGaps().empty());
  f.makeAdult(Sex::Female, 30);
  const HouseholdId hh = f.me().household;
  int pet = 0, church = 0, join = 0;
  bool afterDeath = true;
  w.onLifeEvent = [&](const LifeEventReport& r) {
    if (r.eventId == "t_pet") {
      ++pet;
      const Day died = w.household(hh).petDiedOn;
      afterDeath = afterDeath && died != kNone && r.day >= died && r.day - died <= w.cfg.narrative.petDiedDays;
    }
    church += r.eventId == "t_church";
    join += r.eventId == "t_join";
  };
  for (int d = 0; d < 7 * 3; ++d) f.sim.stepDay();
  CHECK(pet == 0 && church == 0);
  // The household's pet dies of age in three days.
  w.household(hh).flags.push_back("pet");
  w.household(hh).petDiesOn = w.today + 3;
  for (int d = 0; d < 7 * 7; ++d) f.sim.stepDay();
  CHECK(w.household(hh).petDiedOn != kNone);
  CHECK(w.household(hh).petDiesOn == kNone);
  CHECK(pet >= 2);
  CHECK(afterDeath);
  CHECK(church == 0);
  w.household(hh).flags.push_back("churchgoing");
  for (int d = 0; d < 7 * 6; ++d) f.sim.stepDay();
  CHECK(church >= 1);
  CHECK(join == 1);
  CHECK(f.me().household == hh);
  // A choice's setsFlag "household.<name>" goes on the household, not the person.
  CHECK(w.household(hh).hasFlag("quiet"));
  CHECK(!f.me().hasFlag("household.quiet"));
  Simulation copy(cfg, 1);
  CHECK(copy.load(f.sim.save(), err));
  CHECK(copy.world().household(hh).flags == w.household(hh).flags);
  CHECK(copy.world().household(hh).petDiedOn == w.household(hh).petDiedOn);
}

TEST_CASE(the_last_of_a_class_is_the_one_whose_classmates_are_all_gone) {
  SimConfig cfg = everyWeekForThePlayer();
  cfg.population.mortalityBase = cfg.population.gompertzA = 0.0; // nobody dies of age during the test
  Fixture f(9, cfg);
  World& w = f.w();
  NarrativeSources src;
  src.lifeEvents = oneStageEvents(R"(
    { "id": "t_zero", "stage": "Elder", "ageRange": [61, 200], "cooldownYears": 0.01,
      "trigger": { "when": ["self.classmates.remaining == 0", "self.classmates.count >= 1"] }, "text": "x" },
    { "id": "t_alias", "stage": "Elder", "ageRange": [61, 200], "cooldownYears": 0.01,
      "trigger": { "when": ["all classmates of self are dead or gone"] }, "text": "x" })");
  std::string err;
  CHECK(f.sim.loadNarrative(src, err));
  CHECK(f.sim.lifeEventGaps().empty());
  f.makeAdult(Sex::Male, 85); // older than any founder: nobody else in town was born then
  const PersonId me = f.me().id;
  PersonId mate = kNone;
  for (PersonId id : w.living)
    if (id != me && w.person(id).soul == kNone) {
      mate = id;
      break;
    }
  CHECK(mate != kNone);
  if (mate == kNone) return;
  int fired = 0;
  w.onLifeEvent = [&](const LifeEventReport& r) { fired += r.eventId == "t_zero" || r.eventId == "t_alias"; };
  for (int d = 0; d < 7 * 3; ++d) f.sim.stepDay();
  CHECK(fired == 0); // no class at all: not the last of one
  w.person(mate).birthDay = f.me().birthDay + 200; // a classmate, still here
  for (int d = 0; d < 7 * 3; ++d) f.sim.stepDay();
  CHECK(fired == 0);
  sys::emigrate(w, mate);
  w.refreshLiving();
  for (int d = 0; d < 7 * 3; ++d) f.sim.stepDay();
  CHECK(fired >= 2);
}

// ---- Haunting (loop_haunting) -----------------------------------------------

namespace {
// An enemy of the player who lives in a household with a woman who is expecting
// in `dueInDays`. Returns the enemy.
PersonId hauntSetup(Fixture& f, int dueInDays) {
  World& w = f.w();
  f.makeAdult(Sex::Male, 50);
  const PersonId me = f.me().id;
  const PersonId enemy = f.findSingle(Sex::Female, 22, 38);
  if (enemy == kNone) return kNone;
  w.touch(me, enemy).affinity = -0.9;
  w.touch(enemy, me).affinity = -0.9;
  w.person(enemy).pregnancyDue = w.today + dueInDays;
  w.person(enemy).pregnancyFather = kNone;
  return enemy;
}
} // namespace

TEST_CASE(haunting_is_born_under_the_enemys_roof_when_the_gap_is_short) {
  SimConfig cfg;
  cfg.reincarnation.gapBuckets = {{3, 3, 1.0}}; // every gap rolls 3 years
  cfg.romance.bondThreshold = 2.0;
  Fixture f(31, cfg);
  const PersonId enemy = hauntSetup(f, 4 * kDaysPerYear);
  CHECK(enemy != kNone);
  const PersonId me = f.me().id;
  f.sim.player().die("Fell", false);
  World& w = f.w();
  CHECK(w.rebirth.causalRule == "haunting");
  CHECK(std::find(w.rebirth.enemies.begin(), w.rebirth.enemies.end(), enemy) != w.rebirth.enemies.end());
  CHECK(w.rebirth.hauntUntil == w.person(me).deathDay + 20 * kDaysPerYear);
  {
    const std::string bytes = f.sim.save();
    std::string err;
    CHECK_MSG(f.sim.load(bytes, err), err);
    CHECK(f.w().rebirth.causalRule == "haunting" && !f.w().rebirth.enemies.empty());
  }
  CHECK(f.sim.resolveAfterlife());
  const Soul& s = f.w().soul(f.sim.playerSoul());
  CHECK(s.lastCausalRule == "haunting");
  CHECK(s.hasAchievement("Haunting"));
  const Person& now = f.me();
  bool underRoof = now.mother == enemy || now.father == enemy;
  if (now.household != kNone)
    for (PersonId m : f.w().household(now.household).members) underRoof = underRoof || m == enemy;
  CHECK(underRoof);
}

TEST_CASE(haunting_needs_a_short_gap_a_living_enemy_and_no_suicide) {
  {
    SimConfig cfg;
    cfg.reincarnation.gapBuckets = {{30, 30, 1.0}}; // the gap rolls over the window
    Fixture f(31, cfg);
    CHECK(hauntSetup(f, 4 * kDaysPerYear) != kNone);
    f.sim.player().die("Fell", false);
    CHECK(f.w().rebirth.causalRule.empty());
  }
  {
    SimConfig cfg;
    cfg.reincarnation.gapBuckets = {{3, 3, 1.0}};
    Fixture f(31, cfg);
    CHECK(hauntSetup(f, 4 * kDaysPerYear) != kNone);
    f.sim.player().die("Chosen", true); // suicide never counts
    CHECK(f.w().rebirth.causalRule.empty());
  }
  {
    SimConfig cfg;
    cfg.reincarnation.gapBuckets = {{3, 3, 1.0}};
    Fixture f(31, cfg);
    f.makeAdult(Sex::Male, 50);
    for (PersonId c : f.w().contacts(f.me().id)) f.w().touch(f.me().id, c).affinity = 0.2; // nobody hated
    f.sim.player().die("Fell", false);
    CHECK(f.w().rebirth.causalRule.empty());
  }
  {
    SimConfig cfg; // the enemy leaves town with no child on the way: ordinary birth resumes
    cfg.reincarnation.gapBuckets = {{3, 3, 1.0}};
    Fixture f(31, cfg);
    const PersonId enemy = hauntSetup(f, 4 * kDaysPerYear);
    for (PersonId c : f.w().contacts(f.me().id))
      if (c != enemy) f.w().touch(f.me().id, c).affinity = 0.2;
    f.sim.player().die("Fell", false);
    CHECK(f.w().rebirth.causalRule == "haunting");
    f.w().person(enemy).pregnancyDue = kNone;
    f.w().person(enemy).emigrated = true;
    f.sim.step();
    CHECK(f.w().rebirth.causalRule.empty() && f.w().rebirth.enemies.empty());
    CHECK(f.w().rebirth.gapYears == 3); // the gap already rolled stands
  }
}

TEST_CASE(haunting_waits_for_a_child_under_their_roof_and_no_longer) {
  {
    SimConfig cfg; // an enemy whose household never expects: the haunting lapses a birth window after the gap
    cfg.reincarnation.gapBuckets = {{3, 3, 1.0}};
    cfg.romance.bondThreshold = 2.0;
    Fixture f(31, cfg);
    const PersonId enemy = hauntSetup(f, 4 * kDaysPerYear);
    f.w().person(enemy).pregnancyDue = kNone;
    f.sim.player().die("Fell", false);
    CHECK(f.w().rebirth.causalRule == "haunting");
    const Day lapse = f.w().rebirth.earliestBirth + Day(f.w().cfg.reincarnation.birthWindowYears * kDaysPerYear);
    while (f.w().today < lapse - 7 && f.w().runState == RunState::Afterlife) {
      f.sim.step();
      if (f.w().today < lapse - 7) CHECK(f.w().rebirth.causalRule == "haunting");
    }
    for (int i = 0; i < 3 && !f.w().rebirth.causalRule.empty(); ++i) f.sim.step();
    CHECK(f.w().runState != RunState::Afterlife || f.w().rebirth.causalRule.empty());
  }
  {
    SimConfig cfg; // the enemy dies with his child on the way: the haunting holds and takes that child
    cfg.reincarnation.gapBuckets = {{3, 3, 1.0}};
    cfg.romance.bondThreshold = 2.0;
    Fixture f(31, cfg);
    f.makeAdult(Sex::Male, 50);
    const PersonId me = f.me().id;
    World& w = f.w();
    const PersonId enemy = f.findSingle(Sex::Male, 25, 45);
    const PersonId mother = f.findSingle(Sex::Female, 22, 38);
    CHECK(enemy != kNone && mother != kNone);
    for (PersonId c : w.contacts(me)) w.touch(me, c).affinity = 0.2;
    w.touch(me, enemy).affinity = -0.9;
    w.person(mother).pregnancyDue = w.today + 4 * kDaysPerYear;
    w.person(mother).pregnancyFather = enemy;
    f.sim.player().die("Fell", false);
    CHECK(w.rebirth.causalRule == "haunting");
    sys::kill(w, enemy, "Illness", DeathKind::Illness);
    f.sim.step();
    CHECK(w.rebirth.causalRule == "haunting");
    CHECK(f.sim.resolveAfterlife());
    CHECK(f.w().soul(f.sim.playerSoul()).lastCausalRule == "haunting");
    CHECK(f.me().mother == mother && f.me().father == enemy);
  }
}

// ---- BLD-06: lots owned apart from living there -----------------------------

TEST_CASE(a_household_buys_an_empty_lot_builds_and_moves_in) {
  Fixture f(12);
  f.makeAdult(Sex::Female, 30);
  World& w = f.w();
  PlayerApi& api = f.sim.player();
  // Make one house an empty lot nobody lives on.
  BuildingId lot = kNone;
  for (auto& b : w.buildings)
    if (b.kind == BuildingKind::House && b.occupant == kNone) {
      lot = b.id;
      break;
    }
  if (lot == kNone) {
    for (auto& b : w.buildings)
      if (b.kind == BuildingKind::House && b.occupant != f.me().household && b.occupant != kNone) {
        sys::moveHousehold(w, b.occupant, kNone);
        lot = b.id;
        break;
      }
  }
  CHECK(lot != kNone);
  w.building(lot).condition = 0.0;
  const int gen = w.building(lot).generation;
  CHECK(sys::stageOf(w, w.building(lot)) == BuildingStage::EmptyLot);
  const HouseholdId hh = f.me().household;
  CHECK(hh != kNone);
  CHECK(f.sim.lotOwner(lot) == kNone);
  CHECK(f.sim.lotOwner(-3) == kNone);
  w.household(hh).wealth = 100;
  CHECK(!api.buyLot(lot, 500));                       // can't afford it
  CHECK(!api.buyLot(lot, std::nan("")));              // NaN reads as the default price (still too dear)
  CHECK(w.building(lot).owner == kNone);
  CHECK(!api.moveHome(lot));                          // not theirs
  w.household(hh).wealth = 1000;
  const double town = w.treasury;
  CHECK(api.buyLot(lot, 500));
  CHECK(f.sim.lotOwner(lot) == hh);
  CHECK(w.household(hh).wealth == 500 && w.treasury == town + 500);
  CHECK(w.records.back().kind == RecordKind::Deed);
  CHECK(!api.buyLot(lot, 0));                         // already owned
  // The town neither hands it to anyone nor rebuilds it.
  // Build mode finished the house: it stands again, and still the town gives it to
  // nobody, even with a family looking for a home.
  f.sim.markBuilt(lot);
  CHECK(sys::stageOf(w, w.building(lot)) != BuildingStage::EmptyLot);
  CHECK(sys::findFreeHouse(w) != lot);
  const PersonId lodger = f.findSingle(Sex::Male, 25, 60);
  CHECK(lodger != kNone);
  const HouseholdId homeless = sys::newHouseholdFor(w, lodger, "Lodger");
  for (int i = 0; i < 8; ++i) f.sim.step();
  CHECK(w.building(lot).occupant == kNone);
  CHECK(w.household(homeless).home != lot);
  CHECK(w.building(lot).generation == gen);
  // Saved and loaded.
  {
    const std::string bytes = f.sim.save();
    std::string err;
    CHECK_MSG(f.sim.load(bytes, err), err);
    CHECK(f.sim.lotOwner(lot) == hh);
  }
  World& w2 = f.w();
  if (f.sim.player().alive()) {
    CHECK(f.sim.player().moveHome(lot));
    CHECK(w2.household(hh).home == lot && w2.building(lot).occupant == hh);
    CHECK(sys::stageOf(w2, w2.building(lot)) != BuildingStage::EmptyLot);
    CHECK(w2.building(lot).condition > 90);
    CHECK(w2.building(lot).generation == gen); // build mode keeps its plan
    CHECK(!f.sim.player().moveHome(lot));       // already home
  }
}

TEST_CASE(an_owned_lot_returns_to_the_town_when_its_household_is_gone) {
  Fixture f(12);
  f.makeAdult(Sex::Female, 30);
  World& w = f.w();
  BuildingId lot = kNone;
  for (auto& b : w.buildings)
    if (b.kind == BuildingKind::House && b.occupant != f.me().household && b.occupant != kNone) {
      sys::moveHousehold(w, b.occupant, kNone);
      lot = b.id;
      break;
    }
  CHECK(lot != kNone);
  w.building(lot).condition = 0.0;
  const PersonId me = f.me().id;
  const HouseholdId solo = sys::newHouseholdFor(w, me, "Solo");
  w.household(solo).wealth = 5000;
  CHECK(f.sim.player().buyLot(lot));                  // the default price
  CHECK(w.household(solo).wealth == 5000 - w.cfg.economy.defaultLotPrice);
  f.sim.player().die("Fell", false);                  // the household dies with her
  CHECK(w.building(lot).owner == kNone);
}

TEST_CASE(a_bought_lot_follows_the_player_to_a_new_household) {
  Fixture f(12);
  f.makeAdult(Sex::Female, 30);
  World& w = f.w();
  BuildingId lot = kNone;
  for (auto& b : w.buildings)
    if (b.kind == BuildingKind::House && b.occupant != f.me().household && b.occupant != kNone) {
      sys::moveHousehold(w, b.occupant, kNone);
      lot = b.id;
      break;
    }
  CHECK(lot != kNone);
  w.building(lot).condition = 0.0;
  const HouseholdId parents = f.me().household;
  w.household(parents).wealth = 5000;
  CHECK(f.sim.player().buyLot(lot, 300));
  const HouseholdId mine = sys::newHouseholdFor(w, f.me().id, "Mine"); // she moves out
  CHECK(f.sim.lotOwner(lot) == mine);
  f.sim.markBuilt(lot);
  CHECK(f.sim.player().moveHome(lot));
  CHECK(w.household(mine).home == lot);
}

TEST_CASE(an_achievement_during_the_time_skip_keeps_the_save_loadable) {
  Fixture f(5);
  f.makeAdult(Sex::Male, 40);
  f.sim.player().die("Fell", false);
  World& w = f.w();
  CHECK(w.runState == RunState::Afterlife);
  sys::grant(w, f.sim.playerSoul(), "Test While Dead");
  CHECK(w.facts.back().kind == FactKind::Achievement && w.facts.back().actors.empty());
  // A save written before the fix: the fact named kNone.
  w.facts.back().actors = {kNone};
  const std::string bytes = f.sim.save();
  std::string err;
  CHECK_MSG(f.sim.load(bytes, err), err);
  CHECK(f.w().facts.back().actors.empty());
  CHECK(f.sim.resolveAfterlife());
}

// ---- QA-20 Long Table, QA-21 Unmarked ----------------------------------------

namespace {
// The player (a woman of 25) with a partner who wants no children at all.
PersonId reluctantPartner(Fixture& f, double affinity) {
  World& w = f.w();
  f.makeAdult(Sex::Female, 25);
  const PersonId me = f.me().id;
  const PersonId him = f.findSingle(Sex::Male, 22, 40);
  if (him == kNone) return kNone;
  w.person(me).partner = him;
  w.person(him).partner = me;
  w.person(him).traits.familyDesire = 0.0; // desiredChildren = 0
  w.touch(him, me).affinity = affinity;
  w.touch(me, him).affinity = 0.9;
  f.agent.child = true;
  return him;
}
} // namespace

TEST_CASE(long_table_a_fond_partner_goes_along_with_more_children) {
  SimConfig cfg;
  cfg.romance.conceptionChancePerWeek = 1.0;
  {
    Fixture f(8, cfg);
    CHECK(reluctantPartner(f, 0.8) != kNone);
    for (int i = 0; i < 4 && f.me().pregnancyDue == kNone; ++i) f.sim.step();
    CHECK(f.me().pregnancyDue != kNone);
  }
  {
    Fixture f(8, cfg); // not fond enough: no
    CHECK(reluctantPartner(f, 0.1) != kNone);
    for (int i = 0; i < 4; ++i) f.sim.step();
    CHECK(f.me().pregnancyDue == kNone);
  }
  {
    SimConfig none = cfg; // and only up to a few more than they wanted
    none.romance.partnerYieldExtraChildren = 0;
    Fixture f(8, none);
    CHECK(reluctantPartner(f, 0.8) != kNone);
    for (int i = 0; i < 4; ++i) f.sim.step();
    CHECK(f.me().pregnancyDue == kNone);
  }
}

namespace {
// The player alone in their own household, nobody's kin.
void aloneInTheWorld(Fixture& f) {
  World& w = f.w();
  f.makeAdult(Sex::Male, 70);
  const PersonId me = f.me().id;
  const HouseholdId hh = f.me().household;
  if (hh != kNone) {
    for (PersonId m : w.household(hh).members)
      if (m != me) w.person(m).household = kNone;
    w.household(hh).members = {me};
    w.household(hh).wealth = 0;
  }
}
} // namespace

TEST_CASE(unmarked_needs_no_stone_and_nobody_who_really_knew_you) {
  {
    SimConfig cfg;
    cfg.legacy.unmarkedMinFamiliarity = 1.01; // nobody knew them that well
    cfg.legacy.headstoneUnknownChance = 0.0;
    Fixture f(14, cfg);
    aloneInTheWorld(f);
    const PersonId me = f.me().id;
    CHECK(f.me().children.empty() && f.me().partner == kNone);
    f.sim.player().die("Old age", false);
    CHECK(f.w().person(me).headstone == kNone);
    CHECK(f.w().soul(f.sim.playerSoul()).hasAchievement("Unmarked"));
  }
  {
    SimConfig cfg;
    cfg.legacy.headstoneUnknownChance = 0.0;
    cfg.legacy.headstoneBaseChance = 0.0;
    cfg.legacy.headstonePerMourner = 0.0;
    cfg.legacy.headstoneWealthBonus = 0.0;
    Fixture f(14, cfg); // one old friend who knew them well: not Unmarked
    aloneInTheWorld(f);
    const PersonId me = f.me().id;
    PersonId friendId = kNone;
    for (PersonId id : f.w().living)
      if (id != me && f.w().person(id).ageYears(f.w().today) >= 30 && friendId == kNone) friendId = id;
    CHECK(friendId != kNone);
    if (friendId == kNone) return;
    f.w().touch(friendId, me).familiarity = 0.95;
    f.w().touch(friendId, me).affinity = 0.5;
    f.w().touch(me, friendId).familiarity = 0.95; // contacts run both ways
    f.sim.player().die("Old age", false);
    CHECK(f.w().person(me).headstone == kNone);
    CHECK(sys::peopleWhoKnew(f.w(), me) >= 1);
    CHECK(!f.w().soul(f.sim.playerSoul()).hasAchievement("Unmarked"));
  }
  {
    SimConfig cfg;
    cfg.legacy.unmarkedMinFamiliarity = 1.01; // only kin can count
    cfg.legacy.headstoneUnknownChance = 0.0;
    cfg.legacy.headstoneBaseChance = 0.0;
    cfg.legacy.headstonePerMourner = 0.0;
    cfg.legacy.headstoneWealthBonus = 0.0;
    // A living partner knew them: not Unmarked. Kin still raise the odds of a stone
    // (+0.25), so try towns until one leaves them without one.
    bool tried = false;
    for (uint64_t seed = 14; seed < 40 && !tried; ++seed) {
      Fixture f(seed, cfg);
      aloneInTheWorld(f);
      const PersonId me = f.me().id;
      const PersonId wife = f.findSingle(Sex::Female, 30, 90);
      if (wife == kNone) continue;
      f.w().person(me).partner = wife;
      f.w().person(wife).partner = me;
      f.sim.player().die("Old age", false);
      if (f.w().person(me).headstone != kNone) continue;
      tried = true;
      CHECK(!f.w().soul(f.sim.playerSoul()).hasAchievement("Unmarked"));
    }
    CHECK(tried);
  }
}

TEST_CASE(keep_to_yourself_shuts_out_everyone_but_the_household) {
  // Off by default, and the switch changes nothing until it's used.
  {
    Fixture a(21), b(21);
    CHECK(!a.sim.player().keepsToSelf());
    b.sim.player().keepToYourself(false);
    a.sim.stepYears(3);
    b.sim.stepYears(3);
    CHECK(a.sim.stateHash() == b.sim.stateHash());
  }
  Fixture f(21);
  f.makeAdult(Sex::Female, 30);
  const PersonId me = f.me().id;
  PlayerApi& api = f.sim.player();
  api.keepToYourself(true);
  CHECK(api.keepsToSelf());
  CHECK(f.w().person(me).keepsToSelf);

  auto inMyHouse = [&](PersonId c) {
    const HouseholdId h = f.w().person(me).household;
    return h != kNone && f.w().person(c).household == h;
  };
  // Someone outside who knew the character well.
  PersonId outsider = kNone;
  for (PersonId id : f.w().living)
    if (id != me && !inMyHouse(id) && f.w().person(id).ageYears(f.w().today) >= 20) {
      outsider = id;
      break;
    }
  CHECK(outsider != kNone);
  if (outsider == kNone) return;
  f.w().touch(outsider, me).familiarity = 0.9;
  f.w().touch(me, outsider).familiarity = 0.9;

  PersonId housemate = kNone;
  for (PersonId id : f.w().living)
    if (id != me && inMyHouse(id) && f.w().person(id).ageYears(f.w().today) >= 3) housemate = id;
  std::map<PersonId, double> before;
  for (PersonId c : f.w().contacts(me))
    if (const Opinion* o = f.w().opinion(c, me)) before[c] = o->familiarity;
  const Day start = f.w().today;
  f.sim.stepYears(1);
  // Nobody outside the household has dealt with them, and they are fading.
  int outsiders = 0;
  for (PersonId c : f.w().contacts(me)) {
    const Opinion* o = f.w().opinion(c, me);
    if (!o || c == me || inMyHouse(c) || !f.w().person(c).alive()) continue;
    ++outsiders;
    auto it = before.find(c);
    if (it != before.end()) CHECK(o->familiarity <= it->second + 1e-9 || o->familiarity <= 0.1 + 1e-9);
    CHECK(o->lastContact <= start || before.find(c) == before.end()); // no interaction with anyone outside
  }
  CHECK(outsiders > 0);
  // ...but the household still deals with them.
  CHECK(housemate != kNone);
  if (housemate != kNone) CHECK(f.w().opinion(housemate, me) && f.w().opinion(housemate, me)->lastContact > start);
  CHECK(f.w().opinion(outsider, me)->familiarity <= 0.9 - 50 * f.w().cfg.social.keepToSelfFadePerWeek + 1e-9);
  CHECK(f.w().opinion(outsider, me)->lastContact < start + 1); // no interaction since

  // The player's own verbs still work.
  const double fam = f.w().opinion(outsider, me)->familiarity;
  while (api.actionsLeft() == 0) f.sim.stepDay();
  CHECK(api.befriend(outsider));
  CHECK(f.w().opinion(outsider, me)->familiarity > fam);

  // It persists through a save.
  std::string err;
  const std::string snap = f.sim.save();
  Simulation g(SimConfig{}, 1);
  TestAgent agent;
  g.setAgent(&agent);
  CHECK(g.load(snap, err));
  CHECK(g.player().keepsToSelf());
  api.keepToYourself(false);
  CHECK(!api.keepsToSelf());
}

TEST_CASE(keeping_to_yourself_keeps_you_out_of_other_peoples_stories) {
  // Social life events cast a solitary character only at keepToSelfCastChance.
  auto castsOfMeIn = [](double chance, bool on, uint64_t seed) {
    SimConfig cfg;
    cfg.social.keepToSelfCastChance = chance;
    Simulation sim(cfg, seed);
    std::string err;
    CHECK(sim.loadNarrative(allNarrative(), err));
    sim.generateTown();
    TestAgent agent;
    sim.startRun(&agent);
    World& w = sim.world();
    const PersonId me = sim.player().self().id;
    sim.player().self().birthDay = w.today - yearsToDays(30);
    sim.player().keepToYourself(on);
    int n = 0;
    w.onLifeEvent = [&](const LifeEventReport& r) {
      if (r.other != me || r.subject == me) return;
      const PersonId h = w.person(me).household;
      if (h != kNone && w.person(r.subject).household == h) return; // the household is exempt
      const Person& s = w.person(r.subject);
      if (s.partner == me || s.latePartner == me || s.mother == me || s.father == me) return; // kin casts
      const Person& m = w.person(me);
      if (m.mother == r.subject || m.father == r.subject || s.killedBy == me) return;
      ++n;
    };
    for (int week = 0; week < 52 * 15 && sim.player().alive(); ++week) sim.step();
    return n;
  };
  // Several towns: whether anyone casts you in 15 years of one town is luck.
  auto castsOfMe = [&](double chance, bool on) {
    int n = 0;
    for (uint64_t seed : {31u, 32u, 33u, 34u}) n += castsOfMeIn(chance, on, seed);
    return n;
  };
  const int open = castsOfMe(0.0, false);
  const int shut = castsOfMe(0.0, true);
  CHECK(open > 0);
  CHECK(shut == 0);
}

// ---- Event feed (SIM-04) ----------------------------------------------------

TEST_CASE(the_event_feed_reports_in_order_and_never_changes_history) {
  Fixture off(21), on(21);
  on.sim.enableEventFeed(true);
  std::vector<SimEvent> all;
  for (int week = 0; week < 5 * kWeeksPerYear; ++week) {
    off.sim.step();
    on.sim.step();
    for (auto& e : on.sim.takeEvents()) all.push_back(std::move(e));
  }
  CHECK(off.sim.stateHash() == on.sim.stateHash());
  CHECK(std::equal(std::begin(off.w().textRng.state), std::end(off.w().textRng.state), std::begin(on.w().textRng.state)));
  CHECK(off.sim.takeEvents().empty()); // off: nothing recorded
  int facts = 0, births = 0;
  Day last = 0;
  bool ordered = true;
  for (const auto& e : all) {
    ordered = ordered && e.day >= last;
    last = e.day;
    facts += e.kind == SimEventKind::Fact;
    if (e.kind == SimEventKind::Birth) {
      ++births;
      CHECK(on.w().person(e.subject).birthDay == e.day && on.w().person(e.subject).mother == e.other);
    }
    if (e.kind == SimEventKind::Fact) CHECK(on.w().fact(e.fact).kind == e.factKind);
    if (e.kind == SimEventKind::Death) CHECK(on.w().person(e.subject).deathDay == e.day);
  }
  CHECK(ordered);
  CHECK(births > 0);
  // Every fact of the five years is in the feed, once.
  int factsSince = 0;
  for (const auto& f : on.w().facts) factsSince += f.day > off.w().today - 5 * kDaysPerYear;
  CHECK(facts == factsSince);
  CHECK(on.sim.takeEvents().empty()); // drained
}

TEST_CASE(the_gap_summary_tells_what_the_time_skip_changed) {
  Fixture f(5);
  f.sim.enableEventFeed(true);
  f.makeAdult(Sex::Male, 40);
  const PersonId me = f.me().id;
  const SoulId soul = f.sim.playerSoul();
  CHECK(!f.sim.lastGap().valid);
  f.sim.player().die("Fell", false);
  const Day died = f.w().today;
  CHECK(f.sim.resolveAfterlife());
  const GapSummary& g = f.sim.lastGap();
  CHECK(g.valid && g.beforeKnown);
  CHECK(g.soul == soul && g.previous == me && g.rebornAs == f.me().id);
  CHECK(g.deathDay == died && g.endDay == f.w().today);
  CHECK(g.gapYears == (g.endDay - g.deathDay) / kDaysPerYear);
  CHECK(g.buildings.size() == f.w().buildings.size());
  CHECK(g.remembered == f.w().soul(soul).pastLifeFacts);
  CHECK(std::find(g.births.begin(), g.births.end(), g.rebornAs) == g.births.end());
  CHECK(std::find(g.deaths.begin(), g.deaths.end(), me) == g.deaths.end());
  for (PersonId b : g.births) CHECK(f.w().person(b).birthDay > died);
  for (PersonId d : g.deaths) CHECK(f.w().person(d).deathDay >= died);
  CHECK(std::is_sorted(g.births.begin(), g.births.end()));
  bool aged = false;
  for (const auto& c : g.buildings) { // "after" = at the rebirth (the week's upkeep may follow)
    CHECK(c.building >= 0 && size_t(c.building) < f.w().buildings.size());
    aged = aged || c.conditionBefore != c.conditionAfter;
  }
  CHECK(g.gapYears < 2 || aged);
  for (FactId m : g.moves)
    CHECK(f.w().fact(m).kind == FactKind::MovedIn || f.w().fact(m).kind == FactKind::MovedOut);
  // The feed has the death, then the rebirth, in that order.
  const auto events = f.sim.takeEvents();
  int deathAt = -1, rebirthAt = -1;
  for (size_t i = 0; i < events.size(); ++i) {
    if (events[i].kind == SimEventKind::Death && events[i].subject == me) deathAt = int(i);
    if (events[i].kind == SimEventKind::Rebirth) {
      rebirthAt = int(i);
      CHECK(events[i].subject == g.rebornAs && events[i].other == me);
    }
  }
  CHECK(deathAt >= 0 && rebirthAt > deathAt);
}

TEST_CASE(the_feed_on_or_off_keeps_the_hash_across_death_and_rebirth) {
  Fixture off(7), on(7);
  on.sim.enableEventFeed(true);
  int moved = 0, stages = 0, deaths = 0, rebirths = 0;
  for (int life = 0; life < 2; ++life) {
    for (Fixture* f : {&off, &on}) {
      f->sim.stepYears(3);
      if (f->sim.state() != RunState::Alive) continue;
      f->sim.player().die("Fell", false);
      f->sim.resolveAfterlife();
    }
    CHECK(off.sim.stateHash() == on.sim.stateHash());
    for (const auto& e : on.sim.takeEvents()) {
      moved += e.kind == SimEventKind::Moved;
      stages += e.kind == SimEventKind::BuildingStage;
      deaths += e.kind == SimEventKind::Death;
      rebirths += e.kind == SimEventKind::Rebirth;
      if (e.kind == SimEventKind::BuildingStage) CHECK(e.stageBefore != e.stageAfter && e.building != kNone);
      if (e.kind == SimEventKind::Moved) CHECK(e.building != e.fromBuilding);
    }
  }
  CHECK(moved > 0 && stages > 0 && deaths > 0);
  CHECK(rebirths >= 1);
}

TEST_CASE(a_load_keeps_the_feed_switch_and_empties_the_list) {
  Fixture f(5);
  f.sim.enableEventFeed(true);
  f.makeAdult(Sex::Male, 40);
  f.sim.player().die("Fell", false); // mid-gap save: the "before" is lost on load
  for (int i = 0; i < 3; ++i) f.sim.step();
  const std::string bytes = f.sim.save();
  CHECK(!f.w().events.empty());
  std::string err;
  CHECK_MSG(f.sim.load(bytes, err), err);
  CHECK(f.sim.eventFeedEnabled());
  CHECK(f.w().events.empty());
  CHECK(f.sim.resolveAfterlife());
  CHECK(f.sim.lastGap().valid && !f.sim.lastGap().beforeKnown);
  for (const auto& c : f.sim.lastGap().buildings) CHECK(c.conditionBefore == c.conditionAfter);
  f.sim.enableEventFeed(false);
  CHECK(f.w().events.empty());
}


// ---- Return to Sender, Family Resemblance, The Same Name (QA-19) ------------

TEST_CASE(return_to_sender_comes_back_when_your_letter_is_delivered) {
  SimConfig cfg;
  cfg.romance.bondThreshold = 2.0;
  Fixture f(33, cfg);
  f.makeAdult(Sex::Male, 50);
  World& w = f.w();
  const RecordId letter = f.sim.player().writeDeadLetter("See you soon.", w.year() + 6);
  CHECK(letter != kNone);
  f.sim.player().die("Fell", false);
  CHECK(w.rebirth.causalRule == "return_to_sender");
  CHECK(w.rebirth.letter == letter);
  const Day due = w.record(letter).deliverOn;
  CHECK(w.rebirth.earliestBirth == due);
  {
    const std::string bytes = f.sim.save();
    std::string err;
    CHECK_MSG(f.sim.load(bytes, err), err);
    CHECK(f.w().rebirth.letter == letter);
  }
  CHECK(f.sim.resolveAfterlife());
  CHECK(f.me().birthDay >= due);
  for (const Person& p : f.w().people) { // the first birth in town on or after the day
    bool bornHere = false; // immigrants' children were born elsewhere
    for (const Fact& fact : f.w().facts)
      bornHere = bornHere || (fact.kind == FactKind::Birth && !fact.actors.empty() && fact.actors[0] == p.id);
    CHECK(!(bornHere && p.birthDay >= due && p.birthDay < f.me().birthDay));
  }
  const Soul& s = f.w().soul(f.sim.playerSoul());
  CHECK(s.lastCausalRule == "return_to_sender" && s.hasAchievement("Return to Sender"));
  // The new self has to live to school age to read it: no illness or accidents from here.
  f.w().cfg.population.infantMortality = f.w().cfg.population.mortalityBase = f.w().cfg.population.gompertzA = 0.0;
  f.w().cfg.health.accidentPerYear = 0.0;
  f.sim.step();
  CHECK(!f.w().record(letter).delivered); // it waits until the new self is school age (NAR-11)
  for (int i = 0; i < 6 * 52 && !f.w().record(letter).delivered; ++i) f.sim.step();
  CHECK(f.w().record(letter).delivered);
}

TEST_CASE(return_to_sender_needs_a_letter_due_after_the_gap_that_survives) {
  {
    Fixture f(33); // due too soon (inside the minimum gap): an ordinary roll
    f.makeAdult(Sex::Male, 50);
    CHECK(f.sim.player().writeDeadLetter("Soon.", f.w().year() + 1) != kNone);
    f.sim.player().die("Fell", false);
    CHECK(f.w().rebirth.causalRule != "return_to_sender");
  }
  {
    Fixture f(33); // suicide never counts
    f.makeAdult(Sex::Male, 50);
    CHECK(f.sim.player().writeDeadLetter("Later.", f.w().year() + 6) != kNone);
    f.sim.player().die("Fell", true);
    CHECK(f.w().rebirth.causalRule != "return_to_sender");
  }
  {
    Fixture f(33); // the letter burns: back to the roll, from the death
    f.makeAdult(Sex::Male, 50);
    const RecordId letter = f.sim.player().writeDeadLetter("Later.", f.w().year() + 6);
    f.sim.player().die("Fell", false);
    CHECK(f.w().rebirth.causalRule == "return_to_sender");
    f.w().record(letter).destroyed = true;
    f.sim.step();
    CHECK(f.w().rebirth.causalRule.empty() && f.w().rebirth.letter == kNone);
    CHECK(f.w().rebirth.earliestBirth == f.w().rebirth.deathDay + f.w().rebirth.gapYears * kDaysPerYear);
  }
}

namespace {
// A sworn enemy of the player, a young woman expecting in `dueInDays`, kills them.
PersonId cradleSetup(Fixture& f, int dueInDays, double affinity) {
  World& w = f.w();
  f.makeAdult(Sex::Male, 50);
  const PersonId me = f.me().id;
  const PersonId killer = f.findSingle(Sex::Female, 22, 38);
  if (killer == kNone) return kNone;
  w.touch(me, killer).affinity = affinity;
  w.person(killer).pregnancyDue = w.today + dueInDays;
  w.person(killer).pregnancyFather = kNone;
  sys::killBy(w, me, killer, "Killed by " + w.nameOf(killer), true);
  return killer;
}
} // namespace

TEST_CASE(family_resemblance_is_born_to_the_sworn_enemy_who_killed_you) {
  SimConfig cfg;
  cfg.romance.bondThreshold = 2.0;
  Fixture f(31, cfg);
  const PersonId me = f.me().id;
  const PersonId killer = cradleSetup(f, 3 * kDaysPerYear, -0.9);
  CHECK(killer != kNone);
  World& w = f.w();
  CHECK(w.person(me).deathKind == DeathKind::Killed);
  CHECK(w.rebirth.causalRule == "killers_cradle" && w.rebirth.killer == killer);
  CHECK(w.rebirth.earliestBirth == w.rebirth.deathDay + 2 * kDaysPerYear);
  CHECK(f.sim.resolveAfterlife());
  const Soul& s = f.w().soul(f.sim.playerSoul());
  CHECK(s.lastCausalRule == "killers_cradle" && s.hasAchievement("Family Resemblance"));
  CHECK(f.me().mother == killer);
  CHECK(std::binary_search(s.pastEnemies.begin(), s.pastEnemies.end(), killer));
}

TEST_CASE(a_will_for_the_house_outranks_a_letter_to_yourself) {
  // Narrative priority: Your Own Heir (5) before Return to Sender (6).
  SimConfig cfg;
  const auto& rules = cfg.reincarnation.causalRules;
  auto pos = [&](const char* id) {
    for (size_t i = 0; i < rules.size(); ++i)
      if (rules[i].id == id) return int(i);
    return -1;
  };
  CHECK(pos("killers_cradle") < pos("your_own_heir"));
  CHECK(pos("your_own_heir") < pos("return_to_sender"));
  CHECK(pos("return_to_sender") < pos("marrows_bet"));
  CHECK(pos("marrows_bet") < pos("haunting"));
}

TEST_CASE(family_resemblance_needs_a_sworn_enemy_and_their_line) {
  {
    Fixture f(31); // killed by someone you didn't hate: no loop
    CHECK(cradleSetup(f, 3 * kDaysPerYear, 0.2) != kNone);
    CHECK(f.w().rebirth.causalRule != "killers_cradle");
  }
  {
    SimConfig cfg;
    cfg.romance.bondThreshold = 2.0;
    Fixture f(31, cfg); // the killer dies with no child on the way: the loop breaks
    const PersonId killer = cradleSetup(f, 3 * kDaysPerYear, -0.9);
    CHECK(f.w().rebirth.causalRule == "killers_cradle");
    f.w().person(killer).pregnancyDue = kNone;
    sys::kill(f.w(), killer, "Illness");
    f.sim.step();
    CHECK(f.w().rebirth.causalRule != "killers_cradle" && f.w().rebirth.killer == kNone);
  }
}

namespace {
// Everyone alive fondly remembers the player's last self, whose stone stands.
void rememberFondly(Fixture& f, PersonId past) {
  World& w = f.w();
  if (w.person(past).headstone == kNone) {
    const RecordId r = w.addRecord(RecordKind::Headstone, past, kNone, w.cemetery, "Here lies", {});
    w.person(past).headstone = r;
  }
  for (PersonId id : w.living) {
    Memory m;
    m.subject = past;
    m.impression = 0.9;
    m.strength = 0.9;
    w.person(id).memories.push_back(m);
  }
}
} // namespace

TEST_CASE(the_same_name_a_fond_parent_names_the_child_after_a_past_self) {
  SimConfig cfg;
  cfg.reincarnation.gapBuckets = {{2, 2, 1.0}};
  Fixture f(12, cfg);
  f.makeAdult(Sex::Female, 60);
  const PersonId past = f.me().id;
  f.sim.player().die("Fell", false);
  rememberFondly(f, past);
  CHECK(f.sim.resolveAfterlife());
  const std::string first = f.me().firstName, middle = f.me().middleName;
  const std::string name = f.w().person(past).firstName;
  CHECK(f.me().sex == Sex::Female ? first == name : middle == name);
  CHECK(f.w().soul(f.sim.playerSoul()).hasAchievement("The Same Name"));
  const std::string full = f.me().fullName();
  bool recorded = false;
  for (const auto& r : f.w().records)
    if (r.kind == RecordKind::BirthRecord && r.subject == f.me().id) recorded = r.text.find(full) != std::string::npos;
  CHECK(recorded); // the birth record carries the new name
  {
    const std::string bytes = f.sim.save();
    std::string err;
    CHECK_MSG(f.sim.load(bytes, err), err);
    CHECK(f.me().firstName == first && f.me().middleName == middle);
  }
}

TEST_CASE(the_same_name_needs_a_legible_undefaced_stone) {
  SimConfig cfg;
  cfg.reincarnation.gapBuckets = {{2, 2, 1.0}};
  Fixture f(12, cfg);
  f.makeAdult(Sex::Female, 60);
  const PersonId past = f.me().id;
  f.sim.player().die("Fell", false);
  rememberFondly(f, past);
  f.w().record(f.w().person(past).headstone).defaced = true;
  CHECK(f.sim.resolveAfterlife());
  CHECK(f.me().middleName.empty());
  CHECK(!f.w().soul(f.sim.playerSoul()).hasAchievement("The Same Name"));
  for (const auto& fact : f.w().facts) CHECK(fact.text.find(" named ") == std::string::npos || fact.kind != FactKind::Birth);
}

// --- QA-19: achievement hooks ----------------------------------------------

namespace {
void loadRealAchievements(Fixture& f) {
  NarrativeSources src;
  src.achievements = readData("achievements.json");
  std::string err;
  CHECK(f.sim.loadNarrative(src, err));
}

bool hasGap(const Simulation& sim, const std::string& name) {
  for (const auto& g : sim.achievementRuleGaps())
    if (g.first == name) return true;
  return false;
}

// Dies as `past`, and comes back two years on: returns the past self.
PersonId liveAgain(Fixture& f) {
  f.makeAdult(Sex::Female, 50);
  const PersonId past = f.me().id;
  f.sim.player().die("Fell", false);
  CHECK(f.sim.resolveAfterlife());
  return past;
}

PersonId someoneElse(Fixture& f, PersonId notThis) {
  for (PersonId id : f.w().living)
    if (id != f.me().id && id != notThis && f.w().person(id).present() && f.w().person(id).ageYears(f.w().today) >= 20)
      return id;
  return kNone;
}
} // namespace

TEST_CASE(qa19_rules_compile_from_the_real_achievements_file) {
  Fixture f(5);
  loadRealAchievements(f);
  for (const char* n : {"Boom Town", "Cupid, Unlicensed", "Nana Bell Knew", "Setting the Record Straight",
                        "Some Things Never Change", "Water Under the Bridge"})
    CHECK(!hasGap(f.sim, n));
}

TEST_CASE(introduced_couples_who_marry_count_as_matches) {
  Fixture f(9);
  loadRealAchievements(f);
  f.makeAdult(Sex::Female, 40);
  World& w = f.w();
  PlayerApi& api = f.sim.player();
  // Six grown-ups nobody is attached to, for three couples.
  std::vector<PersonId> pool;
  for (PersonId id : w.living) {
    Person& p = w.person(id);
    if (id == f.me().id || !p.present() || p.ageYears(w.today) < 18 || pool.size() == 6) continue;
    if (p.partner != kNone) w.person(p.partner).partner = kNone, w.person(p.partner).married = false;
    p.partner = kNone;
    p.married = false;
    p.keepsToSelf = false;
    pool.push_back(id);
  }
  CHECK(pool.size() == 6);
  int matches = 0;
  for (size_t i = 0; i + 1 < pool.size(); i += 2) {
    const PersonId a = pool[i], b = pool[i + 1];
    w.playerActionsUsed = 0;
    if (!w.opinion(f.me().id, a) || !w.opinion(f.me().id, b)) CHECK(!api.introduce(a, b)); // you have to have met them
    w.touch(f.me().id, a);
    w.touch(f.me().id, b);
    w.playerActionsUsed = 0;
    CHECK(api.introduce(a, b));
    CHECK(!api.introduce(a, a));
    w.person(a).partner = b;
    w.person(b).partner = a;
    w.playerActionsUsed = 0;
    CHECK(!api.introduce(a, b)); // already a couple
    w.weddings.push_back(Wedding{a, b, w.today});
    sys::holdWeddings(w);
    CHECK(w.person(a).married);
    ++matches;
  }
  CHECK(matches == 3);
  const Soul& s = w.soul(f.sim.playerSoul());
  CHECK(s.life.matchesMade == 3);
  CHECK(s.lifeIntroductions.empty());
  // A wedding nobody introduced counts for nothing.
  const PersonId c = f.findSingle(Sex::Male, 20, 60), d = f.findSingle(Sex::Female, 20, 60);
  if (c != kNone && d != kNone && d != f.me().id) {
    w.person(c).partner = d;
    w.person(d).partner = c;
    w.weddings.push_back(Wedding{c, d, w.today});
    sys::holdWeddings(w);
    CHECK(s.life.matchesMade == 3);
  }
  sys::achievementHook(w, "yearly", f.me().id, kNone);
  CHECK(s.hasAchievement("Cupid, Unlicensed"));
}

TEST_CASE(a_started_business_stays_open_and_boom_town_reads_its_growth) {
  Fixture f(9);
  loadRealAchievements(f);
  f.makeAdult(Sex::Male, 35);
  World& w = f.w();
  PlayerApi& api = f.sim.player();
  BuildingId shop = kNone;
  for (const auto& b : w.buildings)
    if (b.kind == BuildingKind::Workplace && shop == kNone) shop = b.id;
  CHECK(shop != kNone);
  w.buildings[size_t(shop)].open = true;
  w.household(f.me().household).wealth = 5000;
  CHECK(!api.startBusiness(shop)); // already open
  w.buildings[size_t(shop)].open = false;
  w.household(f.me().household).wealth = 10;
  CHECK(!api.startBusiness(shop)); // can't afford it
  w.household(f.me().household).wealth = 5000;
  w.playerActionsUsed = 0;
  CHECK(api.startBusiness(shop));
  const Building& b = w.building(shop);
  CHECK(b.open && b.foundedBy == f.me().id && b.foundedPopulation == w.population());
  CHECK(f.me().workplace == shop);
  // The town alone would close it in a town this size; the founder keeps it going.
  for (auto& def : w.cfg.town.workplaces) def.minPopulationToOpen = 100000;
  for (int d = 0; d < 14; ++d) f.sim.stepDay();
  CHECK(w.building(shop).open);
  sys::achievementHook(w, "yearly", f.me().id, kNone);
  CHECK(!w.soul(f.sim.playerSoul()).hasAchievement("Boom Town"));
  // Pretend the town was two-thirds this size the day it opened.
  w.buildings[size_t(shop)].foundedPopulation = std::max(1, w.population() * 2 / 3);
  sys::achievementHook(w, "yearly", f.me().id, kNone);
  CHECK(w.soul(f.sim.playerSoul()).hasAchievement("Boom Town"));
  // Once the founder is gone the town's rules apply again.
  f.sim.player().die("Accident", false);
  CHECK(f.sim.resolveAfterlife());
  for (int d = 0; d < 14; ++d) f.sim.stepDay();
  CHECK(!w.building(shop).open);
}

TEST_CASE(births_are_attended_and_nana_bell_can_know_you) {
  Fixture f(31);
  loadRealAchievements(f);
  World& w = f.w();
  // No clinic staff: the eldest grown-up of the midwife family attends.
  for (PersonId id : w.living) {
    Person& p = w.person(id);
    if (p.workplace != kNone &&
        w.cfg.town.workplaces[size_t(w.building(p.workplace).workplaceDef)].name == w.cfg.health.clinicWorkplace)
      p.workplace = kNone;
  }
  PersonId mother = kNone;
  setUpPregnancy(f, 3, mother);
  const PersonId bell = someoneElse(f, mother);
  CHECK(bell != kNone);
  w.person(bell).lastName = "Bell";
  w.person(bell).birthDay = w.today - yearsToDays(95); // the eldest Bell
  const PersonId baby = sys::giveBirth(w, mother);
  CHECK(w.person(baby).deliveredBy == bell);

  // A new life, delivered by a Bell who remembers the last one.
  const PersonId past = liveAgain(f);
  sys::achievementHook(w, "incarnation", f.me().id, kNone);
  CHECK(!w.soul(f.sim.playerSoul()).hasAchievement("Nana Bell Knew"));
  f.me().deliveredBy = bell;
  Memory m;
  m.subject = past;
  m.impression = 0.4;
  m.strength = 0.8;
  w.person(bell).memories.push_back(m);
  sys::achievementHook(w, "incarnation", f.me().id, kNone);
  CHECK(w.soul(f.sim.playerSoul()).hasAchievement("Nana Bell Knew"));
}

TEST_CASE(a_wrong_story_answered_from_a_record_sets_the_record_straight) {
  Fixture f(12);
  loadRealAchievements(f);
  const PersonId past = liveAgain(f);
  World& w = f.w();
  PlayerApi& api = f.sim.player();
  f.makeAdult(Sex::Male, 30);
  const PersonId teller = someoneElse(f, past);
  CHECK(teller != kNone);
  Memory m;
  m.subject = past;
  m.impression = w.reputation(past) >= 0 ? -0.9 : 0.9; // the story gets them backwards
  m.strength = 1.0;
  m.hops = 1;
  w.person(teller).memories = {m};
  w.playerActionsUsed = 0;
  const Story s = api.hearStoryFrom(teller);
  CHECK(s.exists && s.wrong);
  CHECK(w.soul(f.sim.playerSoul()).lifeWrongStories.size() == 1);
  const FactId told = w.addFact(FactKind::Town, 0.5, "Something told", {past});
  const FactId read = w.addFact(FactKind::Town, 0.5, "Something read", {past});
  w.learn(f.me().id, told, KnowledgeSource::Told);
  w.learn(f.me().id, read, KnowledgeSource::Read);
  w.playerActionsUsed = 0;
  CHECK(api.tellFact(teller, told)); // hearsay doesn't correct anything
  CHECK(w.soul(f.sim.playerSoul()).life.recordsCorrected == 0);
  w.playerActionsUsed = 0;
  CHECK(api.tellFact(teller, read));
  CHECK(w.soul(f.sim.playerSoul()).life.recordsCorrected == 1);
  CHECK(w.soul(f.sim.playerSoul()).lifeWrongStories.empty());
  sys::achievementHook(w, "yearly", f.me().id, kNone);
  CHECK(w.soul(f.sim.playerSoul()).hasAchievement("Setting the Record Straight"));
}

TEST_CASE(past_life_enemies_can_stay_enemies_or_become_friends) {
  Fixture f(14);
  loadRealAchievements(f);
  const PersonId past = liveAgain(f);
  World& w = f.w();
  const PersonId foe = someoneElse(f, past);
  const PersonId other = someoneElse(f, foe) == foe ? kNone : someoneElse(f, foe);
  CHECK(foe != kNone);
  Soul& soul = w.soul(f.sim.playerSoul());
  soul.pastEnemies = {foe};
  const PersonId me = f.me().id;
  sys::achievementHook(w, "yearly", me, kNone);
  CHECK(!soul.hasAchievement("Some Things Never Change"));
  CHECK(!soul.hasAchievement("Water Under the Bridge"));
  w.touch(me, foe).affinity = w.cfg.social.enemyThreshold - 0.1;
  sys::achievementHook(w, "yearly", me, kNone);
  CHECK(soul.hasAchievement("Some Things Never Change"));
  CHECK(!soul.hasAchievement("Water Under the Bridge"));
  w.touch(me, foe).affinity = w.cfg.social.friendThreshold + 0.05;
  sys::achievementHook(w, "yearly", me, kNone);
  CHECK(!soul.hasAchievement("Water Under the Bridge")); // not friends until it's both ways
  w.touch(foe, me).affinity = w.cfg.social.friendThreshold + 0.05;
  sys::achievementHook(w, "yearly", me, kNone);
  CHECK(soul.hasAchievement("Water Under the Bridge"));
  (void)other;
}

TEST_CASE(narrative_hooks_newest_child_living_birth_and_leaving_home) {
  Fixture f(9);
  NarrativeSources src;
  src.achievements = R"J({ "schema": "its-history/narrative/achievements@1", "achievements": [
    { "name": "Baby Here", "grant": [ { "hook": "readRecord", "when": ["fact.Birth of a living self.child within 30 days"] } ] },
    { "name": "Any Baby", "grant": [ { "hook": "readRecord", "when": ["fact.Birth of self.child within 30 days"] } ] },
    { "name": "Moved Out", "grant": [ { "hook": "readRecord", "when": ["fact.MovedOut of self within 60 days"] } ] } ] })J";
  std::string err;
  CHECK(f.sim.loadNarrative(src, err));
  CHECK(f.sim.achievementRuleGaps().empty());
  f.makeAdult(Sex::Female, 30);
  World& w = f.w();
  const PersonId me = f.me().id;
  // Two "children": an older one and a newborn (test shortcut: borrow townsfolk).
  std::vector<PersonId> kids;
  for (PersonId id : w.living)
    if (id != me && w.person(id).soul == kNone && kids.size() < 2) kids.push_back(id);
  CHECK(kids.size() == 2);
  if (kids.size() < 2) return;
  w.person(kids[0]).birthDay = w.today - yearsToDays(5);
  w.person(kids[1]).birthDay = w.today - 3;
  f.me().children = kids;
  sys::TextCtx c;
  c.subject = me;
  CHECK(sys::expandText(w, "{newest_child}", c) == w.person(kids[1]).firstName);
  // The newborn dies: the newest living child is named, and the living-birth check fails.
  w.person(kids[1]).deathDay = w.today;
  CHECK(sys::expandText(w, "{newest_child}", c) == w.person(kids[0]).firstName);
  const RecordId rec = w.addRecord(RecordKind::Newspaper, kNone, kNone, kNone, "News", {});
  CHECK(f.sim.player().readRecord(rec));
  const SoulId soul = f.sim.playerSoul();
  CHECK(w.soul(soul).hasAchievement("Any Baby"));
  CHECK(!w.soul(soul).hasAchievement("Baby Here"));
  w.person(kids[1]).deathDay = kNone; // alive after all
  CHECK(f.sim.player().readRecord(rec));
  CHECK(w.soul(soul).hasAchievement("Baby Here"));
  CHECK(!w.soul(soul).hasAchievement("Moved Out"));
  f.me().leftHomeOn = w.today - 90; // too long ago
  CHECK(f.sim.player().readRecord(rec));
  CHECK(!w.soul(soul).hasAchievement("Moved Out"));
  f.me().leftHomeOn = w.today - 10;
  CHECK(f.sim.player().readRecord(rec));
  CHECK(w.soul(soul).hasAchievement("Moved Out"));
  w.person(kids[0]).deathDay = w.today;
  w.person(kids[1]).deathDay = w.today;
  CHECK(sys::expandText(w, "{newest_child}", c) == w.person(kids[1]).firstName); // none alive: the newest

  // Leaving a parent's household for one's own sets leftHome; a parentless move doesn't.
  PersonId child = kNone;
  for (PersonId id : w.living) {
    const Person& p = w.person(id);
    if (p.household == kNone || p.soul != kNone) continue;
    for (PersonId m : w.household(p.household).members)
      if (m == p.mother || m == p.father) child = id;
    if (child != kNone) break;
  }
  CHECK(child != kNone);
  if (child == kNone) return;
  CHECK(!w.person(child).hasFlag("leftHome"));
  const size_t factsBefore = w.facts.size();
  sys::newHouseholdFor(w, child, w.person(child).lastName);
  CHECK(w.person(child).hasFlag("leftHome"));
  CHECK(w.person(child).leftHomeOn == w.today);
  CHECK(w.facts.size() == factsBefore + 1 && w.facts.back().kind == FactKind::MovedOut &&
        w.facts.back().actors == std::vector<PersonId>{child});
  sys::newHouseholdFor(w, child, w.person(child).lastName); // alone now: no second flag
  int n = 0;
  for (const auto& fl : w.person(child).flags) n += fl == "leftHome";
  CHECK(n == 1);
  CHECK(w.facts.size() == factsBefore + 1); // no parent in that household: no second fact

  // A partner who leaves their parents to join the couple's new home has left home too.
  PersonId bride = kNone;
  for (PersonId id : w.living) {
    const Person& p = w.person(id);
    if (id == child || p.soul != kNone || p.household == kNone || p.hasFlag("leftHome")) continue;
    for (PersonId m : w.household(p.household).members)
      if (m == p.mother || m == p.father) bride = id;
    if (bride != kNone) break;
  }
  CHECK(bride != kNone);
  if (bride != kNone) {
    sys::joinHousehold(w, bride, w.person(child).household);
    CHECK(w.person(bride).hasFlag("leftHome") && w.person(bride).leftHomeOn == w.today);
  }
  // Moving in with a parent (a lodger going back to mum) is not leaving home.
  PersonId mum = w.person(child).mother != kNone ? w.person(child).mother : w.person(child).father;
  if (mum != kNone && w.person(mum).alive() && w.person(mum).household != kNone) {
    const Day was = w.person(child).leftHomeOn;
    w.person(child).leftHomeOn = kNone;
    sys::joinHousehold(w, child, w.person(mum).household);
    CHECK(w.person(child).leftHomeOn == kNone);
    w.person(child).leftHomeOn = was;
  }
  // Emigrating sets nothing.
  PersonId leaver = kNone;
  for (PersonId id : w.living) {
    const Person& p = w.person(id);
    if (p.soul != kNone || p.household == kNone || p.hasFlag("leftHome")) continue;
    for (PersonId m : w.household(p.household).members)
      if (m == p.mother || m == p.father) leaver = id;
    if (leaver != kNone) break;
  }
  if (leaver != kNone) {
    sys::emigrate(w, leaver);
    CHECK(!w.person(leaver).hasFlag("leftHome") && w.person(leaver).leftHomeOn == kNone);
  }
  // Both new fields survive a save.
  f.me().leftHomeOn = w.today - 3;
  if (!w.soul(soul).omens.empty()) w.soul(soul).omens[0].readInAlmanac = true;
  const std::string snap = f.sim.save();
  Simulation g(SimConfig{}, 1);
  TestAgent agent2;
  g.setAgent(&agent2);
  CHECK(g.load(snap, err));
  CHECK(g.player().self().leftHomeOn == w.today - 3);
  if (!w.soul(soul).omens.empty()) CHECK(g.world().soul(soul).omens[0].readInAlmanac);
  CHECK(!livesInPastHome(w, SoulId(-1)));

  // livesInPastHome is public and safe on a bad soul id.
  CHECK(!livesInPastHome(w, SoulId(w.souls.size())));
  CHECK(livesInPastHome(w, soul) == sys::livesInPastHome(w, soul));
}

TEST_CASE(any_household_can_pay_for_building_work) {
  Fixture f(9);
  World& w = f.w();
  HouseholdId hh = kNone;
  for (const auto& h : w.households)
    if (!h.dissolved && !h.members.empty() && h.wealth > 10.0) {
      hh = h.id;
      break;
    }
  CHECK(hh != kNone);
  if (hh == kNone) return;
  w.household(hh).wealth = 100.0; // round numbers, so the sums are exact
  CHECK(f.sim.spendForHousehold(hh, 10.0));
  CHECK(w.household(hh).wealth == 90.0);
  CHECK(f.sim.spendForHousehold(hh, -4.0)); // a refund
  CHECK(w.household(hh).wealth == 94.0);
  const double now = w.household(hh).wealth;
  CHECK(!f.sim.spendForHousehold(hh, now + 1.0)); // can't afford it
  CHECK(!f.sim.spendForHousehold(hh, std::numeric_limits<double>::quiet_NaN()));
  CHECK(!f.sim.spendForHousehold(hh, std::numeric_limits<double>::infinity()));
  CHECK(!f.sim.spendForHousehold(HouseholdId(w.households.size()), 1.0)); // no such household
  CHECK(!f.sim.spendForHousehold(kNone, 1.0));
  CHECK(!f.sim.spendForHousehold(HouseholdId(-5), 1.0));
  CHECK(w.household(hh).wealth == now);
  w.household(hh).wealth = 1e308;
  CHECK(!f.sim.spendForHousehold(hh, -1e308)); // an absurd refund
  CHECK(w.household(hh).wealth == 1e308);
  w.household(hh).wealth = now;
  // The sim clears a household's members before dissolving it; test each guard alone.
  const std::vector<PersonId> members = w.household(hh).members;
  w.household(hh).members.clear(); // empty
  CHECK(!f.sim.spendForHousehold(hh, 1.0));
  w.household(hh).members = members;
  w.household(hh).dissolved = true; // gone
  CHECK(!f.sim.spendForHousehold(hh, 1.0));
  CHECK(w.household(hh).wealth == now);
}

// SIM-27: the sim's own lines carry ids and args. Loading sim_fallbacks.json
// must give exactly today's English (so the hash can't move), and every line
// the sim writes must be in the file with all of its tokens filled.
TEST_CASE(sim_lines_are_ids_with_args_and_the_file_matches_the_built_in_english) {
  StatelessPlayer player;
  std::string err;
  NarrativeSources only;
  only.simFallbacks = readData("sim_fallbacks.json");
  CHECK(!only.simFallbacks.empty());

  Simulation plain(SimConfig{}, 11);
  plain.world().likeness = fakeFaces;
  plain.generateTown();
  plain.startRun(&player);
  plain.stepYears(60);

  Simulation filed(SimConfig{}, 11);
  CHECK(filed.loadNarrative(only, err));
  filed.world().likeness = fakeFaces;
  filed.generateTown();
  filed.startRun(&player);
  filed.stepYears(60);
  CHECK(filed.stateHash() == plain.stateHash());

  const World& w = filed.world();
  CHECK(w.narrative && w.narrative->simLines.size() >= 60);
  const std::string missing = "\x01missing";
  size_t described = 0;
  std::set<std::string> ids;
  auto check = [&](const TextRef& ref, const std::string& text, bool exact) {
    if (ref.empty()) return;
    ++described;
    const std::string prefix = "Narrative_SimFallbacks/";
    CHECK(ref.templateId.compare(0, prefix.size(), prefix) == 0);
    ids.insert(ref.templateId.substr(prefix.size()));
    CHECK(w.narrative->simLines.count(ref.templateId.substr(prefix.size())) == 1);
    const std::string again = w.say(ref, missing);
    CHECK(again != missing); // every token filled
    if (exact) CHECK(again == text);
    for (const auto& a : ref.args) CHECK(!a.name.empty());
  };
  for (const Fact& f : w.facts) check(f.ref, f.text, true);
  for (const Record& r : w.records) check(r.ref, r.text, !r.defaced);
  CHECK(described > 500);
  for (const char* id : {"fact.town_founded", "fact.friends", "fact.married", "fact.moved_in", "fact.died", "record.birth",
                         "record.death", "record.deed", "record.marriage", "record.almanac", "fact.almanac_sign"})
    CHECK(ids.count(id) == 1);
  // The Almanac page keeps one "- " line per Sign (the Signs screen reads them) and Narrative's footer.
  for (const Record& r : w.records)
    if (r.kind == RecordKind::Almanac) {
      size_t bullets = 0;
      for (size_t at = r.text.find("\n- "); at != std::string::npos; at = r.text.find("\n- ", at + 1)) ++bullets;
      CHECK(bullets == size_t(SimConfig{}.rebirthChoice.omensPerLife));
      CHECK(r.text.find("All of them, mind. Not most.") != std::string::npos);
    }

  // The plain run wrote the same refs (ids are the sim's, not the file's) and,
  // word for word, the same English (the hash doesn't read text, so compare it).
  CHECK(plain.world().facts.size() == w.facts.size());
  for (size_t i = 0; i < w.facts.size() && i < plain.world().facts.size(); ++i) {
    CHECK(plain.world().facts[i].ref.templateId == w.facts[i].ref.templateId);
    CHECK(plain.world().facts[i].ref.args.size() == w.facts[i].ref.args.size());
    CHECK(plain.world().facts[i].text == w.facts[i].text);
  }
  CHECK(plain.world().records.size() == w.records.size());
  for (size_t i = 0; i < w.records.size() && i < plain.world().records.size(); ++i)
    CHECK(plain.world().records[i].text == w.records[i].text);

  // Refs survive a save.
  const std::string snap = filed.save();
  Simulation back(SimConfig{}, 1);
  CHECK(back.loadNarrative(only, err));
  back.world().likeness = fakeFaces;
  back.setAgent(&player);
  CHECK(back.load(snap, err));
  for (size_t i = 0; i < w.facts.size(); ++i) {
    const TextRef& a = w.facts[i].ref;
    const TextRef& b = back.world().facts[i].ref;
    CHECK(a.templateId == b.templateId && a.variant == b.variant && a.args.size() == b.args.size());
    for (size_t k = 0; k < a.args.size() && k < b.args.size(); ++k)
      CHECK(a.args[k].name == b.args[k].name && a.args[k].kind == b.args[k].kind && a.args[k].id == b.args[k].id &&
            a.args[k].number == b.args[k].number && a.args[k].key == b.args[k].key);
  }
}

TEST_CASE(a_sim_line_reworded_in_the_file_is_what_the_town_reads) {
  StatelessPlayer player;
  std::string err;
  NarrativeSources src;
  src.simFallbacks = R"({ "schema": "its-history/narrative/sim_fallbacks@1", "lines": [
    { "id": "fact.town_founded", "text": "Marrow Falls got its charter" },
    { "id": "fact.friends", "text": "{other} took a shine to {name}" },
    { "id": "fact.moved_in", "text": "{place} has new people: {people}" },
    { "id": "fact.left_town", "text": "{name} left for {nowhere}" } ] })";
  Simulation sim(SimConfig{}, 3);
  CHECK(sim.loadNarrative(src, err));
  sim.generateTown();
  sim.startRun(&player);
  sim.stepYears(20);
  const World& w = sim.world();
  bool founded = false, friends = false, moved = false, left = false;
  for (const Fact& f : w.facts) {
    if (f.ref.templateId == "Narrative_SimFallbacks/fact.town_founded") founded = f.text == "Marrow Falls got its charter";
    if (f.ref.templateId == "Narrative_SimFallbacks/fact.friends" && !friends) {
      friends = f.text == w.nameOf(f.actors[1]) + " took a shine to " + w.nameOf(f.actors[0]);
      CHECK(friends);
    }
    if (f.ref.templateId == "Narrative_SimFallbacks/fact.moved_in") {
      moved = true;
      CHECK(f.text.find(" has new people: ") != std::string::npos);
    }
    if (f.ref.templateId == "Narrative_SimFallbacks/fact.left_town") {
      left = true;
      CHECK(f.text == w.nameOf(f.actors[0]) + " left town"); // {nowhere} isn't filled: built-in English
    }
  }
  CHECK(founded && friends && moved);
  (void)left;

  // A duplicate id is refused.
  NarrativeSources dup;
  dup.simFallbacks = R"({ "schema": "its-history/narrative/sim_fallbacks@1", "lines": [
    { "id": "fact.friends", "text": "a" }, { "id": "fact.friends", "text": "b" } ] })";
  Simulation bad(SimConfig{}, 3);
  CHECK(!bad.loadNarrative(dup, err));
  CHECK(err.find("duplicate") != std::string::npos);
}

TEST_CASE(the_gone_forget_but_the_living_and_past_selves_keep_their_ties) {
  Fixture f(9);
  World& w = f.w();
  f.makeAdult(Sex::Female, 40);
  // A past self, with an opinion of someone who will die before the year turns.
  const PersonId me = f.me().id;
  PersonId x = kNone, y = kNone;
  for (PersonId id : w.living) {
    if (id == me || w.person(id).soul != kNone) continue;
    if (x == kNone) x = id;
    else if (y == kNone) y = id;
  }
  CHECK(x != kNone && y != kNone);
  w.touch(me, x).affinity = -0.5;
  w.touch(x, y).affinity = 0.4; // two townsfolk who knew each other
  w.touch(y, x).affinity = 0.4;
  // Someone alive who knew x: their list must keep its exact order.
  PersonId z = kNone;
  for (PersonId id : w.living)
    if (id != me && id != x && id != y && w.person(id).soul == kNone) z = id;
  CHECK(z != kNone);
  w.touch(z, x);
  sys::kill(w, x, "Fell", DeathKind::Accident);
  sys::kill(w, y, "Fell", DeathKind::Accident);
  f.sim.player().die("Fell", false);
  const std::vector<PersonId> zBefore = w.contacts(z);
  CHECK(!w.person(x).knowledge.empty());
  for (int d = 0; d < kDaysPerYear + 7; ++d) f.sim.stepDay();
  CHECK(w.person(x).knowledge.empty() && w.person(y).knowledge.empty());
  CHECK(w.opinion(x, y) == nullptr && w.opinion(y, x) == nullptr); // two gone townsfolk
  CHECK(w.opinion(me, x) != nullptr);                              // a past self keeps hers
  CHECK(w.person(me).knowledge.empty());                           // (copied into pastLifeFacts at death)
  CHECK(!w.soul(w.person(me).soul).pastLifeFacts.empty());
  // The living keep their lists exactly (their order drives the RNG), dead entries included.
  const std::vector<PersonId>& zAfter = w.contacts(z);
  CHECK(zAfter.size() >= zBefore.size());
  CHECK(std::equal(zBefore.begin(), zBefore.end(), zAfter.begin()));
  for (const Person& p : w.people)
    if (!p.alive()) CHECK(p.knowledge.empty());
}

TEST_CASE(the_player_can_ask_for_work_and_gets_first_look_at_openings) {
  Fixture f(9);
  World& w = f.w();
  f.makeAdult(Sex::Male, 30);
  const PersonId me = f.me().id;
  f.me().workplace = kNone;
  f.me().education = 0.0; // poor grades
  PlayerApi& api = f.sim.player();
  BuildingId farm = kNone, clinic = kNone;
  for (const auto& b : w.buildings)
    if (b.kind == BuildingKind::Workplace) {
      const auto& def = w.cfg.town.workplaces[size_t(b.workplaceDef)];
      if (def.minEducation <= 0.0 && farm == kNone) farm = b.id;
      if (def.minEducation >= 0.5 && clinic == kNone) clinic = b.id;
    }
  CHECK(farm != kNone && clinic != kNone);
  if (farm == kNone || clinic == kNone) return;
  while (api.actionsLeft() == 0) f.sim.stepDay();
  const int start = api.actionsLeft();
  CHECK(!api.applyForJob(clinic)); // not schooled enough
  CHECK(!api.applyForJob(BuildingId(-1)));
  w.building(farm).open = false;
  CHECK(!api.applyForJob(farm)); // closed
  w.building(farm).open = true;
  f.makeAdult(Sex::Male, 70);
  CHECK(!api.applyForJob(farm)); // past retirement age
  f.makeAdult(Sex::Male, 30);
  CHECK(api.actionsLeft() == start); // refusals cost nothing
  // Fill the farm with steady workers, then make one of them poor at it.
  const int slots = w.cfg.town.workplaces[size_t(w.building(farm).workplaceDef)].jobSlots;
  int taken = 0;
  PersonId weakest = kNone;
  for (PersonId id : w.living) {
    Person& o = w.person(id);
    if (o.workplace == farm) ++taken;
  }
  for (PersonId id : w.living) {
    Person& o = w.person(id);
    if (taken >= slots) break;
    const double age = o.ageYears(w.today);
    if (id == me || o.workplace != kNone || age < 20 || age > 60) continue;
    o.workplace = farm;
    ++taken;
  }
  CHECK(taken > 0);
  w.cfg.town.workplaces[size_t(w.building(farm).workplaceDef)].jobSlots = taken; // full now
  for (PersonId id : w.living) {
    Person& o = w.person(id);
    if (o.workplace != farm) continue;
    o.workPerformance = 0.9;
    if (weakest == kNone) weakest = id;
  }
  CHECK(weakest != kNone);
  if (weakest == kNone) return;
  api.setWorkPerformance(0.5);
  CHECK(!api.applyForJob(farm)); // full, and every worker is better
  w.person(weakest).workPerformance = 0.1;
  const int before = api.actionsLeft();
  CHECK(api.applyForJob(farm));
  CHECK(f.me().workplace == farm && api.careerLevel() == 1 && f.me().careerWorkplace == farm);
  CHECK(w.person(weakest).careerLevel == 0 && w.person(weakest).careerWorkplace == kNone);
  CHECK(w.person(weakest).workplace == kNone && w.person(weakest).laidOffOn == w.today);
  CHECK(api.actionsLeft() == before - 1);
  CHECK(!api.applyForJob(farm)); // already works there
  // Barred after quitting.
  while (api.actionsLeft() == 0) f.sim.stepDay();
  CHECK(api.quitJob());
  while (api.actionsLeft() == 0) f.sim.stepDay();
  CHECK(!api.applyForJob(farm));
}

TEST_CASE(the_yearly_job_market_seats_the_player_first) {
  // A poorly schooled adult player with no job: the market seats them before
  // better-schooled townsfolk, as long as a no-schooling job has room.
  Fixture f(9);
  World& w = f.w();
  f.makeAdult(Sex::Female, 25);
  f.me().workplace = kNone;
  f.me().education = 0.0;
  // Free exactly one no-schooling slot; unemployed townsfolk with better grades compete for it.
  BuildingId diner = kNone;
  for (const auto& b : w.buildings)
    if (b.kind == BuildingKind::Workplace && b.name == "Diner") diner = b.id;
  CHECK(diner != kNone);
  if (diner == kNone) return;
  for (auto& b : w.buildings)
    if (b.kind == BuildingKind::Workplace && b.id != diner) b.open = false; // only the diner hires
  int slots = w.cfg.town.workplaces[size_t(w.building(diner).workplaceDef)].jobSlots;
  for (PersonId id : w.living) {
    Person& o = w.person(id);
    if (o.workplace == diner && o.id != f.me().id) {
      if (slots > 1) --slots;
      else o.workplace = kNone;
    }
  }
  const PersonId me = f.me().id;
  for (int d = 0; d < kDaysPerYear + 7 && w.person(me).alive(); ++d) {
    f.sim.stepDay();
    if (w.person(me).workplace != kNone) break;
  }
  CHECK(w.person(me).workplace == diner);
}

TEST_CASE(weather_getters_follow_the_storm_and_flood_days) {
  Fixture f(9);
  World& w = f.w();
  w.stormUntil = kNone;
  w.floodUntil = kNone;
  CHECK(!f.sim.stormingNow() && !f.sim.floodedNow());
  CHECK(f.sim.stormDaysLeft() == 0 && f.sim.floodDaysLeft() == 0);
  w.stormUntil = w.today + 3;
  w.floodUntil = w.today + 10;
  CHECK(f.sim.stormingNow() && f.sim.floodedNow());
  CHECK(f.sim.stormDaysLeft() == 3 && f.sim.floodDaysLeft() == 10);
  w.stormUntil = w.today; // over today
  CHECK(!f.sim.stormingNow() && f.sim.stormDaysLeft() == 0);
}

TEST_CASE(qa19_fields_survive_a_save_and_load) {
  Fixture f(9);
  f.makeAdult(Sex::Male, 35);
  World& w = f.w();
  Soul& s = w.soul(f.sim.playerSoul());
  const PersonId p0 = w.living[0] == f.me().id ? w.living[1] : w.living[0];
  w.person(p0).deliveredBy = f.me().id;
  w.buildings[0].foundedBy = f.me().id;
  w.buildings[0].foundedPopulation = 42;
  s.life.matchesMade = 2;
  s.ledger.recordsCorrected = 1;
  s.lifeIntroductions = {7, 9};
  s.lifeWrongStories = {11};
  const std::string snap = f.sim.save();
  Simulation b(SimConfig{}, 1);
  std::string err;
  CHECK(b.load(snap, err));
  const World& v = b.world();
  const Soul& t = v.soul(b.playerSoul());
  CHECK(v.person(p0).deliveredBy == f.me().id);
  CHECK(v.buildings[0].foundedBy == f.me().id && v.buildings[0].foundedPopulation == 42);
  CHECK(t.life.matchesMade == 2 && t.ledger.recordsCorrected == 1);
  CHECK(t.lifeIntroductions == std::vector<uint64_t>({7, 9}) && t.lifeWrongStories == std::vector<uint64_t>({11}));
}

TEST_CASE(clinic_staff_attend_births_and_a_bell_on_staff_comes_first) {
  Fixture f(31);
  World& w = f.w();
  BuildingId clinic = kNone;
  for (const auto& b : w.buildings)
    if (b.kind == BuildingKind::Workplace && b.workplaceDef >= 0 &&
        w.cfg.town.workplaces[size_t(b.workplaceDef)].name == w.cfg.health.clinicWorkplace)
      clinic = b.id;
  CHECK(clinic != kNone);
  w.buildings[size_t(clinic)].open = true;
  PersonId mother = kNone;
  setUpPregnancy(f, 3, mother);
  std::vector<PersonId> staff;
  for (PersonId id : w.living) {
    Person& p = w.person(id);
    if (id == mother || id == f.me().id || !p.present() || p.ageYears(w.today) < 20 || staff.size() == 2) continue;
    if (p.lastName == "Bell") p.lastName = "Notbell";
    p.workplace = clinic;
    staff.push_back(id);
  }
  CHECK(staff.size() == 2);
  for (PersonId id : w.living)
    if (w.person(id).workplace == clinic && std::find(staff.begin(), staff.end(), id) == staff.end())
      w.person(id).workplace = kNone;
  const PersonId first = sys::giveBirth(w, mother);
  const PersonId att = w.person(first).deliveredBy;
  CHECK(att == staff[0] || att == staff[1]);
  w.person(staff[1]).lastName = "Bell";
  w.person(mother).pregnancyDue = w.today;
  w.person(mother).pregnancyFather = f.me().id;
  const PersonId second = sys::giveBirth(w, mother);
  CHECK(w.person(second).deliveredBy == staff[1]);
  // No clinic and no Bells: the mother's mother, if she is around.
  for (PersonId id : staff) w.person(id).workplace = kNone;
  for (PersonId id : w.living)
    if (w.person(id).lastName == "Bell") w.person(id).lastName = "Notbell";
  const PersonId gran = w.person(mother).mother;
  const PersonId third = sys::giveBirth(w, mother);
  CHECK(w.person(third).deliveredBy == (gran != kNone && w.person(gran).present() ? gran : kNone));
}

// SIM-28: causes are ids, and grammar comes from the template, not from code.
TEST_CASE(causes_are_ids_and_pronouns_come_from_gender_args) {
  CHECK(causeIdOf("Old age") == "old_age");
  CHECK(causeIdOf("Car accident") == "car_accident");
  CHECK(causeIdOf("Killed by ") == "killed_by");
  CHECK(causeIdOf("  Heart-failure!! ") == "heart_failure");
  CHECK(causeIdOf("") == "");

  std::string err;
  NarrativeSources src;
  src.simFallbacks = R"J({ "schema": "its-history/narrative/sim_fallbacks@1", "lines": [
    { "id": "t.pronoun", "text": "{name} lost {name_g}|gender(his,her,their) hat" },
    { "id": "t.rel", "text": "{ancestor_g}|gender(grandfather,grandmother,grandparent)" },
    { "id": "t.outer", "text": "{name} has {name_g}|gender(his,her,their) {relation} {ancestor}'s eyes" },
    { "id": "t.two", "text": "{name_g}|gender(he,she)" } ] })J";
  Simulation sim(SimConfig{}, 4);
  CHECK(sim.loadNarrative(src, err));
  sim.generateTown();
  World& w = sim.world();
  PersonId man = kNone, woman = kNone;
  for (PersonId id : w.living) {
    if (w.person(id).sex == Sex::Male && man == kNone) man = id;
    if (w.person(id).sex == Sex::Female && woman == kNone) woman = id;
  }
  CHECK(man != kNone && woman != kNone);
  auto line = [](const char* id, std::vector<TextArg> args) {
    return TextRef{std::string("Narrative_SimFallbacks/") + id, -1, std::move(args)};
  };
  CHECK(w.say(line("t.pronoun", {textPerson("name", man)}), "x") == w.nameOf(man) + " lost his hat");
  CHECK(w.say(line("t.pronoun", {textPerson("name", woman)}), "x") == w.nameOf(woman) + " lost her hat");
  // "<name>_g" as a Key overrides the person's sex (neuter = they).
  CHECK(w.say(line("t.pronoun", {textPerson("name", woman), textKey("name_g", "neuter")}), "x") ==
        w.nameOf(woman) + " lost their hat");
  // A sub-line sees the outer line's args.
  CHECK(w.say(line("t.outer", {textPerson("name", man), textPerson("ancestor", woman),
                               textTemplate("relation", "Narrative_SimFallbacks/t.rel")}),
              "x") == w.nameOf(man) + " has his grandmother " + w.nameOf(woman) + "'s eyes");
  // A gender block without the form asked for can't render: built-in English.
  CHECK(w.say(line("t.two", {textPerson("name", woman), textKey("name_g", "neuter")}), "english") == "english");
}

TEST_CASE(moving_into_a_house_shows_in_moved_in_and_bought_by_conditions) {
  Fixture f(12);
  World& w = f.w();
  f.makeAdult(Sex::Female, 30);
  const PersonId me = f.me().id;
  w.today += 2000; // well past the founding moves
  bool parsed = false;
  CHECK(!sys::conditionHolds(w, me, "fact.MovedIn of self within 30 days", parsed) && parsed);
  CHECK(!sys::conditionHolds(w, me, "deed.boughtBy(self.household) within 30 days", parsed) && parsed);
  const HouseholdId hh = sys::newHouseholdFor(w, me, w.person(me).lastName);
  const BuildingId house = sys::findFreeHouse(w);
  CHECK(house != kNone);
  if (house == kNone) return;
  sys::moveHousehold(w, hh, house);
  CHECK(sys::conditionHolds(w, me, "fact.MovedIn of self within 30 days", parsed) && parsed);
  CHECK(sys::conditionHolds(w, me, "deed.boughtBy(self.household) within 30 days", parsed) && parsed);
  // Someone who joins afterwards (marrying in) didn't move: neither holds for them.
  const PersonId later = f.findSingle(Sex::Male, 20, 60);
  if (later != kNone) {
    w.today += 1;
    sys::joinHousehold(w, later, hh);
    CHECK(w.person(later).household == hh);
    CHECK(!sys::conditionHolds(w, later, "deed.boughtBy(self.household) within 30 days", parsed) && parsed);
  }
  w.today += 31;
  CHECK(!sys::conditionHolds(w, me, "fact.MovedIn of self within 30 days", parsed) && parsed);
  CHECK(!sys::conditionHolds(w, me, "deed.boughtBy(self.household) within 30 days", parsed) && parsed);
}

TEST_CASE(life_event_cause_conditions_compare_ids) {
  // Narrative writes causes in English ('Old age'); the sim compares them as ids.
  Fixture f(12);
  World& w = f.w();
  const PersonId p = w.living[0];
  sys::kill(w, p, "Old age", DeathKind::OldAge);
  CHECK(w.person(p).causeId == "old_age");
  bool parsed = false;
  CHECK(sys::conditionHolds(w, p, "cause == 'Old age'", parsed) && parsed);
  CHECK(sys::conditionHolds(w, p, "cause in ['Fire', 'Old age']", parsed) && parsed);
  CHECK(!sys::conditionHolds(w, p, "cause startsWith 'Killed by '", parsed) && parsed);
  CHECK(!sys::conditionHolds(w, p, "cause == 'Fire'", parsed) && parsed);
  const PersonId q = w.living[0] == p ? w.living[1] : w.living[0];
  sys::killBy(w, q, w.living[2], "Killed by " + w.nameOf(w.living[2]), true);
  CHECK(sys::conditionHolds(w, q, "cause startsWith 'Killed by '", parsed) && parsed);
  // A prefix matches whole words only.
  CHECK(causeIdStartsWith("killed_by", "killed_by") && causeIdStartsWith("killed_by_bob", "killed_by"));
  CHECK(!causeIdStartsWith("killed_bystander", "killed_by"));
}

TEST_CASE(distant_ancestors_read_the_same_with_or_without_the_file) {
  // Past great-great, the built-in English and relation.distant_grandparent both say forefather/foremother.
  StatelessPlayer player;
  std::string err;
  NarrativeSources only;
  only.simFallbacks = readData("sim_fallbacks.json");
  SimConfig cfg;
  cfg.likeness.ancestorGenerations = 6;
  cfg.likeness.birthRemarkChance = 1.0;
  cfg.likeness.minSharedFeatures = 1;
  Simulation plain(cfg, 5);
  plain.world().likeness = fakeFaces;
  plain.generateTown();
  plain.startRun(&player);
  plain.stepYears(140);
  Simulation filed(cfg, 5);
  CHECK(filed.loadNarrative(only, err));
  filed.world().likeness = fakeFaces;
  filed.generateTown();
  filed.startRun(&player);
  filed.stepYears(140);
  const World& a = plain.world();
  const World& b = filed.world();
  CHECK(a.facts.size() == b.facts.size());
  size_t distant = 0;
  for (size_t i = 0; i < a.facts.size() && i < b.facts.size(); ++i) {
    CHECK(a.facts[i].text == b.facts[i].text);
    if (b.facts[i].text.find("forefather") != std::string::npos || b.facts[i].text.find("foremother") != std::string::npos)
      ++distant;
  }
  CHECK(distant > 0);
}

TEST_CASE(town_hall_burns_in_hard_times_and_a_recovered_town_rebuilds_it) {
  // QA-23: "Allegedly" (Town Hall reduced to an empty lot) must be reachable.
  SimConfig cfg;
  cfg.economy.townHallFireChancePerYear = 1.0;
  Fixture f(12, cfg);
  World& w = f.w();
  CHECK(w.townHall != kNone);
  const PersonId me = f.me().id;
  bool parsed = false;
  CHECK(!sys::conditionHolds(w, me, "building(town_hall).stage == EmptyLot", parsed) && parsed);
  // A thriving town: no fire, even at certain odds.
  sys::yearlyTown(w);
  CHECK(sys::stageOf(w, w.building(w.townHall)) != BuildingStage::EmptyLot);
  // Hard times: the town has fallen well below its peak.
  const RecordId kept = w.addRecord(RecordKind::Deed, me, kNone, w.townHall, "Deed: test.", {});
  const RecordId letter = w.addRecord(RecordKind::DeadLetter, me, me, w.townHall, "To whoever I am next.", {});
  w.records[size_t(letter)].deliverOn = w.today + 5000; // waiting for its day (Return to Sender)
  w.peakPopulation = w.population() * 3;
  sys::yearlyTown(w);
  CHECK(sys::stageOf(w, w.building(w.townHall)) == BuildingStage::EmptyLot);
  CHECK(w.records[size_t(kept)].destroyed); // the archive goes with it
  CHECK(!w.records[size_t(letter)].destroyed); // a dead letter waiting for its day survives
  CHECK(!w.building(w.townHall).open);
  bool burned = false;
  for (const Fact& fact : w.facts) burned = burned || fact.ref.templateId == "Narrative_SimFallbacks/fact.town_hall_burned";
  CHECK(burned);
  CHECK(sys::conditionHolds(w, me, "building(town_hall).stage == EmptyLot", parsed) && parsed);
  // Still hard times: it stays down.
  sys::yearlyTown(w);
  CHECK(sys::stageOf(w, w.building(w.townHall)) == BuildingStage::EmptyLot);
  // Papers filed while the hall is down are kept, not lost within the year.
  const RecordId filed = w.addRecord(RecordKind::Deed, me, kNone, w.townHall, "Deed: filed after the fire.", {});
  f.sim.stepYears(1);
  CHECK(!w.records[size_t(filed)].destroyed);
  // A town that never regrows still rebuilds once the hall has been down long enough.
  w.treasury = cfg.economy.rebuildTownHallCost + cfg.economy.publicRepairReserve + 100;
  w.culture.prosperity = 0.6;
  w.peakPopulation = w.population() * 3;
  CHECK(w.townHallFellOn != kNone);
  w.today = w.townHallFellOn + Day(cfg.economy.townHallRebuildAfterYears) * kDaysPerYear;
  sys::yearlyTown(w);
  CHECK(sys::stageOf(w, w.building(w.townHall)) != BuildingStage::EmptyLot);
  CHECK(w.townHallFellOn == kNone);
  CHECK(w.building(w.townHall).open);
  CHECK(!w.records[size_t(letter)].destroyed);
  // Or as soon as times recover and the treasury can pay.
  w.building(w.townHall).condition = 0;
  w.peakPopulation = w.population();
  w.treasury = cfg.economy.rebuildTownHallCost + cfg.economy.publicRepairReserve + 100;
  sys::yearlyTown(w);
  CHECK(sys::stageOf(w, w.building(w.townHall)) != BuildingStage::EmptyLot);
  bool rebuilt = false;
  for (const Fact& fact : w.facts) rebuilt = rebuilt || fact.text == w.building(w.townHall).name + " was rebuilt";
  CHECK(rebuilt);
}

TEST_CASE(public_buildings_are_not_repaired_below_the_treasury_reserve) {
  Fixture f(12);
  World& w = f.w();
  Building& hall = w.building(w.townHall);
  hall.condition = 50;
  w.treasury = w.cfg.economy.publicRepairReserve + 0.1; // less than one week of repairs above it
  sys::weeklyBuildings(w);
  CHECK(w.treasury >= w.cfg.economy.publicRepairReserve);
  CHECK(w.building(w.townHall).condition < 50); // decayed, not repaired
  w.treasury = 100000;
  sys::weeklyBuildings(w);
  CHECK(w.building(w.townHall).condition > 49.0);
}

// Tony, 17 Dec: no same-sex couples. Two women or two men are never romantically eligible.
TEST_CASE(same_sex_pairs_are_never_romantically_eligible) {
  Fixture f(5);
  World& w = f.w();
  std::vector<PersonId> women, men;
  for (PersonId id : w.living) {
    const Person& p = w.person(id);
    const double age = p.ageYears(w.today);
    if (age < 20 || age > 60) continue;
    (p.sex == Sex::Female ? women : men).push_back(id);
  }
  CHECK(women.size() >= 2 && men.size() >= 2);
  if (women.size() < 2 || men.size() < 2) return;
  for (size_t i = 0; i + 1 < women.size(); ++i)
    CHECK(!sys::romanticallyEligible(w, w.person(women[i]), w.person(women[i + 1])));
  for (size_t i = 0; i + 1 < men.size(); ++i)
    CHECK(!sys::romanticallyEligible(w, w.person(men[i]), w.person(men[i + 1])));
}

// SIM-33: romance casts (crush, a date, a classmate you like, an affair, "opposite sex")
// only ever pick a man for a woman or a woman for a man, never close kin.
TEST_CASE(romance_casts_are_always_a_man_and_a_woman) {
  SimConfig cfg;
  cfg.narrative.eventChancePerWeek = 0.5;
  Simulation sim(cfg, 21);
  NarrativeSources src;
  src.lifeEvents = R"({ "schema": "its-history/narrative/life_events@1", "events": [
    { "id": "t_crush", "stage": "Teen", "ageRange": [13, 17], "weight": 1, "cooldownYears": 0,
      "trigger": { "cast": { "other": "a friend or crush" } }, "text": "x" },
    { "id": "t_class", "stage": "Teen", "ageRange": [13, 17], "weight": 1, "cooldownYears": 0,
      "trigger": { "cast": { "other": "a classmate you like" } }, "text": "x" },
    { "id": "t_date", "stage": "Adult", "ageRange": [18, 120], "weight": 1, "cooldownYears": 0,
      "trigger": { "cast": { "other": "a single adult you like" } }, "text": "x" },
    { "id": "t_tagged", "stage": "Adult", "ageRange": [18, 120], "weight": 1, "cooldownYears": 0,
      "trigger": { "cast": { "other": "someone you like, opposite sex" } }, "text": "x" } ] })";
  std::string err;
  CHECK(sim.loadNarrative(src, err));
  sim.generateTown();
  FamilyPolicy policy;
  sim.startRun(&policy);
  World& w = sim.world();
  int casts = 0, bad = 0;
  w.onLifeEvent = [&](const LifeEventReport& r) {
    if (r.other == kNone) return;
    ++casts;
    if (!sys::romanceAllowed(w, w.person(r.subject), w.person(r.other))) ++bad;
  };
  sim.stepYears(30);
  CHECK(casts > 0);
  CHECK(bad == 0);
  // The rule itself.
  PersonId woman = kNone, woman2 = kNone, man = kNone;
  for (PersonId id : w.living) {
    const Person& p = w.person(id);
    if (p.sex == Sex::Female) (woman == kNone ? woman : woman2 == kNone ? woman2 : woman) = id;
    else if (man == kNone) man = id;
  }
  CHECK(woman2 != kNone && man != kNone);
  if (woman2 == kNone || man == kNone) return;
  CHECK(!sys::romanceAllowed(w, w.person(woman), w.person(woman2)));
  CHECK(sys::romanceAllowed(w, w.person(woman), w.person(man)) == !w.closeKin(woman, man));
}

// ---- SIM-06: adoption --------------------------------------------------------------

namespace {

bool husbandAndWife(Fixture& f, PersonId& a, PersonId& b) {
  World& w = f.w();
  a = b = kNone;
  for (PersonId id : w.living) {
    const Person& p = w.person(id);
    const double age = p.ageYears(w.today);
    if (p.soul != kNone || p.partner != kNone || age < 20 || age > 48 || p.pregnancyDue != kNone)
      continue;
    if (p.sex == Sex::Female && a == kNone) a = id;
    else if (p.sex == Sex::Male && b == kNone) b = id;
    if (a != kNone && b != kNone && !w.closeKin(a, b)) return true;
    if (a != kNone && b != kNone) b = kNone; // kin: keep looking for another man
  }
  return false;
}
} // namespace

TEST_CASE(a_couple_adopts_an_orphan_then_a_baby_from_away) {
  SimConfig cfg;
  cfg.romance.adoptChancePerYear = 1.0;
  cfg.romance.adoptInfantFromAwayChance = 1.0;
  cfg.romance.adoptMaxChildren = 10;
  Fixture f(33, cfg);
  std::string err;
  NarrativeSources only;
  only.simFallbacks = readData("sim_fallbacks.json");
  CHECK(f.sim.loadNarrative(only, err));
  World& w = f.w();
  PersonId a = kNone, b = kNone;
  CHECK(husbandAndWife(f, a, b));
  if (b == kNone) return;
  // Partners in a home of their own (test shortcut), with money for the fee.
  const HouseholdId hh = sys::newHouseholdFor(w, a, w.person(a).lastName);
  const BuildingId house = sys::findFreeHouse(w);
  CHECK(house != kNone);
  if (house == kNone) return;
  sys::moveHousehold(w, hh, house);
  sys::joinHousehold(w, b, hh);
  w.person(a).partner = b;
  w.person(b).partner = a;
  // Together long enough with no child of their own.
  w.person(a).partneredOn = w.person(b).partneredOn =
      w.today - Day(cfg.romance.adoptAfterYearsTogetherNoChildren) * kDaysPerYear;
  for (PersonId id : {a, b}) w.person(id).traits.familyDesire = 1.0;
  w.household(hh).wealth = 1000;
  // An orphan: a child of the town whose parents are gone (test shortcut: unlink them).
  PersonId orphan = kNone;
  for (PersonId id : w.living) {
    const Person& p = w.person(id);
    if (p.soul == kNone && p.ageYears(w.today) < 10 && p.household != hh) orphan = id;
  }
  CHECK(orphan != kNone);
  if (orphan == kNone) return;
  for (PersonId par : {w.person(orphan).mother, w.person(orphan).father})
    if (par != kNone) {
      auto& kids = w.person(par).children;
      kids.erase(std::remove(kids.begin(), kids.end(), orphan), kids.end());
    }
  w.person(orphan).mother = w.person(orphan).father = kNone;
  const HouseholdId alone = sys::newHouseholdFor(w, orphan, w.person(orphan).lastName); // nobody grown has taken them in yet
  w.household(alone).wealth = 0;
  const double treasury = w.treasury;
  const size_t people0 = w.people.size();
  sys::yearlyAdoptions(w);
  const Person& o = w.person(orphan);
  CHECK(o.adoptiveParents[0] == a && o.adoptiveParents[1] == b && o.adoptedOn == w.today);
  CHECK(o.household == hh && o.mother == kNone && o.father == kNone);
  CHECK(w.person(a).adoptedChildren == std::vector<PersonId>{orphan});
  CHECK(w.person(b).adoptedChildren == std::vector<PersonId>{orphan});
  CHECK(w.person(a).children.empty()); // children stay biological
  CHECK(w.people.size() == people0);    // an orphan in town comes first
  CHECK(w.household(hh).wealth == 1000 - cfg.romance.adoptionCost && w.treasury == treasury + cfg.romance.adoptionCost);
  CHECK(w.opinion(a, orphan) && w.opinion(a, orphan)->familiarity >= 0.6);
  const Fact& fact = w.facts.back();
  CHECK(fact.kind == FactKind::Adoption);
  CHECK(fact.text == w.nameOf(orphan) + " was adopted by " + w.nameOf(a) + " and " + w.nameOf(b));
  CHECK(w.say(fact.ref, "\x01") == fact.text);
  const Record& rec = w.records.back();
  CHECK(rec.kind == RecordKind::AdoptionRecord && rec.location == w.townHall && rec.subject == orphan);
  CHECK(rec.text == "Adoption: " + w.nameOf(orphan) + ", to " + w.nameOf(a) + " and " + w.nameOf(b) + ", " +
                        w.yearLabel() + ".");
  CHECK(w.say(rec.ref, "\x01") == rec.text);
  CHECK(std::string(toString(RecordKind::AdoptionRecord)) == "adoption record");
  CHECK(std::string(toString(FactKind::Adoption)) == "Adoption");
  CHECK(w.knows(b, fact.id) && w.knows(orphan, fact.id));
  CHECK(w.closeKin(a, orphan) && w.closeKin(orphan, b));
  CHECK(!sys::romanticallyEligible(w, w.person(a), w.person(orphan)));

  // The next year: no orphan left, so a baby from away.
  w.today += kDaysPerYear;
  sys::yearlyAdoptions(w);
  CHECK(w.people.size() == people0 + 1);
  const PersonId baby = PersonId(w.people.size() - 1);
  const Person& c = w.person(baby);
  CHECK(c.alive() && c.ageYears(w.today) < 1.0 && c.ageYears(w.today) >= 0.0);
  CHECK(c.lastName == w.household(hh).familyName && c.household == hh);
  CHECK(c.adoptiveParents[0] == a && c.adoptiveParents[1] == b && c.mother == kNone);
  CHECK(std::find(w.living.begin(), w.living.end(), baby) != w.living.end());
  CHECK(w.stats.adoptions == 2 && w.stats.adoptionsFromAway == 1);
  // Adopted siblings are close kin; so is a parent's own child.
  CHECK(w.closeKin(orphan, baby) && w.adoptiveKin(orphan, baby));
  PersonId stranger = kNone;
  for (PersonId id : w.living)
    if (id != a && id != b && id != orphan && id != baby && !w.closeKin(id, baby) && w.person(id).soul == kNone) {
      stranger = id;
      break;
    }
  CHECK(stranger != kNone);
  if (stranger != kNone) {
    w.person(stranger).mother = a; // a's own child (test shortcut)
    CHECK(w.closeKin(stranger, baby) && w.adoptiveKin(baby, stranger));
    w.person(stranger).mother = kNone;
  }

  // {newest_child} and the adoption condition: the newest arrival, born or adopted.
  bool parsed = false;
  const std::string cond = "fact.Adoption of a living self.child within 30 days";
  CHECK(sys::conditionHolds(w, a, cond, parsed) && parsed);
  CHECK(!sys::conditionHolds(w, orphan, cond, parsed) && parsed);
  sys::TextCtx tc;
  tc.subject = a;
  CHECK(sys::expandText(w, "{newest_child}", tc) == c.firstName);
  w.person(a).children.push_back(stranger); // a child born to a since the baby came
  const Day strangerBorn = w.person(stranger).birthDay;
  w.person(stranger).birthDay = w.today + 1;
  w.today += 31;
  CHECK(sys::expandText(w, "{newest_child}", tc) == w.person(stranger).firstName);
  CHECK(!sys::conditionHolds(w, a, cond, parsed) && parsed);
  w.person(stranger).birthDay = strangerBorn;
  w.person(a).children.clear();

  // At the cap: no more.
  w.cfg.romance.adoptMaxChildren = 2;
  w.today += kDaysPerYear;
  sys::yearlyAdoptions(w);
  CHECK(w.stats.adoptions == 2);

  // A save keeps the adoptive links.
  const std::string bytes = f.sim.save();
  Simulation loaded(SimConfig{}, 1);
  CHECK(loaded.load(bytes, err));
  CHECK(loaded.stateHash() == f.sim.stateHash());
  const World& l = loaded.world();
  CHECK(l.person(baby).adoptiveParents[0] == a && l.person(baby).adoptiveParents[1] == b);
  CHECK(l.person(orphan).adoptedOn == o.adoptedOn && l.person(baby).adoptedOn == c.adoptedOn);
  CHECK(l.person(a).adoptedChildren == w.person(a).adoptedChildren);
  CHECK(l.person(b).adoptedChildren == w.person(b).adoptedChildren);
  CHECK(l.person(a).partneredOn == w.person(a).partneredOn);
  CHECK(l.stats.adoptions == 2 && l.stats.adoptionsFromAway == 1);
  CHECK(l.facts.size() == w.facts.size() && l.cfg.romance.adoptMaxChildren == 2);
  CHECK(l.closeKin(orphan, baby));
}

TEST_CASE(a_man_and_a_woman_adopt_only_after_years_without_a_child) {
  SimConfig cfg;
  cfg.romance.adoptChancePerYear = 1.0;
  cfg.romance.adoptInfantFromAwayChance = 1.0;
  Fixture f(35, cfg);
  World& w = f.w();
  // Opposite-sex founding couples with no children together: none adopt in their first years.
  w.today += 2 * kDaysPerYear;
  sys::yearlyAdoptions(w);
  CHECK(w.stats.adoptions == 0);
  // After adoptAfterYearsTogetherNoChildren years, a childless couple who want one may.
  // (Built by hand, so the test doesn't depend on which couples a seed founds.)
  PersonId wife = kNone, husband = kNone;
  for (PersonId id : w.living) {
    const Person& p = w.person(id);
    if (p.partner != kNone || p.soul != kNone || !p.children.empty() || p.pregnancyDue != kNone ||
        p.ageYears(w.today) < 22 || p.ageYears(w.today) > 45)
      continue;
    if (p.sex == Sex::Female && wife == kNone) wife = id;
    if (p.sex == Sex::Male && husband == kNone) husband = id;
  }
  CHECK(wife != kNone && husband != kNone);
  if (wife == kNone || husband == kNone) return;
  const HouseholdId home = sys::newHouseholdFor(w, wife, w.person(husband).lastName);
  sys::joinHousehold(w, husband, home);
  const BuildingId house = sys::findFreeHouse(w);
  CHECK(house != kNone);
  if (house == kNone) return;
  sys::moveHousehold(w, home, house);
  w.person(wife).partner = husband;
  w.person(husband).partner = wife;
  w.person(wife).partneredOn = w.person(husband).partneredOn = w.today;
  sys::yearlyAdoptions(w); // together less than the wait: not yet
  CHECK(w.person(wife).adoptedChildren.empty());
  for (PersonId id : {wife, husband}) w.person(id).traits.familyDesire = 1.0;
  w.household(w.person(wife).household).wealth = 1000;
  w.person(wife).partneredOn = w.person(husband).partneredOn =
      w.today - Day(cfg.romance.adoptAfterYearsTogetherNoChildren) * kDaysPerYear;
  sys::yearlyAdoptions(w);
  CHECK(!w.person(wife).adoptedChildren.empty());
  CHECK(w.person(wife).adoptedChildren == w.person(husband).adoptedChildren);
}

TEST_CASE(an_adopted_child_counts_as_family_when_a_parent_dies) {
  // SIM-06 Checker: estates, mourners and epitaphs treat an adopted child like a born one.
  Fixture f(12);
  World& w = f.w();
  PersonId a = kNone, b = kNone;
  for (PersonId id : w.living) {
    const Person& p = w.person(id);
    if (p.soul != kNone || p.ageYears(w.today) < 20) continue;
    if (a == kNone) a = id;
    else if (b == kNone) b = id;
  }
  CHECK(a != kNone && b != kNone);
  if (a == kNone || b == kNone) return;
  const HouseholdId hh = sys::newHouseholdFor(w, a, w.person(a).lastName);
  sys::joinHousehold(w, b, hh);
  const BuildingId house = sys::findFreeHouse(w);
  if (house != kNone) sys::moveHousehold(w, hh, house);
  w.household(hh).wealth = 1000;
  const PersonId kid = sys::spawnPerson(w, Sex::Male, w.today - 30, w.household(hh).familyName, kNone);
  sys::adopt(w, a, b, kid);
  CHECK(w.person(kid).adoptiveParents[0] == a);
  CHECK(w.person(a).children.empty()); // biology unchanged
  // The adopted child is among those who knew her.
  const int knew = sys::peopleWhoKnew(w, a);
  CHECK(knew >= 2); // partner's household-mate and the child
  bool kidCounted = false;
  for (PersonId m : w.household(hh).members) kidCounted = kidCounted || m == kid;
  CHECK(kidCounted);
}

TEST_CASE(dynasty_counts_adopted_descendants) {
  // Tony (17 Dec): adopted descendants count toward Dynasty; biology stays separate.
  Fixture f(12);
  World& w = f.w();
  const PersonId a = sys::spawnPerson(w, Sex::Female, w.today - yearsToDays(70), "Quill", kNone);
  const PersonId b = sys::spawnPerson(w, Sex::Male, w.today - yearsToDays(70), "Quill", kNone);
  const PersonId kid = sys::spawnPerson(w, Sex::Female, w.today - yearsToDays(40), "Quill", kNone);
  const PersonId grandkid = sys::spawnPerson(w, Sex::Male, w.today - yearsToDays(10), "Quill", kNone);
  w.person(kid).adoptiveParents = {{a, b}};
  w.person(grandkid).mother = kid;
  CHECK(w.isFamilyDescendantOf(kid, a, 10) && w.isFamilyDescendantOf(grandkid, b, 10));
  CHECK(!w.isDescendantOf(kid, a, 10) && !w.isDescendantOf(grandkid, b, 10));
}
