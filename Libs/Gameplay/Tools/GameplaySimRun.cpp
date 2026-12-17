// Seeded sim run with the gameplay rules wired in (GPL-02) and a timed run per
// pace preset (GPL-04). IT'S HISTORY - a game by Apoth/TP.
//
// Plays whole lives in the real sim core with a scripted player who pulls the
// same levers as the UE glue (UIHGameplaySubsystem's season close; seasons here
// count from birth and act at each season's start, so rolls differ): once a season it
// works out school/work performance and the health score with Libs/Gameplay,
// then hands them to the sim (setEducationEffort, setWorkPerformance,
// setLifestyle). Dares go through takeRisk(what, danger, place). Every outcome
// (grades turning into education, promotions, firings, illness, accidents,
// death) is rolled by the sim, not here. For each life it prints the real
// hours that life would take at each of the sim's pace presets (a preset under
// an hour, the sim's Demo, prints in minutes and plays with brief cards: see
// ihg::paceFor).
//
//   its_history_gameplay_simrun [--seeds A-B] [--lives N] [--style lean|diligent|slacker|daredevil|all]
//                               [--config Data/Gameplay/gameplay.json] [--quiet] [--check]
//                               [--economy] [--build-data DIR] [--sim-config F]
//                               [--pacing-report] [--narrative DIR]
//
// --check: exits non-zero unless the run is deterministic (each seed and style
// played twice gives the same State hash) and the wiring shows up: the sim keeps
// every lever it is given (read back from the Person), every style has school
// seasons, every style but slacker holds a job in some life (GPL-12: the player
// asks for work with applyForJob), a lean or diligent worker gets promoted by the sim, the daredevil's
// dares reach the sim, and every dare death carries its place. Signs (GPL-05):
// every omen kind in the sim's pool has a gameplay case, and an omen the sim
// marks met reads as met from the counts too (for kinds that never go back).
//
// --economy (GPL-07): per life, the player household's wealth and weekly net
// income at ages 25, 35, 45 and 55, and how many weeks of the player's wage
// (and of the household's saving) buy a 1-room extension, a 2-room kit, an 8x12
// lot and a lot plus a starter house. Prices come from Libs/Build and its CSVs
// (Data/Build, or --build-data DIR); --sim-config F applies a sim config JSON
// override the way the runner's --config does. Read-only: the agent never
// spends, so State hashes don't change.
//
// --pacing-report (QA-05, GPL-13): loads Narrative's data the way the game does
// (Data/Narrative, or --narrative DIR: the sim's life events, and beats.json for
// the beat cards) and puts every player beat of each life on a real-time line at
// the Standard preset: milestones (age, fact, first job, the last day), chapter
// cards, the stance picker and beat card of a school or work day, quiet-season
// cards (pacing.quiet), a Sign reaching a higher band, a dare and its cooldown
// ending. Each played day takes the time ihg::dayPace gives it (lean-back, and
// a Skipper column) plus its cards. Prints per style the longest quiet stretch
// between beats (median and max, real minutes), the median gap, beats per real
// hour, and what the longest stretches were (retired, out of work...). The sim's
// life events are not shown by the game yet (Docs/INTEGRATION.md), so they are a
// separate "+ life events" column and don't count for the target. With --check:
// fails unless the lean style's longest quiet stretch is at most
// pacing.quiet.targetMinutes in every life.
#include "ItsHistory/Simulation.h"
#include "ItsHistoryGameplay/Gameplay.h"
#include "ItsHistoryGameplay/SimJobs.h"
#include "ItsHistoryGameplay/SimSigns.h"
#include "Policies.h"
#if IHG_WITH_BUILD
#include "ItsHistoryBuild/Catalog.h"
#include "ItsHistoryBuild/Edit.h"
#endif

#include <cerrno>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace {

// lean: Autopilot's defaults (head down, Okay mood, no habits, no dares).
// diligent: shines in a good mood, exercises and eats well.
// slacker: coasts and skips in a low mood, smokes and drinks.
// daredevil: plays like lean but takes a Reckless or Deadly dare now and then.
// Every style but slacker asks the sim for work each season while unemployed
// (GPL-12, jobHunt in gameplay.json); the slacker only now and then.
enum class Style : uint8_t { Lean, Diligent, Slacker, Daredevil };
const char* toString(Style s) {
  return s == Style::Lean ? "lean" : s == Style::Diligent ? "diligent" : s == Style::Slacker ? "slacker" : "daredevil";
}

// "12.6 h", or "38 min" under an hour (the Demo preset).
static std::string hoursText(double h) {
  char buf[32];
  if (h < 1.0) std::snprintf(buf, sizeof buf, "%.0f min", h * 60.0);
  else std::snprintf(buf, sizeof buf, "%.1f h", h);
  return buf;
}
// The economy read (GPL-07) at one age.
constexpr int kEconAges[] = {25, 35, 45, 55};
constexpr int kEconAgeCount = 4;
struct EconSnap {
  bool taken = false;
  double age = 0.0;
  double wealth = 0.0;
  double takeHome = 0.0;     // the player's wage after tax, per week (0 = no job)
  double householdNet = 0.0; // every member's wage after tax less living costs, per week
  double observed = 0.0;     // household wealth change per week over the past year (all sinks)
  int members = 0;
  int level = 0;
};

struct LifeLog {
  ih::PersonId person = ih::kNone;
  int seasons = 0;
  int schoolSeasons = 0, workSeasons = 0;
  double schoolPerf = 0.0, workPerf = 0.0;
  int grades[5] = {0, 0, 0, 0, 0}; // A B C D F
  int maxLevel = 0, lastLevel = 0, levelChanges = 0;
  int daresAsked = 0, daresTaken = 0, daresRefused = 0;
  int jobAsks = 0, jobHires = 0; // GPL-12: applyForJob calls, and the ones the sim said yes to
  double firstJobAge = -1.0;     // age at the first season start with a job (-1: never)
  int leversLost = 0; // a lever the sim didn't keep (read back after setting it)
  double healthScore = 0.0;
  double lifestyle = 0.5;
  double deathAge = 0.0;
  std::string cause, place;
  bool diedOfDare = false;
  // Signs (GPL-05), read at each season close the way UIHGameplaySubsystem::GetSigns does.
  int signs = 0, signsMet = 0, signsRead = 0;
  int bandChanges = 0;   // seasons where some Sign changed band (OnSignsChanged in Unreal)
  int signMismatches = 0; // the sim says met but the counts disagree (kinds that never go back)
  std::vector<uint8_t> bands;
  // GPL-10: each omen's id and the highest band it reached while the sim had not met it.
  std::vector<std::string> signIds;
  std::vector<uint8_t> unmetPeak;
  EconSnap econ[kEconAgeCount];
};

// --- pacing between beats (QA-05) ---------------------------------------------------------

enum class BeatKind : uint8_t { Milestone, Chapter, Stance, BeatCard, Quiet, Sign, Dare, DareReady, LifeEvent };

struct BeatEvt {
  int64_t season = 0; // played day from birth
  double hour = 0.0;  // played hours from dawn
  BeatKind kind = BeatKind::Milestone;
};

// What a played day held for the timeline (taken at the season's start).
struct SeasonRec {
  bool set = false;
  ihg::Stage stage = ihg::Stage::Infant;
  bool school = false, work = false;
  std::string deck; // "School" or the workplace name
  int level = 1;
  bool skip = false; // the Skip stance: no beat card
};

struct PaceLog {
  int64_t birthDay = 0;
  uint64_t seed = 0;
  int lifeNumber = 1;
  std::vector<SeasonRec> seasons;
  std::vector<BeatEvt> beats;
  std::vector<std::string> firedOnce; // first_* milestones
  double lastAge = -1.0;
  int lastStage = -1;
  int lastCooldown = 0;
  bool hired = false;
  std::vector<uint8_t> bands;
  void add(int64_t simDay, BeatKind k, int64_t perSeason) {
    BeatEvt e;
    const int64_t into = simDay - birthDay;
    e.season = into / perSeason;
    e.hour = (double(into - e.season * perSeason) + 0.5) * 24.0 / double(perSeason);
    e.kind = k;
    beats.push_back(e);
  }
  void addAt(int64_t season, double hour, BeatKind k) {
    BeatEvt e;
    e.season = season;
    e.hour = hour;
    e.kind = k;
    beats.push_back(e);
  }
};

// What the sim pays `p` per week before tax: Town.cpp's wageOf, read from
// Sim/Public (workplace multiplier, education, career level).
double weeklyWage(const ih::World& w, const ih::Person& p) {
  if (p.workplace == ih::kNone) return 0.0;
  const ih::Building& b = w.building(p.workplace);
  const double mul = b.workplaceDef >= 0 ? w.cfg.town.workplaces[size_t(b.workplaceDef)].wageMultiplier : 1.0;
  int level = p.careerWorkplace == p.workplace ? p.careerLevel : 1;
  if (level < 1) level = 1;
  if (level > 99) level = 99;
  const double career = 1.0 + w.cfg.career.wageStepPerLevel * double(level - 1);
  return w.cfg.economy.baseWagePerWeek * mul * (0.6 + p.education) * career;
}

