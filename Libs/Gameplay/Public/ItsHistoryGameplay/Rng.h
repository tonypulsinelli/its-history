// Stateless, deterministic rolls for gameplay-only outcomes (stance variance,
// a Thrill dare's scrape, beat picks). Keyed by the person's stable sim seed
// (ih::Person::seed), the sim day and a salt, so the same life replays the
// same way and nothing is drawn from World::rng: the sim's State hash is never
// touched. Anything that changes a life's outcome still goes through the sim.
#pragma once

#include <cstdint>

namespace ihg {

inline uint64_t mix64(uint64_t x) {
  x += 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}

inline uint64_t hashKey(uint64_t seed, int64_t day, uint64_t salt) {
  uint64_t h = mix64(seed);
  h = mix64(h ^ uint64_t(day));
  return mix64(h ^ salt);
}

// Uniform in [0, 1): the top 53 bits, exact on every compiler.
inline double roll01(uint64_t seed, int64_t day, uint64_t salt) {
  return double(hashKey(seed, day, salt) >> 11) * (1.0 / 9007199254740992.0);
}

// Compile-time salt from a short tag (FNV-1a), e.g. salt("stance").
constexpr uint64_t salt(const char* s, uint64_t h = 0xCBF29CE484222325ull) {
  return *s ? salt(s + 1, (h ^ uint64_t(uint8_t(*s))) * 0x100000001B3ull) : h;
}

} // namespace ihg
