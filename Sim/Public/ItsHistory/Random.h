#pragma once
// Deterministic PRNG (xoshiro256** seeded by SplitMix64). Never use std::rand or
// <random> distributions in the sim: their output differs between standard
// libraries, which would break replays and guaranteed causal loops.
#include <cstddef>
#include <cstdint>
#include <vector>

#include "ItsHistory/Types.h" // IH_API

namespace ih {

class IH_API Rng {
public:
  explicit Rng(uint64_t seed = 0x1234ABCDull) { reseed(seed); }

  void reseed(uint64_t seed);
  uint64_t next();
  // Uniform double in [0, 1).
  double uniform() { return double(next() >> 11) * (1.0 / 9007199254740992.0); }
  double uniform(double lo, double hi) { return lo + (hi - lo) * uniform(); }
  // Uniform int in [lo, hi] inclusive.
  int range(int lo, int hi);
  bool chance(double p) { return p > 0.0 && uniform() < p; }
  // Approximately normal (Irwin-Hall of 4), no transcendental functions.
  double normal(double mean, double sd);
  // Index chosen by non-negative weights; returns -1 if all weights are 0.
  int weighted(const std::vector<double>& weights);
  template <class T> const T& pick(const std::vector<T>& v) { return v[size_t(range(0, int(v.size()) - 1))]; }

  uint64_t state[4];
};

// Stable 64-bit mix, used for hashing state and deriving sub-seeds.
IH_API uint64_t mix64(uint64_t x);

} // namespace ih
