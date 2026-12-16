#include "ItsHistoryVFX/Math.h"

namespace ihv {

double frac(double x) {
  // Truncate toward zero through int64 (exact below 2^52), then fix negatives.
  if (!(x < 4503599627370496.0 && x > -4503599627370496.0)) return 0.0; // also NaN and inf
  const double t = double(int64_t(x));
  double f = x - t;
  if (f < 0.0) f += 1.0;
  if (f >= 1.0) f = 0.0;
  return f;
}

double wrap(double x, double period) {
  if (period <= 0.0) return 0.0;
  return frac(x / period) * period;
}

double wrapSigned(double x, double period) {
  if (period <= 0.0) return 0.0;
  return wrap(x + period * 0.5, period) - period * 0.5;
}

// sin on [-pi, pi] by reducing to [-pi/2, pi/2] and a degree-11 Taylor
// polynomial (error < 6e-8 at the edge, far below anything visible).
double sin(double x) {
  double r = wrapSigned(x, kTwoPi); // [-pi, pi)
  if (r > kPi * 0.5) r = kPi - r;
  else if (r < -kPi * 0.5) r = -kPi - r;
  const double r2 = r * r;
  // Horner: r(1 - r2/6(1 - r2/20(1 - r2/42(1 - r2/72(1 - r2/110)))))
  double p = 1.0 - r2 / 110.0;
  p = 1.0 - r2 / 72.0 * p;
  p = 1.0 - r2 / 42.0 * p;
  p = 1.0 - r2 / 20.0 * p;
  p = 1.0 - r2 / 6.0 * p;
  return r * p;
}

double cos(double x) { return sin(x + kPi * 0.5); }

double sqrt(double x) {
  if (!(x > 0.0)) return 0.0;
  // Start from a power-of-two estimate, then Newton.
  double g = 1.0;
  while (g * g < x) g *= 2.0;
  while (g * g > x * 4.0) g *= 0.5;
  for (int i = 0; i < 8; ++i) g = 0.5 * (g + x / g);
  return g;
}

uint64_t hash64(uint64_t x) {
  x += 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}

uint64_t hashCombine(uint64_t a, uint64_t b) { return hash64(a ^ (hash64(b) + 0x632BE59BD9B4E019ull)); }

double unit(uint64_t h) { return double(h >> 11) * (1.0 / 9007199254740992.0); }

static int hexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

Rgb hexToRgb(const char* hex) {
  Rgb out;
  if (!hex || hex[0] != '#') return out;
  int v[6];
  for (int i = 0; i < 6; ++i) {
    if (!hex[1 + i]) return out;
    v[i] = hexDigit(hex[1 + i]);
    if (v[i] < 0) return out;
  }
  out.r = double(v[0] * 16 + v[1]) / 255.0;
  out.g = double(v[2] * 16 + v[3]) / 255.0;
  out.b = double(v[4] * 16 + v[5]) / 255.0;
  return out;
}

Rgb mix(const Rgb& a, const Rgb& b, double t) { return Rgb{lerp(a.r, b.r, t), lerp(a.g, b.g, t), lerp(a.b, b.b, t)}; }

} // namespace ihv
