// qa_playtest: automated playtests for It's History (a game by Apoth/TP).
//
// Plays many seeded runs with many scripted players, checks world invariants
// as it goes, reruns some to prove determinism, probes the player API for
// exploits, and writes CSVs that Tools/QA/report.py turns into a report.
//
//   qa_playtest [--seeds 1-40] [--policies all|a,b,c] [--lives 12] [--max-years 700]
//               [--check-every 13] [--determinism 3] [--jobs 8] [--out qa-out]
//               [--probes-only] [--no-probes] [--config overrides.json]
//
// Each run executes in its own process (POSIX), so a crash is a finding with
// a repro line, not the end of the sweep.
#include "Invariants.h"
#include "Playthrough.h"
#include "Probes.h"
#include "QaPolicies.h"
#include "CharacterLikeness.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#ifndef _WIN32
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace ih;
using qa::LifeRow;
using qa::RunRow;

namespace {

struct Options {
  int seedLo = 1, seedHi = 20;
  std::vector<std::string> policies;
  qa::PlayOptions play;
  int determinism = 3;
  int jobs = 4;
  std::string out = "qa-out";
  std::string configPath;
  bool probes = true;
  bool sweep = true;
  bool selftest = false;
  std::string narrativeDir = QA_REPO_DIR "/Data/Narrative"; // "" = built-in text only
  bool likeness = true;
  bool saveCheck = true;
};

std::vector<std::string> split(const std::string& s, char sep) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : s) {
    if (c == sep) { out.push_back(cur); cur.clear(); }
    else cur += c;
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

bool parseArgs(int argc, char** argv, Options& o) {
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&](std::string& v) { if (i + 1 >= argc) return false; v = argv[++i]; return true; };
    std::string v;
    if (a == "--seeds" && next(v)) {
      const auto parts = split(v, '-');
      o.seedLo = std::atoi(parts[0].c_str());
      o.seedHi = parts.size() > 1 ? std::atoi(parts[1].c_str()) : o.seedLo;
    } else if (a == "--policies" && next(v)) o.policies = v == "all" ? qa::allPolicies() : split(v, ',');
    else if (a == "--lives" && next(v)) o.play.lives = std::atoi(v.c_str());
    else if (a == "--max-years" && next(v)) o.play.maxYears = std::atoi(v.c_str());
    else if (a == "--check-every" && next(v)) o.play.checkEvery = std::max(1, std::atoi(v.c_str()));
    else if (a == "--determinism" && next(v)) o.determinism = std::atoi(v.c_str());
    else if (a == "--jobs" && next(v)) o.jobs = std::max(1, std::atoi(v.c_str()));
    else if (a == "--out" && next(v)) o.out = v;
    else if (a == "--config" && next(v)) o.configPath = v;
    else if (a == "--probes-only") o.sweep = false;
    else if (a == "--no-probes") o.probes = false;
    else if (a == "--selftest") o.selftest = true;
    else if (a == "--narrative" && next(v)) o.narrativeDir = v;
    else if (a == "--no-narrative") o.narrativeDir.clear();
    else if (a == "--no-likeness") o.likeness = false;
    else if (a == "--no-save-check") o.saveCheck = false;
    else { std::fprintf(stderr, "unknown argument: %s\n", a.c_str()); return false; }
  }
  if (o.policies.empty()) o.policies = qa::allPolicies();
  for (const auto& p : o.policies)
    if (!qa::makeQaPolicy(p)) { std::fprintf(stderr, "unknown policy %s\n", p.c_str()); return false; }
  if (!o.narrativeDir.empty() && !std::ifstream(o.narrativeDir + "/life_events.json")) {
    std::fprintf(stderr, "cannot open %s/life_events.json (use --narrative DIR or --no-narrative)\n",
                 o.narrativeDir.c_str());
    return false;
  }
  return true;
}

bool loadConfig(const std::string& path, SimConfig& cfg) {
  if (path.empty()) return true;
  std::ifstream in(path);
  if (!in) { std::fprintf(stderr, "cannot open %s\n", path.c_str()); return false; }
  std::stringstream ss;
  ss << in.rdbuf();
  std::string err;
  if (!applyConfigJson(ss.str(), cfg, err)) { std::fprintf(stderr, "config error: %s\n", err.c_str()); return false; }
  return true;
}

std::string csvq(const std::string& s) {
  std::string o = "\"";
  for (char c : s) { if (c == '"') o += '"'; o += (c == '\n' ? ' ' : c); }
  return o + "\"";
}

