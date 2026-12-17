// Headless runner: plays several lives with a scripted policy and prints a
// readable town history, so the simulation can be judged without graphics.
//
//   its_history_runner [--seed N] [--lives N] [--policy family|saboteur|ownfather|heir|mixed]
//                      [--config overrides.json] [--town-lots Data/Town/lots.json]
//                      [--dump-config] [--verbose]
#include "ItsHistory/Simulation.h"
#include "CharacterLikeness.h"
#include "Policies.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

using namespace ih;

namespace {

struct Options {
  uint64_t seed = 1;
  int lives = 4;
  std::string policy = "mixed";
  std::string configPath;
  std::string lotsPath; // Data/Town/lots.json: house addresses from the town plan
  bool dumpConfig = false;
  bool verbose = false;
  std::string narrativeDir; // Data/Narrative: load the text banks and life events
  bool narrativeReport = false;
  bool likeness = false; // plug Libs/Characters into World::likeness
  std::string pace; // a pacing preset: print how long each life takes in real time at it
};

bool parseArgs(int argc, char** argv, Options& o) {
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&](std::string& out) {
      if (i + 1 >= argc) return false;
      out = argv[++i];
      return true;
    };
    std::string v;
    if (a == "--seed" && next(v)) o.seed = std::strtoull(v.c_str(), nullptr, 10);
    else if (a == "--lives" && next(v)) o.lives = std::atoi(v.c_str());
    else if (a == "--policy" && next(v)) o.policy = v;
    else if (a == "--config" && next(v)) o.configPath = v;
    else if (a == "--town-lots" && next(v)) o.lotsPath = v;
    else if (a == "--dump-config") o.dumpConfig = true;
    else if (a == "--verbose") o.verbose = true;
    else if (a == "--narrative" && next(v)) o.narrativeDir = v;
    else if (a == "--narrative-report") o.narrativeReport = true;
    else if (a == "--likeness") o.likeness = true;
    else if (a == "--pace" && next(v)) o.pace = v;
    else {
      std::fprintf(stderr, "unknown argument: %s\n", a.c_str());
      return false;
    }
  }
  return true;
}

std::string indent(const std::string& s, const std::string& pad) {
  std::string out = pad;
  for (char c : s) {
    out += c;
    if (c == '\n') out += pad;
  }
  return out;
}

const char* stageName(const World& w, const Building& b) {
  return toString(b.stage(w.cfg.buildings.ruinBelow, w.cfg.buildings.emptyLotBelow));
}

void printLifeStart(Simulation& sim, int lifeNo) {
  World& w = sim.world();
  const Soul& s = w.soul(sim.playerSoul());
  const Person& me = w.person(s.current);
  std::printf("\n==================================================================\n");
  std::printf("LIFE %d: %s, born %s", lifeNo, me.fullName().c_str(), w.yearLabel().c_str());
  if (me.mother != kNone) std::printf(" to %s", w.nameOf(me.mother).c_str());
  if (me.father != kNone) std::printf(" and %s", w.nameOf(me.father).c_str());
  std::printf("\n");
  if (me.household != kNone && w.household(me.household).home != kNone) {
    const Building& home = w.building(w.household(me.household).home);
    std::printf("  Home: %s (%s)\n", home.name.c_str(), stageName(w, home));
  }
  if (lifeNo > 1) {
    if (s.lastBirthChosen) std::printf("  ** The omens of the last life were all met: you chose this birth. **\n");
    if (!s.lastCausalRule.empty())
      std::printf("  ** Causal loop \"%s\" (%d years after the last death). **\n", s.lastCausalRule.c_str(), s.lastGapYears);
    if (me.father != kNone && w.person(me.father).soul == s.id)
      std::printf("  Your father was %s. That was you.\n", w.nameOf(me.father).c_str());
  }
  std::printf("==================================================================\n");
}