// The scripted player: the family policy's social life, plus the gameplay
// layer's seasonal levers.
class GameplayAgent : public ih::FamilyPolicy {
public:
  GameplayAgent(const ihg::GameplayConfig& cfg, Style style) : cfg_(cfg), style_(style) {}

  void onDay(ih::PlayerApi& api) override {
    ih::World& w = api.world();
    const ih::Person& me = api.self();
    if (pacing) trackDay(api);
    if (me.id != log.person) {
      // A same-day rebirth (a causal loop) skips play()'s read: keep the old log.
      if (log.person != ih::kNone) finished.push_back(log);
      log = LifeLog();
      log.person = me.id;
      health_ = ihg::HealthState();
      lastSeason_ = -1;
      wealthBySeason_.clear();
    }
    const int64_t perSeason = cfg_.clock.simDaysPerPlayedDay;
    const int64_t season = int64_t(w.today - me.birthDay) / perSeason;
    if (season == lastSeason_) return;
    lastSeason_ = season;
    endSeason(api, season);
  }

  LifeLog log;
  std::vector<LifeLog> finished;
  bool pacing = false;                 // --pacing-report: keep a PaceLog per life
  std::map<ih::PersonId, PaceLog> pace; // by person (a std::map: iterated in id order)
  int lifeNumber = 0;

  PaceLog& paceOf(const ih::World& w, ih::PersonId id) {
    auto it = pace.find(id);
    if (it != pace.end()) return it->second;
    PaceLog& p = pace[id];
    p.birthDay = w.person(id).birthDay;
    p.seed = w.person(id).seed;
    p.lifeNumber = ++lifeNumber;
    return p;
  }

  // A sim fact that Gameplay shows as a milestone (UIHGameplaySubsystem::HandleFactId).
  void onFact(const ih::World& w, const ih::Fact& f) {
    if (w.playerSoul == ih::kNone) return;
    const ih::PersonId meId = w.soul(w.playerSoul).current;
    if (meId == ih::kNone || meId >= ih::PersonId(w.people.size())) return;
    const std::string kind = ih::toString(f.kind);
    const ihg::MilestoneDef* m = ihg::milestoneForEvent(cfg_, ihg::factEventName(kind, f.text));
    if (!m) return;
    const ih::Person& me = w.person(meId);
    if (me.deathDay != ih::kNone) return;
    ihg::PlayerTies ties;
    ties.self = meId;
    auto tie = [&ties](ih::PersonId id) { if (id != ih::kNone) ties.family.push_back(id); };
    tie(me.mother);
    tie(me.father);
    tie(me.partner);
    tie(me.latePartner);
    for (ih::PersonId c : me.children) tie(c);
    for (ih::PersonId parent : {me.mother, me.father}) {
      if (parent == ih::kNone) continue;
      for (ih::PersonId sib : w.person(parent).children)
        if (sib != meId) tie(sib);
    }
    std::vector<int64_t> actors(f.actors.begin(), f.actors.end());
    if (!ihg::factMilestone(kind, actors, ties).fires) return;
    milestone(w, meId, m->id, f.day);
  }

  // The sim's life events for the player (not shown in the game yet: a separate column).
  void onLifeEvent(const ih::World& w, const ih::LifeEventReport& r) {
    if (w.playerSoul == ih::kNone || r.subject == ih::kNone) return;
    if (w.person(r.subject).soul != w.playerSoul || w.person(r.subject).deathDay != ih::kNone) return;
    paceOf(w, r.subject).add(r.day, BeatKind::LifeEvent, cfg_.clock.simDaysPerPlayedDay);
  }

  // The log for `person`'s life (empty if they never had a season).
  LifeLog logFor(ih::PersonId person) const {
    if (log.person == person) return log;
    for (const LifeLog& l : finished)
      if (l.person == person) return l;
    LifeLog none;
    none.person = person;
    return none;
  }

private:
  void milestone(const ih::World& w, ih::PersonId id, const std::string& mid, int64_t day) {
    PaceLog& p = paceOf(w, id);
    if (mid.rfind("first_", 0) == 0) { // once a life, as FireMilestone
      for (const std::string& d : p.firedOnce)
        if (d == mid) return;
      p.firedOnce.push_back(mid);
    }
    p.add(day, BeatKind::Milestone, cfg_.clock.simDaysPerPlayedDay);
  }

  // Age milestones, chapter cards and a dare's cooldown ending, day by day.
  void trackDay(ih::PlayerApi& api) {
    const ih::World& w = api.world();
    const ih::Person& me = api.self();
    PaceLog& p = paceOf(w, me.id);
    const double age = me.ageYears(w.today);
    if (p.lastAge >= 0.0)
      for (const ihg::MilestoneDef* m : ihg::ageMilestonesCrossed(cfg_, p.lastAge, age)) milestone(w, me.id, m->id, w.today);
    p.lastAge = age;
    const int stage = int(w.stageOf(me));
    if (p.lastStage >= 0 && stage != p.lastStage) p.add(w.today, BeatKind::Chapter, cfg_.clock.simDaysPerPlayedDay);
    p.lastStage = stage;
    const int cd = api.riskCooldownDaysLeft();
    if (p.lastCooldown > 0 && cd == 0) p.add(w.today, BeatKind::DareReady, cfg_.clock.simDaysPerPlayedDay);
    p.lastCooldown = cd;
  }

  void endSeason(ih::PlayerApi& api, int64_t season) {
    ih::World& w = api.world();
    const ih::PersonId meId = api.self().id;
    const double age = w.person(meId).ageYears(w.today);
    const uint64_t seed = w.person(meId).seed;
    ++log.seasons;
    readEconomy(w, meId, age);

    // Habits by style; setHabit refuses until the habit's minimum age.
    if (style_ == Style::Diligent) {
      ihg::setHabit(cfg_, health_, "exercise", true, age);
      ihg::setHabit(cfg_, health_, "eat_well", true, age);
    } else if (style_ == Style::Slacker) {
      ihg::setHabit(cfg_, health_, "smoking", true, age);
      ihg::setHabit(cfg_, health_, "heavy_drinking", true, age);
    }

    // Looking for work (GPL-12): an unemployed adult of working age, not in
    // school, asks the sim once a season (by style) where it could hire them.
    lookForWork(api, meId, seed, season);

    // School or work this season (the sim decides enrolment and hiring).
    // Same rule as UIHGameplaySubsystem: the sim teaches everyone of school age
    // while the school is open (pupils have no workplace); the rest with a
    // workplace are employed.
    const ih::BuildingId place = w.person(meId).workplace;
    const auto& pop = w.cfg.population;
    const bool schoolOpen = w.school != ih::kNone && w.building(w.school).open;
    const bool pupil = schoolOpen && age >= double(pop.schoolStartAge) && age < double(pop.schoolEndAge);
    const bool employed = place != ih::kNone && !pupil;
    if (employed && log.firstJobAge < 0.0) log.firstJobAge = age;
    if (pupil || employed) {
      ihg::SeasonInput in;
      in.stance = stanceFor(season);
      in.moodModifier = style_ == Style::Diligent ? cfg_.mood.modGood
                        : style_ == Style::Slacker ? cfg_.mood.modLow : cfg_.mood.modOkay;
      in.habits = ihg::habitPerformance(cfg_, health_);
      in.personSeed = seed;
      in.seasonIndex = season;
      const double perf = ihg::seasonPerformance(cfg_, in);
      if (pupil) {
        const double mult = ihg::educationMultiplier(cfg_.career, perf);
        api.setEducationEffort(mult);
        const auto& k = w.cfg.career;
        const double want = mult < k.educationEffortMin ? k.educationEffortMin
                            : mult > k.educationEffortMax ? k.educationEffortMax : mult;
        if (w.person(meId).educationEffort != want) ++log.leversLost;
        ++log.schoolSeasons;
        log.schoolPerf += perf;
        const char g = ihg::grade(cfg_.career, perf);
        ++log.grades[g == 'A' ? 0 : g == 'B' ? 1 : g == 'C' ? 2 : g == 'D' ? 3 : 4];
      } else {
        api.setWorkPerformance(perf);
        if (w.person(meId).workPerformance < 0.0) ++log.leversLost;
        ++log.workSeasons;
        log.workPerf += perf;
      }
    }
    const int level = api.careerLevel();
    if (pacing) {
      PaceLog& p = paceOf(w, meId);
      if (p.seasons.size() <= size_t(season)) p.seasons.resize(size_t(season) + 1);
      SeasonRec& r = p.seasons[size_t(season)];
      r.set = true;
      r.stage = ihg::Stage(uint8_t(w.stageOf(w.person(meId))));
      r.school = pupil;
      r.work = employed;
      r.deck = pupil ? std::string("School") : employed ? w.building(place).name : std::string();
      r.level = level > 0 ? level : 1;
      r.skip = (pupil || employed) && stanceFor(season) == ihg::Stance::Skip;
      if (employed && !p.hired) {
        p.hired = true; // UIHGameplaySubsystem fires first_job when the workplace first appears
        const ihg::Obligation ob = ihg::obligationFor(cfg_, r.stage, false, true);
        double h = ob.startClock - cfg_.clock.dawnHour;
        if (h < 0) h += 24.0;
        if (std::find(p.firedOnce.begin(), p.firedOnce.end(), "first_job") == p.firedOnce.end()) {
          p.firedOnce.push_back("first_job");
          p.addAt(season, h, BeatKind::Milestone);
        }
      }
    }
    if (level != log.lastLevel && log.lastLevel != 0 && level != 0) ++log.levelChanges;
    if (level != 0) log.lastLevel = level;
    if (level > log.maxLevel) log.maxLevel = level;

    // Health score -> the sim's lifestyle lever.
    ihg::applyHealthSeason(cfg_, health_, style_ == Style::Slacker ? 0.2 : 0.0);
    const double range = cfg_.health.scoreMax - cfg_.health.scoreMin;
    log.lifestyle = range > 0 ? (health_.score - cfg_.health.scoreMin) / range : 0.5;
    log.healthScore = health_.score;
    api.setLifestyle(log.lifestyle);
    if (w.person(meId).lifestyle != log.lifestyle) ++log.leversLost;

    // Signs before the dare: a dare can end this life.
    readSigns(api.world());
    if (pacing) {
      PaceLog& p = paceOf(w, meId);
      bool up = false;
      for (size_t i = 0; i < log.bands.size(); ++i)
        if (i < p.bands.size() && log.bands[i] > p.bands[i]) up = true;
      if (up) p.addAt(season, 0.0, BeatKind::Sign); // RefreshSigns at the season close (dawn)
      p.bands = log.bands;
    }
    // The daredevil takes a risky dare now and then; the sim rolls it.
    if (style_ == Style::Daredevil) tryDare(api, age, seed, season);
  }

