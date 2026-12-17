#include "Probes.h"

#include "Invariants.h"
#include "Policies.h"

#include <algorithm>
#include <climits>
#include <cstdio>
#include <functional>
#include <memory>

#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace ih;

namespace qa {
namespace {

// Lives a normal family life on its own, but takes no turns while `quiet` is
// set, so a probe can spend the week's actions itself.
class ProbeAgent : public FamilyPolicy {
public:
  bool quiet = false;
  void takeTurn(PlayerApi& api) override { if (!quiet) FamilyPolicy::takeTurn(api); }
};

struct Rig {
  std::unique_ptr<Simulation> sim;
  ProbeAgent agent;
  World& w() { return sim->world(); }
  PlayerApi& api() { return sim->player(); }
};

std::string repro(uint64_t seed, int life, double age) {
  char b[160];
  std::snprintf(b, sizeof b, " Repro: seed %llu, family policy (no turns once the probe starts), life %d at age %.0f, then the calls above.",
                (unsigned long long)seed, life, age);
  return b;
}

// Steps until the player is alive in life `life` (1-based) aged >= minAge.
// Returns false if the run ends first or the cap is hit.
bool reach(Rig& r, const SimConfig& cfg, uint64_t seed, int life, double minAge) {
  r.agent.quiet = false; // live normally until the probe takes over
  r.sim.reset(new Simulation(cfg, seed));
  r.sim->generateTown();
  r.sim->startRun(&r.agent);
  for (int weeks = 0; weeks < 600 * kWeeksPerYear; ++weeks) {
    World& w = r.w();
    if (r.sim->state() == RunState::Ended) return false;
    const Soul& s = w.soul(w.playerSoul);
    if (r.sim->state() == RunState::Alive && int(s.incarnations.size()) == life && r.api().alive() &&
        w.person(s.current).ageYears(w.today) >= minAge)
      return true;
    if (int(s.incarnations.size()) > life) return false;
    r.sim->step();
  }
  return false;
}

// Finds a seed (from 1) where the rig reaches the state; returns 0 if none.
uint64_t reachAny(Rig& r, const SimConfig& cfg, int life, double minAge) {
  for (uint64_t seed = 1; seed <= 30; ++seed)
    if (reach(r, cfg, seed, life, minAge)) return seed;
  return 0;
}

// A past-life fact the current self cannot discuss, and a living witness.
bool slipSetup(Rig& r, FactId& fact, PersonId& witness) {
  World& w = r.w();
  const Soul& s = w.soul(w.playerSoul);
  fact = kNone;
  for (FactId f : s.pastLifeFacts)
    if (!r.api().canDiscuss(f)) { fact = f; break; }
  witness = kNone;
  for (PersonId id : w.living)
    if (id != s.current) { witness = id; break; }
  return fact != kNone && witness != kNone;
}

ProbeResult make(const char* id, const char* sev, const char* title) {
  ProbeResult p;
  p.id = id;
  p.severity = sev;
  p.title = title;
  p.status = "pass";
  return p;
}

#ifndef _WIN32
// Runs fn in a child process; returns "" if it exited cleanly, else how it died.
std::string isolated(const std::function<void()>& fn) {
  std::fflush(stdout);
  const pid_t pid = fork();
  if (pid < 0) return "could not fork";
  if (pid == 0) {
    fn();
    std::_Exit(0);
  }
  int status = 0;
  waitpid(pid, &status, 0);
  if (WIFSIGNALED(status)) return "killed by signal " + std::to_string(WTERMSIG(status));
  if (WEXITSTATUS(status) != 0) return "exit code " + std::to_string(WEXITSTATUS(status));
  return "";
}
#endif

} // namespace

std::vector<ProbeResult> runProbes(const SimConfig& cfg) {
  std::vector<ProbeResult> out;
  Rig r;

  // --- 1. The weekly action budget holds across verbs -----------------------
  {
    ProbeResult p = make("action_budget", "S2", "The action budget holds across verbs");
    const uint64_t seed = reachAny(r, cfg, 1, 20);
    if (!seed) { p.status = "info"; p.detail = "could not reach an adult player"; }
    else {
      r.agent.quiet = true;
      r.sim->step(); // no turn taken
      World& w = r.w();
      w.playerActionsUsed = 0; // a full budget whatever the period (SIM-34)
      const PersonId me = r.api().self().id;
      int ok = 0;
      for (PersonId t : w.living)
        if (t != me && ok < 10) ok += r.api().befriend(t) ? 1 : 0;
      p.detail = std::to_string(ok) + " befriend calls succeeded on a full budget (budget " +
                 std::to_string(w.cfg.player.actionsPerPeriod) + ").";
      if (ok != w.cfg.player.actionsPerPeriod) p.status = "FAIL";
      // Which verbs are free (cost no action)? Fresh week, fresh baseline per verb.
      std::string free;
      r.sim->step();
      r.w().playerActionsUsed = 0;
      auto costs = [&](const char* name, const std::function<void()>& fn) {
        if (!r.api().alive()) return;
        const int before = r.api().actionsLeft();
        fn();
        if (r.api().actionsLeft() == before) free += std::string(name) + " ";
      };
      costs("takeMedicine", [&] { r.api().takeMedicine(); });
      costs("readRecord(x50)", [&] { for (size_t i = 0; i < w.records.size() && i < 50; ++i) r.api().readRecord(RecordId(i)); });
      costs("hearStoryFrom(everyone)", [&] { for (PersonId t : std::vector<PersonId>(w.living)) if (t != me) r.api().hearStoryFrom(t); });
      costs("visitHeadstone(all)", [&] { for (size_t i = 0; i < w.records.size(); ++i) r.api().visitHeadstone(RecordId(i)); });
      p.detail += " Free verbs (no action spent): " + free + ".";
      p.detail += repro(seed, 1, 20);
    }
    out.push_back(p);
  }

  // --- 2. One slip with the same witness listed many times ------------------
  {
    ProbeResult p = make("slip_duplicate_witnesses", "S2", "A slip counts each witness once");
    const uint64_t seed = reachAny(r, cfg, 2, 16);
    FactId f;
    PersonId wit;
    if (!seed || !slipSetup(r, f, wit)) { p.status = "info"; p.detail = "no second life with a past-life fact reached"; }
    else {
      Person& me = r.api().self();
      const double before = me.uncanny;
      const SoulId sid = r.w().playerSoul;
      r.api().actOnPastLife(f, std::vector<PersonId>(10, wit));
      const double after = r.api().self().uncanny;
      const bool oldSoul = hasAchievement(r.w().soul(sid), "Old Soul");
      char b[300];
      std::snprintf(b, sizeof b,
                    "actOnPastLife(fact %d, {witness %d x10}) raised uncanny %.2f -> %.2f (one witness should add %.2f).%s",
                    f, wit, before, after, r.w().cfg.knowledge.slipWitnessSuspicion,
                    oldSoul ? " Old Soul was granted by this one call." : "");
      p.detail = std::string(b) + repro(seed, 2, 16);
      if (after - before > r.w().cfg.knowledge.slipWitnessSuspicion * 1.01) p.status = "FAIL";
    }
    out.push_back(p);
  }

  // --- 3. Slips are free: how fast is Old Soul? -----------------------------
  {
    ProbeResult p = make("slip_spam_old_soul", "S2", "Old Soul can't be farmed in one sitting");
    const uint64_t seed = reachAny(r, cfg, 2, 16);
    FactId f;
    PersonId wit;
    if (!seed || !slipSetup(r, f, wit)) { p.status = "info"; p.detail = "no second life with a past-life fact reached"; }
    else {
      const SoulId sid = r.w().playerSoul;
      const int actions = r.api().actionsLeft();
      int calls = 0;
      while (calls < 50 && !hasAchievement(r.w().soul(sid), "Old Soul") && r.api().actOnPastLife(f, {wit})) ++calls;
      const bool got = hasAchievement(r.w().soul(sid), "Old Soul");
      p.detail = std::to_string(calls) + " slips of the same fact to the same person on one day " +
                 (got ? "earned Old Soul" : "did not earn Old Soul") + "; actions left " + std::to_string(actions) + " -> " +
                 std::to_string(r.api().actionsLeft()) + "." + repro(seed, 2, 16);
      if (got && calls <= 10) p.status = "FAIL";
    }
    out.push_back(p);
  }

  // --- 4. takeRisk at most once a day ---------------------------------------
  {
    ProbeResult p = make("risk_cooldown", "S2", "takeRisk rolls once, then waits out its cooldown");
    SimConfig c = cfg;
    c.health.deathChanceAtFullDanger = 1e-12; // draws a number but (almost) never kills
    const uint64_t seed = reachAny(r, c, 1, 18);
    if (!seed) { p.status = "info"; p.detail = "could not reach an adult"; }
    else {
      const int cooldown = std::max(1, c.health.riskCooldownDays);
      // Does this call draw a random number (i.e. actually roll)?
      auto rolls = [&](const char* what) {
        const uint64_t before = r.w().rng.state[0];
        r.api().takeRisk(what);
        return r.w().rng.state[0] != before;
      };
      std::string d;
      const bool first = rolls("a");
      if (!first) { p.status = "FAIL"; d += "the first risk did not roll. "; }
      if (rolls("b")) { p.status = "FAIL"; d += "a second risk the same day rolled. "; }
      int rolledEarly = 0, days = 0;
      for (; days < cooldown - 1 && r.api().alive(); ++days) {
        r.sim->stepDay();
        rolledEarly += rolls("c") ? 1 : 0;
      }
      if (rolledEarly) { p.status = "FAIL"; d += std::to_string(rolledEarly) + " risks rolled inside the cooldown. "; }
      bool after = false;
      for (int extra = 0; extra < 3 && r.api().alive() && !after; ++extra) {
        r.sim->stepDay();
        after = rolls("d");
      }
      if (!after && r.api().alive()) { p.status = "FAIL"; d += "no risk was allowed again after the cooldown. "; }
      if (d.empty())
        d = "first risk rolled; every attempt during the " + std::to_string(cooldown) +
            "-day cooldown was refused without a roll; allowed again after it. ";
      p.detail = d + repro(seed, 1, 18);
    }
    out.push_back(p);
  }

  // --- 5. Nothing works once you're dead; dying twice is one death ----------
  {
    ProbeResult p = make("dead_player_verbs", "S1", "A dead player can't act, and dies once");
    const uint64_t seed = reachAny(r, cfg, 1, 25);
    if (!seed) { p.status = "info"; p.detail = "could not reach an adult"; }
    else {
      World& w = r.w();
      PersonId other = kNone;
      for (PersonId id : w.living)
        if (id != r.api().self().id) { other = id; break; }
      const int deaths = w.stats.deaths;
      r.api().die("probe", false);
      r.api().die("probe again", false);
      const int died = w.stats.deaths - deaths;
      const size_t facts = w.facts.size();
      int worked = 0;
      worked += r.api().befriend(other);
      worked += r.api().insult(other);
      worked += r.api().flirt(other);
      worked += r.api().writeDiary("x") != kNone;
      worked += r.api().writeDeadLetter("x", w.year() + 10) != kNone;
      worked += r.api().takeRisk("x");
      worked += r.api().hearStoryFrom(other).exists;
      p.detail = std::to_string(worked) + " verbs worked after death; death counted " + std::to_string(died) +
                 " time(s); " + std::to_string(w.facts.size() - facts) + " facts added.";
      if (worked || died != 1 || w.facts.size() != facts) p.status = "FAIL";
      p.detail += repro(seed, 1, 25);
    }
    out.push_back(p);
  }

  // --- 6. Knowledge gating: pencil facts can't be told -----------------------
  {
    ProbeResult p = make("tell_pencil_fact", "S2", "A past-life fact can't be told in this life");
    const uint64_t seed = reachAny(r, cfg, 2, 16);
    FactId f;
    PersonId wit;
    if (!seed || !slipSetup(r, f, wit)) { p.status = "info"; p.detail = "no second life reached"; }
    else {
      const bool told = r.api().tellFact(wit, f);
      p.detail = told ? "tellFact succeeded with a fact only a past self knew" : "refused";
      if (told) p.status = "FAIL";
      p.detail += repro(seed, 2, 16);
    }
    out.push_back(p);
  }

  // --- 7. Dead letter years far out of range --------------------------------
  {
    ProbeResult p = make("dead_letter_year_range", "S3", "Dead letter delivery year is range-checked");
    const uint64_t seed = reachAny(r, cfg, 1, 30);
    if (!seed) { p.status = "info"; p.detail = "could not reach an adult"; }
    else {
      r.agent.quiet = true;
      r.sim->step();
      World& w = r.w();
      const RecordId a = r.api().writeDeadLetter("far", INT_MAX / 2);
      const RecordId b = r.api().writeDeadLetter("past", w.cfg.town.startYear - 50);
      std::string d;
      if (a != kNone) {
        const Day on = w.record(a).deliverOn;
        d += "deliverYear=INT_MAX/2 gave deliverOn=" + std::to_string(on) + (on < w.today ? " (in the past: signed overflow)" : "") + ". ";
        if (on < w.today) p.status = "FAIL";
      }
      if (b != kNone)
        d += "deliverYear before the founding gave deliverOn=" + std::to_string(w.record(b).deliverOn) +
             " (delivered at the first week of the next life). ";
      p.detail = d + repro(seed, 1, 30);
    }
    out.push_back(p);
  }

  // --- 8. Sabotage your own relationship / the same person twice ------------
  {
    ProbeResult p = make("sabotage_bad_pairs", "S3", "Sabotage refuses self and same-person pairs");
    const uint64_t seed = reachAny(r, cfg, 1, 20);
    if (!seed) { p.status = "info"; p.detail = "could not reach an adult"; }
    else {
      World& w = r.w();
      const PersonId me = r.api().self().id;
      PersonId t = kNone;
      for (PersonId c : w.contacts(me))
        if (w.person(c).alive()) { t = c; break; }
      const bool a = t != kNone && r.api().sabotage(me, t);
      const bool b = t != kNone && r.api().sabotage(t, t);
      p.detail = std::string("sabotage(me, x)=") + (a ? "true" : "false") + ", sabotage(x, x)=" + (b ? "true" : "false");
      if (a || b) p.status = "FAIL";
      p.detail += repro(seed, 1, 20);
    }
    out.push_back(p);
  }

#ifndef _WIN32
  // --- 9. Negative ids other than kNone -------------------------------------
  {
    ProbeResult p = make("negative_person_ids", "S1", "Verbs reject every out-of-range person id");
    const uint64_t seed = reachAny(r, cfg, 1, 20);
    if (!seed) { p.status = "info"; p.detail = "could not reach an adult"; }
    else {
      std::string results;
      for (const char* verb : {"befriend", "insult", "flirt", "tellFact", "sabotage"}) {
        const std::string v = verb;
        const std::string how = isolated([&] {
          PlayerApi& api = r.api();
          r.agent.quiet = true;
          r.sim->step();
          bool ok = false;
          if (v == "befriend") ok = api.befriend(-2);
          else if (v == "insult") ok = api.insult(-7);
          else if (v == "flirt") ok = api.flirt(-3);
          else if (v == "tellFact") ok = api.tellFact(-2, 0);
          else ok = api.sabotage(-2, -3);
          std::_Exit(ok ? 3 : 0);
        });
        if (!how.empty()) {
          results += v + "(-2): " + (how == "exit code 3" ? "accepted the id and spent an action" : how) + ". ";
          p.status = "FAIL";
        }
      }
#ifdef QA_SANITIZED
      p.detail = results.empty() ? "all refused (ASan build)" : results + "validTarget() in Sim/Private/Simulation.cpp only rejects -1 (kNone), so any other negative id indexes people[] out of bounds.";
#else
      // Without sanitizers an out-of-bounds read usually lands in mapped heap and
      // returns garbage, so "no crash" proves nothing here.
      if (results.empty()) {
        p.status = "info";
        p.detail = "inconclusive without -DQA_SANITIZE=ON (an out-of-bounds read need not crash); run the ASan build.";
      } else p.detail = results;
#endif
      p.detail += repro(seed, 1, 20);
    }
    out.push_back(p);
  }
#endif

  // --- 10. Medicine every week: how long does it buy? ------------------------
  {
    ProbeResult p = make("medicine_free_and_permanent", "S3", "Medicine has a cost or a limit");
    p.status = "info";
    p.detail = "takeMedicine() costs no action and resets a full year of 100% medicine each call; the medic policy in the "
               "sweep measures the lifespan it buys (see report).";
    out.push_back(p);
  }
  return out;
}

} // namespace qa
