// QA-owned edge-input harness for the engine-independent studio libraries
// (It's History, a game by Apoth/TP). Owner: QA. Never edits Libs/.
//
// Each driver calls one lib's public API with edge inputs and checks what its
// header comments promise. A broken promise prints
//   FAIL <lib> <check>: <what> | repro: <one line>
// unless it is a finding QA has already filed: then it prints KNOWN once per
// finding (with the first repro) and does not fail the run. A known finding
// that no longer reproduces prints NOTE, so stale entries get removed.
//
// Some known findings hang, crash or are undefined behaviour (float to int of
// NaN, signed overflow). Those probes only run with --probe-known, so the
// default run (the ctest) stays clean under ASan/UBSan; without the flag they
// print KNOWN ... (probe skipped).
//
// Deterministic: inputs come from splitmix64 with fixed seeds, never <random>.
#pragma once

#include <algorithm>
#include <cinttypes>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <string>
#include <vector>

namespace qa {

const double kNaN = std::numeric_limits<double>::quiet_NaN();
const double kInf = std::numeric_limits<double>::infinity();

struct SplitMix {
  uint64_t s;
  explicit SplitMix(uint64_t seed) : s(seed) {}
  uint64_t next() {
    uint64_t z = (s += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
  }
  double unit() { return double(next() >> 11) * (1.0 / 9007199254740992.0); }
  double range(double lo, double hi) { return lo + (hi - lo) * unit(); }
  int irange(int lo, int hi) { return lo + int(next() % uint64_t(int64_t(hi) - lo + 1)); }
  // A double that is often an edge value: 0, +-1, huge, tiny, NaN, inf, or plain.
  double edgy(double lo, double hi) {
    static const double kEdges[] = {0.0, -0.0, 1.0, -1.0, 0.5, 1e-300, -1e-300, 1e9, -1e9, 1e300, -1e300};
    const uint64_t pick = next() % 16;
    if (pick < 11) return kEdges[pick];
    if (pick == 11) return range(lo - (hi - lo), hi + (hi - lo));
    return range(lo, hi);
  }
};

struct Known {
  const char* id;
  const char* summary;
};

class Harness {
public:
  Harness(const char* lib, std::vector<Known> known, int argc, char** argv) : lib_(lib), known_(std::move(known)) {
    for (int i = 1; i < argc; ++i) {
      if (std::strcmp(argv[i], "--probe-known") == 0) probeKnown_ = true;
      else if (std::strcmp(argv[i], "--verbose") == 0) verbose_ = true;
    }
  }

  bool probeKnown() const { return probeKnown_; }
  bool verbose() const { return verbose_; }

  // A promise from a header. `known` is a finding id from the known list, or
  // nullptr for a check that must hold.
  bool check(bool ok, const char* check, const char* known, const char* fmt, ...)
#if defined(__GNUC__)
      __attribute__((format(printf, 5, 6)))
#endif
  {
    ++checks_;
    if (known) seen_[known] += 0; // the check ran
    if (ok) return true;
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (known && isKnown(known)) {
      if (seen_[known]++ == 0) std::printf("KNOWN %s %s [%s]: %s | repro: %s\n", lib_, check, known, summary(known), buf);
      return false;
    }
    ++fails_;
    ++failsByCheck_[check];
    if (failsByCheck_[check] <= 5) std::printf("FAIL %s %s: repro: %s\n", lib_, check, buf);
    return false;
  }

  // A known finding whose probe hangs, crashes or is UB: only run on request.
  bool probe(const char* known, const char* repro) {
    if (probeKnown_) {
      seen_[known] += 0;
      return true;
    }
    if (seen_[known]++ == 0)
      std::printf("KNOWN %s [%s]: %s | repro: %s (probe skipped; --probe-known runs it)\n", lib_, known, summary(known), repro);
    return false;
  }
  // After a --probe-known probe that did not hang or crash: report what it showed.
  void probed(const char* known, bool reproduced, const char* what) {
    if (reproduced) {
      if (seen_[known]++ == 0) std::printf("KNOWN %s [%s]: %s | probe: %s\n", lib_, known, summary(known), what);
    } else if (seen_[known]++ == 0) {
      std::printf("PROBE %s [%s]: ran without a visible symptom (%s); UB shows only under QA_SANITIZE\n", lib_, known, what);
    }
  }

  int finish() {
    for (const Known& k : known_) {
      auto it = seen_.find(k.id);
      if (it == seen_.end()) std::printf("NOTE %s [%s] was never checked: wire it up or drop it\n", lib_, k.id);
      else if (it->second == 0)
        std::printf("NOTE %s [%s] no longer reproduces: confirm the fix and drop it from the known list\n", lib_, k.id);
    }
    for (const auto& f : failsByCheck_) std::printf("FAIL %s %s: %d failures in all\n", lib_, f.first.c_str(), f.second);
    std::printf("%s %s: %d checks, %d failures\n", fails_ ? "FAIL" : "PASS", lib_, checks_, fails_);
    return fails_ ? 1 : 0;
  }

private:
  bool isKnown(const char* id) const {
    for (const Known& k : known_)
      if (std::strcmp(k.id, id) == 0) return true;
    return false;
  }
  const char* summary(const char* id) const {
    for (const Known& k : known_)
      if (std::strcmp(k.id, id) == 0) return k.summary;
    return "?";
  }

  const char* lib_;
  std::vector<Known> known_;
  std::map<std::string, int> seen_, failsByCheck_;
  int checks_ = 0, fails_ = 0;
  bool probeKnown_ = false, verbose_ = false;
};

inline bool finite(double x) { return std::isfinite(x); }
inline bool in01(double x) { return x >= 0.0 && x <= 1.0; }
inline bool inRange(double x, double lo, double hi) { return x >= lo && x <= hi; }

// Bitwise equality (NaN == NaN with the same payload): for determinism checks.
inline bool same(double a, double b) { return std::memcmp(&a, &b, sizeof a) == 0; }

inline const std::vector<double>& edgeDoubles() {
  static const std::vector<double> v = {0.0, -0.0, 1.0, -1.0, 0.5, 23.999999, 24.0, 25.0, -24.0, 1e9, -1e9,
                                        1e17, 1e300, -1e300, 1e-300, kNaN, kInf, -kInf};
  return v;
}
inline const std::vector<int>& edgeInts() {
  static const std::vector<int> v = {0, 1, 2, -1, -2, 3, 4, 5, 7, 8, 23, 24, 25, 80, 365, 366, 500, 1000000000,
                                     std::numeric_limits<int>::max(), std::numeric_limits<int>::min()};
  return v;
}

}  // namespace qa
