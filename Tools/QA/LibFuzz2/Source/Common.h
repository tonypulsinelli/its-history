// QA LibFuzz2 (It's History, a game by Apoth/TP; owner: QA studio).
// Shared bits for the per-library drivers: a splitmix64 stream (never
// <random>), edge-value pickers, FAIL/KNOWN reporting and a child-process
// probe for inputs that crash or hang (so a known crash keeps ctest green).
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace qa {

struct Mix {
  uint64_t s;
  explicit Mix(uint64_t seed) : s(seed) {}
  uint64_t next() {
    uint64_t z = (s += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
  }
  double unit() { return double(next() >> 11) * (1.0 / 9007199254740992.0); }
  // Uniform in [lo, hi] (inclusive).
  int range(int lo, int hi) { return lo + int(next() % uint64_t(int64_t(hi) - lo + 1)); }
  bool chance(double p) { return unit() < p; }
  double uniform(double lo, double hi) { return lo + (hi - lo) * unit(); }
  // Mostly sane values in [lo, hi]; sometimes an edge (NaN, inf, negative, huge, denormal).
  double edgeDouble(double lo, double hi);
  // Any of the edge values above, never a sane one.
  double nastyDouble();
  std::string randomString(size_t maxLen);
  std::string mutate(const std::string& text);
};

// One finding the QA studio has filed. A check that fails with a known id
// prints KNOWN (counted, once per id) instead of FAIL, so ctest stays green.
struct Known {
  const char* id;
  const char* summary;
};

class Report {
public:
  explicit Report(const char* lib) : lib_(lib) {}
  // Returns ok. `id` empty: a new failure (FAIL). `id` set: a filed finding.
  bool check(bool ok, const std::string& what, const std::string& repro, const char* knownId = nullptr);
  void note(const std::string& s);
  int fails() const { return fails_; }
  int checks() const { return checks_; }
  int knownHits() const { return int(knownSeen_.size()); }
  const char* lib() const { return lib_; }
  void summary() const;

private:
  const char* lib_;
  int checks_ = 0, fails_ = 0, failsPrinted_ = 0;
  std::vector<std::string> knownSeen_;
  std::vector<int> knownCount_;
  std::vector<std::string> knownChecked_; // known ids whose checks ran (hit or not)
};

enum class ProbeResult { Ok, Crashed, Hung, Skipped };
const char* toString(ProbeResult r);
// Runs fn in a child process (POSIX fork) with a wall-clock limit in milliseconds. Skipped on
// platforms without fork. The child's stderr is silenced unless QA_VERBOSE is set.
ProbeResult probe(const std::function<void()>& fn, int millis);

bool readFile(const std::string& path, std::string& out);
std::string fmt(double v);

int runGameplay(uint64_t seed, int scale);
int runNpc(uint64_t seed, int scale);
int runBuild(uint64_t seed, int scale);
int runUi(uint64_t seed, int scale);
int runAnimation(uint64_t seed, int scale);

} // namespace qa

#ifndef QA_REPO_DIR
#define QA_REPO_DIR "."
#endif
