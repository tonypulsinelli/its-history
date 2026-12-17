// Deterministic maths for VFX. Only + - * / and comparisons, so GCC, Clang and
// MSVC give the same bits (with -ffp-contract=off / /fp:precise). No <cmath>
// transcendental calls: C runtimes round those differently.
#pragma once

#include <cstdint>

namespace ihv {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 6.28318530717958647692;

inline double clamp(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline double clamp01(double v) { return clamp(v, 0.0, 1.0); }
inline double lerp(double a, double b, double t) { return a + (b - a) * t; }
inline double absd(double v) { return v < 0.0 ? -v : v; }
// v if finite, else fallback (NaN and +-inf never reach a cast or a count).
inline double finiteOr(double v, double fallback) { return (v < 1e300 && v > -1e300) ? v : fallback; }
inline double mind(double a, double b) { return a < b ? a : b; }
inline double maxd(double a, double b) { return a > b ? a : b; }

// Hermite 0..1 between edges.
inline double smoothstep(double e0, double e1, double x) {
  if (e1 == e0) return x < e0 ? 0.0 : 1.0;
  const double t = clamp01((x - e0) / (e1 - e0));
  return t * t * (3.0 - 2.0 * t);
}

// x - floor(x), without std::floor (exact for |x| < 2^52).
double frac(double x);
// Wrap x into [0, period).
double wrap(double x, double period);
// Wrap x into [-period/2, period/2).
double wrapSigned(double x, double period);

// sin and cos to ~6e-8, from a fixed polynomial (same bits everywhere).
double sin(double x);
double cos(double x);

// Square root by Newton steps from a fixed start (std::sqrt is IEEE exact on
// every compiler, but keep the lib free of <cmath> so the rule is simple).
double sqrt(double x);

// Stateless 64-bit hash (SplitMix64 finaliser). Same input, same output.
uint64_t hash64(uint64_t x);
uint64_t hashCombine(uint64_t a, uint64_t b);
// Uniform 0..1 from a hash (53 bits).
double unit(uint64_t h);

// Linear sRGB-agnostic colour, components 0..1 (sRGB as authored).
struct Rgb {
  double r = 0.0, g = 0.0, b = 0.0;
};
// "#RRGGBB" -> Rgb. Returns black on a malformed string.
Rgb hexToRgb(const char* hex);
Rgb mix(const Rgb& a, const Rgb& b, double t);

} // namespace ihv
