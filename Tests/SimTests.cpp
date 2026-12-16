#include "ItsHistory/Simulation.h"
#include "Policies.h"
#include "Systems.h"
#include "TestFramework.h"

#include <algorithm>
#include <chrono>

using namespace ih;

namespace {

// A player who does nothing on their own; tests drive them directly.
struct TestAgent : PlayerAgent {
  bool bond = false, child = false;
  bool acceptsBond(const World&, const Person&, const Person&) override { return bond; }
  bool wantsChild(const World&, const Person&) override { return child; }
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

TEST_CASE(your_own_father_loop_is_guaranteed_inside_the_window) {
  Fixture f(21);
  PersonId mother;
  setUpPregnancy(f, 40, mother);
  const PersonId father = f.me().id;
  f.sim.player().die("Fell from the mill roof", false);
  CHECK(f.w().rebirth.causalRule == "own_father");
  CHECK(f.w().rebirth.forcedMother == mother);
  CHECK(f.sim.resolveAfterlife());
  const Person& me = f.me();
  CHECK(me.father == father);
  CHECK(me.mother == mother);
  CHECK(me.birthDay - f.w().person(father).deathDay < 2 * kDaysPerYear); // breaks the 2-year minimum
  CHECK(f.w().soul(f.sim.playerSoul()).hasAchievement("Your Own Father"));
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
    setUpPregnancy(f, 40, mother);
    f.sim.player().die("Jumped from the bridge", true);
    CHECK(f.w().rebirth.causalRule.empty());
  }
  {
    SimConfig cfg; // designers can switch a loop off from data
    for (auto& r : cfg.reincarnation.causalRules) r.enabled = r.id != "own_father";
    Fixture f(21, cfg);
    PersonId mother;
    setUpPregnancy(f, 40, mother);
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
  CHECK(f.w().record(letter).delivered);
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

TEST_CASE(your_own_father_holds_when_birth_and_death_share_a_week) {
  Fixture f(21);
  PersonId mother;
  setUpPregnancy(f, 0, mother);
  f.w().person(mother).pregnancyDue = f.w().today - 3; // delivered later this tick
  f.sim.player().die("Accident", false);
  CHECK(f.w().rebirth.causalRule == "own_father");
  CHECK(f.sim.resolveAfterlife());
  CHECK(f.me().mother == mother);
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