  double jobHuntChance() const {
    const ihg::JobHuntConfig& j = cfg_.jobHunt;
    switch (style_) {
    case Style::Diligent: return j.diligentChance;
    case Style::Slacker: return j.slackerChance;
    case Style::Daredevil: return j.daredevilChance;
    default: return j.leanChance;
    }
  }

  void lookForWork(ih::PlayerApi& api, ih::PersonId meId, uint64_t seed, int64_t season) {
    const ih::World& w = api.world();
    if (!ihg::simJobSeeker(w, meId) || !ihg::applyThisSeason(jobHuntChance(), seed, season)) return;
    const ih::BuildingId at = ihg::simPickWorkplace(w, meId, cfg_.jobHunt.outdoWeakest);
    if (at == ih::kNone || api.actionsLeft() <= 0) return; // asking costs an action when hired
    ++log.jobAsks;
    if (api.applyForJob(at)) ++log.jobHires;
  }

  void readSigns(const ih::World& w) {
    const std::vector<ihg::SimSign> signs = ihg::simSigns(w, cfg_.signs);
    const ih::Soul& s = w.soul(w.playerSoul);
    const ihg::OmenCounts c = ihg::omenCountsFromSim(w, s.current);
    std::vector<uint8_t> bands;
    log.signs = int(signs.size());
    log.signsMet = log.signsRead = 0;
    for (const ihg::SimSign& g : signs) {
      bands.push_back(uint8_t(g.reading.band));
      log.signsMet += g.met ? 1 : 0;
      log.signsRead += g.read ? 1 : 0;
      // These counts never go back down, so a met omen must read 1 from them too.
      const bool monotone = g.kind == "age" || g.kind == "diaries" || g.kind == "child" || g.kind == "past_headstone" ||
                            g.kind == "past_record" || g.kind == "past_story";
      if (g.met && monotone && ihg::omenProgress(g.kind, g.param, c) < 1.0) ++log.signMismatches;
    }
    if (!log.bands.empty() && bands != log.bands) ++log.bandChanges;
    log.bands = bands;
    if (log.signIds.size() != signs.size()) {
      log.signIds.clear();
      log.unmetPeak.assign(signs.size(), 0);
      for (const ihg::SimSign& g : signs) log.signIds.push_back(g.id);
    }
    for (size_t i = 0; i < signs.size(); ++i)
      if (!signs[i].met) log.unmetPeak[i] = std::max(log.unmetPeak[i], uint8_t(signs[i].reading.band));
  }

  // Wealth and income at each of kEconAges, the first season start at or past it.
  void readEconomy(const ih::World& w, ih::PersonId meId, double age) {
    const ih::Person& me = w.person(meId);
    const ih::Household* h = me.household != ih::kNone ? &w.household(me.household) : nullptr;
    const double wealth = h ? h->wealth : 0.0;
    wealthBySeason_.push_back(wealth);
    const double weeksPerSeason = double(cfg_.clock.simDaysPerPlayedDay) / double(ih::kDaysPerWeek);
    const size_t seasonsPerYear = size_t(double(ih::kWeeksPerYear) / weeksPerSeason + 0.5);
    for (int i = 0; i < kEconAgeCount; ++i) {
      EconSnap& e = log.econ[i];
      if (e.taken || age < double(kEconAges[i])) continue;
      e.taken = true;
      e.age = age;
      e.wealth = wealth;
      const double keep = 1.0 - w.cfg.economy.taxRate;
      e.takeHome = weeklyWage(w, me) * keep;
      e.level = me.workplace != ih::kNone ? (me.careerWorkplace == me.workplace ? me.careerLevel : 1) : 0;
      if (h) {
        e.members = int(h->members.size());
        double net = -w.cfg.economy.livingCostPerMemberPerWeek * double(h->members.size());
        for (ih::PersonId m : h->members) net += weeklyWage(w, w.person(m)) * keep;
        e.householdNet = net;
      }
      const size_t n = wealthBySeason_.size();
      if (seasonsPerYear > 0 && n > seasonsPerYear)
        e.observed = (wealth - wealthBySeason_[n - 1 - seasonsPerYear]) / (double(seasonsPerYear) * weeksPerSeason);
    }
  }

  ihg::Stance stanceFor(int64_t season) const {
    switch (style_) {
    case Style::Diligent: return ihg::Stance::Shine;
    case Style::Slacker: return season % 3 == 2 ? ihg::Stance::Skip : ihg::Stance::Coast;
    default: return ihg::Stance::HeadDown;
    }
  }

  void tryDare(ih::PlayerApi& api, double age, uint64_t seed, int64_t season) {
    if (ihg::roll01(seed, season, ihg::salt("simrun.dare")) >= 0.25) return;
    if (api.riskCooldownDaysLeft() > 0) return;
    std::vector<const ihg::DareDef*> open;
    for (const ihg::DareDef& d : cfg_.dares) {
      const ihg::DareCheck c = ihg::checkDare(cfg_, d, age, 0, api.riskDeathChance(d.danger), true);
      if (c.allowed && c.callsSim) open.push_back(&d);
    }
    if (open.empty()) return;
    const double r = ihg::roll01(seed, season, ihg::salt("simrun.pick"));
    const ihg::DareDef& d = *open[size_t(r * double(open.size())) % open.size()];
    ++log.daresAsked;
    const int before = api.riskCooldownDaysLeft();
    const ih::PersonId meId = api.self().id;
    const bool died = api.takeRisk(d.label, d.danger, d.place);
    // takeRisk may create a person: no Person& is held across it.
    if (died) log.diedOfDare = true;
    if (died || api.riskCooldownDaysLeft() > before) {
      ++log.daresTaken;
      if (pacing) paceOf(api.world(), meId).addAt(season, 12.0, BeatKind::Dare);
    }
    else ++log.daresRefused;
  }

  const ihg::GameplayConfig& cfg_;
  Style style_;
  ihg::HealthState health_;
  int64_t lastSeason_ = -1;
  std::vector<double> wealthBySeason_;
};

struct Totals {
  int lives = 0, schoolLives = 0, workLives = 0, promotions = 0, leversLost = 0;
  int adultLives = 0, jobAsks = 0, jobHires = 0; // adultLives: lived to population.adultAge
  double firstJobAge = 0.0;                      // summed over lives that worked
  int daresAsked = 0, daresTaken = 0, dareDeaths = 0, accidentDareDeaths = 0;
  int signs = 0, signsMet = 0, signMismatches = 0;
  double years = 0.0;
  std::vector<double> hours; // per preset, lean-back
};

struct RunResult {
  uint64_t hash = 0;
  std::vector<LifeLog> lives;
  std::vector<PaceLog> pace; // --pacing-report: one per life, same order
};