void printEchoes(Simulation& sim) {
  World& w = sim.world();
  const Echoes e = sim.player().echoes();
  if (e.rememberers.empty() && e.headstones.empty() && e.records.empty() && e.homes.empty()) {
    std::printf("  Echoes of past lives: none. The town has forgotten you.\n");
    return;
  }
  std::printf("  Echoes of past lives found in this life:\n");
  int shown = 0;
  for (const auto& r : e.rememberers) {
    if (shown++ >= 6) {
      std::printf("    ...and %d more who remember\n", int(e.rememberers.size()) - 6);
      break;
    }
    std::printf("    %s remembers %s (%s, %s)\n", w.nameOf(r.who).c_str(), w.nameOf(r.remembers).c_str(),
                r.impression > 0.3 ? "fondly" : r.impression < -0.3 ? "bitterly" : "vaguely",
                r.hops == 0 ? "knew them" : r.hops == 1 ? "a parent's story" : "an old family story");
  }
  for (RecordId h : e.headstones) {
    const Record& r = w.records[size_t(h)];
    std::printf("    Headstone (condition %d%%):\n%s\n", int(r.condition), indent(r.text, "      | ").c_str());
  }
  for (BuildingId b : e.homes)
    std::printf("    Old home %s is %s%s\n", w.building(b).name.c_str(), stageName(w, w.building(b)),
                w.building(b).occupant != kNone ? (", the " + w.household(w.building(b).occupant).familyName +
                                                    " family lives there").c_str()
                                                : ", empty");
  int diaries = 0, archive = 0;
  for (RecordId r : e.records) (w.records[size_t(r)].kind == RecordKind::Diary ? diaries : archive)++;
  if (diaries + archive) std::printf("    Records: %d diary pages, %d archive entries\n", diaries, archive);
  if (!e.livingDescendants.empty()) std::printf("    Living descendants of past selves: %d\n", int(e.livingDescendants.size()));
}

void printLifeEvents(Simulation& sim, size_t fromFact, PersonId me, bool verbose) {
  World& w = sim.world();
  int perKind[32] = {0};
  int hidden = 0;
  for (size_t i = fromFact; i < w.facts.size(); ++i) {
    const Fact& f = w.facts[i];
    const bool mine = std::find(f.actors.begin(), f.actors.end(), me) != f.actors.end();
    const bool caused = f.causedBySoul == sim.playerSoul();
    if (!(mine || caused)) continue;
    if (f.kind == FactKind::Reincarnation || f.kind == FactKind::Friendship) continue;
    if (!verbose && f.significance < 0.3 && f.kind != FactKind::Achievement && f.kind != FactKind::Insult &&
        f.kind != FactKind::Resemblance)
      continue;
    if (!verbose && f.kind == FactKind::MovedIn && !mine) continue;
    if (!verbose && (f.kind == FactKind::Sabotage || f.kind == FactKind::Breakup) && ++perKind[int(f.kind)] > 4) {
      ++hidden;
      continue;
    }
    std::printf("  [%s] %s\n", w.yearLabel(f.day).c_str(), f.text.c_str());
  }
  if (hidden) std::printf("  ...and %d more rumors and break-ups (--verbose to list)\n", hidden);
}

void printDeath(Simulation& sim, PersonId me) {
  World& w = sim.world();
  const Person& p = w.person(me);
  const Soul& s = w.soul(sim.playerSoul());
  int remember = 0;
  for (PersonId id : w.living)
    for (const auto& m : w.person(id).memories)
      if (m.subject == me) ++remember;
  std::printf("  Died %s, %s, aged %d. Children: %d. Remembered by %d people. Reputation %.2f.\n", w.yearLabel(p.deathDay).c_str(),
              p.causeOfDeath.c_str(), int(p.ageYears(p.deathDay)), int(p.children.size()), remember, w.reputation(me));
  {
    const Soul& so = w.soul(sim.playerSoul());
    std::printf("  Omens of this life (from the Almanac):");
    for (const auto& o : so.omens)
      std::printf(" [%s %s]", o.met ? "met:" : "unmet:", w.cfg.rebirthChoice.omenPool[size_t(o.def)].id.c_str());
    std::printf("\n");
  }
  if (p.headstone != kNone) std::printf("%s\n", indent(w.records[size_t(p.headstone)].text, "      | ").c_str());
  else std::printf("  No headstone.\n");
  std::printf("  This life: %d bonds prevented, %d couples broken up, %d sabotages, %d diaries.\n",
              s.life.bondsPrevented, s.life.bondsBroken, s.life.sabotages, s.life.diariesWritten);
}

