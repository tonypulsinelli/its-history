#include "Playthrough.h"

#include "QaPolicies.h"

#include <algorithm>
#include <chrono>

using namespace ih;

namespace qa {
namespace {

const char* runEndName(const World& w) {
  switch (w.runEnd) {
    case RunEnd::Extinction: return "extinction";
    case RunEnd::NoBirths: return "no_births";
    case RunEnd::Retired: return "retired";
    default: break;
  }
  return w.runState == RunState::Afterlife ? "cap_in_afterlife" : w.runState == RunState::Alive ? "cap_alive" : "none";
}



bool isBeat(const Fact& f, PersonId me, SoulId soul) {
  if (f.kind == FactKind::Reincarnation || f.kind == FactKind::Friendship || f.kind == FactKind::Omen) return false;
  const bool mine = std::find(f.actors.begin(), f.actors.end(), me) != f.actors.end();
  const bool caused = f.causedBySoul == soul && f.kind != FactKind::Achievement;
  if (!(mine || caused)) return false;
  return f.significance >= 0.3 || f.kind == FactKind::Achievement || f.kind == FactKind::Insult;
}

// Plays one run. Returns the run row and appends per-life rows.
} // namespace

RunRow playRun(const SimConfig& cfg, const std::string& policyName, uint64_t seed, const PlayOptions& opt,
               std::vector<LifeRow>& lives, Violations& v) {
  RunRow row;
  row.policy = policyName;
  row.seed = seed;
  auto policy = makeQaPolicy(policyName);
  const auto t0 = std::chrono::steady_clock::now();
  Simulation sim(cfg, seed);
  sim.generateTown();
  sim.startRun(policy.get());
  World& w = sim.world();
  const double minutesPerDay = realSecondsPerSimDay(cfg, "Standard") / 60.0;

  int lifeNo = 0;
  PersonId me = kNone;
  size_t factFrom = 0;
  LifeRow cur;
  int achBefore = 0;
  std::vector<OmenState> lastOmens;
  bool lastUnlocked = false;
  Day lastDeathDay = kNone;
  auto deathClock = std::chrono::steady_clock::now();
  int weeks = 0;
  bool cappedByLives = false;
  Day afterlifeSince = kNone;
  const int afterlifeLimitDays = (cfg.reincarnation.maxGapYears + cfg.achievements.extinctionEpilogueYears + 5) * kDaysPerYear;

  auto closeLife = [&]() {
    if (me == kNone) return;
    const Person& p = w.person(me);
    const SoulId sid = w.playerSoul;
    cur.life = lifeNo;
    cur.id = me;
    cur.sex = p.sex == Sex::Male ? "M" : "F";
    const Day end = p.deathDay == kNone ? w.today : p.deathDay;
    cur.ageAtDeath = p.ageYears(end);
    cur.deathKind = p.deathDay == kNone ? "alive" : toString(p.deathKind);
    cur.cause = p.causeOfDeath;
    cur.children = int(p.children.size());
    cur.married = false;
    std::vector<Day> beatDays;
    for (size_t i = factFrom; i < w.facts.size(); ++i) {
      const Fact& f = w.facts[i];
      if (f.day > end) break;
      if (f.kind == FactKind::Wedding && std::find(f.actors.begin(), f.actors.end(), me) != f.actors.end()) cur.married = true;
      if ((f.kind == FactKind::Bond || f.kind == FactKind::Wedding) && cur.firstBondAge < 0 &&
          std::find(f.actors.begin(), f.actors.end(), me) != f.actors.end())
        cur.firstBondAge = p.ageYears(f.day);
      if (isBeat(f, me, sid)) beatDays.push_back(f.day);
    }
    if (!p.children.empty()) cur.firstChildAge = p.ageYears(w.person(p.children.front()).birthDay);
    cur.beats = int(beatDays.size());
    cur.beatsPerYear = cur.ageAtDeath > 0 ? cur.beats / cur.ageAtDeath : 0;
    Day prev = p.birthDay + 6 * kDaysPerYear;
    double quiet = 0;
    for (Day d : beatDays) {
      if (d < prev) continue;
      quiet = std::max(quiet, daysToYears(d - prev));
      prev = d;
    }
    if (end > prev) quiet = std::max(quiet, daysToYears(end - prev));
    cur.longestQuietYears = quiet;
    cur.omens = int(lastOmens.size());
    cur.omensMet = 0;
    for (const auto& o : lastOmens) cur.omensMet += o.met;
    cur.choiceUnlocked = lastUnlocked;
    cur.achievementsEarned = int(w.soul(sid).achievements.size()) - achBefore;
    cur.realMinutesStandard = (end - p.birthDay) * minutesPerDay;
    lastDeathDay = p.deathDay;
    deathClock = std::chrono::steady_clock::now();
    lives.push_back(cur);
  };

  auto openLife = [&]() {
    const Soul& s = w.soul(w.playerSoul);
    if (!lives.empty() && lastDeathDay != kNone && lives.back().gapYearsAfter < 0) {
      lives.back().gapYearsAfter = (w.person(s.current).birthDay - lastDeathDay) / kDaysPerYear;
      lives.back().loopAfter = s.lastCausalRule;
      lives.back().skipWallSec = std::chrono::duration<double>(std::chrono::steady_clock::now() - deathClock).count();
    }
    ++lifeNo;
    me = s.current;
    factFrom = w.facts.size();
    while (factFrom > 0 && w.facts[factFrom - 1].day >= w.person(me).birthDay) --factFrom;
    cur = LifeRow{};
    achBefore = int(s.achievements.size());
  };

  if (sim.state() == RunState::Alive) openLife();
  while (sim.state() != RunState::Ended) {
    if (w.year() - cfg.town.startYear >= opt.maxYears) {
      break; // a capped run (end = cap_alive / cap_in_afterlife), not a soft-lock
    }
    sim.step();
    ++weeks;
    row.peakPop = std::max(row.peakPop, w.population());
    row.minPop = std::min(row.minPop, w.population());
    if (weeks % opt.checkEvery == 0) checkWorld(sim, v);
    const Soul& s = w.soul(w.playerSoul);
    if (me != kNone && w.person(me).alive()) {
      lastOmens = s.omens;
      lastUnlocked = s.rebirthChoiceUnlocked;
      if (cur.echoesAt12 < 0 && w.person(me).ageYears(w.today) >= 12) {
        const Echoes e = sim.player().echoes();
        cur.echoesAt12 = int(e.rememberers.size() + e.records.size() + e.headstones.size() + e.homes.size());
      }
    }
    // Life over (possibly reborn the same day through a loop)?
    if (me != kNone && (!w.person(me).alive() || s.current != me)) {
      closeLife();
      me = kNone;
      if (lifeNo >= opt.lives) { cappedByLives = true; break; }
    }
    if (me == kNone && sim.state() == RunState::Alive && s.current != kNone) openLife();
    if (sim.state() == RunState::Afterlife) {
      if (afterlifeSince == kNone) afterlifeSince = w.today;
      if (w.today - afterlifeSince > afterlifeLimitDays) {
        row.stuck = true;
        row.stuckWhy = "afterlife never resolved after " + std::to_string((w.today - afterlifeSince) / kDaysPerYear) + " years";
        break;
      }
    } else afterlifeSince = kNone;
  }
  if (me != kNone && lifeNo <= opt.lives) closeLife();
  checkWorld(sim, v);
  checkRunEnd(sim, v);

  row.lives = int(w.soul(w.playerSoul).incarnations.size());
  row.end = cappedByLives && w.runState != RunState::Ended ? "cap_lives" : runEndName(w);
  row.years = w.year() - cfg.town.startYear;
  row.finalPop = w.population();
  row.achievements = w.soul(w.playerSoul).achievements;
  row.hash = sim.stateHash();
  row.facts = int(w.facts.size());
  row.records = int(w.records.size());
  row.peopleEver = int(w.people.size());
  row.wallSec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  return row;
}


} // namespace qa
