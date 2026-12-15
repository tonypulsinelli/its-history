#include "ItsHistory/Random.h"

namespace ih {

uint64_t mix64(uint64_t x) {
  x += 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}

void Rng::reseed(uint64_t seed) {
  uint64_t x = seed;
  for (int i = 0; i < 4; ++i) {
    x = mix64(x);
    state[i] = x;
  }
}

static inline uint64_t rotl(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }

uint64_t Rng::next() {
  const uint64_t result = rotl(state[1] * 5, 7) * 9;
  const uint64_t t = state[1] << 17;
  state[2] ^= state[0];
  state[3] ^= state[1];
  state[1] ^= state[2];
  state[0] ^= state[3];
  state[2] ^= t;
  state[3] = rotl(state[3], 45);
  return result;
}

int Rng::range(int lo, int hi) {
  if (hi <= lo) return lo;
  const uint64_t span = uint64_t(int64_t(hi) - int64_t(lo) + 1);
  return lo + int(next() % span);
}

double Rng::normal(double mean, double sd) {
  // Draw in a fixed order: operands of + are unsequenced in C++.
  double s = uniform();
  s += uniform();
  s += uniform();
  s += uniform(); // mean 2, var 1/3
  return mean + sd * (s - 2.0) * 1.7320508075688772;
}

int Rng::weighted(const std::vector<double>& weights) {
  double total = 0;
  for (double x : weights) total += x > 0 ? x : 0;
  if (total <= 0) return -1;
  double r = uniform() * total;
  for (size_t i = 0; i < weights.size(); ++i) {
    const double x = weights[i] > 0 ? weights[i] : 0;
    if (r < x) return int(i);
    r -= x;
  }
  for (size_t i = weights.size(); i-- > 0;)
    if (weights[i] > 0) return int(i);
  return -1;
}

} // namespace ih