// narrative: Narrative's data for the sim (life events), or null to play without (the default run).
RunResult play(const ih::SimConfig& simCfg, const ihg::GameplayConfig& cfg, uint64_t seed, Style style, int lives,
               const ih::NarrativeSources* narrative = nullptr) {
  RunResult out;
  GameplayAgent agent(cfg, style);
  ih::Simulation sim(simCfg, seed);
  if (narrative) {
    std::string err;
    if (!sim.loadNarrative(*narrative, err)) std::fprintf(stderr, "narrative: %s\n", err.c_str());
  }
  sim.generateTown();
  ih::World& w = sim.world();
  if (narrative) {
    agent.pacing = true;
    w.onFact = [&agent, &w](const ih::Fact& f) { agent.onFact(w, f); };
    w.onLifeEvent = [&agent, &w](const ih::LifeEventReport& r) { agent.onLifeEvent(w, r); };
  }
  sim.startRun(&agent);
  for (int life = 1; life <= lives && sim.state() == ih::RunState::Alive; ++life) {
    const ih::PersonId me = w.soul(sim.playerSoul()).current;
    while (sim.state() == ih::RunState::Alive && w.soul(sim.playerSoul()).current == me) sim.stepDay();
    LifeLog l = agent.logFor(me);
    const ih::Person& p = w.person(me);
    l.deathAge = ih::daysToYears((p.deathDay == ih::kNone ? w.today : p.deathDay) - p.birthDay);
    l.cause = p.causeOfDeath;
    l.place = p.deathPlace;
    out.lives.push_back(l);
    if (agent.pacing) out.pace.push_back(agent.paceOf(w, me));
    if (sim.state() == ih::RunState::Ended || life == lives) break;
    if (sim.state() != ih::RunState::Alive) sim.resolveAfterlife();
  }
  out.hash = sim.stateHash();
  return out;
}