std::string runLine(const RunRow& r, const qa::Violations& v) {
  std::string ach;
  for (const auto& a : r.achievements) ach += (ach.empty() ? "" : ";") + a;
  char buf[512];
  std::snprintf(buf, sizeof buf, "%s,%llu,%d,%s,%d,%d,%d,%d,%016llx,%.3f,%d,%d,%d,%d,%d,", r.policy.c_str(),
                (unsigned long long)r.seed, r.lives, r.end.c_str(), r.years, r.finalPop, r.peakPop,
                r.minPop == (1 << 30) ? 0 : r.minPop, (unsigned long long)r.hash, r.wallSec, r.facts, r.records,
                r.peopleEver, v.total(), int(r.stuck));
  return std::string(buf) + csvq(ach) + "," + csvq(r.stuckWhy) + "," + std::to_string(r.saveChecks) + "," +
         std::to_string(r.saveBytesMax) + "," + std::to_string(r.saveBytesFinal);
}

std::string lifeLine(const RunRow& r, const LifeRow& l) {
  char buf[512];
  std::snprintf(buf, sizeof buf, "%s,%llu,%d,%s,%.2f,%s,%d,%d,%d,%d,%d,%d,%d,%.3f,%.2f,%.2f,%.2f,%d,%d,%.1f,%.3f,%d,", r.policy.c_str(),
                (unsigned long long)r.seed, l.life, l.sex.c_str(), l.ageAtDeath, l.deathKind.c_str(), l.children,
                int(l.married), l.gapYearsAfter, l.omensMet, l.omens, int(l.choiceUnlocked), l.beats, l.beatsPerYear,
                l.longestQuietYears, l.firstBondAge, l.firstChildAge, l.echoesAt12, l.achievementsEarned,
                l.realMinutesStandard, l.skipWallSec, l.lifeEvents);
  return std::string(buf) + csvq(l.cause) + "," + csvq(l.loopAfter);
}

std::string violationLines(const RunRow& r, const qa::Violations& v) {
  std::string out;
  for (const auto& kv : v.byRule) {
    std::string ex;
    for (const auto& e : kv.second.examples) ex += (ex.empty() ? "" : " | ") + e;
    out += r.policy + "," + std::to_string(r.seed) + "," + kv.first + "," + std::to_string(kv.second.count) + "," + csvq(ex) + "\n";
  }
  return out;
}

// The checker must catch broken worlds: break a few things on purpose.
int selfTest() {
  SimConfig cfg;
  Simulation sim(cfg, 1);
  sim.generateTown();
  sim.stepYears(20);
  World& w = sim.world();
  int failed = 0;
  auto expect = [&](const char* rule, const std::function<void()>& breakIt) {
    breakIt(); // breaks accumulate; each rule is distinct
    qa::Violations v;
    qa::checkWorld(sim, v);
    const bool caught = v.byRule.count(rule) > 0;
    std::printf("selftest %-32s %s\n", rule, caught ? "caught" : "MISSED");
    failed += !caught;
  };
  PersonId b = kNone;
  for (PersonId id : w.living)
    if (w.person(id).partner != kNone) { b = w.person(id).partner; break; }
  if (b != kNone) expect("partner.not_symmetric", [&] { w.person(b).partner = kNone; });
  expect("building.condition_range", [&] { w.buildings[0].condition = 150.0; });
  expect("culture.range", [&] { w.culture.trust = -0.5; });
  expect("living.has_dead", [&] { w.person(w.living.back()).deathDay = w.today; });

  // Run-end rules: forge the soul's incarnations into a broken chain.
  Simulation sim2(cfg, 2);
  sim2.generateTown();
  qa::IdlePolicy idle;
  sim2.startRun(&idle);
  sim2.stepYears(30);
  World& w2 = sim2.world();
  Soul& soul = w2.soul(w2.playerSoul);
  auto expectEnd = [&](const char* rule, bool found) {
    qa::Violations v;
    if (found) qa::checkRunEnd(sim2, v);
    const bool caught = found && v.byRule.count(rule) > 0;
    std::printf("selftest %-32s %s\n", rule, caught ? "caught" : (found ? "MISSED" : "MISSED (no setup)"));
    failed += !caught;
  };
  // A stranger born within a year of a death: a gap under two years, no loop.
  PersonId dead = kNone, stranger = kNone;
  for (const Person& a : w2.people) {
    if (a.deathDay == kNone || a.suicide) continue;
    for (const Person& b : w2.people)
      if (b.birthDay > a.deathDay && b.birthDay - a.deathDay < kDaysPerYear && b.father != a.id && b.mother != a.id &&
          (b.father == kNone || (w2.person(b.father).father != a.id && w2.person(b.father).mother != a.id)) &&
          (b.mother == kNone || (w2.person(b.mother).father != a.id && w2.person(b.mother).mother != a.id))) {
        dead = a.id;
        stranger = b.id;
        break;
      }
    if (dead != kNone) break;
  }
  if (dead != kNone) soul.incarnations = {dead, stranger};
  expectEnd("gap.under_two_years_without_loop", dead != kNone);
  // A suicide on the day their child is born, reborn as that child.
  PersonId parent = kNone, child = kNone;
  for (const Person& c : w2.people)
    if (c.mother != kNone && c.birthDay > 0) { parent = c.mother; child = c.id; break; }
  if (parent != kNone) {
    w2.person(parent).deathDay = w2.person(child).birthDay;
    w2.person(parent).suicide = true;
    soul.incarnations = {parent, child};
  }
  expectEnd("loop.rewarded_suicide", parent != kNone);
  return failed;
}

