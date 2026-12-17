// Tests for the gameplay rules library. IT'S HISTORY - a game by Apoth/TP.
// Run: cmake -S Libs/Gameplay -B build/gameplay && cmake --build build/gameplay && ctest --test-dir build/gameplay
//      ./build/gameplay/its_history_gameplay_tests [name-filter]
#include "ItsHistoryGameplay/Gameplay.h"

#include <cmath>
#include <limits>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

using namespace ihg;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond)                                                                  \
  do {                                                                               \
    if (cond) ++g_pass;                                                              \
    else { ++g_fail; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); }   \
  } while (0)
#define NEAR(a, b, eps) CHECK(std::fabs(double(a) - double(b)) <= (eps))

static GameplayConfig C() { return defaultGameplayConfig(); }

// --- contracts ----------------------------------------------------------------

static void enumOrdersMatchContracts() {
  // ih::ui::NeedKind: Hunger, Energy, Hygiene, Social, Fun, Purpose
  CHECK(int(Need::Hunger) == 0 && int(Need::Energy) == 1 && int(Need::Hygiene) == 2);
  CHECK(int(Need::Social) == 3 && int(Need::Fun) == 4 && int(Need::Purpose) == 5);
  // ih::LifeStage: Infant, Child, Adolescent, Adult, Elder
  CHECK(int(Stage::Infant) == 0 && int(Stage::Child) == 1 && int(Stage::Adolescent) == 2);
  CHECK(int(Stage::Adult) == 3 && int(Stage::Elder) == 4);
  // ih::ui::TimeSpeed: Paused, Normal, Fast, Ultra; ih::ui::Activity: Awake, Asleep, Working
  CHECK(int(Speed::Paused) == 0 && int(Speed::Normal) == 1 && int(Speed::Fast) == 2 && int(Speed::Ultra) == 3);
  CHECK(int(Activity::Awake) == 0 && int(Activity::Asleep) == 1 && int(Activity::Working) == 2);
}

static void defaultsAreValid() {
  const GameplayConfig c = C();
  CHECK(validate(c).empty());
  CHECK(c.credit == "Apoth/TP");
  CHECK(c.clock.simDaysPerPlayedDay == 364); // one played day = one year (Tony, 17 Dec); = UIHSettings::VisualDaySimDays
  CHECK(c.clock.dawnHour == 5.0);           // = FIHDate::Hour at DayAlpha 0
  for (const ActivityDef& a : c.activities)
    if (a.id == "write_diary" || a.id == "read_record" || a.id == "visit_grave") CHECK(a.simAction && !a.autopilot);
}

static void validateCatchesMistakes() {
  GameplayConfig c = C();
  c.credit = "someone";
  CHECK(!validate(c).empty());
  c = C();
  for (DareDef& d : c.dares)
    if (d.id == "quarry_swim") d.danger = 0.0; // a risky dare with no danger
  CHECK(!validate(c).empty());
  c = C();
  std::swap(c.needs[0], c.needs[1]);
  CHECK(!validate(c).empty());
  c = C();
  c.dares[0].tier = "extreme";
  CHECK(!validate(c).empty());
  c = C();
  c.ladders[0].titles.pop_back();
  CHECK(!validate(c).empty());
  c = C();
  c.activities[0].moodlet = "nope";
  CHECK(!validate(c).empty());
  c = C();
  for (ActivityDef& a : c.activities)
    if (a.simAction) a.autopilot = true; // a data edit can't put sim actions on Autopilot
  CHECK(!validate(c).empty());
}

// --- JSON ---------------------------------------------------------------------

static void jsonRoundTrip() {
  const GameplayConfig a = C();
  const std::string j = gameplayConfigToJson(a);
  GameplayConfig b;
  b.needs.clear();
  b.activities.clear();
  std::string err;
  CHECK(applyGameplayJson(j, b, err));
  CHECK(err.empty());
  CHECK(gameplayConfigToJson(b) == j);
  CHECK(b.activities.size() == a.activities.size());
  CHECK(b.needs[3].decayPerHour.adolescent == a.needs[3].decayPerHour.adolescent);
}

static void jsonPartialAndErrors() {
  GameplayConfig c = C();
  std::string err;
  CHECK(applyGameplayJson("{\"pacing\": {\"fastMultiplier\": 4}}", c, err));
  CHECK(c.pacing.fastMultiplier == 4.0);
  CHECK(c.pacing.ultraMultiplier == 10.0); // untouched
  CHECK(!c.activities.empty());            // untouched
  const double before = c.career.gradeA;
  CHECK(!applyGameplayJson("{\"career\": {\"gradeA\": \"high\"}}", c, err));
  CHECK(!err.empty());
  CHECK(c.career.gradeA == before); // a failed load changes nothing
  CHECK(!applyGameplayJson("{\"career\": {", c, err));
  CHECK(!applyGameplayJson("[1,2]", c, err));
  CHECK(applyGameplayJson("{\"clock\": {\"simDaysPerPlayedDay\": 7}}", c, err));
  CHECK(c.clock.simDaysPerPlayedDay == 7);
  CHECK(!applyGameplayJson("{\"clock\": {\"simDaysPerPlayedDay\": 7.5}}", c, err));
  CHECK(applyGameplayJson("{\"moodlets\": [{\"id\": \"x\", \"label\": \"caf\\u00e9\", \"value\": -1.5e-1}]}", c, err));
  CHECK(c.moodlets.size() == 1 && c.moodlets[0].label == "caf\xC3\xA9" && c.moodlets[0].value == -0.15);
  // Out-of-range numbers are refused (inf would hang the clock).
  CHECK(!applyGameplayJson("{\"clock\": {\"dawnHour\": 1e400}}", c, err));
  CHECK(!applyGameplayJson("{\"clock\": {\"dawnHour\": 0e400}}", c, err));
  CHECK(!applyGameplayJson("{\"clock\": {\"simDaysPerPlayedDay\": 1e12}}", c, err));
  CHECK(c.clock.dawnHour == 5.0);
}

static void shippedDataMatchesDefaults() {
#ifdef IHG_DATA_DIR
  std::ifstream f(std::string(IHG_DATA_DIR) + "/gameplay.json", std::ios::binary);
  CHECK(bool(f));
  std::stringstream ss;
  ss << f.rdbuf();
  // Regenerate with: its_history_gameplay_proto --dump-config > Data/Gameplay/gameplay.json
  CHECK(ss.str() == gameplayConfigToJson(C()));
  GameplayConfig c = C();
  std::string err;
  CHECK(applyGameplayJson(ss.str(), c, err));
  CHECK(validate(c).empty());
#endif
}

// --- clock --------------------------------------------------------------------

static void seasonClock() {
  {
    // Shipped frame: one played day = one sim year (364 days), seasons pass
    // inside the day (spring at dawn, winter late in the evening).
    const GameplayConfig ship = C();
    const SeasonClock y(ship.clock);
    NEAR(y.playedDaysPerYear(), 1.0, 1e-12);
    ClockTime u = y.at(364 * 3);
    CHECK(u.playedDay == 3 && u.season == Season::Spring);
    NEAR(u.clockHour, 5.0, 1e-12);
    u = y.at(364 * 3 + 182);
    CHECK(u.playedDay == 3 && u.season == Season::Autumn);
    NEAR(u.clockHour, 17.0, 1e-9);
    // Standard preset at raw sim pace: 18 h over 80 years = 13.5 min a day.
    NEAR(y.realSecondsPerPlayedHour(18.0 * 3600 / (80 * 364.0)) * 24.0 / 60.0, 13.5, 1e-9);
  }
  // The clock maths is generic: a played day of one season still works.
  GameplayConfig cfg = C();
  cfg.clock.simDaysPerPlayedDay = 91;
  const SeasonClock k(cfg.clock);
  ClockTime t = k.at(0);
  CHECK(t.playedDay == 0 && t.season == Season::Spring);
  NEAR(t.clockHour, 5.0, 1e-12);
  t = k.at(91);
  CHECK(t.playedDay == 1 && t.season == Season::Summer);
  t = k.at(364 + 2 * 91);
  CHECK(t.playedDay == 6 && t.season == Season::Autumn);
  NEAR(k.playedDaysPerYear(), 4.0, 1e-12);
  // Half a played day in = 12 played hours = 5 PM.
  t = k.at(45, 0.5);
  NEAR(t.playedHour, 12.0, 1e-9);
  NEAR(t.clockHour, 17.0, 1e-9);
  // 8 AM on played day 2 and back.
  const double d = k.simDayAtClockHour(2, 8.0);
  NEAR(d, 182 + 3 * 91.0 / 24.0, 1e-9);
  const int64_t whole = int64_t(d);
  NEAR(k.at(whole, d - double(whole)).clockHour, 8.0, 1e-9);
  // Standard preset: 18 h over 80 sim years -> ~8.44 s per played hour.
  NEAR(k.realSecondsPerPlayedHour(18.0 * 3600 / (80 * 364.0)), 8.4375, 1e-6);
  CHECK(k.isNight(Stage::Adult, 2.0) && !k.isNight(Stage::Adult, 12.0) && k.isNight(Stage::Child, 21.0));
  NEAR(k.hoursUntilWake(Stage::Adult, 23.0), 7.5, 1e-12);
  NEAR(k.hoursUntil(t, 8.0), 15.0, 1e-9);
}

// --- needs and mood -------------------------------------------------------------

static void needsDrainAndRefill() {
  const GameplayConfig cfg = C();
  Needs n;
  for (int i = 0; i < kNeedCount; ++i) n.set(Need(i), 1.0);
  n.tick(cfg, Stage::Adult, 4.0);
  NEAR(n.get(Need::Hunger), 1.0 - 0.05 * 4, 1e-9);
  NEAR(n.get(Need::Purpose), 1.0 - 0.03 * 4, 1e-9);
  n.set(Need::Hunger, 0.1);
  n.tick(cfg, Stage::Adult, 0.5, cfg.activity("eat_home"));
  NEAR(n.get(Need::Hunger), 0.1 + (1.0 - 0.05) * 0.5, 1e-9);
  n.set(Need::Hunger, 0.0);
  n.tick(cfg, Stage::Adult, 10.0);
  CHECK(n.get(Need::Hunger) == 0.0); // clamps, nothing dies
  // Sleep: energy up, the rest drain at sleepDrain.
  Needs s;
  s.set(Need::Energy, 0.2);
  s.set(Need::Fun, 0.8);
  s.tick(cfg, Stage::Adult, 2.0, cfg.activity("sleep"));
  NEAR(s.get(Need::Energy), 0.2 + (0.16 - 0.05) * 2, 1e-9);
  NEAR(s.get(Need::Fun), 0.8 - 0.035 * 0.3 * 2, 1e-9);
  // One long tick == many short ones.
  Needs a, b;
  a.tick(cfg, Stage::Child, 3.0, cfg.activity("play"));
  for (int i = 0; i < 12; ++i) b.tick(cfg, Stage::Child, 0.25, cfg.activity("play"));
  for (int i = 0; i < kNeedCount; ++i) NEAR(a.get(Need(i)), b.get(Need(i)), 1e-12);
}

