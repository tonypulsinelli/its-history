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
// hours that life would take at each of the sim's pace presets.
//
//   its_history_gameplay_simrun [--seeds A-B] [--lives N] [--style lean|diligent|slacker|daredevil|all]
//                               [--config Data/Gameplay/gameplay.json] [--quiet] [--check]
//
// --check: exits non-zero unless the run is deterministic (each seed and style
// played twice gives the same State hash) and the wiring shows up: the sim keeps
// every lever it is given (read back from the Person), every style has school
// seasons, a lean or diligent worker gets promoted by the sim, the daredevil's
// dares reach the sim, and every dare death carries its place. Signs (GPL-05):
// every omen kind in the sim's pool has a gameplay case, and an omen the sim
// marks met reads as met from the counts too (for kinds that never go back).
#include "ItsHistory/Simulation.h"
#include "ItsHistoryGameplay/Gameplay.h"
#include "ItsHistoryGameplay/SimSigns.h"
#include "Policies.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

// lean: Autopilot's defaults (head down, Okay mood, no habits, no dares).
// diligent: shines in a good mood, exercises and eats well.
// slacker: coasts and skips in a low mood, smokes and drinks.
// daredevil: plays like lean but takes a Reckless or Deadly dare now and then.
enum class Style : uint8_t { Lean, Diligent, Slacker, Daredevil };
const char* toString(Style s) {
  return s == Style::Lean ? "lean" : s == Style::Diligent ? "diligent" : s == Style::Slacker ? "slacker" : "daredevil";
}

struct LifeLog {
  ih::PersonId person = ih::kNone;
  int seasons = 0;
  int schoolSeasons = 0, workSeasons = 0;
  double schoolPerf = 0.0, workPerf = 0.0;
  int grades[5] = {0, 0, 0, 0, 0}; // A B C D F
  int maxLevel = 0, lastLevel = 0, levelChanges = 0;
  int daresAsked = 0, daresTaken = 0, daresRefused = 0;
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
};

// The scripted player: the family policy's social life, plus the gameplay
// layer's seasonal levers.
class GameplayAgent : public ih::FamilyPolicy {
public:
  GameplayAgent(const ihg::GameplayConfig& cfg, Style style) : cfg_(cfg), style_(style) {}

  void onDay(ih::PlayerApi& api) override {
    ih::World& w = api.world();
    const ih::Person& me = api.self();
    if (me.id != log.person) {
      // A same-day rebirth (a causal loop) skips play()'s read: keep the old log.
      if (log.person != ih::kNone) finished.push_back(log);
      log = LifeLog();
      log.person = me.id;
      health_ = ihg::HealthState();
      lastSeason_ = -1;
    }
    const int64_t perSeason = cfg_.clock.simDaysPerPlayedDay;
    const int64_t season = int64_t(w.today - me.birthDay) / perSeason;
    if (season == lastSeason_) return;
    lastSeason_ = season;
    endSeason(api, season);
  }

  LifeLog log;
  std::vector<LifeLog> finished;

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
  void endSeason(ih::PlayerApi& api, int64_t season) {
    ih::World& w = api.world();
    const ih::PersonId meId = api.self().id;
    const double age = w.person(meId).ageYears(w.today);
    const uint64_t seed = w.person(meId).seed;
    ++log.seasons;

    // Habits by style; setHabit refuses until the habit's minimum age.
    if (style_ == Style::Diligent) {
      ihg::setHabit(cfg_, health_, "exercise", true, age);
      ihg::setHabit(cfg_, health_, "eat_well", true, age);
    } else if (style_ == Style::Slacker) {
      ihg::setHabit(cfg_, health_, "smoking", true, age);
      ihg::setHabit(cfg_, health_, "heavy_drinking", true, age);
    }

    // School or work this season (the sim decides enrolment and hiring).
    // Same rule as UIHGameplaySubsystem: the sim teaches everyone of school age
    // while the school is open (pupils have no workplace); the rest with a
    // workplace are employed.
    const ih::BuildingId place = w.person(meId).workplace;
    const auto& pop = w.cfg.population;
    const bool schoolOpen = w.school != ih::kNone && w.building(w.school).open;
    const bool pupil = schoolOpen && age >= double(pop.schoolStartAge) && age < double(pop.schoolEndAge);
    const bool employed = place != ih::kNone && !pupil;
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
    // The daredevil takes a risky dare now and then; the sim rolls it.
    if (style_ == Style::Daredevil) tryDare(api, age, seed, season);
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
    const bool died = api.takeRisk(d.label, d.danger, d.place);
    // takeRisk may create a person: no Person& is held across it.
    if (died) log.diedOfDare = true;
    if (died || api.riskCooldownDaysLeft() > before) ++log.daresTaken;
    else ++log.daresRefused;
  }

