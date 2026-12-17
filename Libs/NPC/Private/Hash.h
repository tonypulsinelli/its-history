// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
// Hashed randomness: every roll is a pure function of (seed, day, salt), so a
// person's day never depends on who else is in town or the order of calls.
// One roll per statement (C++ leaves argument order unspecified).
#pragma once

#include <cstdint>

namespace ihnpc {
namespace detail {

inline uint64_t mix(uint64_t z) {
  z += 0x9E3779B97F4A7C15ull;
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}

inline uint64_t hash3(uint64_t a, uint64_t b, uint64_t c) { return mix(a ^ mix(b ^ mix(c))); }

inline double unitOf(uint64_t h) { return double(h >> 11) * (1.0 / 9007199254740992.0); }

struct Roll {
  uint64_t state;
  Roll(uint64_t a, uint64_t b, uint64_t c) : state(hash3(a, b, c)) {}
  double next() {
    state = mix(state);
    return unitOf(state);
  }
  // Uniform in [-1, 1).
  double signedNext() {
    double u = next();
    return u * 2.0 - 1.0;
  }
};

// Salts, so independent decisions don't correlate.
enum Salt : uint64_t {
  kSaltWake = 11, kSaltBed, kSaltSick, kSaltClinic, kSaltEvent, kSaltShift, kSaltLunch,
  kSaltDevotion, kSaltFamily, kSaltFree, kSaltFriend, kSaltJoin, kSaltMood, kSaltIdle,
  kSaltReact, kSaltPregnant, kSaltAngry, kSaltPlace, kSaltChat, kSaltChatTopic, kSaltJourney,
  kSaltUmbrella,
};

} // namespace detail
} // namespace ihnpc