static void moodBandsAndMoodlets() {
  const GameplayConfig cfg = C();
  Needs n;
  for (int i = 0; i < kNeedCount; ++i) n.set(Need(i), 1.0);
  CHECK(n.band(cfg) == MoodBand::Glowing);
  NEAR(n.modifier(cfg), 0.10, 1e-12);
  for (int i = 0; i < kNeedCount; ++i) n.set(Need(i), 0.05);
  CHECK(n.band(cfg) == MoodBand::Miserable);
  NEAR(n.modifier(cfg), -0.15, 1e-12);
  for (int i = 0; i < kNeedCount; ++i) n.set(Need(i), 0.5);
  CHECK(n.band(cfg) == MoodBand::Okay);
  CHECK(n.addMoodlet(cfg, "thrilled"));
  CHECK(n.band(cfg) == MoodBand::Good);
  CHECK(!n.addMoodlet(cfg, "no_such_moodlet"));
  n.tick(cfg, Stage::Adult, 4.0); // thrilled lasts 4 h
  CHECK(!n.hasMoodlet("thrilled"));
  // Moodlets are capped.
  Needs m;
  for (int i = 0; i < kNeedCount; ++i) m.set(Need(i), 0.5);
  m.addMoodlet(cfg, "grieving");
  m.addMoodlet(cfg, "let_go");
  NEAR(m.mood(cfg), -cfg.mood.moodletCap, 1e-12);
  // Refreshing a moodlet doesn't stack it.
  m.addMoodlet(cfg, "grieving");
  CHECK(m.moodlets().size() == 2);
}

static void miserableShareCounts() {
  const GameplayConfig cfg = C();
  Needs n;
  for (int i = 0; i < kNeedCount; ++i) n.set(Need(i), 0.0);
  n.tick(cfg, Stage::Adult, 6.0);
  for (int i = 0; i < kNeedCount; ++i) n.set(Need(i), 1.0);
  n.tick(cfg, Stage::Adult, 2.0);
  NEAR(n.miserableShare(), 0.75, 1e-9);
  n.resetSeasonStats();
  CHECK(n.miserableShare() == 0.0);
}

static void mostUrgent() {
  const GameplayConfig cfg = C();
  Needs n;
  for (int i = 0; i < kNeedCount; ++i) n.set(Need(i), 0.9);
  n.set(Need::Social, 0.1);
  CHECK(n.mostUrgent(cfg) == Need::Social);
}

// --- queue and Autopilot ------------------------------------------------------------

static void actionQueue() {
  ActionQueue q;
  for (int i = 0; i < ActionQueue::kMax; ++i) CHECK(q.push({ActionKind::Activity, "a" + std::to_string(i)}));
  CHECK(!q.push({ActionKind::Activity, "overflow"}));
  CHECK(q.move(4, 0));
  CHECK(q.front()->id == "a4");
  CHECK(q.cancel(0));
  CHECK(q.front()->id == "a0");
  CHECK(!q.cancel(9));
  QueuedAction ap{ActionKind::Activity, "eat_home"};
  ap.fromAutopilot = true;
  q.clear();
  q.push(ap);
  q.push({ActionKind::Verb, "Befriend", 12});
  q.clearAutopilot();
  CHECK(q.size() == 1 && q.front()->id == "Befriend");
  q.popFront();
  CHECK(q.empty() && q.front() == nullptr);
}

static void autopilotPicks() {
  const GameplayConfig cfg = C();
  const SeasonClock k(cfg.clock);
  AutopilotContext ctx;
  ctx.stage = Stage::Adult;
  ctx.clockHour = 12.0;
  Needs n;
  for (int i = 0; i < kNeedCount; ++i) n.set(Need(i), 0.9);
  n.set(Need::Hunger, 0.05);
  const ActivityDef* a = autopilotPick(cfg, k, n, ctx);
  CHECK(a && (a->id == "eat_home" || a->id == "eat_out"));
  n.set(Need::Hunger, 0.9);
  n.set(Need::Hygiene, 0.05);
  a = autopilotPick(cfg, k, n, ctx);
  CHECK(a && a->id == "shower");
  // Night: a full night's sleep, never a nap.
  ctx.clockHour = 23.5;
  a = autopilotPick(cfg, k, n, ctx);
  CHECK(a && a->id == "sleep");
  // Infants can't shower or study; chat needs company.
  ctx.stage = Stage::Infant;
  ctx.clockHour = 12.0;
  n.set(Need::Hygiene, 0.05);
  a = autopilotPick(cfg, k, n, ctx);
  CHECK(a && a->id != "shower" && stageAllows(*a, Stage::Infant));
  ctx.stage = Stage::Adult;
  for (int i = 0; i < kNeedCount; ++i) n.set(Need(i), 0.9);
  n.set(Need::Social, 0.05);
  ctx.companyNearby = false;
  a = autopilotPick(cfg, k, n, ctx);
  CHECK(!a || a->id != "chat");
  ctx.companyNearby = true;
  a = autopilotPick(cfg, k, n, ctx);
  CHECK(a && a->id == "chat");
  // Never a sim verb, a dare or a record.
  for (int i = 0; i < kNeedCount; ++i) n.set(Need(i), 0.0);
  a = autopilotPick(cfg, k, n, ctx);
  CHECK(a && a->autopilot);
  // All needs full: idle.
  for (int i = 0; i < kNeedCount; ++i) n.set(Need(i), 1.0);
  CHECK(autopilotPick(cfg, k, n, ctx) == nullptr);
}

static void obligations() {
  const GameplayConfig cfg = C();
  Obligation o = obligationFor(cfg, Stage::Child, true, false);
  CHECK(o.kind == ObligationKind::School && o.covers(8.0) && !o.covers(15.0));
  o = obligationFor(cfg, Stage::Adult, false, true);
  CHECK(o.kind == ObligationKind::Work && o.hours() == 8.0);
  CHECK(obligationFor(cfg, Stage::Infant, true, true).kind == ObligationKind::None);
  CHECK(obligationFor(cfg, Stage::Elder, false, false).kind == ObligationKind::None);
  Obligation night;
  night.kind = ObligationKind::Work;
  night.startClock = 22.0;
  night.endClock = 6.0;
  CHECK(night.covers(23.0) && night.covers(2.0) && !night.covers(12.0) && night.hours() == 8.0);
}

// --- school and work -------------------------------------------------------------

static void performanceAndGrades() {
  const GameplayConfig cfg = C();
  SeasonInput in;
  in.stance = Stance::HeadDown;
  in.personSeed = 42;
  const double p = seasonPerformance(cfg, in);
  CHECK(p > 0.55 && p < 0.65);
  CHECK(seasonPerformance(cfg, in) == p); // deterministic
  in.moodModifier = 0.10;
  CHECK(seasonPerformance(cfg, in) > p);
  in.stance = Stance::Skip;
  in.moodModifier = 0.0;
  CHECK(seasonPerformance(cfg, in) < cfg.career.poorBelow);
  in.stance = Stance::Shine;
  double lo = 1, hi = 0;
  for (int s = 0; s < 200; ++s) {
    in.seasonIndex = s;
    const double q = seasonPerformance(cfg, in);
    lo = q < lo ? q : lo;
    hi = q > hi ? q : hi;
    CHECK(q >= 0.0 && q <= 1.0);
  }
  CHECK(hi - lo > 0.2); // Shine swings
  CHECK(grade(cfg.career, 0.9) == 'A' && grade(cfg.career, 0.6) == 'C' && grade(cfg.career, 0.1) == 'F');
  NEAR(educationMultiplier(cfg.career, 0.0), 0.6, 1e-12);
  NEAR(educationMultiplier(cfg.career, 1.0), 1.4, 1e-12);
}

static void careerLadder() {
  const GameplayConfig cfg = C();
  CareerState s;
  s.workplace = "Clinic";
  CHECK(jobTitle(cfg, "Clinic", s.level) == "Orderly");
  CHECK(applySeason(cfg.career, s, 0.8) == CareerOutcome::None);
  CHECK(applySeason(cfg.career, s, 0.8) == CareerOutcome::Promoted);
  CHECK(s.level == 2 && jobTitle(cfg, "Clinic", 2) == "Nurse");
  NEAR(wageMultiplier(cfg.career, 2), 1.15, 1e-12);
  CHECK(applySeason(cfg.career, s, 0.1) == CareerOutcome::None);
  CHECK(applySeason(cfg.career, s, 0.1) == CareerOutcome::Demoted);
  CHECK(s.level == 1);
  CHECK(applySeason(cfg.career, s, 0.1) == CareerOutcome::None);
  CHECK(applySeason(cfg.career, s, 0.1) == CareerOutcome::None);
  CHECK(applySeason(cfg.career, s, 0.1) == CareerOutcome::LetGo);
  CHECK(s.workplace.empty());
  // An okay season breaks a streak.
  CareerState t;
  applySeason(cfg.career, t, 0.8);
  applySeason(cfg.career, t, 0.5);
  CHECK(applySeason(cfg.career, t, 0.8) == CareerOutcome::None);
  // Top of the ladder stays put.
  t.level = cfg.career.levels;
  applySeason(cfg.career, t, 0.9);
  CHECK(applySeason(cfg.career, t, 0.9) == CareerOutcome::None && t.level == cfg.career.levels);
  CHECK(jobTitle(cfg, "Nowhere", 1).empty());
}

// GPL-12: where and when an unemployed player asks the sim for work.
static void jobHunt() {
  // A free place beats a full one; best wage first; ties keep the earlier entry.
  std::vector<JobOpening> o(4);
  o[0] = {10, 1.0, 1, 2.0};
  o[1] = {11, 1.6, 0, 0.3}; // full, best wage
  o[2] = {12, 1.2, 2, 2.0};
  o[3] = {13, 1.2, 1, 2.0}; // same wage as 12: 12 wins
  CHECK(pickOpening(o, 0.9, true) == 2);
  CHECK(pickOpening({}, 0.9, true) == -1);
  // Every place full: only where the player outdoes the weakest worker.
  for (JobOpening& j : o) j.freeSlots = 0;
  o[0].weakestPerformance = 0.2;
  o[1].weakestPerformance = 0.7;
  o[2].weakestPerformance = 0.5;
  o[3].weakestPerformance = 0.6;
  CHECK(pickOpening(o, 0.55, true) == 2); // 10 and 12 take them; 12 pays more
  CHECK(pickOpening(o, 0.8, true) == 1);  // outdoes everyone: the best wage
  CHECK(pickOpening(o, 0.35, true) == 0);
  CHECK(pickOpening(o, 0.1, true) == -1); // outdoes nobody
  CHECK(pickOpening(o, 0.2, true) == -1); // equal isn't outdoing (the sim needs more)
  CHECK(pickOpening(o, 0.9, false) == -1); // not allowed to bump anyone
  CHECK(pickOpening(o, std::nan(""), true) == -1);
  // How often: 1 always, 0 never, in between about that share of seasons, stable per key.
  int yes = 0;
  for (int64_t season = 0; season < 4000; ++season) {
    CHECK(applyThisSeason(1.0, 7, season));
    CHECK(!applyThisSeason(0.0, 7, season));
    CHECK(!applyThisSeason(std::nan(""), 7, season));
    yes += applyThisSeason(0.25, 7, season) ? 1 : 0;
  }
  CHECK(yes > 900 && yes < 1100);
  CHECK(applyThisSeason(0.25, 99, 3) == applyThisSeason(0.25, 99, 3));
  // The defaults: every style but the slacker asks every season.
  const GameplayConfig cfg = C();
  NEAR(cfg.jobHunt.autopilotChance, 1.0, 0);
  NEAR(cfg.jobHunt.leanChance, 1.0, 0);
  CHECK(cfg.jobHunt.slackerChance < 0.5 && cfg.jobHunt.outdoWeakest);
  GameplayConfig bad = cfg;
  bad.jobHunt.slackerChance = 1.5;
  CHECK(!validate(bad).empty());
  bad.jobHunt.slackerChance = std::nan("");
  CHECK(!validate(bad).empty());
}