  const ihg::GameplayConfig& cfg_;
  Style style_;
  ihg::HealthState health_;
  int64_t lastSeason_ = -1;
};

struct Totals {
  int lives = 0, schoolLives = 0, workLives = 0, promotions = 0, leversLost = 0;
  int daresAsked = 0, daresTaken = 0, dareDeaths = 0, accidentDareDeaths = 0;
  int signs = 0, signsMet = 0, signMismatches = 0;
  double years = 0.0;
  std::vector<double> hours; // per preset, lean-back
};

struct RunResult {
  uint64_t hash = 0;
  std::vector<LifeLog> lives;
};

RunResult play(const ih::SimConfig& simCfg, const ihg::GameplayConfig& cfg, uint64_t seed, Style style, int lives) {
  RunResult out;
  GameplayAgent agent(cfg, style);
  ih::Simulation sim(simCfg, seed);
  sim.generateTown();
  ih::World& w = sim.world();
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

} // namespace

int main(int argc, char** argv) {
  uint64_t seedFrom = 1, seedTo = 4;
  int lives = 3;
  std::vector<Style> styles{Style::Lean, Style::Diligent, Style::Slacker, Style::Daredevil};
  bool quiet = false, check = false;
  ihg::GameplayConfig cfg = ihg::defaultGameplayConfig();
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    const bool more = i + 1 < argc;
    if (a == "--seeds" && more) {
      const std::string v = argv[++i];
      const size_t dash = v.find('-');
      seedFrom = std::strtoull(v.c_str(), nullptr, 10);
      seedTo = dash == std::string::npos ? seedFrom : std::strtoull(v.c_str() + dash + 1, nullptr, 10);
    } else if (a == "--lives" && more) lives = std::atoi(argv[++i]);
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
    } else if (a == "--quiet") quiet = true;
    else if (a == "--check") check = true;
    else {
      std::fprintf(stderr, "usage: %s [--seeds A-B] [--lives N] [--style lean|diligent|slacker|daredevil|all] [--config F] [--quiet] [--check]\n", argv[0]);
      return 2;
    }
  }
  if (seedTo < seedFrom || lives < 1) { std::fprintf(stderr, "bad --seeds or --lives\n"); return 2; }
  const std::string bad = ihg::validate(cfg);
  if (!bad.empty()) { std::fprintf(stderr, "invalid gameplay config: %s\n", bad.c_str()); return 2; }

  const ih::SimConfig simCfg;
  const auto& presets = simCfg.pacing.presets;
  const ihg::LifeModel model;
  std::printf("IT'S HISTORY gameplay x sim run - a game by Apoth/TP\n");
  std::printf("Seeds %llu-%llu, %d lives each. One played day = one season (%d sim days); normalScale %.2f.\n\n",
              (unsigned long long)seedFrom, (unsigned long long)seedTo, lives, cfg.clock.simDaysPerPlayedDay,
              cfg.pacing.normalScale);

  bool ok = true;
  // Every omen kind the sim can roll has a gameplay case (Omens.h).
  for (const ih::OmenDef& d : simCfg.rebirthChoice.omenPool)
    if (!ihg::isKnownOmenKind(d.kind)) {
      std::printf("%s omen %s: kind %s has no omenProgress case\n", check ? "FAIL" : "NOTE", d.id.c_str(), d.kind.c_str());
      if (check) ok = false;
    }
  std::vector<Totals> totals(styles.size());
  for (size_t si = 0; si < styles.size(); ++si) {
    const Style style = styles[si];
    Totals& t = totals[si];
    t.hours.assign(presets.size(), 0.0);
    for (uint64_t seed = seedFrom; seed <= seedTo; ++seed) {
      const RunResult r = play(simCfg, cfg, seed, style, lives);
      if (check) {
        const RunResult again = play(simCfg, cfg, seed, style, lives);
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
        t.promotions += l.maxLevel > 1 ? l.maxLevel - 1 : 0;
        t.leversLost += l.leversLost;
        t.daresAsked += l.daresAsked;
        t.daresTaken += l.daresTaken;
        t.signs += l.signs;
        t.signsMet += l.signsMet;
        t.signMismatches += l.signMismatches;
        if (l.diedOfDare) {
          ++t.dareDeaths;
          if (!l.place.empty()) ++t.accidentDareDeaths;
        }
        if (quiet) continue;
        std::printf("  life %d: died at %.1f (%s%s%s)\n", n, l.deathAge, l.cause.empty() ? "?" : l.cause.c_str(),
                    l.place.empty() ? "" : ", place ", l.place.c_str());
        if (l.schoolSeasons)
          std::printf("    school %d seasons, avg %.2f, grades A%d B%d C%d D%d F%d (education effort -> sim)\n",
                      l.schoolSeasons, l.schoolPerf / l.schoolSeasons, l.grades[0], l.grades[1], l.grades[2],
                      l.grades[3], l.grades[4]);
        if (l.workSeasons)
          std::printf("    work %d seasons, avg %.2f -> sim career level %d (top %d, %d moves)\n", l.workSeasons,
                      l.workPerf / l.workSeasons, l.lastLevel, l.maxLevel, l.levelChanges);
        std::printf("    health score %.0f -> lifestyle %.2f; dares %d asked, %d rolled by the sim, %d refused\n",
                    l.healthScore, l.lifestyle, l.daresAsked, l.daresTaken, l.daresRefused);
        std::printf("    signs %d (%d met, %d read in the Almanac), band changes in %d seasons\n", l.signs, l.signsMet,
                    l.signsRead, l.bandChanges);
        std::printf("    real hours (lean-back / skipper):");
        for (size_t p = 0; p < presets.size(); ++p) {
          const double sec = ih::realSecondsPerSimDay(simCfg, presets[p].name);
          const auto lean = ihg::estimateLife(cfg, model, sec, l.deathAge, ihg::PlayStyle::LeanBack);
          const auto skip = ihg::estimateLife(cfg, model, sec, l.deathAge, ihg::PlayStyle::Skipper);
          std::printf("  %s %.1f/%.1f", presets[p].name.c_str(), lean.realHours, skip.realHours);
        }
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
    for (double h : t.hours) std::printf(" %10.1f", h / n);
    std::printf("  %3d/%-3d %10d  %d/%d, %d  %d/%d\n", t.workLives, t.lives, t.promotions, t.daresTaken, t.daresAsked,
                t.dareDeaths, t.signsMet, t.signs);
  }
  std::printf("Reference 80-year life (lean-back):");
  for (const auto& p : presets)
    std::printf("  %s %.1f h", p.name.c_str(),
                ihg::estimateLife(cfg, model, ih::realSecondsPerSimDay(simCfg, p.name), simCfg.pacing.referenceLifeYears,
                                  ihg::PlayStyle::LeanBack).realHours);
  std::printf("\n");

  if (check) {
    for (size_t si = 0; si < styles.size(); ++si) {
      const Totals& t = totals[si];
      if (t.leversLost) { std::printf("FAIL %s: the sim didn't keep a lever %d times\n", toString(styles[si]), t.leversLost); ok = false; }
      if (t.schoolLives == 0) { std::printf("FAIL %s: no life had a school season\n", toString(styles[si])); ok = false; }
      if ((styles[si] == Style::Lean || styles[si] == Style::Diligent) && t.workLives > 0 && t.promotions == 0) {
        std::printf("FAIL %s: worked but the sim never promoted\n", toString(styles[si]));
        ok = false;
      }
      // Hiring is the sim's job market, not gameplay wiring: report, don't fail
      // (a small sample can miss every hire; SIM's player job-market card owns it).
      if (t.workLives == 0) std::printf("NOTE %s: nobody was hired in this sample\n", toString(styles[si]));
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