void printGap(Simulation& sim, Day from, int popBefore, size_t fromFact) {
  World& w = sim.world();
  const int years = (w.today - from) / kDaysPerYear;
  std::printf("\n  ---- %d years later ----  (%s to %s)\n", years, w.yearLabel(from).c_str(), w.yearLabel().c_str());
  int births = 0, deaths = 0, inMig = 0, outMig = 0, weddings = 0;
  for (const auto& h : w.history)
    if (h.year >= w.yearOf(from) && h.year < w.year()) {
      births += h.counters.births;
      deaths += h.counters.deaths;
      inMig += h.counters.immigrants;
      outMig += h.counters.emigrants;
      weddings += h.counters.weddings;
    }
  std::printf("  Population %d -> %d. %d births, %d deaths, %d weddings, %d moved in, %d left.\n", popBefore,
              w.population(), births, deaths, weddings, inMig, outMig);
  // The most-mourned mourned, plus whatever else shook the town.
  std::vector<const Fact*> mourned, other, notable;
  for (size_t i = fromFact; i < w.facts.size(); ++i) {
    const Fact& f = w.facts[i];
    if (f.kind == FactKind::Death) mourned.push_back(&f);
    else if (f.significance >= 0.45 && f.kind != FactKind::Wedding && f.kind != FactKind::Bond &&
             f.kind != FactKind::Breakup && f.kind != FactKind::Feud)
      other.push_back(&f);
  }
  auto bySig = [](const Fact* a, const Fact* b) { return a->significance > b->significance; };
  std::stable_sort(mourned.begin(), mourned.end(), bySig);
  std::stable_sort(other.begin(), other.end(), bySig);
  if (mourned.size() > 3) mourned.resize(3);
  if (other.size() > 7) other.resize(7);
  notable = mourned;
  notable.insert(notable.end(), other.begin(), other.end());
  std::stable_sort(notable.begin(), notable.end(), [](const Fact* a, const Fact* b) { return a->day < b->day; });
  for (const Fact* f : notable) std::printf("    [%s] %s\n", w.yearLabel(f->day).c_str(), f->text.c_str());
  const TownCulture& c = w.culture;
  std::printf("  Town culture: trust %.2f, romance %.2f, prosperity %.2f, fear %.2f, memory %.2f\n", c.trust, c.romance,
              c.prosperity, c.fear, c.memory);
}

void printSummary(Simulation& sim, double seconds) {
  World& w = sim.world();
  const Soul& s = w.soul(sim.playerSoul());
  std::printf("\n==================================================================\n");
  std::printf("RUN SUMMARY (%s to %s)\n", w.yearLabel(0).c_str(), w.yearLabel().c_str());
  const char* end = w.runEnd == RunEnd::Extinction ? "the town died out"
                    : w.runEnd == RunEnd::NoBirths ? "no child was born to return as"
                                                   : "still running";
  std::printf("  Lives lived: %d. Run end: %s.\n", int(s.incarnations.size()), end);
  std::printf("  Achievements:");
  if (s.achievements.empty()) std::printf(" none");
  for (const auto& a : s.achievements) std::printf(" [%s]", a.c_str());
  {
    const Day windowStart = w.stats.lastBirth - w.cfg.achievements.extinctionWindowYears * kDaysPerYear;
    int total = 0, yours = 0;
    for (const auto& fb : w.failedBonds)
      if (fb.day >= windowStart && fb.day <= w.stats.lastBirth) {
        ++total;
        yours += fb.causedBySoul == s.id;
      }
    std::printf("\n  Failed pair bonds in the %d years before the last birth (%s): %d, %d of them your doing.",
                w.cfg.achievements.extinctionWindowYears, w.yearLabel(w.stats.lastBirth).c_str(), total, yours);
  }
  std::printf("\n  Across all lives: %d children, %d bonds prevented, %d couples broken up, %d diaries.\n",
              s.ledger.childrenTotal, s.ledger.bondsPrevented, s.ledger.bondsBroken, s.ledger.diariesWritten);
  std::printf("  Population by decade:\n");
  int maxPop = 1;
  for (const auto& h : w.history) maxPop = std::max(maxPop, h.population);
  for (const auto& h : w.history) {
    if (h.year % 10 != 1) continue;
    const int bar = h.population * 50 / maxPop;
    std::printf("    %-9s %4d %s\n", (w.cfg.town.yearPrefix + std::to_string(h.year)).c_str(), h.population, std::string(size_t(bar), '#').c_str());
  }
  std::printf("  Simulated %d years in %.2f s (%zu people ever lived, %zu facts, %zu records).\n",
              w.year() - w.cfg.town.startYear, seconds, w.people.size(), w.facts.size(), w.records.size());
  std::printf("  State hash: %016llx\n", (unsigned long long)sim.stateHash());
}

} // namespace