// --- risk and health ---------------------------------------------------------------

static void dares() {
  const GameplayConfig cfg = C();
  const DareDef* thrill = cfg.dareDef("creek_jump");
  const DareDef* reckless = cfg.dareDef("quarry_swim");
  const DareDef* deadly = cfg.dareDef("mill_roof_storm");
  CHECK(thrill && reckless && deadly);
  DareCheck c = checkDare(cfg, *thrill, 9, 0, 0.2, false);
  CHECK(c.allowed && !c.callsSim && c.deathChance == 0.0);
  CHECK(!checkDare(cfg, *thrill, 6, 0, 0.2, false).allowed);
  CHECK(checkDare(cfg, *thrill, 9, 1, 0.2, false).allowed);
  CHECK(!checkDare(cfg, *thrill, 9, 2, 0.2, false).allowed); // two a day (a day is a year)
  // Reckless waits for the sim's per-dare danger.
  c = checkDare(cfg, *reckless, 20, 0, 0.2, false);
  CHECK(!c.allowed);
  c = checkDare(cfg, *reckless, 20, 0, 0.016, true);
  CHECK(c.allowed && c.callsSim && c.deathChance == 0.016);
  CHECK(!checkDare(cfg, *reckless, 20, 0, 1.0, true).allowed); // never a certain death
  CHECK(reckless->danger > 0.0 && reckless->danger < deadly->danger && deadly->danger < 1.0);
  // Deadly shows the sim's own chance and goes through takeRisk.
  c = checkDare(cfg, *deadly, 30, 0, 0.2, false);
  CHECK(c.allowed && c.callsSim && c.deathChance == 0.2);
  CHECK(!checkDare(cfg, *deadly, 15, 0, 0.2, false).allowed);
  CHECK(!checkDare(cfg, *deadly, 30, 0, 1.0, false).allowed); // a certain death is never offered
  // Thrill scrapes are deterministic and near the configured rate.
  int hurts = 0;
  for (int d = 0; d < 4000; ++d) hurts += thrillHurts(cfg, 7, d, "creek_jump") ? 1 : 0;
  CHECK(hurts > 450 && hurts < 750);
  CHECK(thrillHurts(cfg, 7, 123, "creek_jump") == thrillHurts(cfg, 7, 123, "creek_jump"));
}

static void keepToSelf() {
  const GameplayConfig cfg = defaultGameplayConfig();
  const HabitDef* k = cfg.habit("keep_to_self");
  CHECK(k && k->simLever == "keepToYourself" && k->avoidCompany && k->seasonMoodlet == "lonely");
  HealthState s;
  CHECK(!setHabit(cfg, s, "keep_to_self", true, 12.0)); // adolescents and up
  CHECK(!habitLeverOn(cfg, s, "keepToYourself") && habitSocialDrain(cfg, s) == 1.0 && !habitsAvoidCompany(cfg, s));
  CHECK(setHabit(cfg, s, "keep_to_self", true, 30.0));
  CHECK(habitLeverOn(cfg, s, "keepToYourself") && !habitLeverOn(cfg, s, ""));
  NEAR(habitSocialDrain(cfg, s), 1.5, 1e-12);
  CHECK(habitsAvoidCompany(cfg, s));
  const auto m = habitSeasonMoodlets(cfg, s);
  CHECK(m.size() == 1 && m[0] == "lonely" && cfg.moodlet("lonely"));
  // Health is untouched: no push, and it recovers toward 0 as usual.
  s.score = 0.0;
  NEAR(seasonHealthDelta(cfg, s, 0.0), 0.0, 1e-12);
  // Autopilot never picks chat or the diner while it's on, even starved of company.
  const SeasonClock clock(cfg.clock);
  Needs n;
  n.set(Need::Social, 0.0);
  n.set(Need::Fun, 0.3);
  AutopilotContext ctx;
  ctx.stage = Stage::Adult;
  ctx.clockHour = 19.0;
  ctx.companyNearby = true;
  const ActivityDef* before = autopilotPick(cfg, clock, n, ctx);
  CHECK(before && (before->place != "home" && before->social > 0.0));
  ctx.avoidCompany = true;
  for (int h = 10; h < 22; ++h) {
    ctx.clockHour = double(h);
    const ActivityDef* a = autopilotPick(cfg, clock, n, ctx);
    CHECK(!a || a->place == "home" || a->social < 0.1);
  }
  CHECK(setHabit(cfg, s, "keep_to_self", false, 30.0) && !habitLeverOn(cfg, s, "keepToYourself"));
}

static void habitsAndHealth() {
  const GameplayConfig cfg = C();
  HealthState h;
  CHECK(!setHabit(cfg, h, "smoking", true, 12)); // too young
  CHECK(setHabit(cfg, h, "smoking", true, 20));
  CHECK(setHabit(cfg, h, "exercise", true, 20));
  CHECK(!setHabit(cfg, h, "juggling", true, 20));
  NEAR(seasonHealthDelta(cfg, h, 0.0), 4.0, 1e-12);  // exercise +8, smoking -4 (per year)
  NEAR(seasonHealthDelta(cfg, h, 0.6), -4.0, 1e-12); // hard living -8
  {
    // Smoking and drinking for a whole life only shorten it a little: the score
    // settles near their floor, far from scoreMin.
    HealthState v;
    CHECK(setHabit(cfg, v, "smoking", true, 30));
    CHECK(setHabit(cfg, v, "heavy_drinking", true, 30));
    for (int s = 0; s < 80; ++s) applyHealthSeason(cfg, v, 0.0);
    NEAR(v.score, -15.0, 1e-12); // stops at the floor exactly, and stays there
    applyHealthSeason(cfg, v, 0.0);
    NEAR(v.score, -15.0, 1e-12);
    CHECK(illnessMultiplier(cfg.health, v.score) < 1.1);
  }
  {
    // The order habits were taken up in never changes the result.
    HealthState a, b;
    a.score = b.score = -14.0;
    CHECK(setHabit(cfg, a, "smoking", true, 30) && setHabit(cfg, a, "exercise", true, 30));
    CHECK(setHabit(cfg, b, "exercise", true, 30) && setHabit(cfg, b, "smoking", true, 30));
    NEAR(seasonHealthDelta(cfg, a, 0.0), seasonHealthDelta(cfg, b, 0.0), 1e-12);
    NEAR(seasonHealthDelta(cfg, a, 0.0), 4.0, 1e-12); // +8 to -6, then smoking's full -4
    HealthState c, e;
    c.score = e.score = -14.0;
    CHECK(setHabit(cfg, c, "smoking", true, 30) && setHabit(cfg, c, "overwork", true, 30));
    CHECK(setHabit(cfg, e, "overwork", true, 30) && setHabit(cfg, e, "smoking", true, 30));
    NEAR(seasonHealthDelta(cfg, c, 0.0), seasonHealthDelta(cfg, e, 0.0), 1e-12);
  }
  {
    // Below the floor (hard living, overwork) a smoker still recovers, up to the floor.
    HealthState v;
    v.score = -50.0;
    CHECK(setHabit(cfg, v, "smoking", true, 30));
    applyHealthSeason(cfg, v, 0.0);
    NEAR(v.score, -48.0, 1e-12);
    for (int s = 0; s < 40; ++s) {
      applyHealthSeason(cfg, v, 0.0);
      CHECK(v.score <= -15.0 + 1e-12); // never overshoots the floor on the way up
    }
    NEAR(v.score, -15.0, 1e-12);
    HealthState odd; // an odd gap to the floor: -16 -> -15, not -14
    odd.score = -16.0;
    CHECK(setHabit(cfg, odd, "smoking", true, 30));
    applyHealthSeason(cfg, odd, 0.0);
    NEAR(odd.score, -15.0, 1e-12);
    // Healthy and harmful cancelling to 0 still drift toward 0.
    HealthState w;
    w.score = -40.0;
    CHECK(setHabit(cfg, w, "exercise", true, 30));
    applyHealthSeason(cfg, w, 0.6); // +8 - 8 hard living
    NEAR(w.score, -38.0, 1e-12);
  }
  CHECK(setHabit(cfg, h, "smoking", false, 20));
  CHECK(!h.has("smoking") && h.has("exercise"));
  for (int s = 0; s < 200; ++s) applyHealthSeason(cfg, h, 0.0);
  CHECK(h.score == cfg.health.scoreMax);
  NEAR(illnessMultiplier(cfg.health, 0), 1.0, 1e-12);
  NEAR(illnessMultiplier(cfg.health, 100), 0.6, 1e-12);
  NEAR(illnessMultiplier(cfg.health, -100), 1.5, 1e-12);
  NEAR(illnessMultiplier(cfg.health, -50), 1.25, 1e-12);
  // No habits: drifts back toward 0.
  HealthState d;
  d.score = 4.8;
  applyHealthSeason(cfg, d, 0.0);
  NEAR(d.score, 2.8, 1e-12);
  applyHealthSeason(cfg, d, 0.0);
  applyHealthSeason(cfg, d, 0.0);
  CHECK(d.score == 0.0);
  HealthState w;
  setHabit(cfg, w, "overwork", true, 30);
  NEAR(habitPerformance(cfg, w), 0.05, 1e-12);
}

// --- pacing --------------------------------------------------------------------------

static void director() {
  const GameplayConfig cfg = C();
  PacingInput in;
  in.stage = Stage::Infant;
  CHECK(direct(cfg.pacing, in).speed == Speed::Fast);
  in.stage = Stage::Adult;
  in.activity = Activity::Asleep;
  CHECK(direct(cfg.pacing, in).speed == Speed::Ultra);
  in.queueEmpty = false;
  CHECK(direct(cfg.pacing, in).speed == Speed::Normal);
  in.queueEmpty = true;
  in.activity = Activity::Working;
  in.beatPending = true;
  CHECK(direct(cfg.pacing, in).speed == Speed::Normal);
  in.beatPending = false;
  // Awake: Ultra folds to Fast.
  in.activity = Activity::Awake;
  in.playerOverride = true;
  in.playerSpeed = Speed::Ultra;
  CHECK(direct(cfg.pacing, in).speed == Speed::Fast);
  in.playerSpeed = Speed::Paused;
  CHECK(direct(cfg.pacing, in).speed == Speed::Paused);
  // Moments: Normal, pause if the milestone says so, override ends.
  in.moment = true;
  in.momentPauses = true;
  PacingOutput o = direct(cfg.pacing, in);
  CHECK(o.speed == Speed::Normal && o.pause && !o.offerSkip);
  in.moment = false;
  in.playerOverride = false;
  // Calm stretch offers Skip; a notable person nearby, a bad mood or a loop day doesn't.
  in.calmHours = 3;
  in.mood = MoodBand::Good;
  CHECK(direct(cfg.pacing, in).offerSkip);
  in.notableNearby = true;
  CHECK(!direct(cfg.pacing, in).offerSkip);
  in.notableNearby = false;
  in.mood = MoodBand::Low;
  CHECK(!direct(cfg.pacing, in).offerSkip);
  in.mood = MoodBand::Good;
  in.markedDay = true;
  o = direct(cfg.pacing, in);
  CHECK(!o.offerSkip);
  in.activity = Activity::Asleep;
  CHECK(direct(cfg.pacing, in).speed == Speed::Normal); // a loop day never runs at Ultra
  in.playerOverride = true;
  in.playerSpeed = Speed::Ultra;
  CHECK(direct(cfg.pacing, in).speed == Speed::Normal);
  in.playerSpeed = Speed::Paused;
  CHECK(direct(cfg.pacing, in).speed == Speed::Paused);
  // Elders get "Live out the years".
  PacingInput e;
  e.stage = Stage::Elder;
  CHECK(direct(cfg.pacing, e).offerLiveOut);
  e.markedDay = true;
  CHECK(!direct(cfg.pacing, e).offerLiveOut);
  NEAR(speedMultiplier(cfg.pacing, Speed::Fast), 3.0, 0);
  CHECK(speedMultiplier(cfg.pacing, Speed::Paused) == 0.0);
}