bool readFile(const char* path, std::string& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

// Whole decimal numbers only: no sign, no junk, no overflow (QA-LF-GPL, simrun).
bool parseU64(const char* s, uint64_t& out) {
  if (!s || *s < '0' || *s > '9') return false;
  errno = 0;
  char* end = nullptr;
  const unsigned long long v = std::strtoull(s, &end, 10);
  if (errno == ERANGE || end == s || *end != '\0') return false;
  out = uint64_t(v);
  return true;
}

constexpr long long kMaxLives = 1000;
constexpr uint64_t kMaxSeedSpan = 100000; // seeds in one run

// "N" or "A-B" with A <= B; the loop's ++seed must not wrap, so B < 2^64-1.
bool parseSeeds(const std::string& v, uint64_t& from, uint64_t& to) {
  const size_t dash = v.find('-');
  const bool ok = dash == std::string::npos
                      ? parseU64(v.c_str(), from) && parseU64(v.c_str(), to)
                      : parseU64(v.substr(0, dash).c_str(), from) && parseU64(v.c_str() + dash + 1, to);
  return ok && from <= to && to < UINT64_MAX && to - from < kMaxSeedSpan;
}

bool parseLives(const char* s, int& out) {
  if (!s || *s < '0' || *s > '9') return false;
  errno = 0;
  char* end = nullptr;
  const long long v = std::strtoll(s, &end, 10);
  if (errno == ERANGE || end == s || *end != '\0' || v < 1 || v > kMaxLives) return false;
  out = int(v);
  return true;
}

// ---------------------------------------------------------------- economy (GPL-07)

// What the player can buy, priced by Build's library (permit fees included).
enum { kExt1, kKit2, kLot, kLotHouse, kItemCount };
const char* const kItemNames[kItemCount] = {"1-room extension", "2-room kit", "8x12 lot", "lot + starter house"};
const char* const kItemShort[kItemCount] = {"ext1", "kit2", "lot", "lot+house"};
constexpr int kStarterRooms = 4; // the town's 2x2 footprint, one storey

struct Prices {
  double item[kItemCount] = {0, 0, 0, 0};
  double starter = 0.0; // the starter house kit alone
  int lotPricePerCell = 0, roomCost = 0, permitFee = 0, kitDiscountPct = 0;
  std::vector<std::pair<std::string, int>> furniture; // buy mode (BLD-12): id, cost, in catalog order
  int bedroom = 0; // a furnished bedroom: bed_double + bookcase + desk + armchair (0 = a piece is missing)
};

#if IHG_WITH_BUILD
bool loadPrices(const std::string& dir, Prices& out, std::string& err) {
  std::string text;
  ihb::Catalog cat;
  ihb::Rules rules;
  const std::string catPath = dir + "/catalog.csv", rulesPath = dir + "/rules.csv";
  if (!readFile(catPath.c_str(), text)) { err = "can't read " + catPath; return false; }
  if (!cat.parseCsv(text, err)) { err = catPath + ": " + err; return false; }
  if (!readFile(rulesPath.c_str(), text)) { err = "can't read " + rulesPath; return false; }
  if (!rules.parseCsv(text, err)) { err = rulesPath + ": " + err; return false; }

  ihb::Builder rich;
  rich.ageYears = 40;
  rich.wealth = 1e12;
  rich.owns = true;
  rich.permitGranted = true; // fees are added below, as the player pays them
  ihb::Lot lot;
  lot.width = 8;
  lot.depth = 12;
  lot.kind = ihb::LotKind::House;
  out.item[kLot] = double(ihb::lotPrice(lot, rules));

  // A kit on the empty lot: priceKit (discount) plus its one permit fee.
  auto kitPrice = [&](int rooms, double& price) -> bool {
    ihb::Plan empty;
    empty.lot = lot;
    const std::vector<ihb::Action> kit = ihb::houseKit(empty, cat, rules, rooms, 1);
    if (kit.empty()) return false;
    const ihb::Verdict v = ihb::priceKit(empty, cat, rules, rich, kit);
    if (!v.ok()) return false;
    price = v.cost + (v.permit ? double(v.permitFee) : 0.0);
    return true;
  };
  if (!kitPrice(2, out.item[kKit2])) { err = "no 2-room kit fits an 8x12 lot"; return false; }
  if (!kitPrice(kStarterRooms, out.starter)) { err = "no starter kit fits an 8x12 lot"; return false; }
  out.item[kLotHouse] = out.item[kLot] + out.starter;

  // One room onto the town's house (2x2, one storey): the first cell that
  // takes a room, at catalog price plus its permit fee.
  const ihb::Plan home = ihb::startingPlan(lot, cat, rules, 2, 2, 1, 0);
  bool found = false;
  for (int y = 0; y < lot.depth && !found; ++y)
    for (int x = 0; x < lot.width && !found; ++x) {
      const ihb::Verdict v = ihb::checkAction(home, cat, rules, rich, ihb::Action::place("room", x, y));
      if (!v.ok()) continue;
      out.item[kExt1] = v.cost + (v.permit ? double(v.permitFee) : 0.0);
      found = true;
    }
  if (!found) { err = "no room fits beside the town's 2x2 house on an 8x12 lot"; return false; }
  out.lotPricePerCell = rules.lotPricePerCell;
  out.permitFee = rules.permitFee;
  out.kitDiscountPct = rules.kitDiscountPct;
  const int room = cat.find("room");
  out.roomCost = room >= 0 ? cat.pieces[size_t(room)].cost : 0;
  for (const ihb::PieceDef& p : cat.pieces)
    if (p.category == ihb::Category::Furniture) out.furniture.emplace_back(p.id, p.cost);
  out.bedroom = 0;
  for (const char* id : {"bed_double", "bookcase", "desk", "armchair"}) {
    const int i = cat.find(id);
    if (i < 0) { out.bedroom = 0; break; }
    out.bedroom += cat.pieces[size_t(i)].cost;
  }
  return true;
}
#else
bool loadPrices(const std::string&, Prices&, std::string& err) {
  err = "built without Libs/Build (it isn't next door): --economy can't price anything";
  return false;
}
#endif

// The q-th quantile (0..1) of v, linear between ranks; 0 when empty.
double quantile(std::vector<double> v, double q) {
  if (v.empty()) return 0.0;
  std::sort(v.begin(), v.end());
  const double pos = q * double(v.size() - 1);
  const size_t lo = size_t(pos);
  const size_t hi = lo + 1 < v.size() ? lo + 1 : lo;
  return v[lo] + (v[hi] - v[lo]) * (pos - double(lo));
}
double median(const std::vector<double>& v) { return quantile(v, 0.5); }

void printEconomyLife(const LifeLog& l, const Prices& pr) {
  for (int i = 0; i < kEconAgeCount; ++i) {
    const EconSnap& e = l.econ[i];
    if (!e.taken) {
      std::printf("    economy at %d: not reached\n", kEconAges[i]);
      continue;
    }
    std::printf("    economy at %d: wealth %.0f, take-home %.1f/wk (level %d), household net %+.1f/wk (%d members), past year %+.1f/wk\n",
                kEconAges[i], e.wealth, e.takeHome, e.level, e.householdNet, e.members, e.observed);
    std::printf("      weeks of wage:");
    for (int k = 0; k < kItemCount; ++k) {
      if (e.takeHome > 0) std::printf("  %s %.0f", kItemShort[k], pr.item[k] / e.takeHome);
      else std::printf("  %s -", kItemShort[k]);
    }
    std::printf("   | years of household saving:");
    for (int k = 0; k < kItemCount; ++k) {
      if (e.householdNet > 0) std::printf("  %s %.1f", kItemShort[k], pr.item[k] / e.householdNet / double(ih::kWeeksPerYear));
      else std::printf("  %s -", kItemShort[k]);
    }
    std::printf("\n");
  }
}

// Years of household saving per item, for a mid-career adult: ages 35 and 45,
// employed, household saving. Returns the number of samples.
int midCareerYears(const std::vector<LifeLog>& lives, const Prices& pr, std::vector<double> (&years)[kItemCount]) {
  int samples = 0;
  for (const LifeLog& l : lives)
    for (int i = 1; i <= 2; ++i) {
      const EconSnap& e = l.econ[i];
      if (!e.taken || e.takeHome <= 0 || e.householdNet <= 0) continue;
      ++samples;
      for (int k = 0; k < kItemCount; ++k) years[k].push_back(pr.item[k] / e.householdNet / double(ih::kWeeksPerYear));
    }
  return samples;
}

// Medians over every life, then Ops' targets for a mid-career adult (ages 35
// and 45, employed, household saving): an extension (1 room or a 2-room kit)
// in 0.5-2 years of saving, a lot plus a starter house in 5-15.
bool printEconomySummary(const std::vector<LifeLog>& lives, const Prices& pr) {
  std::printf("\nEconomy (GPL-07). Prices from Build (permit fee included):");
  for (int k = 0; k < kItemCount; ++k) std::printf("  %s %.0f", kItemNames[k], pr.item[k]);
  std::printf("\n  (lot_price_per_cell %d, room %d, permit_fee %d, kit_discount_pct %d; starter house = %d-room kit, 1 storey)\n",
              pr.lotPricePerCell, pr.roomCost, pr.permitFee, pr.kitDiscountPct, kStarterRooms);
  std::printf("%-4s %5s %8s %10s %10s %10s", "age", "lives", "wealth", "take-home", "hh net", "past yr");
  for (int k = 0; k < kItemCount; ++k) std::printf(" %9s", kItemShort[k]);
  std::printf("   (medians; items in weeks of take-home wage)\n");
  for (int i = 0; i < kEconAgeCount; ++i) {
    std::vector<double> wealth, take, net, obs, weeks[kItemCount];
    for (const LifeLog& l : lives) {
      const EconSnap& e = l.econ[i];
      if (!e.taken) continue;
      wealth.push_back(e.wealth);
      take.push_back(e.takeHome);
      net.push_back(e.householdNet);
      obs.push_back(e.observed);
      if (e.takeHome > 0)
        for (int k = 0; k < kItemCount; ++k) weeks[k].push_back(pr.item[k] / e.takeHome);
    }
    std::printf("%-4d %5d %8.0f %10.1f %10.1f %10.1f", kEconAges[i], int(wealth.size()), median(wealth), median(take),
                median(net), median(obs));
    for (int k = 0; k < kItemCount; ++k) std::printf(" %9.0f", median(weeks[k]));
    std::printf("\n");
  }
  std::vector<double> years[kItemCount];
  const int samples = midCareerYears(lives, pr, years);
  std::printf("Mid-career (ages 35 and 45, employed, %d samples), years of household saving, median [p25-p75]:\n ", samples);
  for (int k = 0; k < kItemCount; ++k)
    std::printf("  %s %.2f [%.2f-%.2f]", kItemShort[k], median(years[k]), quantile(years[k], 0.25), quantile(years[k], 0.75));
  std::printf("\n");
  if (samples == 0) {
    std::printf("TARGETS: no mid-career sample\n");
    return false;
  }
  const double ext1 = median(years[kExt1]), kit2 = median(years[kKit2]), lh = median(years[kLotHouse]);
  const bool extOk = ext1 >= 0.5 && ext1 <= 2.0 && kit2 >= 0.5 && kit2 <= 2.0;
  const bool lotOk = lh >= 5.0 && lh <= 15.0;
  std::printf("TARGETS: extension 0.5-2 years (ext1 %.2f, kit2 %.2f) %s; lot + starter house 5-15 years (%.2f) %s\n", ext1,
              kit2, extOk ? "MET" : "MISSED", lh, lotOk ? "MET" : "MISSED");
  return extOk && lotOk;
}

// ---------------------------------------------------------------- pacing between beats (QA-05)

// Where a life's longest quiet stretch fell.
enum { kQuietInfancy, kQuietSchool, kQuietWork, kQuietNoJob, kQuietRetired, kQuietCauseCount };
const char* const kQuietCauseNames[kQuietCauseCount] = {"infancy (0-5)", "school", "work", "adult, no job",
                                                        "elder, no job"};

struct PaceResult {
  double lifeMinutes = 0.0;
  int beats = 0, lifeEvents = 0, quietCards = 0, oddJobs = 0, beatCards = 0;
  double longest = 0.0, longestWithEvents = 0.0; // real minutes
  double longestFromAge = 0.0, longestToAge = 0.0;
  int longestCause = kQuietInfancy;
  std::vector<double> gaps; // every gap between gameplay beats, real minutes
};

// Puts one life's beats on a real-time line at `secPerSimDay` (the Standard
// preset), each played day timed by ihg::dayPace, dealing beat cards and
// quiet-season cards the way UIHGameplaySubsystem does.
PaceResult paceLife(const PaceLog& p, const ihg::GameplayConfig& cfg, const ihg::BeatBook& book, double secPerSimDay,
                    double deathAge, ihg::PlayStyle style) {
  PaceResult out;
  const ihg::SeasonClock clock(cfg.clock);
  const ihg::PacingConfig pace = ihg::paceFor(cfg.pacing, secPerSimDay, cfg.clock.simDaysPerPlayedDay);
  const bool brief = ihg::briefCards(cfg.pacing, secPerSimDay);
  const double secPerNormalHour = clock.realSecondsPerPlayedHour(secPerSimDay) * pace.normalScale;
  const double perSeason = double(cfg.clock.simDaysPerPlayedDay);
  const double lifeDays = deathAge * 364.0;
  const int64_t seasons = int64_t(lifeDays / perSeason) + 1;
  const double lastHour = (lifeDays - double(seasons - 1) * perSeason) * 24.0 / perSeason;
  const ihg::LifeModel model;

  struct Point { double t; int64_t season; bool event; };
  std::vector<Point> pts;
  pts.push_back({0.0, 0, false}); // birth
  std::vector<BeatEvt> beats = p.beats;
  std::stable_sort(beats.begin(), beats.end(), [](const BeatEvt& a, const BeatEvt& b) {
    return a.season != b.season ? a.season < b.season : a.hour < b.hour;
  });
  ihg::BeatHistory history;
  std::string lastDeck;
  int lastLevel = 1;
  int64_t lastBeatDay = 0; // birth
  SeasonRec rec;
  double t = 0.0;
  size_t bi = 0;
  for (int64_t s = 0; s < seasons; ++s) {
    if (size_t(s) < p.seasons.size() && p.seasons[size_t(s)].set) rec = p.seasons[size_t(s)];
    else {
      const bool keep = rec.set;
      rec = SeasonRec();
      rec.set = keep;
      rec.stage = model.stageAt((double(s) + 0.5) / clock.playedDaysPerYear());
    }
    const double age = double(s) / clock.playedDaysPerYear();
    const ihg::Obligation ob = ihg::obligationFor(cfg, rec.stage, rec.school, rec.work);
    const bool hasOb = ob.kind != ihg::ObligationKind::None;
    const ihg::DayPace day = ihg::dayPace(cfg, pace, secPerNormalHour, rec.stage, ob, style);
    const double endHour = s == seasons - 1 ? lastHour : 24.0;
    // This day's beats: recorded ones, plus the school/work day's stance picker and beat card.
    std::vector<BeatEvt> today;
    while (bi < beats.size() && beats[bi].season < s) ++bi;
    for (size_t k = bi; k < beats.size() && beats[k].season == s; ++k) today.push_back(beats[k]);
    if (hasOb) {
      lastDeck = rec.deck;
      lastLevel = rec.level;
      double start = ob.startClock - cfg.clock.dawnHour;
      if (start < 0) start += 24.0;
      today.push_back({s, start, BeatKind::Stance});
      if (!rec.skip && !(brief && pace.brief.skipBeats)) {
        ihg::BeatAsk ask;
        ask.deck = rec.deck;
        ask.stage = rec.stage;
        ask.careerLevel = rec.level;
        ask.lifeNumber = p.lifeNumber;
        ask.personSeed = p.seed;
        ask.playedDay = s;
        if (const ihg::BeatCard* c = ihg::dealBeat(book, ask, history, cfg.career.beatNoRepeatPlayedDays)) {
          history.add(c->id, s);
          today.push_back({s, start + ob.hours() * 0.45, BeatKind::BeatCard});
        }
      }
    }
    std::stable_sort(today.begin(), today.end(), [](const BeatEvt& a, const BeatEvt& b) { return a.hour < b.hour; });
    double quietHour = pace.quiet.atHour - cfg.clock.dawnHour;
    if (quietHour < 0) quietHour += 24.0;
    bool quietTried = hasOb || (brief && pace.brief.skipBeats);
    double cards = s > 0 ? pace.dawnCardSeconds : 0.0; // QA-28: no dawn card for the birth season
    auto place = [&](double hour, BeatKind k) {
      const double at = t + cards + day.secondsAt(hour);
      const bool event = k == BeatKind::LifeEvent;
      pts.push_back({at, s, event});
      if (event) { ++out.lifeEvents; return; }
      ++out.beats;
      lastBeatDay = s;
      if (k == BeatKind::Milestone) cards += pace.milestoneSeconds;
      if (k == BeatKind::BeatCard || k == BeatKind::Quiet) { cards += pace.beatSeconds; ++out.beatCards; }
      if (k == BeatKind::Quiet) ++out.quietCards;
    };
    auto tryQuiet = [&]() {
      quietTried = true;
      ihg::QuietAsk when;
      when.ageYears = age;
      when.obligation = hasOb;
      when.playedDay = s;
      when.lastBeatPlayedDay = lastBeatDay;
      ihg::BeatAsk ask;
      ask.stage = rec.stage;
      ask.careerLevel = lastLevel;
      ask.lifeNumber = p.lifeNumber;
      ask.personSeed = p.seed;
      const ihg::QuietDeal d =
          ihg::dealQuietBeat(book, pace.quiet, when, ask, lastDeck, history, cfg.career.beatNoRepeatPlayedDays);
      if (d.card) {
        history.add(d.card->id, s);
        if (d.oddJob) ++out.oddJobs;
        place(quietHour, BeatKind::Quiet);
      }
    };
    for (const BeatEvt& e : today) {
      if (e.hour > endHour) break;
      if (!quietTried && e.hour > quietHour) tryQuiet();
      place(e.hour, e.kind);
    }
    if (!quietTried && quietHour <= endHour) tryQuiet();
    t += cards + day.secondsAt(endHour);
  }
  pts.push_back({t, seasons - 1, false}); // the last day (deathbed)
  ++out.beats;
  out.lifeMinutes = t / 60.0;
  std::stable_sort(pts.begin(), pts.end(), [](const Point& a, const Point& b) { return a.t < b.t; });
  double prev = 0.0, prevAll = 0.0;
  int64_t prevSeason = 0;
  for (const Point& q : pts) {
    const double gapAll = (q.t - prevAll) / 60.0;
    out.longestWithEvents = std::max(out.longestWithEvents, gapAll);
    prevAll = q.t;
    if (q.event) continue;
    const double gap = (q.t - prev) / 60.0;
    if (q.t > 0.0) out.gaps.push_back(gap);
    if (gap > out.longest) {
      out.longest = gap;
      out.longestFromAge = double(prevSeason) / clock.playedDaysPerYear();
      out.longestToAge = double(q.season) / clock.playedDaysPerYear();
      const int64_t mid = (prevSeason + q.season) / 2;
      SeasonRec r;
      for (int64_t k = mid; k >= 0; --k)
        if (size_t(k) < p.seasons.size() && p.seasons[size_t(k)].set) { r = p.seasons[size_t(k)]; break; }
      const double midAge = double(mid) / clock.playedDaysPerYear();
      out.longestCause = midAge < model.schoolFrom ? kQuietInfancy
                         : r.school                ? kQuietSchool
                         : r.work                  ? kQuietWork
                         : r.stage == ihg::Stage::Elder ? kQuietRetired
                                                        : kQuietNoJob;
    }
    prev = q.t;
    prevSeason = q.season;
  }
  return out;
}

// Buy mode (GPL-07 with Build's BLD-12): every furniture piece in weeks of a
// mid-career take-home wage W (ages 35 and 45, employed), against the agreed
// tiers: everyday 0.5-1.5 W, household 2-4, big-ticket 5-10, heirloom 25-50.
// The check is the band they all fall in, 0.25-60 W, plus a furnished bedroom
// costing no more than the room it goes in.
bool printBuyCatalog(const std::vector<LifeLog>& lives, const Prices& pr) {
  std::vector<double> take;
  for (const LifeLog& l : lives)
    for (int i = 1; i <= 2; ++i)
      if (l.econ[i].taken && l.econ[i].takeHome > 0) take.push_back(l.econ[i].takeHome);
  const double W = median(take);
  std::printf("\nBuy mode (BLD-12): %d furniture pieces in weeks of a mid-career take-home wage (W = %.1f/wk, %d samples)\n",
              int(pr.furniture.size()), W, int(take.size()));
  if (W <= 0) {
    std::printf("BUY: no mid-career wage sample\n");
    return false;
  }
  bool ok = true;
  int col = 0;
  for (const auto& f : pr.furniture) {
    const double weeks = double(f.second) / W;
    const char* tier = weeks < 1.75 ? "everyday" : weeks < 4.5 ? "household" : weeks < 17.5 ? "big" : "heirloom";
    const bool in = weeks >= 0.25 && weeks <= 60.0;
    if (!in) ok = false;
    std::printf("  %-18s %5d %5.1f W %-9s%s", f.first.c_str(), f.second, weeks, tier, in ? "" : " OUT");
    if (++col % 3 == 0) std::printf("\n");
  }
  if (col % 3) std::printf("\n");
  const bool bedOk = pr.bedroom > 0 && pr.bedroom <= pr.roomCost;
  std::printf("BUY: furnished bedroom %d vs room %d (%s); every piece within 0.25-60 W %s\n", pr.bedroom, pr.roomCost,
              bedOk ? "ok" : "TOO DEAR", ok ? "MET" : "MISSED");
  return ok && bedOk;
}

} // namespace

