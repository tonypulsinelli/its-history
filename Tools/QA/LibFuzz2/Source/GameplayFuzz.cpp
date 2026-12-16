// Libs/Gameplay driver: season clock, needs, actions, career, health, pacing,
// beats and the gameplay.json reader, fed edge inputs (It's History, Apoth/TP).
#include "Common.h"

#include "ItsHistoryGameplay/Gameplay.h"

#include <cmath>
#include <limits>

namespace qa {

using namespace ihg;

namespace {

bool finite(double v) { return v - v == 0.0; }
bool in01(double v) { return v >= 0.0 && v <= 1.0; }

void configChecks(Report& r, Mix& m, int scale, GameplayConfig& base) {
  std::string text, err;
  const std::string path = std::string(QA_REPO_DIR) + "/Data/Gameplay/gameplay.json";
  r.check(readFile(path, text), "read Data/Gameplay/gameplay.json", path);
  GameplayConfig cfg = defaultGameplayConfig();
  if (const bool qaOk = (applyGameplayJson(text, cfg, err)); true) r.check(qaOk, "shipped gameplay.json loads: " + err, "applyGameplayJson(" + path + ")");
  r.check(validate(cfg).empty(), "shipped gameplay.json validates: " + validate(cfg), "validate(shipped)");
  r.check(gameplayConfigToJson(cfg) == gameplayConfigToJson(defaultGameplayConfig()),
          "Data/Gameplay/gameplay.json equals defaultGameplayConfig() (regenerate with --dump-config)",
          "its_history_gameplay_proto --dump-config | diff - Data/Gameplay/gameplay.json");
  base = cfg;

  // Round trip: dump -> read -> dump is a fixed point.
  {
    const std::string a = gameplayConfigToJson(cfg);
    GameplayConfig c2 = defaultGameplayConfig();
    r.check(applyGameplayJson(a, c2, err) && gameplayConfigToJson(c2) == a, "config JSON round trip",
            "applyGameplayJson(gameplayConfigToJson(cfg))");
  }

  // Malformed and mutated JSON: never crash; a rejected file leaves cfg alone.
  const char* const fixed[] = {"", "{", "}", "[]", "null", "{\"clock\":", "{\"clock\":{\"dawnHour\":1e400}}",
                               "{\"clock\":{\"dawnHour\":0e400}}", "{\"clock\":{\"simDaysPerPlayedDay\":1e20}}",
                               "{\"clock\":{\"simDaysPerPlayedDay\":2.5}}", "{\"needs\":[]}", "{\"needs\":[1]}",
                               "\"\\u12\"", "{\"a\":\"\\uZZZZ\"}", "-", "1e", "{\"x\":-0}", "\xEF\xBB\xBF{}"};
  for (const char* f : fixed) {
    GameplayConfig c = cfg;
    const std::string before = gameplayConfigToJson(c);
    const bool ok = applyGameplayJson(f, c, err);
    if (!ok) r.check(gameplayConfigToJson(c) == before, "rejected JSON leaves the config untouched", f);
    validate(c);
  }
  {
    std::string deep(100000, '[');
    GameplayConfig c = cfg;
    r.check(!applyGameplayJson(deep, c, err), "100000 nested arrays are refused, not recursed", "'[' x 100000");
  }
  const int mutations = 400 * scale;
  for (int i = 0; i < mutations; ++i) {
    const std::string t = m.mutate(text);
    GameplayConfig c = defaultGameplayConfig();
    if (applyGameplayJson(t, c, err)) {
      validate(c);
      gameplayConfigToJson(c);
    }
  }

  // validate() is the guard the game relies on (IHGameplaySubsystem calls it).
  // Clock hours it lets through must not hang the clock.
  {
    GameplayConfig c = cfg;
    c.clock.dawnHour = 1e300;
    const bool accepted = validate(c).empty();
    ProbeResult pr = ProbeResult::Skipped;
    if (accepted) {
      pr = probe([c] {
        SeasonClock clock(c.clock);
        (void)clock.at(10, 0.5);
      }, 700);
    }
    r.check(!accepted || pr == ProbeResult::Ok || pr == ProbeResult::Skipped,
            std::string("validate() accepts clock.dawnHour = 1e300 and SeasonClock::at() then ") + toString(pr),
            "applyGameplayJson(\"{\\\"clock\\\":{\\\"dawnHour\\\":1e300}}\"); validate()==\"\"; SeasonClock(c.clock).at(10)",
            "GPL-Q1 wrap24 loops forever on huge/inf hours");
  }
  {
    GameplayConfig c = cfg;
    c.needs[0].weight = -1.0;
    c.mood.criticalPenalty = 5.0;
    c.activities[0].hours = 1e-300;
    (void)validate(c); // unchecked ranges are a design choice; just must not crash
  }
}

void clockChecks(Report& r, Mix& m, int scale, const GameplayConfig& cfg) {
  const SeasonClock clock(cfg.clock);
  const int n = 4000 * scale;
  for (int i = 0; i < n; ++i) {
    const int64_t day = int64_t(m.next() % 2000001) - 1000000;
    const double frac = m.unit();
    const ClockTime t = clock.at(day, frac);
    const std::string rp = "SeasonClock(defaults).at(" + std::to_string(day) + ", " + fmt(frac) + ")";
    r.check(t.playedHour >= 0.0 && t.playedHour < 24.0 + 1e-9, "playedHour in 0..24 (" + fmt(t.playedHour) + ")", rp);
    r.check(t.clockHour >= 0.0 && t.clockHour < 24.0, "clockHour in 0..24 (" + fmt(t.clockHour) + ")", rp);
    r.check(clock.firstSimDay(t.playedDay) <= day && day < clock.firstSimDay(t.playedDay + 1),
            "firstSimDay(playedDayOf(d)) <= d < firstSimDay(+1)", rp);
    r.check(unsigned(t.season) < 4u, "season in range", rp);
    const double target = m.uniform(-48.0, 48.0);
    const double h = clock.hoursUntil(t, target);
    r.check(h >= 0.0 && h < 24.0, "hoursUntil in 0..24", rp + ".hoursUntil(" + fmt(target) + ")");
    const Stage st = Stage(m.range(0, kStageCount - 1));
    const double w = clock.hoursUntilWake(st, target);
    r.check(w >= 0.0 && w < 24.0, "hoursUntilWake in 0..24", "hoursUntilWake(" + std::to_string(int(st)) + ", " + fmt(target) + ")");
    { const double h = m.chance(0.05) ? std::numeric_limits<double>::quiet_NaN() : m.uniform(-100.0, 100.0); (void)clock.isNight(st, h); }
    const double sd = clock.simDayAtClockHour(t.playedDay, t.clockHour);
    r.check(std::fabs(sd - (double(day) + frac)) < 1e-6 || !finite(sd), "simDayAtClockHour inverts at()",
            rp + " -> simDayAtClockHour(" + std::to_string(t.playedDay) + ", " + fmt(t.clockHour) + ") = " + fmt(sd));
  }
  // NaN: comparisons are false, so the loops exit; it just must not hang.
  r.check(probe([clock] { (void)clock.hoursUntilWake(Stage::Adult, std::numeric_limits<double>::quiet_NaN()); }, 700) !=
              ProbeResult::Hung,
          "hoursUntilWake(NaN) returns", "SeasonClock(defaults).hoursUntilWake(Adult, NaN)");
  const ProbeResult inf = probe([clock] {
    ClockTime t;
    (void)clock.hoursUntil(t, std::numeric_limits<double>::infinity());
  }, 700);
  r.check(inf == ProbeResult::Ok || inf == ProbeResult::Skipped,
          std::string("SeasonClock::hoursUntil(t, +inf) ") + toString(inf),
          "SeasonClock(defaults).hoursUntil(ClockTime{}, INFINITY)", "GPL-Q1 wrap24 loops forever on huge/inf hours");
  const ProbeResult big = probe([clock] { (void)clock.isNight(Stage::Adult, 1e18); }, 700);
  r.check(big == ProbeResult::Ok || big == ProbeResult::Skipped,
          std::string("SeasonClock::isNight(Adult, 1e18) ") + toString(big), "SeasonClock(defaults).isNight(Adult, 1e18)",
          "GPL-Q1 wrap24 loops forever on huge/inf hours");
  const ProbeResult af = probe([clock] { (void)clock.at(0, std::numeric_limits<double>::infinity()); }, 700);
  r.check(af == ProbeResult::Ok || af == ProbeResult::Skipped,
          std::string("SeasonClock::at(0, dayFraction=+inf) ") + toString(af), "SeasonClock(defaults).at(0, INFINITY)",
          "GPL-Q1 wrap24 loops forever on huge/inf hours");
}

void needsChecks(Report& r, Mix& m, int scale, const GameplayConfig& cfg) {
  const int lives = 25 * scale;
  for (int life = 0; life < lives; ++life) {
    Needs n;
    const Stage st = Stage(m.range(0, kStageCount - 1));
    for (int step = 0; step < 200; ++step) {
      const ActivityDef* a = m.chance(0.7) && !cfg.activities.empty()
                                 ? &cfg.activities[size_t(m.next() % cfg.activities.size())]
                                 : nullptr;
      DrainScale ds;
      for (double& s : ds.scale) s = m.chance(0.9) ? m.uniform(0.0, 3.0) : m.uniform(-2.0, 50.0);
      double hours = m.chance(0.9) ? m.uniform(0.0, 3.0) : m.uniform(-5.0, 30.0);
      n.tick(cfg, st, hours, a, m.chance(0.5) ? &ds : nullptr);
      if (m.chance(0.1) && !cfg.moodlets.empty()) n.addMoodlet(cfg, cfg.moodlets[size_t(m.next() % cfg.moodlets.size())].id);
      if (m.chance(0.02)) r.check(!n.addMoodlet(cfg, m.randomString(10) + "#"), "unknown moodlet id refused", "Needs::addMoodlet(junk)");
      if (m.chance(0.05)) {
        const Need which = Need(m.range(0, kNeedCount - 1));
        const double v = m.uniform(-3.0, 3.0);
        n.set(which, v);
      }
      for (int k = 0; k < kNeedCount; ++k)
        r.check(in01(n.get(Need(k))), "need stays 0..1 after tick/set", "Needs life " + std::to_string(life));
      const double mood = n.mood(cfg);
      r.check(mood >= -1.0 && mood <= 1.0, "mood in -1..1", "Needs::mood");
      r.check(int(n.band(cfg)) < kMoodBandCount, "mood band in range", "Needs::band");
      r.check(in01(n.miserableShare()), "miserableShare in 0..1", "Needs::miserableShare");
      r.check(int(n.mostUrgent(cfg)) < kNeedCount, "mostUrgent in range", "Needs::mostUrgent");
    }
  }
  {
    Needs n;
    n.set(Need::Hunger, std::numeric_limits<double>::quiet_NaN());
    r.check(in01(n.get(Need::Hunger)), "Needs::set(NaN) keeps the need in 0..1 (got " + fmt(n.get(Need::Hunger)) + ")",
            "Needs n; n.set(Need::Hunger, NAN); n.get(Need::Hunger)", "GPL-Q2 NaN passes the 0..1 clamps");
    const double mood = n.mood(cfg);
    r.check(mood >= -1.0 && mood <= 1.0, "mood stays in -1..1 with a NaN need (got " + fmt(mood) + ")",
            "n.set(Hunger, NAN); n.mood(cfg)", "GPL-Q2 NaN passes the 0..1 clamps");
  }
  {
    const GameplayConfig c = cfg;
    const ProbeResult pr = probe([c] {
      Needs n;
      n.tick(c, Stage::Adult, std::numeric_limits<double>::infinity());
    }, 700);
    r.check(pr == ProbeResult::Ok || pr == ProbeResult::Skipped, std::string("Needs::tick(hours=+inf) ") + toString(pr),
            "Needs n; n.tick(defaults, Adult, INFINITY)", "GPL-Q3 Needs::tick loops forever on inf hours");
  }
}

void actionChecks(Report& r, Mix& m, int scale, const GameplayConfig& cfg) {
  const SeasonClock clock(cfg.clock);
  for (int i = 0; i < 1000 * scale; ++i) {
    ActionQueue q;
    for (int k = 0; k < 30; ++k) {
      const int op = m.range(0, 4);
      QueuedAction a;
      a.id = m.randomString(6);
      a.fromAutopilot = m.chance(0.5);
      const int before = q.size();
      if (op == 0) {
        const bool ok = q.push(a);
        r.check(ok == (before < ActionQueue::kMax), "push succeeds exactly when not full", "ActionQueue::push");
      } else if (op == 1) {
        const int idx = m.range(-3, 8);
        r.check(q.cancel(idx) == (idx >= 0 && idx < before), "cancel(idx) only in range", "ActionQueue::cancel(" + std::to_string(idx) + ")");
      } else if (op == 2) {
        const int from = m.range(-2, 7), to = m.range(-2, 7);
        const bool ok = q.move(from, to);
        r.check(ok == (from >= 0 && from < before && to >= 0 && to < before) && q.size() == before, "move keeps size",
                "ActionQueue::move(" + std::to_string(from) + "," + std::to_string(to) + ")");
      } else if (op == 3) {
        q.clearAutopilot();
        for (const QueuedAction& x : q.items()) r.check(!x.fromAutopilot, "clearAutopilot drops every Autopilot item", "clearAutopilot");
      } else {
        q.popFront();
      }
      r.check(q.size() >= 0 && q.size() <= ActionQueue::kMax, "queue size 0..kMax", "ActionQueue ops");
    }
    Needs n;
    for (int k = 0; k < kNeedCount; ++k) n.set(Need(k), m.unit());
    AutopilotContext ctx;
    ctx.stage = Stage(m.range(0, kStageCount - 1));
    ctx.clockHour = m.uniform(0.0, 24.0);
    ctx.companyNearby = m.chance(0.5);
    ctx.familyHome = m.chance(0.5);
    ctx.hasYoungChildren = m.chance(0.5);
    ctx.dinerOpen = m.chance(0.5);
    const ActivityDef* a = autopilotPick(cfg, clock, n, ctx);
    if (a) {
      r.check(a->autopilot && !a->simAction, "Autopilot picks only autopilot, non-sim activities", "autopilotPick -> " + a->id);
      r.check(stageAllows(*a, ctx.stage), "Autopilot respects minStage", "autopilotPick(stage " + std::to_string(int(ctx.stage)) + ") -> " + a->id);
      r.check(autopilotPick(cfg, clock, n, ctx) == a, "autopilotPick deterministic", "autopilotPick twice");
    }
    const bool enrolled = m.chance(0.5);
    const bool employed = m.chance(0.5);
    const Obligation o = obligationFor(cfg, ctx.stage, enrolled, employed);
    r.check(o.hours() >= 0.0 && o.hours() <= 24.0, "obligation hours 0..24", "obligationFor");
    if (o.kind == ObligationKind::School) r.check(ctx.stage == Stage::Child || ctx.stage == Stage::Adolescent, "school only for pupils", "obligationFor");
  }
}

void careerChecks(Report& r, Mix& m, int scale, const GameplayConfig& cfg) {
  for (int i = 0; i < 5000 * scale; ++i) {
    SeasonInput in;
    in.stance = Stance(m.range(0, kStanceCount - 1));
    in.moodModifier = m.uniform(-1.0, 1.0);
    in.beat = m.uniform(-1.0, 1.0);
    in.habits = m.uniform(-1.0, 1.0);
    in.personSeed = m.next();
    in.seasonIndex = int64_t(m.next() % 100000) - 50000;
    const double p = seasonPerformance(cfg, in);
    r.check(in01(p), "seasonPerformance in 0..1", "seasonPerformance(finite inputs)");
    r.check(p == seasonPerformance(cfg, in), "seasonPerformance deterministic", "seasonPerformance twice");
    const char g = grade(cfg.career, p);
    r.check(g == 'A' || g == 'B' || g == 'C' || g == 'D' || g == 'F', "grade A..F", "grade");
    const double em = educationMultiplier(cfg.career, m.edgeDouble(-1.0, 2.0));
    (void)em;
  }
  {
    SeasonInput in;
    in.moodModifier = std::numeric_limits<double>::quiet_NaN();
    const double p = seasonPerformance(cfg, in);
    r.check(in01(p), "seasonPerformance with a NaN mood modifier stays 0..1 (got " + fmt(p) + ")",
            "SeasonInput in; in.moodModifier = NAN; seasonPerformance(defaults, in)", "GPL-Q2 NaN passes the 0..1 clamps");
    const double em = educationMultiplier(cfg.career, std::numeric_limits<double>::quiet_NaN());
    r.check(em >= cfg.career.eduMultAtZero && em <= cfg.career.eduMultAtOne,
            "educationMultiplier(NaN) stays in eduMultAtZero..eduMultAtOne (got " + fmt(em) + ")",
            "educationMultiplier(defaults.career, NAN)", "GPL-Q2 NaN passes the 0..1 clamps");
  }
  for (int i = 0; i < 2000 * scale; ++i) {
    CareerState s;
    s.workplace = "Lumber Mill";
    for (int k = 0; k < 40 && !s.workplace.empty(); ++k) {
      const CareerOutcome o = applySeason(cfg.career, s, m.unit());
      r.check(s.level >= 1 && s.level <= cfg.career.levels, "career level 1..levels", "applySeason x" + std::to_string(k));
      if (o == CareerOutcome::LetGo) r.check(s.workplace.empty() && s.level == 1, "LetGo clears the job", "applySeason LetGo");
      if (o != CareerOutcome::None) r.check(s.goodStreak == 0 && s.poorStreak == 0, "an outcome resets streaks", "applySeason");
    }
    const int lvl = m.range(-5, 20);
    r.check(wageMultiplier(cfg.career, lvl) >= 1.0, "wage multiplier >= 1", "wageMultiplier(" + std::to_string(lvl) + ")");
    (void)jobTitle(cfg, m.chance(0.5) ? "Lumber Mill" : m.randomString(8), lvl);
  }
}

void healthChecks(Report& r, Mix& m, int scale, const GameplayConfig& cfg) {
  for (int i = 0; i < 5000 * scale; ++i) {
    if (cfg.dares.empty()) break;
    const DareDef& d = cfg.dares[size_t(m.next() % cfg.dares.size())];
    const double age = m.edgeDouble(0.0, 100.0);
    const int today = m.range(-2, 4);
    const double chance = m.edgeDouble(0.0, 1.2);
    const bool param = m.chance(0.5);
    const DareCheck c = checkDare(cfg, d, age, today, chance, param);
    const std::string rp = "checkDare(" + d.id + ", age " + fmt(age) + ", daresToday " + std::to_string(today) +
                           ", simChance " + fmt(chance) + ", param " + (param ? "1" : "0") + ")";
    if (c.allowed) {
      r.check(c.deathChance < 1.0, "an allowed dare never has a death chance >= 1", rp);
      r.check(!(age < double(cfg.dare.thrillMinAge)), "too young for any dare is refused", rp);
      r.check(today < cfg.dare.perPlayedDay, "dares per played day respected", rp);
      r.check(c.deathChance >= 0.0, "an allowed dare shows a death chance >= 0 (got " + fmt(c.deathChance) + ")", rp,
              "GPL-Q4 checkDare passes a negative sim chance through as the shown odds");
      if (c.tier == DareTier::Reckless) r.check(param, "Reckless needs the sim's danger param", rp);
    }
  }
  for (int i = 0; i < 500 * scale; ++i) {
    HealthState s;
    for (int k = 0; k < 60; ++k) {
      if (!cfg.habits.empty() && m.chance(0.3)) {
        const std::string& id = cfg.habits[size_t(m.next() % cfg.habits.size())].id;
        const bool on = m.chance(0.6);
        const double age = m.uniform(0.0, 90.0);
        setHabit(cfg, s, id, on, age);
      }
      if (m.chance(0.02)) r.check(!setHabit(cfg, s, m.randomString(6) + "#", true, 40.0), "unknown habit refused", "setHabit(junk)");
      applyHealthSeason(cfg, s, m.edgeDouble(0.0, 1.0));
      r.check(s.score >= cfg.health.scoreMin && s.score <= cfg.health.scoreMax,
              "health score within scoreMin..scoreMax (got " + fmt(s.score) + ")", "applyHealthSeason(edge miserableShare)");
      const double im = illnessMultiplier(cfg.health, s.score);
      r.check(im > 0.0 && finite(im), "illness multiplier positive and finite", "illnessMultiplier(" + fmt(s.score) + ")");
      for (size_t a = 0; a < s.habits.size(); ++a)
        for (size_t b = a + 1; b < s.habits.size(); ++b) r.check(s.habits[a] != s.habits[b], "a habit is held once", "setHabit twice");
    }
  }
  for (int i = 0; i < 1000 * scale; ++i) {
    const uint64_t seed = m.next();
    const int64_t day = int64_t(m.next() % 10000);
    const std::string id = m.randomString(8);
    r.check(thrillHurts(cfg, seed, day, id) == thrillHurts(cfg, seed, day, id), "thrillHurts deterministic", "thrillHurts");
  }
}

void pacingChecks(Report& r, Mix& m, int scale, const GameplayConfig& cfg) {
  const SeasonClock clock(cfg.clock);
  for (int i = 0; i < 10000 * scale; ++i) {
    PacingInput in;
    in.stage = Stage(m.range(0, kStageCount - 1));
    in.activity = Activity(m.range(0, 2));
    in.queueEmpty = m.chance(0.5);
    in.beatPending = m.chance(0.3);
    in.mood = MoodBand(m.range(0, kMoodBandCount - 1));
    in.notableNearby = m.chance(0.3);
    in.calmHours = m.edgeDouble(0.0, 10.0);
    in.moment = m.chance(0.1);
    in.momentPauses = m.chance(0.5);
    in.markedDay = m.chance(0.2);
    in.playerOverride = m.chance(0.4);
    in.playerSpeed = Speed(m.range(0, 3));
    const PacingOutput o = direct(cfg.pacing, in);
    const std::string rp = "direct(stage " + std::to_string(int(in.stage)) + ", activity " + std::to_string(int(in.activity)) +
                           ", marked " + std::to_string(in.markedDay) + ", override " + std::to_string(in.playerOverride) +
                           " speed " + std::to_string(int(in.playerSpeed)) + ", moment " + std::to_string(in.moment) + ")";
    if (in.markedDay) {
      r.check(o.speed == Speed::Normal || o.speed == Speed::Paused, "a causal-loop day never runs faster than Normal", rp);
      r.check(!o.offerSkip && !o.offerLiveOut, "a causal-loop day offers no skip", rp);
    }
    if (in.moment) r.check(o.speed == Speed::Normal, "moments play at Normal", rp);
    if (in.activity == Activity::Awake) r.check(o.speed != Speed::Ultra, "Ultra never runs while awake", rp);
    if (o.offerLiveOut) r.check(in.stage == Stage::Elder, "Live out the years only for elders", rp);
    r.check(speedMultiplier(cfg.pacing, o.speed) >= 0.0, "speed multiplier >= 0", rp);
  }
  for (int i = 0; i < 5000 * scale; ++i) {
    std::vector<SkipTarget> ts(size_t(m.range(0, 6)));
    for (SkipTarget& t : ts) t.playedHour = m.edgeDouble(-5.0, 50.0);
    const double now = m.uniform(0.0, 24.0);
    const int k = pickSkip(now, ts);
    std::string rp = "pickSkip(" + fmt(now) + ", {";
    for (const SkipTarget& t : ts) rp += fmt(t.playedHour) + ",";
    rp += "})";
    if (k >= 0) {
      const double got = ts[size_t(k)].playedHour;
      r.check(got > now, "pickSkip picks a target ahead (picked " + fmt(got) + ")", rp,
              got == got ? nullptr : "GPL-Q5 pickSkip can pick a NaN target");
      for (const SkipTarget& t : ts)
        if (t.playedHour > now) r.check(!(t.playedHour < ts[size_t(k)].playedHour), "pickSkip picks the earliest", rp, ts[size_t(k)].playedHour == ts[size_t(k)].playedHour ? nullptr : "GPL-Q5 pickSkip can pick a NaN target");
    } else {
      // An infinite target is not a real place to skip to (GPL-09 skips it).
      for (const SkipTarget& t : ts)
        if (std::isfinite(t.playedHour)) r.check(!(t.playedHour > now), "pickSkip finds a target ahead when there is one", rp);
    }
    std::vector<int64_t> due(size_t(m.range(0, 4)));
    for (int64_t& d : due) d = int64_t(m.next() % 5000) - 1000;
    const int64_t today = int64_t(m.next() % 5000) - 1000;
    const bool marked = isMarkedPlayedDay(clock, today, due, cfg.signs.markDaysBefore);
    bool expect = false;
    for (int64_t d : due) expect = expect || clock.playedDayOf(d) == clock.playedDayOf(today);
    if (expect) r.check(marked, "the played day of a due day is marked", "isMarkedPlayedDay(today " + std::to_string(today) + ")");
  }
  const double fa = m.uniform(0.0, 50.0);
  for (const MilestoneDef* md : ageMilestonesCrossed(cfg, fa, fa + 30.0))
    r.check(md->kind == "age" && md->age > fa && md->age <= fa + 30.0, "ageMilestonesCrossed in (from, to]", "ageMilestonesCrossed");
  r.check(ageMilestonesCrossed(cfg, 50.0, 10.0).empty(), "no milestones crossed going backwards", "ageMilestonesCrossed(50, 10)");
  const LifeModel life;
  for (int i = 0; i < 20; ++i) {
    const double years = m.uniform(0.0, 120.0);
    const LifeEstimate a = estimateLife(cfg, life, 2.0, years, PlayStyle::LeanBack);
    const LifeEstimate b = estimateLife(cfg, life, 2.0, years, PlayStyle::LeanBack);
    r.check(a.realHours == b.realHours && a.realHours >= 0.0, "estimateLife deterministic and >= 0", "estimateLife(" + fmt(years) + ")");
    const double s = calibrateNormalScale(cfg, life, 2.0, years, 18.0);
    r.check(s > 0.0 && finite(s), "calibrateNormalScale positive", "calibrateNormalScale(" + fmt(years) + ")");
  }
  for (int i = 0; i < 200; ++i) {
    OmenCounts c;
    c.friendsNow = m.range(-5, 20);
    c.children = m.range(-5, 20);
    c.ageYears = m.uniform(-5.0, 120.0);
    c.diaries = m.range(-3, 9);
    const char* kinds[] = {"friends", "enemy", "married", "child", "age", "diaries", "past_headstone", "home_again", "??"};
    const char* kind = kinds[m.next() % 9];
    const int param = m.range(-2, 10);
    const double p = omenProgress(kind, param, c);
    r.check(in01(p), "omenProgress 0..1", std::string("omenProgress(") + kind + ", " + std::to_string(param) + ")");
    const double s = signIntensity(cfg.signs, p);
    r.check(in01(s), "signIntensity 0..1", "signIntensity(" + fmt(p) + ")");
  }
}

void beatChecks(Report& r, Mix& m, int scale) {
  std::string text, err;
  const std::string path = std::string(QA_REPO_DIR) + "/Data/Narrative/beats.json";
  r.check(readFile(path, text), "read Data/Narrative/beats.json", path);
  BeatBook book;
  if (const bool qaOk = (parseBeatBook(text, book, err)); true) r.check(qaOk, "shipped beats.json parses: " + err, "parseBeatBook(" + path + ")");
  for (int i = 0; i < 300 * scale; ++i) {
    BeatBook b2;
    if (parseBeatBook(m.mutate(text), b2, err))
      for (const BeatDeck& d : b2.decks)
        for (const BeatCard& c : d.cards) r.check(!c.id.empty() && !c.choices.empty(), "parsed cards have an id and choices", "parseBeatBook(mutated)");
  }
  for (int i = 0; i < 5000 * scale && !book.decks.empty(); ++i) {
    BeatAsk ask;
    const BeatDeck& deck = book.decks[size_t(m.next() % book.decks.size())];
    ask.deck = m.chance(0.95) ? deck.deck : m.randomString(5);
    ask.stage = Stage(m.range(0, kStageCount - 1));
    ask.careerLevel = m.range(-1, 7);
    ask.lifeNumber = m.range(0, 4);
    ask.personSeed = m.next();
    ask.playedDay = int64_t(m.next() % 1000);
    BeatHistory h;
    for (int k = m.range(0, 20); k > 0; --k)
      if (!deck.cards.empty()) {
        const std::string& id = deck.cards[size_t(m.next() % deck.cards.size())].id;
        const int64_t day = int64_t(m.next() % 1000);
        h.add(id, day);
      }
    const int noRepeat = m.range(-3, 20);
    const BeatCard* c = dealBeat(book, ask, h, noRepeat);
    r.check(c == dealBeat(book, ask, h, noRepeat), "dealBeat deterministic", "dealBeat twice");
    if (c) {
      const BeatDeck* d = book.deck(ask.deck);
      bool inDeck = false;
      for (const BeatCard& x : d->cards) inDeck = inDeck || &x == c;
      r.check(inDeck, "dealBeat deals from the asked deck", "dealBeat(" + ask.deck + ")");
      r.check(!c->choices.empty(), "a dealt card has choices", "dealBeat");
      if (c->pastLife) r.check(ask.lifeNumber >= 2, "past-life cards only from the second life", "dealBeat(lifeNumber " + std::to_string(ask.lifeNumber) + ")");
    }
  }
  for (const MilestoneScene& ms : book.milestones) {
    for (int k = 0; k < 20; ++k) {
      const std::string first = m.chance(0.7) ? "Mara" : "";
      const std::string other = m.chance(0.7) ? "Eli" : "";
      const std::string child = m.chance(0.7) ? "Ada" : "";
      const uint64_t pseed = m.next();
      const int64_t pday = int64_t(m.next() % 9999);
      const std::string t = milestoneText(book, ms.id, pseed, pday, first, other, child);
      r.check(t.find('{') == std::string::npos && t.find('}') == std::string::npos,
              "milestone text has no unfilled placeholder", "milestoneText(" + ms.id + ", '" + first + "','" + other + "','" + child + "') = " + t);
    }
  }
  (void)milestoneText(book, m.randomString(10), 1, 1, "", "", "");
  PlayerTies ties;
  ties.self = 5;
  ties.family = {1, 2, 3};
  const char* kinds[] = {"Birth", "Death", "Omen", "Friendship", "Wedding", "Bond", "Other"};
  for (int i = 0; i < 2000; ++i) {
    std::vector<int64_t> actors(size_t(m.range(0, 4)));
    for (int64_t& a : actors) a = m.range(-2, 7);
    const char* kind = kinds[m.next() % 7];
    const FactMilestone f = factMilestone(kind, actors, ties);
    if (std::string(kind) == "Death" && f.fires) r.check(actors[0] != ties.self, "never a milestone for the player's own death", "factMilestone(Death, self)");
  }
}

} // namespace

int runGameplay(uint64_t seed, int scale) {
  Report r("gameplay");
  Mix m(seed ^ 0x6A09E667F3BCC909ull);
  GameplayConfig cfg = defaultGameplayConfig();
  configChecks(r, m, scale, cfg);
  clockChecks(r, m, scale, cfg);
  needsChecks(r, m, scale, cfg);
  actionChecks(r, m, scale, cfg);
  careerChecks(r, m, scale, cfg);
  healthChecks(r, m, scale, cfg);
  pacingChecks(r, m, scale, cfg);
  beatChecks(r, m, scale);
  r.summary();
  return r.fails();
}

} // namespace qa