static void skipAndMilestones() {
  std::vector<SkipTarget> t = {{3.0, "School"}, {14.0, "Friend off work"}, {9.0, "Dinner"}};
  CHECK(pickSkip(4.0, t) == 2);
  CHECK(pickSkip(20.0, t) == -1);
  const GameplayConfig cfg = C();
  std::vector<const MilestoneDef*> m = ageMilestonesCrossed(cfg, 0.9, 2.1);
  CHECK(m.size() == 2 && m[0]->id == "first_steps" && m[1]->id == "first_word");
  CHECK(ageMilestonesCrossed(cfg, 1.0, 1.9).empty()); // first_steps already passed at 1.0
  const MilestoneDef* w = milestoneForEvent(cfg, "Fact.Wedding");
  CHECK(w && w->pause);
  CHECK(milestoneForEvent(cfg, "Fact.Nothing") == nullptr);
  CHECK(cfg.chapter(Stage::Adolescent) && !cfg.chapter(Stage::Adolescent)->title.empty());
}

static void loopDay() {
  GameplayConfig cfg = C();
  cfg.clock.simDaysPerPlayedDay = 91; // generic: played day 5 = one season
  const SeasonClock k(cfg.clock);
  const std::vector<int64_t> due = {500}; // played day 5 = sim days 455..545
  CHECK(isMarkedPlayedDay(k, 455, due, 0));
  CHECK(isMarkedPlayedDay(k, 545, due, 0));
  CHECK(!isMarkedPlayedDay(k, 454, due, 0));
  CHECK(!isMarkedPlayedDay(k, 546, due, 0));
  CHECK(isMarkedPlayedDay(k, 440, due, 60)); // marked from 60 sim days before
  CHECK(!isMarkedPlayedDay(k, 440, {}, 60));
}

static void lifeLength() {
  GameplayConfig cfg = C();
  const LifeModel life;
  const double standard = 18.0 * 3600 / (80 * 364.0);
  CHECK(life.stageAt(3.9) == Stage::Infant && life.stageAt(4.0) == Stage::Child && life.stageAt(61) == Stage::Elder);
  const LifeEstimate e = estimateLife(cfg, life, standard, 80, PlayStyle::LeanBack);
  NEAR(e.playedDays, 80, 0); // one played day per year (Tony, 17 Dec)
  // A Normal day at Standard lasts 17.5 real minutes; the director's Ultra
  // nights, school and work bring a lean-back life to about 11-12 h.
  NEAR(normalDayMinutes(paceFor(cfg.pacing, standard, cfg.clock.simDaysPerPlayedDay), standard,
                        cfg.clock.simDaysPerPlayedDay), 17.5, 1e-9);
  CHECK(e.realHours > 10.0 && e.realHours < 13.0);
  const LifeEstimate s = estimateLife(cfg, life, standard, 80, PlayStyle::Skipper);
  CHECK(s.realHours < e.realHours);
  const double k = calibrateNormalScale(cfg, life, standard, 80, 18.0);
  cfg.pacing.normalScale = k;
  cfg.pacing.normalDay.minMinutes = 0.0; // normalScale as given, not from the day length
  NEAR(estimateLife(cfg, life, standard, 80, PlayStyle::LeanBack).realHours, 18.0, 1e-6);
}

// GPL-04: the sim's Demo preset (0.625 h per 80-year life) plays with brief
// cards so a lean-back life lands at 30-45 real minutes; the three player
// presets keep their numbers (Docs/Studios/gameplay.md).
static double secPerDay(double presetHours) { return presetHours * 3600 / (80 * 364.0); }

static void demoPaceBriefCards() {
  const GameplayConfig cfg = C();
  const LifeModel life;
  const double demo = secPerDay(0.625);
  NEAR(presetHoursPerLife(cfg.pacing, demo), 0.625, 1e-9);
  CHECK(briefCards(cfg.pacing, demo));
  for (double h : {12.0, 18.0, 24.0}) CHECK(!briefCards(cfg.pacing, secPerDay(h)));
  // paceFor: the normal presets keep their cards; Demo gets brief cards.
  const PacingConfig std18 = paceFor(cfg.pacing, secPerDay(18));
  CHECK(std18.dawnCardSeconds == cfg.pacing.dawnCardSeconds && std18.beatSeconds == cfg.pacing.beatSeconds);
  CHECK(std18.milestoneSeconds == cfg.pacing.milestoneSeconds && std18.normalScale == cfg.pacing.normalScale);
  // GPL-14: given the played day's length, the Normal day lasts 15-20 real
  // minutes (Brisk 15, Standard 17.5, Unhurried 20), whatever normalScale says.
  const int ppd = cfg.clock.simDaysPerPlayedDay;
  NEAR(normalDayMinutes(paceFor(cfg.pacing, secPerDay(12), ppd), secPerDay(12), ppd), 15.0, 1e-9);
  NEAR(normalDayMinutes(paceFor(cfg.pacing, secPerDay(18), ppd), secPerDay(18), ppd), 17.5, 1e-9);
  NEAR(normalDayMinutes(paceFor(cfg.pacing, secPerDay(24), ppd), secPerDay(24), ppd), 20.0, 1e-9);
  NEAR(normalDayMinutes(paceFor(cfg.pacing, secPerDay(30), ppd), secPerDay(30), ppd), 20.0, 1e-9); // clamped
  CHECK(paceFor(cfg.pacing, demo, ppd).normalScale == cfg.pacing.brief.normalScale);
  const PacingConfig d = paceFor(cfg.pacing, demo);
  CHECK(d.dawnCardSeconds == 0.0 && d.beatSeconds == 0.0);
  NEAR(d.milestoneSeconds, cfg.pacing.milestoneSeconds * cfg.pacing.brief.cardScale, 1e-12);
  CHECK(d.normalScale == cfg.pacing.brief.normalScale);
  // Kept cards scale instead of vanishing.
  GameplayConfig keep = C();
  keep.pacing.brief.skipDawnCards = keep.pacing.brief.skipBeats = false;
  const PacingConfig k = paceFor(keep.pacing, demo);
  NEAR(k.dawnCardSeconds, keep.pacing.dawnCardSeconds * keep.pacing.brief.cardScale, 1e-12);
  NEAR(k.beatSeconds, keep.pacing.beatSeconds * keep.pacing.brief.cardScale, 1e-12);

  // The M1 demo's target: one whole lean-back life in 30-45 real minutes.
  const LifeEstimate lean = estimateLife(cfg, life, demo, 80, PlayStyle::LeanBack);
  const LifeEstimate skip = estimateLife(cfg, life, demo, 80, PlayStyle::Skipper);
  CHECK(lean.realHours * 60 >= 30.0 && lean.realHours * 60 <= 45.0);
  CHECK(skip.realHours < lean.realHours);
  CHECK(lean.cardHours * 60 < 5.0); // cards no longer dominate
  // Without brief cards Demo would take well over an hour (the bug this fixes).
  GameplayConfig off = C();
  off.pacing.brief.belowHoursPerLife = 0.0;
  CHECK(estimateLife(off, life, demo, 80, PlayStyle::LeanBack).realHours > 1.5);

  // The three player presets, lean-back (GPL-14: a day is a year, 15-20 min at Normal).
  NEAR(estimateLife(cfg, life, secPerDay(12), 80, PlayStyle::LeanBack).realHours, 9.79, 0.01);
  NEAR(estimateLife(cfg, life, secPerDay(18), 80, PlayStyle::LeanBack).realHours, 11.36, 0.01);
  NEAR(estimateLife(cfg, life, secPerDay(24), 80, PlayStyle::LeanBack).realHours, 12.93, 0.01);
  for (double h : {12.0, 18.0, 24.0})
    NEAR(estimateLife(cfg, life, secPerDay(h), 80, PlayStyle::LeanBack).realHours,
         estimateLife(off, life, secPerDay(h), 80, PlayStyle::LeanBack).realHours, 0);

  // Calibration works in brief mode too: brief.normalScale = k hits the target.
  GameplayConfig cal = C();
  cal.pacing.brief.normalScale = calibrateNormalScale(cal, life, demo, 80, 0.625);
  NEAR(estimateLife(cal, life, demo, 80, PlayStyle::LeanBack).realHours, 0.625, 1e-9);

  // JSON and validation.
  GameplayConfig j = C();
  std::string err;
  CHECK(applyGameplayJson("{\"pacing\": {\"brief\": {\"normalScale\": 1.5, \"skipBeats\": false}}}", j, err));
  CHECK(j.pacing.brief.normalScale == 1.5 && !j.pacing.brief.skipBeats && j.pacing.brief.skipDawnCards);
  j.pacing.brief.normalScale = 0;
  CHECK(!validate(j).empty());
  j = C();
  j.pacing.brief.cardScale = -1;
  CHECK(!validate(j).empty());
}

// --- Signs -----------------------------------------------------------------------------

static void omensAndSigns() {
  OmenCounts c;
  c.friendsNow = 6;
  NEAR(omenProgress("friends", 8, c), 0.75, 1e-12);
  c.friendsNow = 12;
  CHECK(omenProgress("friends", 8, c) == 1.0);
  CHECK(omenProgress("married", 0, c) == 0.0);
  c.married = true;
  CHECK(omenProgress("married", 0, c) == 1.0);
  c.ageYears = 40;
  NEAR(omenProgress("age", 80, c), 0.5, 1e-12);
  CHECK(omenProgress("unknown_kind", 3, c) == 0.0);
  const SignsConfig s = C().signs;
  CHECK(signIntensity(s, 0.5) == 0.0);
  NEAR(signIntensity(s, 0.75), 0.2, 1e-12);
  CHECK(signIntensity(s, 0.9) > 0.2 && signIntensity(s, 0.9) < 1.0);
  CHECK(signIntensity(s, 1.0) == 1.0);
}