int main(int argc, char** argv) {
  uint64_t seedFrom = 1, seedTo = 4;
  int lives = 3;
  std::vector<Style> styles{Style::Lean, Style::Diligent, Style::Slacker, Style::Daredevil};
  bool quiet = false, check = false, economy = false, pacingReport = false;
  std::string narrativeDir =
#ifdef IHG_NARRATIVE_DIR
      IHG_NARRATIVE_DIR;
#else
      "Data/Narrative";
#endif
  std::string buildDir =
#ifdef IHG_BUILD_DATA_DIR
      IHG_BUILD_DATA_DIR;
#else
      "Data/Build";
#endif
  ih::SimConfig simCfg;
  ihg::GameplayConfig cfg = ihg::defaultGameplayConfig();
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    const bool more = i + 1 < argc;
    if (a == "--seeds" && more) {
      const std::string v = argv[++i];
      if (!parseSeeds(v, seedFrom, seedTo)) {
        std::fprintf(stderr, "bad --seeds %s (want N or A-B, A <= B, at most %llu seeds)\n", v.c_str(),
                     (unsigned long long)kMaxSeedSpan);
        return 2;
      }
    } else if (a == "--lives" && more) {
      if (!parseLives(argv[++i], lives)) {
        std::fprintf(stderr, "bad --lives %s (want 1..%lld)\n", argv[i], kMaxLives);
        return 2;
      }
    }
    else if (a == "--style" && more) {
      const std::string v = argv[++i];
      if (v == "lean") styles = {Style::Lean};
      else if (v == "diligent") styles = {Style::Diligent};
      else if (v == "slacker") styles = {Style::Slacker};
      else if (v == "daredevil") styles = {Style::Daredevil};
      else if (v != "all") { std::fprintf(stderr, "unknown style %s\n", v.c_str()); return 2; }
    } else if (a == "--config" && more) {
      std::string text, err;
      if (!readFile(argv[++i], text) || !ihg::applyGameplayJson(text, cfg, err)) {
        std::fprintf(stderr, "config: %s\n", err.empty() ? "can't read file" : err.c_str());
        return 2;
      }
    } else if (a == "--sim-config" && more) {
      std::string text, err;
      if (!readFile(argv[++i], text) || !ih::applyConfigJson(text, simCfg, err)) {
        std::fprintf(stderr, "sim config: %s\n", err.empty() ? "can't read file" : err.c_str());
        return 2;
      }
    } else if (a == "--build-data" && more) buildDir = argv[++i];
    else if (a == "--economy") economy = true;
    else if (a == "--pacing-report") pacingReport = true;
    else if (a == "--narrative" && more) narrativeDir = argv[++i];
    else if (a == "--quiet") quiet = true;
    else if (a == "--check") check = true;
    else {
      std::fprintf(stderr, "usage: %s [--seeds A-B] [--lives N] [--style lean|diligent|slacker|daredevil|all] [--config F] [--quiet] [--check] [--economy] [--build-data DIR] [--sim-config F] [--pacing-report] [--narrative DIR]\n", argv[0]);
      return 2;
    }
  }
  if (seedTo < seedFrom || lives < 1) { std::fprintf(stderr, "bad --seeds or --lives\n"); return 2; }
  const std::string bad = ihg::validate(cfg);
  if (!bad.empty()) { std::fprintf(stderr, "invalid gameplay config: %s\n", bad.c_str()); return 2; }

  Prices prices;
  if (economy) {
    std::string err;
    if (!loadPrices(buildDir, prices, err)) { std::fprintf(stderr, "economy: %s\n", err.c_str()); return 2; }
  }
  std::vector<LifeLog> econLives;
  // --pacing-report: Narrative's data as the game loads it (IHSimSubsystem), and the beat cards.
  ih::NarrativeSources narrative;
  ihg::BeatBook book;
  if (pacingReport) {
    const std::string d = narrativeDir + "/";
    std::string text, err;
    if (!readFile((d + "legacy_templates.json").c_str(), narrative.legacyTemplates) ||
        !readFile((d + "gossip.json").c_str(), narrative.gossip) ||
        !readFile((d + "beats.json").c_str(), text)) {
      std::fprintf(stderr, "pacing: can't read Narrative's data in %s\n", narrativeDir.c_str());
      return 2;
    }
    readFile((d + "life_events.json").c_str(), narrative.lifeEvents);
    readFile((d + "achievements.json").c_str(), narrative.achievements);
    readFile((d + "town.json").c_str(), narrative.town);
    if (!ihg::parseBeatBook(text, book, err)) { std::fprintf(stderr, "pacing: beats.json: %s\n", err.c_str()); return 2; }
  }
  const ih::NarrativeSources* nar = pacingReport ? &narrative : nullptr;
  const double standardSec = ih::realSecondsPerSimDay(simCfg, "Standard");
  struct PaceTotals { std::vector<PaceResult> lean, skip; };
  std::vector<PaceTotals> paceTotals(styles.size());
  const auto& presets = simCfg.pacing.presets;
  const ihg::LifeModel model;
  std::printf("IT'S HISTORY gameplay x sim run - a game by Apoth/TP\n");
  std::printf("Seeds %llu-%llu, %d lives each. One played day = one year of life (%d sim days); Normal day at Standard %.1f min.\n\n",
              (unsigned long long)seedFrom, (unsigned long long)seedTo, lives, cfg.clock.simDaysPerPlayedDay,
              ihg::normalDayMinutes(ihg::paceFor(cfg.pacing, 18.0 * 3600.0 / (80.0 * 364.0), cfg.clock.simDaysPerPlayedDay),
                                    18.0 * 3600.0 / (80.0 * 364.0), cfg.clock.simDaysPerPlayedDay));

  bool ok = true;
  // Every omen kind the sim can roll has a gameplay case (Omens.h).
  for (const ih::OmenDef& d : simCfg.rebirthChoice.omenPool)
    if (!ihg::isKnownOmenKind(d.kind)) {
      std::printf("%s omen %s: kind %s has no omenProgress case\n", check ? "FAIL" : "NOTE", d.id.c_str(), d.kind.c_str());
      if (check) ok = false;
    }
  std::vector<Totals> totals(styles.size());
  // GPL-10: per omen id, lives dealt and lives where it hinted (Faint or Strong) before the sim met it.
  std::map<std::string, std::pair<int, int>> hinted;
  for (size_t si = 0; si < styles.size(); ++si) {
    const Style style = styles[si];
    Totals& t = totals[si];
    t.hours.assign(presets.size(), 0.0);
    for (uint64_t seed = seedFrom; seed <= seedTo; ++seed) {
      const RunResult r = play(simCfg, cfg, seed, style, lives, nar);
      if (check) {
        const RunResult again = play(simCfg, cfg, seed, style, lives, nar);
        if (again.hash != r.hash) {
          std::printf("FAIL determinism: seed %llu style %s hash %016llx vs %016llx\n", (unsigned long long)seed,
                      toString(style), (unsigned long long)r.hash, (unsigned long long)again.hash);
          ok = false;
        }
      }
      if (!quiet) std::printf("seed %llu, %s - State hash %016llx\n", (unsigned long long)seed, toString(style),
                              (unsigned long long)r.hash);
      int n = 0;
      for (const LifeLog& l : r.lives) {
        ++n;
        ++t.lives;
        t.years += l.deathAge;
        if (l.schoolSeasons > 0) ++t.schoolLives;
        if (l.workSeasons > 0) ++t.workLives;
        if (l.deathAge >= double(simCfg.population.adultAge)) ++t.adultLives;
        t.jobAsks += l.jobAsks;
        t.jobHires += l.jobHires;
        if (l.firstJobAge >= 0.0) t.firstJobAge += l.firstJobAge;
        t.promotions += l.maxLevel > 1 ? l.maxLevel - 1 : 0;
        t.leversLost += l.leversLost;
        t.daresAsked += l.daresAsked;
        t.daresTaken += l.daresTaken;
        t.signs += l.signs;
        t.signsMet += l.signsMet;
        t.signMismatches += l.signMismatches;
        for (size_t i = 0; i < l.signIds.size(); ++i) {
          auto& h = hinted[l.signIds[i]];
          ++h.first;
          if (l.unmetPeak[i] >= uint8_t(ihg::SignBand::Faint)) ++h.second;
        }
        if (l.diedOfDare) {
          ++t.dareDeaths;
          if (!l.place.empty()) ++t.accidentDareDeaths;
        }
        if (pacingReport && size_t(n - 1) < r.pace.size()) {
          const PaceLog& pl = r.pace[size_t(n - 1)];
          paceTotals[si].lean.push_back(paceLife(pl, cfg, book, standardSec, l.deathAge, ihg::PlayStyle::LeanBack));
          paceTotals[si].skip.push_back(paceLife(pl, cfg, book, standardSec, l.deathAge, ihg::PlayStyle::Skipper));
        }
        if (quiet) continue;
        if (pacingReport && !paceTotals[si].lean.empty()) {
          const PaceResult& pr = paceTotals[si].lean.back();
          std::printf("  life %d pacing (Standard, lean-back): %d beats (%d beat cards, %d quiet, %d odd jobs) in %.0f min, longest quiet %.1f min from age %.1f to %.1f (%s); + %d life events: %.1f min\n",
                      n, pr.beats, pr.beatCards, pr.quietCards, pr.oddJobs, pr.lifeMinutes, pr.longest, pr.longestFromAge,
                      pr.longestToAge, kQuietCauseNames[pr.longestCause], pr.lifeEvents, pr.longestWithEvents);
        }
        std::printf("  life %d: died at %.1f (%s%s%s)\n", n, l.deathAge, l.cause.empty() ? "?" : l.cause.c_str(),
                    l.place.empty() ? "" : ", place ", l.place.c_str());
        if (l.schoolSeasons)
          std::printf("    school %d played days, avg %.2f, grades A%d B%d C%d D%d F%d (education effort -> sim)\n",
                      l.schoolSeasons, l.schoolPerf / l.schoolSeasons, l.grades[0], l.grades[1], l.grades[2],
                      l.grades[3], l.grades[4]);
        if (l.workSeasons)
          std::printf("    work %d played days from age %.1f, avg %.2f -> sim career level %d (top %d, %d moves)\n",
                      l.workSeasons, l.firstJobAge, l.workPerf / l.workSeasons, l.lastLevel, l.maxLevel, l.levelChanges);
        if (l.jobAsks) std::printf("    asked the sim for work %d times, hired %d\n", l.jobAsks, l.jobHires);
        std::printf("    health score %.0f -> lifestyle %.2f; dares %d asked, %d rolled by the sim, %d refused\n",
                    l.healthScore, l.lifestyle, l.daresAsked, l.daresTaken, l.daresRefused);
        std::printf("    signs %d (%d met, %d read in the Almanac), band changes in %d played days\n", l.signs, l.signsMet,
                    l.signsRead, l.bandChanges);
        std::printf("    real hours (lean-back / skipper):");
        for (size_t p = 0; p < presets.size(); ++p) {
          const double sec = ih::realSecondsPerSimDay(simCfg, presets[p].name);
          const auto lean = ihg::estimateLife(cfg, model, sec, l.deathAge, ihg::PlayStyle::LeanBack);
          const auto skip = ihg::estimateLife(cfg, model, sec, l.deathAge, ihg::PlayStyle::Skipper);
          std::printf("  %s %s/%s", presets[p].name.c_str(), hoursText(lean.realHours).c_str(),
                      hoursText(skip.realHours).c_str());
        }
        std::printf("\n");
        if (economy) printEconomyLife(l, prices);
      }
      if (economy) {
        econLives.insert(econLives.end(), r.lives.begin(), r.lives.end());
        std::vector<double> years[kItemCount];
        const int n = midCareerYears(r.lives, prices, years);
        std::printf("  economy seed %llu, %s: mid-career years of saving (%d samples):", (unsigned long long)seed,
                    toString(style), n);
        for (int k = 0; k < kItemCount; ++k) std::printf("  %s %.2f", kItemShort[k], median(years[k]));
        std::printf("\n");
      }
      for (const LifeLog& l : r.lives)
        for (size_t p = 0; p < presets.size(); ++p)
          t.hours[p] += ihg::estimateLife(cfg, model, ih::realSecondsPerSimDay(simCfg, presets[p].name), l.deathAge,
                                          ihg::PlayStyle::LeanBack).realHours;
    }
    if (!quiet) std::printf("\n");
  }

  std::printf("Summary (mean per life; hours = lean-back real hours for that life's actual length)\n");
  std::printf("%-9s %6s %8s", "style", "lives", "age");
  for (const auto& p : presets) std::printf(" %10s", p.name.c_str());
  std::printf("  worked  promotions  dares(rolled/asked, deaths)  signs(met/dealt)\n");
  for (size_t si = 0; si < styles.size(); ++si) {
    const Totals& t = totals[si];
    const double n = t.lives > 0 ? double(t.lives) : 1.0;
    std::printf("%-9s %6d %8.1f", toString(styles[si]), t.lives, t.years / n);
    for (double h : t.hours) std::printf(" %10s", hoursText(h / n).c_str());
    std::printf("  %3d/%-3d %10d  %d/%d, %d  %d/%d\n", t.workLives, t.lives, t.promotions, t.daresTaken, t.daresAsked,
                t.dareDeaths, t.signsMet, t.signs);
  }
  std::printf("Looking for work (GPL-12): lives that ever worked, of lives that reached %d; applyForJob hired/asked; mean age at first job\n",
              simCfg.population.adultAge);
  for (size_t si = 0; si < styles.size(); ++si) {
    const Totals& t = totals[si];
    std::printf("  %-9s worked %d/%d adult lives (%.0f%%), hired %d/%d asks, first job at %.1f\n", toString(styles[si]),
                t.workLives, t.adultLives, t.adultLives ? 100.0 * t.workLives / t.adultLives : 0.0, t.jobHires,
                t.jobAsks, t.workLives ? t.firstJobAge / t.workLives : 0.0);
  }
  std::printf("Reference %.0f-year life (lean-back / skipper):", simCfg.pacing.referenceLifeYears);
  for (const auto& p : presets) {
    const double sec = ih::realSecondsPerSimDay(simCfg, p.name);
    const double yrs = simCfg.pacing.referenceLifeYears;
    std::printf("  %s %s/%s%s", p.name.c_str(),
                hoursText(ihg::estimateLife(cfg, model, sec, yrs, ihg::PlayStyle::LeanBack).realHours).c_str(),
                hoursText(ihg::estimateLife(cfg, model, sec, yrs, ihg::PlayStyle::Skipper).realHours).c_str(),
                ihg::briefCards(cfg.pacing, sec) ? " (brief cards)" : "");
  }
  std::printf("\n");
  std::printf("Signs that hinted (Faint or Strong) before the sim met them, lives hinted/dealt:");
  for (const auto& h : hinted) std::printf("  %s %d/%d", h.first.c_str(), h.second.second, h.second.first);
  std::printf("\n");
  bool econOk = true;
  if (economy) {
    econOk = printEconomySummary(econLives, prices);
    if (!printBuyCatalog(econLives, prices)) econOk = false;
  }
  if (pacingReport) {
    std::printf("\nPacing between beats (QA-05) at Standard (%.0f h per %.0f-year life), real minutes. Beats: milestones, chapter cards,\n"
                "stance pickers, beat cards (school, work, quiet season), Sign bands, dares. Life events: the sim's, not shown in the game yet.\n",
                ih::realSecondsPerSimDay(simCfg, "Standard") * simCfg.pacing.referenceLifeYears * 364.0 / 3600.0,
                simCfg.pacing.referenceLifeYears);
    std::printf("(gap med: median gap between beats; quiet%%: share of play time inside stretches over pacing.quiet.targetMinutes\n"
                " (%.0f); longest: the median life's longest quiet stretch, max: the worst life's; skip: takes every Skip ahead)\n",
                cfg.pacing.quiet.targetMinutes);
    std::printf("%-9s %5s %8s %8s %7s %9s %9s %9s %9s %11s %11s   longest stretch was in\n", "style", "lives", "beats/h",
                "gap med", "quiet%", "longest", "max", "skip med", "skip max", "+events med", "+events max");
    for (size_t si = 0; si < styles.size(); ++si) {
      const PaceTotals& pt = paceTotals[si];
      std::vector<double> longest, longestSkip, longestEv, gaps;
      double beats = 0, minutes = 0;
      int cause[kQuietCauseCount] = {};
      for (const PaceResult& r : pt.lean) {
        longest.push_back(r.longest);
        longestEv.push_back(r.longestWithEvents);
        gaps.insert(gaps.end(), r.gaps.begin(), r.gaps.end());
        beats += r.beats;
        minutes += r.lifeMinutes;
        ++cause[r.longestCause];
      }
      for (const PaceResult& r : pt.skip) longestSkip.push_back(r.longest);
      const double maxOf = longest.empty() ? 0.0 : *std::max_element(longest.begin(), longest.end());
      double total = 0.0, over = 0.0;
      for (double g : gaps) {
        total += g;
        if (g > cfg.pacing.quiet.targetMinutes) over += g;
      }
      const double typical = total > 0 ? 100.0 * over / total : 0.0;
      std::printf("%-9s %5d %8.1f %8.1f %6.1f%% %9.1f %9.1f %9.1f %9.1f %11.1f %11.1f  ", toString(styles[si]), int(pt.lean.size()),
                  minutes > 0 ? beats / (minutes / 60.0) : 0.0, median(gaps), typical, median(longest), maxOf, median(longestSkip),
                  longestSkip.empty() ? 0.0 : *std::max_element(longestSkip.begin(), longestSkip.end()), median(longestEv),
                  longestEv.empty() ? 0.0 : *std::max_element(longestEv.begin(), longestEv.end()));
      for (int c = 0; c < kQuietCauseCount; ++c)
        if (cause[c]) std::printf(" %s %d", kQuietCauseNames[c], cause[c]);
      std::printf("\n");
      if (check && styles[si] == Style::Lean && maxOf > cfg.pacing.quiet.targetMinutes) {
        std::printf("FAIL lean: longest quiet stretch %.1f real min at Standard > pacing.quiet.targetMinutes %.1f\n", maxOf,
                    cfg.pacing.quiet.targetMinutes);
        ok = false;
      }
    }
  }

  if (check && economy && !econOk) {
    std::printf("FAIL economy: a savings target or the buy-catalog band was missed\n");
    ok = false;
  }
  if (check) {
    // Gameplay tells the "every sign has come to pass" fact by its text (Beats.cpp
    // factEventName, until Sim gives it a kind or flag): the copy must match the sim's.
    if (ihg::factEventName("Omen", ih::kAllOmensMetFactText) != "Fact.Omen.All" ||
        ihg::factEventName("Omen", "A sign came to pass: x") != "Fact.Omen") {
      std::printf("FAIL factEventName no longer matches ih::kAllOmensMetFactText\n");
      ok = false;
    }
    for (size_t si = 0; si < styles.size(); ++si) {
      const Totals& t = totals[si];
      if (t.leversLost) { std::printf("FAIL %s: the sim didn't keep a lever %d times\n", toString(styles[si]), t.leversLost); ok = false; }
      if (t.schoolLives == 0) { std::printf("FAIL %s: no life had a school season\n", toString(styles[si])); ok = false; }
      if ((styles[si] == Style::Lean || styles[si] == Style::Diligent) && t.workLives > 0 && t.promotions == 0) {
        std::printf("FAIL %s: worked but the sim never promoted\n", toString(styles[si]));
        ok = false;
      }
      // GPL-12: the player asks for work (applyForJob, SIM-23), so every style
      // but the slacker (who rarely asks) must hold a job in some life.
      if (t.workLives == 0) {
        // A sample where every life of this style ended before adulthood says nothing about hiring.
        const bool must = styles[si] != Style::Slacker && t.adultLives > 0;
        if (t.adultLives == 0)
          std::printf("NOTE %s: no life reached adulthood in this sample (hiring not checked)\n", toString(styles[si]));
        else
          std::printf("%s %s: nobody was hired in this sample\n", must ? "FAIL" : "NOTE", toString(styles[si]));
        if (must) ok = false;
      }
      if (t.accidentDareDeaths != t.dareDeaths) { std::printf("FAIL %s: a dare death has no place\n", toString(styles[si])); ok = false; }
      if (t.signMismatches) {
        std::printf("FAIL %s: the sim met a Sign the counts don't show %d times\n", toString(styles[si]), t.signMismatches);
        ok = false;
      }
      if (styles[si] == Style::Daredevil && t.daresTaken == 0) { std::printf("FAIL daredevil: no dare reached the sim\n"); ok = false; }
    }
    std::printf(ok ? "CHECK PASSED\n" : "CHECK FAILED\n");
  }
  return ok ? 0 : 1;
}