int main(int argc, char** argv) {
  Options opt;
  if (!parseArgs(argc, argv, opt)) return 2;
  SimConfig cfg;
  if (!opt.configPath.empty()) {
    std::ifstream in(opt.configPath);
    if (!in) {
      std::fprintf(stderr, "cannot open %s\n", opt.configPath.c_str());
      return 2;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    std::string err;
    if (!applyConfigJson(ss.str(), cfg, err)) {
      std::fprintf(stderr, "config error: %s\n", err.c_str());
      return 2;
    }
  }
  if (!opt.lotsPath.empty()) {
    std::ifstream in(opt.lotsPath);
    if (!in) {
      std::fprintf(stderr, "cannot open %s\n", opt.lotsPath.c_str());
      return 2;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    std::string err;
    if (!applyTownLots(ss.str(), cfg, err)) {
      std::fprintf(stderr, "town lots error: %s\n", err.c_str());
      return 2;
    }
  }
  if (opt.dumpConfig) {
    std::cout << configToJson(cfg);
    return 0;
  }
  auto policy = makePolicy(opt.policy);
  if (!policy) {
    std::fprintf(stderr, "unknown policy %s\n", opt.policy.c_str());
    return 2;
  }

  const auto t0 = std::chrono::steady_clock::now();
  Simulation sim(cfg, opt.seed);
  if (!opt.narrativeDir.empty()) {
    auto slurp = [&](const char* name, std::string& out) {
      std::ifstream in(opt.narrativeDir + "/" + name);
      if (!in) return false;
      std::stringstream ss;
      ss << in.rdbuf();
      out = ss.str();
      return true;
    };
    NarrativeSources src;
    if (!slurp("legacy_templates.json", src.legacyTemplates) || !slurp("gossip.json", src.gossip)) {
      std::fprintf(stderr, "cannot read narrative files in %s\n", opt.narrativeDir.c_str());
      return 2;
    }
    slurp("life_events.json", src.lifeEvents);    // optional: without it, text only
    slurp("achievements.json", src.achievements); // optional: data-driven grant rules
    slurp("town.json", src.town);                 // optional: landmark ids for conditions
    slurp("sim_fallbacks.json", src.simFallbacks); // optional: the sim's own lines (SIM-27)
    std::string err;
    if (!sim.loadNarrative(src, err)) {
      std::fprintf(stderr, "narrative error: %s\n", err.c_str());
      return 2;
    }
    const auto gaps = sim.lifeEventGaps();
    if (opt.narrativeReport) {
      std::printf("Life events: %d loaded, %d live, %d waiting on the sim:\n", sim.lifeEventCount(),
                  sim.lifeEventCount() - int(gaps.size()), int(gaps.size()));
      for (const auto& g : gaps) std::printf("  %-34s %s\n", g.first.c_str(), g.second.c_str());
      const auto agaps = sim.achievementRuleGaps();
      std::printf("Achievement rules: %d loaded, %d live, %d waiting on the sim:\n", sim.achievementRuleCount(),
                  sim.achievementRuleCount() - int(agaps.size()), int(agaps.size()));
      for (const auto& g : agaps) std::printf("  %-34s %s\n", g.first.c_str(), g.second.c_str());
      return 0;
    }
  }
  CharacterLikeness faces;
  if (opt.likeness) faces.attach(sim.world()); // before the town: founders' children count too
  sim.generateTown();
  World& w = sim.world();
  std::vector<LifeEventReport> moments; // the player's, this life
  w.onLifeEvent = [&](const LifeEventReport& r) {
    if (w.playerSoul != kNone && r.subject != kNone && w.person(r.subject).soul == w.playerSoul) moments.push_back(r);
  };
  std::printf("IT'S HISTORY - headless run. Seed %llu, policy \"%s\".\n", (unsigned long long)opt.seed, opt.policy.c_str());
  std::printf("The town is founded (%s): %d residents in %d households.\n", w.yearLabel().c_str(), w.population(),
              int(w.households.size()));

  sim.startRun(policy.get());
  const Day firstDay = w.today;
  std::vector<double> lifeYears; // each played life's length, for --pace
  for (int life = 1; life <= opt.lives && sim.state() == RunState::Alive; ++life) {
    const PersonId me = w.soul(sim.playerSoul()).current;
    const size_t factStart = w.facts.size();
    printLifeStart(sim, life);
    // A same-day loop (Your Own Father, Your Own Mother) re-incarnates inside the
    // death itself, so the state never leaves Alive: watch the soul's body too.
    while (sim.state() == RunState::Alive && w.soul(sim.playerSoul()).current == me) {
      sim.step();
      if (life > 1 && sim.state() == RunState::Alive && w.person(me).alive() && w.person(me).ageYears(w.today) >= 12.0 &&
          w.person(me).ageYears(w.today) < 12.0 + 7.0 / kDaysPerYear)
        printEchoes(sim);
    }
    printLifeEvents(sim, factStart, me, opt.verbose);
    if (!moments.empty()) {
      std::printf("  Moments of this life (life_events.json): %d\n", int(moments.size()));
      const size_t show = opt.verbose ? moments.size() : std::min<size_t>(moments.size(), 4);
      for (size_t i = 0; i < show; ++i) {
        const auto& m = moments[i];
        std::printf("    [%s] %s\n", w.yearLabel(m.day).c_str(), m.text.c_str());
        if (!m.choiceLabel.empty()) std::printf("      -> [%s] %s\n", m.choiceLabel.c_str(), m.resultText.c_str());
      }
      if (show < moments.size()) std::printf("    ...and %d more (--verbose to list)\n", int(moments.size() - show));
      moments.clear();
    }
    printDeath(sim, me);
    if (!w.person(me).alive()) lifeYears.push_back(w.person(me).ageYears(w.person(me).deathDay));
    if (sim.state() == RunState::Ended || life == opt.lives) break;
    if (sim.state() == RunState::Alive) {
      std::printf("  The soul is reborn the same day (%s).\n", w.soul(sim.playerSoul()).lastCausalRule.c_str());
      continue;
    }
    const Day deathDay = w.today;
    const int popBefore = w.population();
    const size_t gapFacts = w.facts.size();
    const RebirthPlan plan = w.rebirth;
    if (plan.heirHouse != kNone)
      std::printf("  The soul waits for the first child born at %s (%s).\n", w.building(plan.heirHouse).name.c_str(),
                  plan.causalRule.c_str());
    else if (!plan.causalRule.empty())
      std::printf("  The soul is pulled toward a birth (%s).\n", plan.causalRule.c_str());
    else std::printf("  The soul drifts. (Rolled gap: %d years.)\n", plan.gapYears);
    sim.resolveAfterlife();
    if (!plan.causalRule.empty() && w.soul(sim.playerSoul()).lastCausalRule == plan.causalRule)
      std::printf("\n  ---- %d weeks later, the child is born ----\n", (w.today - deathDay) / kDaysPerWeek);
    else if (plan.heirHouse != kNone)
      std::printf("  (The house left the family, or a child was born there too soon: the loop broke.)\n");
    else
      printGap(sim, deathDay, popBefore, gapFacts);
  }
  const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  printSummary(sim, secs);
  bool paceKnown = false;
  for (const auto& p : w.cfg.pacing.presets) paceKnown = paceKnown || p.name == opt.pace;
  if (!opt.pace.empty() && !paceKnown)
    std::printf("\nPace \"%s\" is not a preset; using \"%s\".\n", opt.pace.c_str(), w.cfg.pacing.defaultPreset.c_str());
  if (!opt.pace.empty()) {
    // Timing proof (sim clock only; Gameplay's cards and beats come on top): real time per life at the preset, and what a simulated day
    // cost this machine against the real time the preset gives it.
    const double perDay = realSecondsPerSimDay(w.cfg, opt.pace);
    std::printf("\nPace \"%s\": %.4f real s per sim day (%.1f real min per %g-year life).\n", opt.pace.c_str(), perDay,
                perDay * w.cfg.pacing.referenceLifeYears * kDaysPerYear / 60.0, w.cfg.pacing.referenceLifeYears);
    for (size_t i = 0; i < lifeYears.size(); ++i)
      std::printf("  Life %d: %.1f years = %.1f real min\n", int(i + 1), lifeYears[i],
                  lifeYears[i] * kDaysPerYear * perDay / 60.0);
    const double days = double(std::max(1, w.today - firstDay));
    std::printf("  Sim cost: %.3f ms per sim day here (%.0fx headroom at this pace).\n", 1000.0 * secs / days,
                perDay / (secs / days));
  }
  return 0;
}