// Every kind the sim's OmenDef can name has a case: 0 with nothing done, 1 when
// the sim would call it met (Fate.cpp omenMet), and the list matches the sim's.
static void everyOmenKindHasACase() {
  OmenCounts none;
  OmenCounts all;
  all.friendsNow = 8;
  all.hasEnemy = all.married = true;
  all.children = 3;
  all.ageYears = 80;
  all.diaries = 25;
  all.pastHeadstone = all.pastRecord = all.pastStory = all.homeAgain = true;
  // The sim's default pool (Sim/Public/ItsHistory/Config.h RebirthChoiceConfig::omenPool).
  const struct { const char* kind; int param; } pool[] = {
      {"friends", 8}, {"enemy", 0}, {"married", 0}, {"child", 3}, {"age", 80},
      {"diaries", 25}, {"past_headstone", 0}, {"past_record", 0}, {"past_story", 0}, {"home_again", 0},
  };
  CHECK(int(sizeof(pool) / sizeof(pool[0])) == kOmenKindCount);
  for (const auto& o : pool) {
    CHECK(isKnownOmenKind(o.kind));
    CHECK(omenProgress(o.kind, o.param, none) == 0.0);
    CHECK(omenProgress(o.kind, o.param, all) == 1.0);
  }
  for (const char* k : kOmenKinds) CHECK(omenProgress(k, 1, all) == 1.0);
  CHECK(!isKnownOmenKind("flood"));
  // Partial counts.
  OmenCounts c;
  c.children = 2;
  NEAR(omenProgress("child", 3, c), 2.0 / 3.0, 1e-12);
  c.diaries = 5;
  NEAR(omenProgress("diaries", 25, c), 0.2, 1e-12);
  // The sim's child omen needs at least one child, even with param 0.
  CHECK(omenProgress("child", 0, none) == 0.0);
  c.children = 1;
  CHECK(omenProgress("child", 0, c) == 1.0);
  // Yes/no kinds don't half-count.
  OmenCounts one;
  one.pastStory = true;
  CHECK(omenProgress("past_story", 0, one) == 1.0 && omenProgress("past_record", 0, one) == 0.0);
}

static void signBandsAndReadings() {
  const SignsConfig s = C().signs;
  CHECK(signBand(s, 0.0) == SignBand::None);
  CHECK(signBand(s, signIntensity(s, s.signsFrom)) == SignBand::Faint); // crossing signsFrom: None -> Faint
  CHECK(signBand(s, s.strongFrom - 1e-9) == SignBand::Faint);
  CHECK(signBand(s, s.strongFrom) == SignBand::Strong);
  CHECK(signBand(s, 0.999) == SignBand::Strong);
  CHECK(signBand(s, 1.0) == SignBand::Peak);
  CHECK(std::strcmp(toString(SignBand::Strong), "strong") == 0);
  // Bands only climb as progress climbs.
  int last = 0;
  for (int i = 0; i <= 100; ++i) {
    const int b = int(signBand(s, signIntensity(s, i / 100.0)));
    CHECK(b >= last);
    last = b;
  }
  CHECK(last == int(SignBand::Peak));

  OmenCounts c;
  c.friendsNow = 7;
  SignReading r = readSign(s, "friends", 8, c, false);
  NEAR(r.progress, 7.0 / 8.0, 1e-12);
  CHECK(r.intensity > 0.2 && r.intensity < 1.0 && r.band != SignBand::None && r.band != SignBand::Peak);
  // The sim says met: progress 1 and Peak even after friends drift away.
  c.friendsNow = 2;
  r = readSign(s, "friends", 8, c, true);
  CHECK(r.progress == 1.0 && r.intensity == 1.0 && r.band == SignBand::Peak);
  // Counts at 1 before the sim's weekly check: Strong, not Peak.
  c.friendsNow = 8;
  r = readSign(s, "friends", 8, c, false);
  CHECK(r.progress == 1.0 && r.band == SignBand::Strong);
  // Far off: nothing.
  CHECK(readSign(s, "age", 80, OmenCounts(), false).band == SignBand::None);
  // An unknown kind never hints unless the sim says met.
  CHECK(readSign(s, "flood", 1, c, false).band == SignBand::None);
  CHECK(readSign(s, "flood", 1, c, true).band == SignBand::Peak);
  // Validation.
  GameplayConfig bad = C();
  bad.signs.strongFrom = 1.0;
  CHECK(!validate(bad).empty());
  bad = C();
  bad.signs.signsFrom = 0.0;
  CHECK(!validate(bad).empty());
}

// GPL-10: the yes/no omens get partial progress from sim steps, so their Faint
// and Strong hints can play; "met" stays the sim's.
static void partialSigns() {
  const SignsConfig s = C().signs;
  // Each band's floor reads as that band.
  CHECK(signBand(s, signIntensity(s, bandFloorProgress(s, SignBand::Faint))) == SignBand::Faint);
  CHECK(signBand(s, signIntensity(s, bandFloorProgress(s, SignBand::Strong))) == SignBand::Strong);
  CHECK(signBand(s, signIntensity(s, bandFloorProgress(s, SignBand::Strong) - 1e-9)) == SignBand::Faint);
  CHECK(bandFloorProgress(s, SignBand::None) == 0.0 && bandFloorProgress(s, SignBand::Peak) == 1.0);

  // vows: courting Faint, a partner Strong, married (before the weekly check) Strong, met Peak.
  OmenCounts c;
  CHECK(readSign(s, "married", 0, c, false).band == SignBand::None);
  c.courting = true;
  CHECK(readSign(s, "married", 0, c, false).band == SignBand::Faint);
  c.coupled = true;
  CHECK(readSign(s, "married", 0, c, false).band == SignBand::Strong);
  c.married = true;
  CHECK(readSign(s, "married", 0, c, false).band == SignBand::Strong);
  CHECK(readSign(s, "married", 0, c, true).band == SignBand::Peak);
  {
    const double tunes[2][2] = {{0.9, 0.35}, {0.7, 0.65}};
    for (const auto& tune : tunes) {
      SignsConfig t = s;
      t.signsFrom = tune[0];
      t.strongFrom = tune[1];
      OmenCounts cc;
      cc.courting = true;
      cc.coupled = true;
      CHECK(readSign(t, "married", 0, cc, false).band == SignBand::Strong);
    }
  }

  // sworn_enemy: the mutual dislike heading to the threshold.
  c = OmenCounts();
  c.enemyNear = 0.5;
  CHECK(readSign(s, "enemy", 0, c, false).band == SignBand::None);
  c.enemyNear = 0.8;
  CHECK(readSign(s, "enemy", 0, c, false).band == SignBand::Faint);
  c.enemyNear = 0.97;
  CHECK(readSign(s, "enemy", 0, c, false).band == SignBand::Strong);
  c.enemyNear = 1.0;
  CHECK(readSign(s, "enemy", 0, c, false).band == SignBand::Strong); // only the sim makes it Peak
  c.hasEnemy = true;
  CHECK(omenProgress("enemy", 0, c) == 1.0);

  // heir: one child short is Faint (2 of 3 is 0.667, under signsFrom).
  c = OmenCounts();
  c.children = 1;
  CHECK(readSign(s, "child", 3, c, false).band == SignBand::None);
  c.children = 2;
  CHECK(readSign(s, "child", 3, c, false).band == SignBand::Faint);
  c.children = 0;
  CHECK(readSign(s, "child", 1, c, false).band == SignBand::None);

  // Past lives.
  c = OmenCounts();
  c.knowsPastHeadstone = true;
  CHECK(readSign(s, "past_headstone", 0, c, false).band == SignBand::Faint);
  c.knowsPastRecord = true;
  CHECK(readSign(s, "past_record", 0, c, false).band == SignBand::Faint);
  c.pastRecordAtHome = true;
  CHECK(readSign(s, "past_record", 0, c, false).band == SignBand::Strong);
  c.pastStoryNearby = true;
  CHECK(readSign(s, "past_story", 0, c, false).band == SignBand::Faint);
  c.pastStoryAtHome = true;
  CHECK(readSign(s, "past_story", 0, c, false).band == SignBand::Strong);
  // home_again has no step the sim keeps.
  CHECK(omenNearBand("home_again", 0, c) == SignBand::None);
  CHECK(readSign(s, "home_again", 0, c, false).band == SignBand::None);
  // Steps never change the raw counts the simrun checks against "met".
  CHECK(omenProgress("past_record", 0, c) == 0.0 && omenProgress("married", 0, c) == 0.0);
  for (const char* k : kOmenKinds) CHECK(omenNearBand(k, 3, c) != SignBand::Peak);
}

static const char* kHintFixture = R"({
  "schema": "its-history/narrative/rare_events@1",
  "almanacOmens": {
    "status": "proposal",
    "omens": [
      {"id": "beloved", "hints": {
        "faint": [{"channel": "radio", "text": "F1"}, {"channel": "stranger", "text": "F2"}, {"channel": "tv", "text": "F3"}],
        "strong": [{"channel": "headline", "text": "S1"}]}},
      {"id": "ink", "almanac": "no hints yet"},
      {"id": "", "hints": {"faint": [{"channel": "radio", "text": "nobody"}]}}
    ],
    "vows": {"hints": {"faint": [{"channel": "graffiti", "text": "V1"}, {"text": ""}], "strong": []}}
  }
})";

static void signHintLines() {
  const SignsConfig s = C().signs;
  SignHintBank bank;
  std::string err;
  CHECK(parseSignHints(kHintFixture, bank, err));
  CHECK(bank.omens.size() == 2);
  CHECK(bank.find("ink") == nullptr && bank.find("vows") != nullptr);
  CHECK(bank.find("vows")->faint.size() == 1 && bank.find("vows")->faint[0].channel == "graffiti");
  // Deterministic per seed, omen index and band; never at None or Peak, or before hintsFromAge.
  const SignHintLine* a = pickSignHint(bank, s, "beloved", SignBand::Faint, 12, 42, 0);
  CHECK(a != nullptr && pickSignHint(bank, s, "beloved", SignBand::Faint, 30, 42, 0) == a);
  CHECK(a->text == "F1" || a->text == "F2" || a->text == "F3");
  bool differs = false;
  for (uint64_t seed = 1; seed < 40; ++seed) differs = differs || pickSignHint(bank, s, "beloved", SignBand::Faint, 12, seed, 0) != a;
  CHECK(differs);
  const SignHintLine* st = pickSignHint(bank, s, "beloved", SignBand::Strong, 12, 42, 0);
  CHECK(st && st->text == "S1" && st->channel == "headline");
  CHECK(pickSignHint(bank, s, "beloved", SignBand::Faint, s.hintsFromAge - 0.01, 42, 0) == nullptr);
  CHECK(pickSignHint(bank, s, "beloved", SignBand::Faint, s.hintsFromAge, 42, 0) != nullptr);
  CHECK(pickSignHint(bank, s, "beloved", SignBand::None, 12, 42, 0) == nullptr);
  CHECK(pickSignHint(bank, s, "beloved", SignBand::Peak, 12, 42, 0) == nullptr);
  CHECK(pickSignHint(bank, s, "vows", SignBand::Strong, 12, 42, 0) == nullptr); // empty band
  CHECK(pickSignHint(bank, s, "old_roof", SignBand::Faint, 12, 42, 0) == nullptr); // no key: empty HintText
  // Files without the bank parse to an empty bank; other schemas and bad JSON fail.
  CHECK(parseSignHints(R"({"schema": "its-history/narrative/rare_events@1", "events": []})", bank, err) && bank.omens.empty());
  CHECK(!parseSignHints(R"({"schema": "its-history/narrative/beats@1"})", bank, err));
  CHECK(!parseSignHints("{", bank, err));
}