struct Job {
  std::string policy;
  uint64_t seed;
  bool rerun; // determinism rerun
};

// Runs a job and writes "R,...", "L,...", "V,..." lines to a file.
void runJob(const SimConfig& cfg, const Job& j, const Options& opt, const std::string& path) {
  std::vector<LifeRow> lives;
  qa::Violations v;
  qa::PlayOptions play = opt.play;
  NarrativeSources narrative;
  if (!opt.narrativeDir.empty()) {
    auto slurp = [&](const char* name, std::string& out) {
      std::ifstream in(opt.narrativeDir + "/" + name);
      std::stringstream ss;
      ss << in.rdbuf();
      out = ss.str();
    };
    slurp("legacy_templates.json", narrative.legacyTemplates);
    slurp("gossip.json", narrative.gossip);
    slurp("life_events.json", narrative.lifeEvents);
    slurp("achievements.json", narrative.achievements);
    slurp("town.json", narrative.town);
    slurp("sim_fallbacks.json", narrative.simFallbacks);
    play.narrative = &narrative;
  }
  if (opt.likeness)
    play.attachLikeness = [](World& w) {
      auto faces = std::make_shared<CharacterLikeness>();
      faces->attach(w);
      return std::shared_ptr<void>(faces);
    };
  play.saveCheck = opt.saveCheck && !j.rerun;
  const RunRow r = qa::playRun(cfg, j.policy, j.seed, play, lives, v);
  std::ofstream f(path);
  f << (j.rerun ? "D," : "R,") << runLine(r, v) << "\n";
  if (j.rerun) return;
  for (const auto& l : lives) f << "L," << lifeLine(r, l) << "\n";
  for (const auto& e : r.eventCounts) f << "E," << r.policy << "," << r.seed << "," << e.first << "," << e.second << "\n";
  const std::string vl = violationLines(r, v);
  for (const auto& line : split(vl, '\n')) f << "V," << line << "\n";
}

} // namespace