#ifdef IHG_DATA_DIR
// Narrative's shipped bank, when present: parses, and every omen id is one the sim deals.
static void shippedSignHints() {
  std::ifstream f(std::string(IHG_DATA_DIR) + "/../Narrative/rare_events.json", std::ios::binary);
  if (!f) { std::printf("  (Data/Narrative/rare_events.json not in this tree: skipped)\n"); return; }
  std::stringstream ss;
  ss << f.rdbuf();
  SignHintBank bank;
  std::string err;
  CHECK(parseSignHints(ss.str(), bank, err));
  const char* ids[] = {"beloved", "sworn_enemy", "vows", "heir", "old_bones", "ink", "own_grave", "own_hand", "own_name", "old_roof"};
  for (const SignHints& h : bank.omens) {
    bool known = false;
    for (const char* id : ids) known = known || h.omen == id;
    CHECK(known);
  }
}
#endif

static void rollsAreStable() {
  // Pinned values: any change to Rng.h breaks replays of gameplay-only rolls.
  CHECK(mix64(0) == 0xE220A8397B1DCDAFull);
  const double r = roll01(1, 2, salt("stance"));
  CHECK(r >= 0.0 && r < 1.0);
  CHECK(roll01(1, 2, salt("stance")) == r);
  CHECK(roll01(1, 3, salt("stance")) != r);
  CHECK(salt("a") != salt("b"));
}

struct TestCase { const char* name; void (*fn)(); };


// --- beat cards and milestone scenes (Narrative, Data/Narrative/beats.json) ------------------

static const char* kBeatsSample = R"({
  "schema": "its-history/narrative/beats@1",
  "decks": [
    { "deck": "School", "cards": [
      { "id": "c1", "text": "Kid card one", "stage": "child", "choices": [ { "label": "A", "performance": 0.04, "moodlet": "proud", "result": "ok" } ] },
      { "id": "c2", "text": "Kid card two", "stage": "child", "choices": [ { "label": "A", "performance": 0, "moodlet": "", "result": "" } ] },
      { "id": "t1", "text": "Teen card", "stage": "adolescent", "choices": [ { "label": "A", "performance": 0, "moodlet": "", "result": "" } ] },
      { "id": "p1", "text": "Past life", "stage": "child", "pastLife": true, "choices": [ { "label": "A", "performance": 0, "moodlet": "", "result": "" } ] }
    ] },
    { "deck": "Diner", "cards": [
      { "id": "d_low", "text": "Dishes", "maxLevel": 1, "choices": [ { "label": "A", "performance": 0, "moodlet": "", "result": "" } ] },
      { "id": "d_mid", "text": "Floor", "minLevel": 2, "maxLevel": 4, "choices": [ { "label": "A", "performance": 0, "moodlet": "", "result": "" } ] },
      { "id": "d_top", "text": "Books", "minLevel": 5, "choices": [ { "label": "A", "performance": 0, "moodlet": "", "result": "" } ] }
    ] }
  ],
  "milestones": [
    { "id": "wedding", "text": ["You and {other_first} are married.", "St. Agnes, a borrowed suit."] },
    { "id": "child_born", "text": ["{child} is here."] }
  ],
  "chapters": [ { "stage": "child", "title": "Chapter 2: Small Hands", "subtitle": "Skinned knees." } ],
  "darePlaces": [ { "place": "trestle", "name": "The Iron Bridge", "landmark": "pike_bridge", "labelOverride": "Walk the Iron Bridge girders at night" },
                  { "place": "creek", "name": "Hollow Creek", "landmark": "farm_coop" } ]
})";

static void beatCards() {
  BeatBook book;
  std::string err;
  CHECK(parseBeatBook(kBeatsSample, book, err));
  CHECK(book.decks.size() == 2 && book.card("p1") && book.card("p1")->pastLife);
  CHECK(!parseBeatBook(R"({"schema":"other"})", book, err));
  CHECK(!parseBeatBook(R"({"schema":"its-history/narrative/beats@1","decks":[{"deck":"X","cards":[{"id":"n"}]}]})", book, err));
  // Quiet decks (QA-05): a deck-level kicker and quiet flag; other decks have neither.
  {
    BeatBook q;
    CHECK(parseBeatBook(R"({"schema":"its-history/narrative/beats@1","decks":[
      {"deck":"Retired","kicker":"In retirement","quiet":true,"cards":[{"id":"r1","text":"Tea.","choices":[{"label":"Sip","performance":0}]}]},
      {"deck":"Diner","cards":[{"id":"d1","text":"Rush.","choices":[{"label":"Go","performance":0}]}]}]})", q, err));
    CHECK(q.deck("Retired") && q.deck("Retired")->kicker == "In retirement" && q.deck("Retired")->quiet);
    CHECK(q.deck("Diner") && q.deck("Diner")->kicker.empty() && !q.deck("Diner")->quiet);
  }
  CHECK(parseBeatBook(kBeatsSample, book, err));

  // Stage, level and past-life gates.
  BeatHistory none;
  BeatAsk kid{"School", Stage::Child, 1, 1, 42, 0};
  for (int64_t d = 0; d < 40; ++d) {
    kid.playedDay = d;
    const BeatCard* c = dealBeat(book, kid, none, 8);
    CHECK(c && (c->id == "c1" || c->id == "c2"));
  }
  BeatAsk teen{"School", Stage::Adolescent, 1, 3, 42, 5};
  CHECK(dealBeat(book, teen, none, 8)->id == "t1");
  BeatAsk cook{"Diner", Stage::Adult, 3, 1, 7, 0};
  CHECK(dealBeat(book, cook, none, 8)->id == "d_mid");
  cook.careerLevel = 1;
  CHECK(dealBeat(book, cook, none, 8)->id == "d_low");
  cook.careerLevel = 5;
  CHECK(dealBeat(book, cook, none, 8)->id == "d_top");
  cook.deck = "Bank";
  CHECK(dealBeat(book, cook, none, 8) == nullptr);

  // Same seed and day: same card. Past lives add the pastLife card.
  BeatAsk again{"School", Stage::Child, 1, 2, 42, 3};
  CHECK(dealBeat(book, again, none, 8) == dealBeat(book, again, none, 8));
  bool sawPast = false;
  for (int64_t d = 0; d < 60; ++d) { again.playedDay = d; sawPast = sawPast || dealBeat(book, again, none, 8)->id == "p1"; }
  CHECK(sawPast);

  // No repeat within the window; when all are recent, the oldest comes back.
  BeatHistory h;
  BeatAsk day{"School", Stage::Child, 1, 1, 9, 0};
  const BeatCard* first = dealBeat(book, day, h, 8);
  h.add(first->id, 0);
  day.playedDay = 1;
  const BeatCard* second = dealBeat(book, day, h, 8);
  CHECK(second->id != first->id);
  h.add(second->id, 1);
  day.playedDay = 2;
  CHECK(dealBeat(book, day, h, 8)->id == first->id); // both recent: oldest
  day.playedDay = 9;
  CHECK(dealBeat(book, day, h, 8) != nullptr);
  {
    // Over a long run of one deck, no card repeats inside 8 played days when the deck has more than 8.
    BeatBook big;
    BeatDeck d;
    d.deck = "Mill";
    for (int i = 0; i < 12; ++i) {
      BeatCard c;
      c.id = "m" + std::to_string(i);
      c.choices.push_back(BeatChoice{});
      d.cards.push_back(c);
    }
    big.decks.push_back(d);
    BeatHistory run;
    BeatAsk mill{"Mill", Stage::Adult, 1, 1, 1234, 0};
    for (int64_t p = 0; p < 200; ++p) {
      mill.playedDay = p;
      const BeatCard* c = dealBeat(big, mill, run, 8);
      const int64_t last = run.lastDealt(c->id);
      CHECK(last < 0 || p - last >= 8);
      run.add(c->id, p);
    }
  }

  // Chapters, dare places.
  CHECK(book.chapter(Stage::Child) && book.chapter(Stage::Child)->subtitle == "Skinned knees.");
  CHECK(book.chapter(Stage::Elder) == nullptr);
  // Chapter titles as patterns (LOC): the name, from the data or the title's "Chapter N: " form.
  CHECK(chapterNumber(Stage::Infant) == 1 && chapterNumber(Stage::Elder) == 5);
  CHECK(chapterName("", book.chapter(Stage::Child)->title) == "Small Hands");
  CHECK(chapterName("Own", "Chapter 2: Small Hands") == "Own");
  CHECK(chapterName("", "Small Hands").empty() && chapterName("", "Chapter : X").empty() && chapterName("", "Chapter 2: ").empty());
  const GameplayConfig cc = C();
  for (const ChapterDef& ch : cc.chapters) {
    Stage st = Stage::Infant;
    CHECK(stageFromString(ch.stage, st));
    CHECK(!ch.name.empty() && ch.title == "Chapter " + std::to_string(chapterNumber(st)) + ": " + ch.name);
  }
  CHECK(dareLabel(book, "trestle", "old") == "Walk the Iron Bridge girders at night");
  CHECK(dareLabel(book, "creek", "Jump the creek") == "Jump the creek");
  CHECK(dareLabel(book, "nowhere", "x") == "x");
}

static void factMilestones() {
  PlayerTies me;
  me.self = 10;
  me.family = {3, 4, 11, 20};
  // Birth: own birth no, a child of the player's yes, someone else's no.
  CHECK(!factMilestone("Birth", {10, 3, 4}, me).fires);
  FactMilestone b = factMilestone("Birth", {21, 30, 10}, me);
  CHECK(b.fires && b.child == 21);
  CHECK(b.with == 21 && b.other == -1); // OnMomentWith: the newborn
  CHECK(factMilestone("Birth", {22, 10, -1}, me).fires);
  CHECK(!factMilestone("Birth", {23, 30, 31}, me).fires);
  // Death: family only, never the player's own.
  CHECK(factMilestone("Death", {3}, me).fires);
  CHECK(factMilestone("Death", {3}, me).with == 3);   // OnMomentWith: the deceased
  CHECK(factMilestone("Death", {3}, me).other == -1); // {other_first} stays unfilled for loss
  CHECK(factMilestone("Death", {50}, me).with == -1);
  CHECK(!factMilestone("Death", {50}, me).fires);
  CHECK(!factMilestone("Death", {10}, me).fires);
  // Omen: met (names the player) yes, planted (no actors) no.
  CHECK(factMilestone("Omen", {10}, me).fires);
  CHECK(!factMilestone("Omen", {}, me).fires);
  // Friendship/Bond/Wedding: the other actor.
  FactMilestone w = factMilestone("Wedding", {10, 77}, me);
  CHECK(w.fires && w.other == 77 && w.with == 77);
  CHECK(factMilestone("Omen", {10}, me).with == -1);
  CHECK(factMilestone("Bond", {77, 10}, me).other == 77);
  CHECK(!factMilestone("Friendship", {77, 78}, me).fires);
  CHECK(factEventName("Omen", "A sign came to pass: a flood") == "Fact.Omen");
  CHECK(factEventName("Omen", "Every sign of this life has come to pass. Next time, you choose.") == "Fact.Omen.All");
  CHECK(factEventName("Birth", "Every sign of this life has come to pass") == "Fact.Birth");
  {
    const GameplayConfig cfg = C();
    const MilestoneDef* all = milestoneForEvent(cfg, "Fact.Omen.All");
    const MilestoneDef* one = milestoneForEvent(cfg, "Fact.Omen");
    CHECK(all && all->id == "all_omens_met" && one && one->id == "omen_met");
  }
  PlayerTies nobody;
  CHECK(!factMilestone("Omen", {10}, nobody).fires);

  BeatBook book;
  std::string err;
  CHECK(parseBeatBook(kBeatsSample, book, err));
  bool sawName = false, sawPlain = false;
  for (int64_t d = 0; d < 40; ++d) {
    const std::string t = milestoneText(book, "wedding", 5, d, "Ada", "Ruth", "");
    CHECK(t.find('{') == std::string::npos);
    sawName = sawName || t == "You and Ruth are married.";
    sawPlain = sawPlain || t == "St. Agnes, a borrowed suit.";
  }
  CHECK(sawName && sawPlain);
  for (int64_t d = 0; d < 20; ++d) CHECK(milestoneText(book, "wedding", 5, d, "Ada", "", "") == "St. Agnes, a borrowed suit.");
  CHECK(milestoneText(book, "child_born", 5, 1, "Ada", "", "Tom") == "Tom is here.");
  CHECK(milestoneText(book, "child_born", 5, 1, "Ada", "", "").empty());
  CHECK(milestoneText(book, "nope", 5, 1, "Ada", "", "").empty());
}

// --- quiet seasons and the day's real time (QA-05, GPL-13) -------------------------

static void quietSeasons() {
  BeatBook book;
  std::string err;
  CHECK(parseBeatBook(kBeatsSample, book, err));
  CHECK(C().pacing.quiet.afterPlayedDays == 1); // a day is a year: every quiet year gets a card
  QuietConfig q = C().pacing.quiet;
  q.afterPlayedDays = 3; // the rule itself, with a longer gap
  q.oddJobDecks = {"Diner"};
  QuietAsk w;
  w.ageYears = 70;
  w.playedDay = 300;
  w.lastBeatPlayedDay = 297;
  CHECK(quietBeatDue(q, w)); // three played days since the last beat
  w.lastBeatPlayedDay = 298;
  CHECK(!quietBeatDue(q, w));
  w.lastBeatPlayedDay = -1;
  CHECK(quietBeatDue(q, w)); // nothing yet this life
  w.lastBeatPlayedDay = 297;
  w.obligation = true; // school or work brings its own beat
  CHECK(!quietBeatDue(q, w));
  w.obligation = false;
  w.ageYears = 3.5; // infancy: milestones only
  CHECK(!quietBeatDue(q, w));
  w.ageYears = 70;
  QuietConfig off = q;
  off.afterPlayedDays = 0;
  CHECK(!quietBeatDue(off, w));

  BeatAsk a;
  a.stage = Stage::Elder;
  a.careerLevel = 5;
  a.personSeed = 42;
  // A retiree: no "Retired" deck yet, so the last workplace's deck at their last level.
  QuietDeal d = dealQuietBeat(book, q, w, a, "Diner", BeatHistory{}, 8);
  CHECK(d.card && d.deck == "Diner" && d.card->id == "d_top" && !d.oddJob);
  // Never worked: School cards don't fit an adult, so odd jobs at oddJobLevel (1).
  a.stage = Stage::Adult;
  d = dealQuietBeat(book, q, w, a, "School", BeatHistory{}, 8);
  CHECK(d.card && d.deck == "Diner" && d.card->id == "d_low" && d.oddJob);
  // No odd-job decks and nothing else: no card.
  QuietConfig none = q;
  none.oddJobDecks.clear();
  CHECK(!dealQuietBeat(book, none, w, a, "School", BeatHistory{}, 8).card);
  CHECK(!dealQuietBeat(book, none, w, a, "", BeatHistory{}, 8).card);
  // A teenager who left school gets no pupil cards on a quiet day.
  a.stage = Stage::Adolescent;
  CHECK(!dealQuietBeat(book, q, w, a, "School", BeatHistory{}, 8).card);
  a.stage = Stage::Adult;
  // Not due: nothing dealt, whatever the decks.
  w.lastBeatPlayedDay = 299;
  CHECK(!dealQuietBeat(book, q, w, a, "Diner", BeatHistory{}, 8).card);
  // Narrative's own deck wins once it exists (homeDeck before the Elder stage).
  BeatBook home = book;
  BeatDeck h;
  h.deck = "Home";
  BeatCard c;
  c.id = "home1";
  c.text = "Rain on the porch.";
  c.choices.push_back(BeatChoice{"Listen", 0.0, "", ""});
  h.cards.push_back(c);
  home.decks.push_back(h);
  w.lastBeatPlayedDay = 290;
  d = dealQuietBeat(home, q, w, a, "Diner", BeatHistory{}, 8);
  CHECK(d.card && d.deck == "Home" && d.card->id == "home1");
  a.stage = Stage::Elder; // elderDeck ("Retired") isn't there: the last deck
  d = dealQuietBeat(home, q, w, a, "Diner", BeatHistory{}, 8);
  CHECK(d.card && d.deck == "Diner");
  // Same seed and day, same card.
  a.stage = Stage::Adult;
  const QuietDeal again = dealQuietBeat(book, q, w, a, "School", BeatHistory{}, 8);
  CHECK(again.card == dealQuietBeat(book, q, w, a, "School", BeatHistory{}, 8).card);

  GameplayConfig bad = C();
  bad.pacing.quiet.afterPlayedDays = -1;
  CHECK(!validate(bad).empty());
  bad = C();
  bad.pacing.quiet.atHour = 24;
  CHECK(!validate(bad).empty());
  bad = C();
  bad.pacing.quiet.oddJobDecks.push_back("Moon Base");
  CHECK(!validate(bad).empty());
  bad = C();
  bad.pacing.quiet.oddJobLevel = 0;
  CHECK(!validate(bad).empty());
  // GPL-14 normal day.
  bad = C();
  bad.pacing.normalDay.maxMinutes = 10.0; // below minMinutes
  CHECK(!validate(bad).empty());
  bad = C();
  bad.pacing.normalDay.toHours = bad.pacing.normalDay.fromHours;
  CHECK(!validate(bad).empty());
  bad = C();
  bad.pacing.normalDay.minMinutes = std::nan("");
  CHECK(!validate(bad).empty());
  // An unusable pace leaves normalScale alone (never 0 or inf to the glue).
  const GameplayConfig ok = C();
  CHECK(paceFor(ok.pacing, std::numeric_limits<double>::infinity(), 364).normalScale == ok.pacing.normalScale);
  CHECK(paceFor(ok.pacing, std::nan(""), 364).normalScale == ok.pacing.normalScale);
}

static void dayPaceMatchesEstimate() {
  const GameplayConfig cfg = C();
  const SeasonClock clock(cfg.clock);
  const double secPerDay = 18.0 * 3600.0 / (80.0 * 364.0); // Standard
  const double hourSec =
      clock.realSecondsPerPlayedHour(secPerDay) * paceFor(cfg.pacing, secPerDay, cfg.clock.simDaysPerPlayedDay).normalScale;
  NEAR(24.0 * hourSec / 60.0, 17.5, 1e-9); // the whole day at Normal
  const Obligation none;
  // Infancy runs at Fast all day.
  const DayPace baby = dayPace(cfg, cfg.pacing, hourSec, Stage::Infant, none, PlayStyle::LeanBack);
  NEAR(baby.clockSeconds(), 24.0 * hourSec / cfg.pacing.fastMultiplier, 1e-9);
  NEAR(baby.secondsAt(12.0), baby.clockSeconds() / 2.0, 1e-9);
  CHECK(baby.secondsAt(-1.0) == 0.0 && baby.secondsAt(30.0) == baby.clockSeconds());
  // A workday: the work block and the night at Ultra, the rest at Normal.
  const Obligation work = obligationFor(cfg, Stage::Adult, false, true);
  const DayPace wd = dayPace(cfg, cfg.pacing, hourSec, Stage::Adult, work, PlayStyle::LeanBack);
  double sleep = 0;
  for (int h = 0; h < 24; ++h) sleep += clock.isNight(Stage::Adult, cfg.clock.dawnHour + h + 0.5) ? 1.0 : 0.0;
  const double free = 24.0 - sleep - work.hours();
  NEAR(wd.clockSeconds(), free * hourSec + (sleep + work.hours()) * hourSec / cfg.pacing.ultraMultiplier, 1e-6);
  // Free hours at Normal take longer than the same hours at work.
  const DayPace off = dayPace(cfg, cfg.pacing, hourSec, Stage::Adult, none, PlayStyle::LeanBack);
  CHECK(off.clockSeconds() > wd.clockSeconds());
  // A Skipper is faster on the same day.
  CHECK(dayPace(cfg, cfg.pacing, hourSec, Stage::Adult, none, PlayStyle::Skipper).clockSeconds() < off.clockSeconds());
  // The free adult day (nights at Ultra) lasts about 12 real minutes at Standard.
  CHECK(off.clockSeconds() / 60.0 > 10.0 && off.clockSeconds() / 60.0 < 15.0);
}

#ifdef IHG_DATA_DIR
// Narrative's real file, when it is in the tree: every deck matches a ladder,
// every milestone and dare place matches gameplay.json, and every deck can deal.
static void shippedBeatsMatchConfig() {
  std::ifstream f(std::string(IHG_DATA_DIR) + "/../Narrative/beats.json", std::ios::binary);
  if (!f) { std::printf("  (Data/Narrative/beats.json not in this tree: skipped)\n"); return; }
  std::stringstream ss;
  ss << f.rdbuf();
  BeatBook book;
  std::string err;
  CHECK(parseBeatBook(ss.str(), book, err));
  const GameplayConfig cfg = C();
  for (const BeatDeck& d : book.decks) {
    bool known = false;
    for (const auto& l : cfg.ladders) known = known || l.workplace == d.deck;
    // QA-05: Narrative's quiet-season decks, once written, are keyed by pacing.quiet.
    known = known || d.deck == cfg.pacing.quiet.homeDeck || d.deck == cfg.pacing.quiet.elderDeck;
    CHECK(known);
    for (int level = 1; level <= 5; ++level) {
      BeatAsk a{d.deck, d.deck == "School" ? Stage::Child : Stage::Adult, level, 1, 1, 0};
      CHECK(dealBeat(book, a, BeatHistory{}, cfg.career.beatNoRepeatPlayedDays) != nullptr);
    }
    for (const BeatCard& c : d.cards)
      for (const BeatChoice& ch : c.choices) {
        CHECK(ch.moodlet.empty() || cfg.moodlet(ch.moodlet) != nullptr);
        CHECK(ch.performance >= -0.06 && ch.performance <= 0.08);
      }
  }
  for (const MilestoneScene& m : book.milestones) {
    bool known = false;
    for (const MilestoneDef& d : cfg.milestones) known = known || d.id == m.id;
    CHECK(known);
  }
  for (const DarePlace& p : book.darePlaces) {
    bool used = false;
    for (const DareDef& d : cfg.dares) used = used || d.place == p.place;
    CHECK(used);
  }
  for (const DareDef& d : cfg.dares) CHECK(dareLabel(book, d.place, d.label) == d.label); // gameplay.json already matches
  // QA-05: every odd-job deck is in the book and deals at oddJobLevel.
  for (const std::string& d : cfg.pacing.quiet.oddJobDecks) {
    BeatAsk a{d, Stage::Adult, cfg.pacing.quiet.oddJobLevel, 1, 1, 0};
    CHECK(dealBeat(book, a, BeatHistory{}, cfg.career.beatNoRepeatPlayedDays) != nullptr);
  }
}
#endif