int main(int argc, char** argv) {
  Options opt;
  if (!parseArgs(argc, argv, opt)) return 2;
  SimConfig cfg;
  if (!loadConfig(opt.configPath, cfg)) return 2;
#ifndef _WIN32
#endif
  std::filesystem::create_directories(opt.out + "/jobs");
  int failures = 0;
  if (opt.selftest) return selfTest() ? 1 : 0;

  if (opt.probes) {
    const auto results = qa::runProbes(cfg);
    std::ofstream f(opt.out + "/probes.csv");
    f << "id,status,severity,title,detail\n";
    for (const auto& p : results) {
      f << p.id << "," << p.status << "," << p.severity << "," << csvq(p.title) << "," << csvq(p.detail) << "\n";
      std::printf("probe %-28s %-6s %s\n", p.id.c_str(), p.status.c_str(), p.title.c_str());
    }
  }
  if (!opt.sweep) return 0;

  std::vector<Job> jobs;
  for (const auto& p : opt.policies)
    for (int s = opt.seedLo; s <= opt.seedHi; ++s) jobs.push_back({p, uint64_t(s), false});
  for (const auto& p : opt.policies)
    for (int s = opt.seedLo; s < opt.seedLo + opt.determinism && s <= opt.seedHi; ++s) jobs.push_back({p, uint64_t(s), true});

  const auto t0 = std::chrono::steady_clock::now();
  std::vector<std::string> crashes;
#ifndef _WIN32
  std::vector<std::pair<pid_t, size_t>> running;
  size_t next = 0, done = 0;
  auto reap = [&](bool block) {
    int status = 0;
    const pid_t pid = waitpid(-1, &status, block ? 0 : WNOHANG);
    if (pid <= 0) return false;
    for (size_t i = 0; i < running.size(); ++i) {
      if (running[i].first != pid) continue;
      const Job& j = jobs[running[i].second];
      if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        char buf[256];
        std::snprintf(buf, sizeof buf, "%s,%llu,%s%d", j.policy.c_str(), (unsigned long long)j.seed,
                      WIFSIGNALED(status) ? "signal " : "exit ", WIFSIGNALED(status) ? WTERMSIG(status) : WEXITSTATUS(status));
        crashes.push_back(buf);
      }
      running.erase(running.begin() + long(i));
      ++done;
      break;
    }
    return true;
  };
  while (next < jobs.size() || !running.empty()) {
    while (next < jobs.size() && int(running.size()) < opt.jobs) {
      const std::string path = opt.out + "/jobs/" + std::to_string(next) + ".txt";
      std::fflush(stdout);
      const pid_t pid = fork();
      if (pid < 0) {
        crashes.push_back(jobs[next].policy + "," + std::to_string(jobs[next].seed) + ",could not fork");
        ++next;
        ++done;
        continue;
      }
      if (pid == 0) {
        runJob(cfg, jobs[next], opt, path);
        std::_Exit(0);
      }
      running.push_back({pid, next});
      ++next;
    }
    reap(true);
    std::fprintf(stderr, "\r%zu/%zu runs", done, jobs.size());
  }
  std::fprintf(stderr, "\n");
#else
  for (size_t i = 0; i < jobs.size(); ++i) runJob(cfg, jobs[i], opt, opt.out + "/jobs/" + std::to_string(i) + ".txt");
#endif

  // Gather in job order, so output is identical however many jobs ran at once.
  std::ofstream runs(opt.out + "/runs.csv"), livesCsv(opt.out + "/lives.csv"), viol(opt.out + "/violations.csv"),
      det(opt.out + "/determinism.csv"), crash(opt.out + "/crashes.csv"), events(opt.out + "/events.csv");
  events << "policy,seed,event,count\n";
  runs << "policy,seed,lives,end,years,final_pop,peak_pop,min_pop,hash,wall_s,facts,records,people_ever,violations,stuck,achievements,stuck_why,save_checks,save_bytes_max,save_bytes_final\n";
  livesCsv << "policy,seed,life,sex,age_at_death,death_kind,children,married,gap_years_after,omens_met,omens,choice_unlocked,"
              "beats,beats_per_year,longest_quiet_years,first_bond_age,first_child_age,echoes_at_12,achievements_earned,"
              "real_minutes_standard,skip_wall_s,life_events,cause,loop_after\n";
  viol << "policy,seed,rule,count,examples\n";
  det << "policy,seed,hash_first,hash_rerun,match\n";
  crash << "policy,seed,how\n";
  std::map<std::string, std::string> firstHash;
  for (size_t i = 0; i < jobs.size(); ++i) {
    std::ifstream in(opt.out + "/jobs/" + std::to_string(i) + ".txt");
    std::string line;
    while (std::getline(in, line)) {
      if (line.size() < 2) continue;
      const std::string body = line.substr(2);
      const auto cols = split(body, ',');
      const std::string key = cols.size() > 1 ? cols[0] + "," + cols[1] : "";
      if (line[0] == 'R') { runs << body << "\n"; if (cols.size() > 8) firstHash[key] = cols[8]; }
      else if (line[0] == 'L') livesCsv << body << "\n";
      else if (line[0] == 'V') viol << body << "\n";
      else if (line[0] == 'E') events << body << "\n";
      else if (line[0] == 'D' && cols.size() > 8) {
        if (!firstHash.count(key)) continue; // the original run crashed: already counted
        const bool match = firstHash[key] == cols[8];
        det << key << "," << firstHash[key] << "," << cols[8] << "," << (match ? 1 : 0) << "\n";
        if (!match) ++failures;
      }
    }
    std::remove((opt.out + "/jobs/" + std::to_string(i) + ".txt").c_str());
  }
  for (const auto& c : crashes) crash << c << "\n";
  failures += int(crashes.size());
  const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  std::printf("%zu runs in %.1f s, %zu crashed. CSVs in %s/. Report: python3 Tools/QA/report.py %s\n", jobs.size(), secs,
              crashes.size(), opt.out.c_str(), opt.out.c_str());
  return failures ? 1 : 0;
}