// --- QA edge-input sweep (QA-LF-GPL, 2026-12-16) ---------------------------------
// Each of these hung, or let a NaN or a negative chance through, before the fix.

static void fuzzClockHoursWrapAndValidate() {
  const double inf = HUGE_VAL, nan = std::nan("");
  GameplayConfig c = C();
  c.clock.dawnHour = 1e300; // QA-LF-GPL-1: passed validate() and hung wrap24
  CHECK(!validate(c).empty());
  const SeasonClock big(c.clock); // the clock itself must not hang either
  const ClockTime t = big.at(1000, 0.5);
  CHECK(t.clockHour >= 0.0 && t.clockHour < 24.0);
  c = C();
  c.clock.dawnHour = 24.0;
  CHECK(!validate(c).empty());
  c = C();
  c.clock.dawnHour = nan;
  CHECK(!validate(c).empty());
  c = C();
  c.clock.wakeHour.adult = -1.0;
  CHECK(!validate(c).empty());
  c = C();
  c.clock.bedtimeHour.elder = inf;
  CHECK(!validate(c).empty());
  c = C();
  c.career.schoolStartHour = 1e300;
  CHECK(!validate(c).empty());
  c = C();
  c.career.workEndHour = 25.0;
  CHECK(!validate(c).empty());
  c = C();
  c.activities[0].hours = nan;
  CHECK(!validate(c).empty());
  c = C();
  c.activities[0].hours = 1e300;
  CHECK(!validate(c).empty());
  c = C();
  c.moodlets[0].hours = inf;
  CHECK(!validate(c).empty());
  c = C();
  c.pacing.calmHoursForSkip = nan;
  CHECK(!validate(c).empty());
  c = C();
  c.pacing.beatSeconds = -1.0;
  CHECK(!validate(c).empty());
  c = C();
  c.pacing.normalScale = nan;
  CHECK(!validate(c).empty());
  c = C();
  c.pacing.ultraMultiplier = inf;
  CHECK(!validate(c).empty());
  c = C();
  c.signs.markDaysBefore = nan;
  CHECK(!validate(c).empty());
  c = C();
  c.milestones[0].age = nan;
  CHECK(!validate(c).empty());

  // Huge, negative and non-finite hours at runtime wrap into [0, 24).
  const GameplayConfig d = C();
  const SeasonClock clock(d.clock);
  const ClockTime now = clock.at(0);
  const double odd[] = {1e300, -1e300, 5.6e41, -1e-20, inf, -inf, nan, 48.0, -24.0};
  for (double h : odd) {
    const double u = clock.hoursUntil(now, h);
    CHECK(u >= 0.0 && u < 24.0);
    const double w = clock.hoursUntilWake(Stage::Adult, h);
    CHECK(w >= 0.0 && w < 24.0);
    (void)clock.isNight(Stage::Adult, h);
    CHECK(std::isfinite(clock.simDayAtClockHour(3, h)));
  }
  // Ordinary hours still wrap exactly as before.
  NEAR(clock.hoursUntil(now, 4.0), 23.0, 1e-12);
  NEAR(clock.hoursUntil(now, 29.0), 0.0, 1e-12);
  NEAR(clock.hoursUntilWake(Stage::Adult, 23.0), 7.5, 1e-12);
}

static void fuzzNeedsTickAndClamps() {
  const GameplayConfig cfg = C();
  const double inf = HUGE_VAL, nan = std::nan("");
  Needs n;
  const Needs before = n;
  n.tick(cfg, Stage::Adult, nan);
  n.tick(cfg, Stage::Adult, -5.0);
  n.tick(cfg, Stage::Adult, -inf);
  for (int i = 0; i < kNeedCount; ++i) CHECK(n.get(Need(i)) == before.get(Need(i)));
  double total = 0.0;
  for (double h : n.bandHours()) total += h;
  CHECK(total == 0.0);

  // QA-LF-GPL-3: an infinite tick used to hang; it now counts as kMaxTickHours.
  n.addMoodlet(cfg, "thrilled");
  n.tick(cfg, Stage::Adult, inf);
  total = 0.0;
  for (double h : n.bandHours()) total += h;
  NEAR(total, Needs::kMaxTickHours, 1e-6);
  CHECK(n.moodlets().empty());
  for (int i = 0; i < kNeedCount; ++i) CHECK(n.get(Need(i)) >= 0.0 && n.get(Need(i)) <= 1.0);
  Needs huge;
  huge.tick(cfg, Stage::Child, 1e300, cfg.activity("play"));
  for (int i = 0; i < kNeedCount; ++i) CHECK(std::isfinite(huge.get(Need(i))));

  // A long settled tick lands where the step-by-step one does.
  Needs a, b;
  a.tick(cfg, Stage::Adult, 4000.0);
  for (int i = 0; i < 4; ++i) b.tick(cfg, Stage::Adult, 1000.0 - 1e-6);
  for (int i = 0; i < kNeedCount; ++i) NEAR(a.get(Need(i)), b.get(Need(i)), 1e-12);
  NEAR(a.miserableShare(), b.miserableShare(), 1e-6);

  // Needs.cpp:7: NaN no longer gets through the clamp.
  Needs s;
  s.set(Need::Fun, 0.4);
  s.set(Need::Fun, nan);
  CHECK(s.get(Need::Fun) == 0.4);
  s.set(Need::Fun, inf);
  CHECK(s.get(Need::Fun) == 1.0);
  s.set(Need::Fun, -inf);
  CHECK(s.get(Need::Fun) == 0.0);
  ActivityDef bad;
  bad.fun = nan;
  Needs t;
  t.tick(cfg, Stage::Adult, 2.0, &bad);
  for (int i = 0; i < kNeedCount; ++i) CHECK(!std::isnan(t.get(Need(i))));
  CHECK(!std::isnan(t.mood(cfg)));
}

static void fuzzCareerClampIsNanSafe() {
  const GameplayConfig cfg = C();
  const double nan = std::nan("");
  SeasonInput in;
  in.moodModifier = nan; // Career.cpp:7
  const double p = seasonPerformance(cfg, in);
  CHECK(p >= 0.0 && p <= 1.0);
  const double e = educationMultiplier(cfg.career, nan);
  CHECK(e == cfg.career.eduMultAtZero);
}

static void fuzzDareChanceShownIn01() {
  const GameplayConfig cfg = C();
  const DareDef* deadly = nullptr;
  for (const DareDef& d : cfg.dares)
    if (d.tier == "deadly") deadly = &d;
  CHECK(deadly != nullptr);
  if (!deadly) return;
  const DareCheck neg = checkDare(cfg, *deadly, 30.0, 0, -0.25, true); // Health.cpp:19,25
  CHECK(neg.deathChance == 0.0);
  CHECK(neg.allowed);
  const DareCheck nan = checkDare(cfg, *deadly, 30.0, 0, std::nan(""), true);
  CHECK(nan.deathChance >= 0.0 && nan.deathChance <= 1.0);
  CHECK(!nan.allowed);
  const DareCheck over = checkDare(cfg, *deadly, 30.0, 0, 7.0, true);
  CHECK(over.deathChance == 1.0);
  CHECK(!over.allowed);
  const DareCheck ok = checkDare(cfg, *deadly, 30.0, 0, 0.02, true);
  CHECK(ok.deathChance == 0.02 && ok.allowed);
}

static void fuzzPickSkipIgnoresNan() {
  const double nan = std::nan("");
  std::vector<SkipTarget> t{{nan, "nan"}, {HUGE_VAL, "inf"}, {6.0, "School"}, {-HUGE_VAL, "past"}};
  CHECK(pickSkip(4.0, t) == 2); // Pacing.cpp:52 used to pick the NaN target
  CHECK(pickSkip(nan, t) == -1);
  CHECK(pickSkip(7.0, t) == -1);
  std::vector<SkipTarget> onlyNan{{nan, "nan"}};
  CHECK(pickSkip(0.0, onlyNan) == -1);
}

int main(int argc, char** argv) {
  const TestCase tests[] = {
      {"enumOrdersMatchContracts", enumOrdersMatchContracts},
      {"defaultsAreValid", defaultsAreValid},
      {"validateCatchesMistakes", validateCatchesMistakes},
      {"jsonRoundTrip", jsonRoundTrip},
      {"jsonPartialAndErrors", jsonPartialAndErrors},
      {"shippedDataMatchesDefaults", shippedDataMatchesDefaults},
      {"seasonClock", seasonClock},
      {"needsDrainAndRefill", needsDrainAndRefill},
      {"moodBandsAndMoodlets", moodBandsAndMoodlets},
      {"miserableShareCounts", miserableShareCounts},
      {"mostUrgent", mostUrgent},
      {"actionQueue", actionQueue},
      {"autopilotPicks", autopilotPicks},
      {"obligations", obligations},
      {"performanceAndGrades", performanceAndGrades},
      {"careerLadder", careerLadder},
      {"jobHunt", jobHunt},
      {"dares", dares},
      {"habitsAndHealth", habitsAndHealth},
      {"keepToSelf", keepToSelf},
      {"director", director},
      {"skipAndMilestones", skipAndMilestones},
      {"loopDay", loopDay},
      {"lifeLength", lifeLength},
      {"demoPaceBriefCards", demoPaceBriefCards},
      {"omensAndSigns", omensAndSigns},
      {"everyOmenKindHasACase", everyOmenKindHasACase},
      {"signBandsAndReadings", signBandsAndReadings},
      {"partialSigns", partialSigns},
      {"signHintLines", signHintLines},
      {"rollsAreStable", rollsAreStable},
      {"beatCards", beatCards},
      {"factMilestones", factMilestones},
      {"quietSeasons", quietSeasons},
      {"dayPaceMatchesEstimate", dayPaceMatchesEstimate},
      {"fuzzClockHoursWrapAndValidate", fuzzClockHoursWrapAndValidate},
      {"fuzzNeedsTickAndClamps", fuzzNeedsTickAndClamps},
      {"fuzzCareerClampIsNanSafe", fuzzCareerClampIsNanSafe},
      {"fuzzDareChanceShownIn01", fuzzDareChanceShownIn01},
      {"fuzzPickSkipIgnoresNan", fuzzPickSkipIgnoresNan},
#ifdef IHG_DATA_DIR
      {"shippedBeatsMatchConfig", shippedBeatsMatchConfig},
      {"shippedSignHints", shippedSignHints},
#endif
  };
  const char* filter = argc > 1 ? argv[1] : nullptr;
  int ran = 0;
  for (const TestCase& t : tests) {
    if (filter && !std::strstr(t.name, filter)) continue;
    const int before = g_fail;
    t.fn();
    ++ran;
    std::printf("%s %s\n", g_fail == before ? "ok  " : "FAIL", t.name);
  }
  std::printf("%d tests, %d checks passed, %d failed\n", ran, g_pass, g_fail);
  return g_fail == 0 ? 0 : 1;
}
