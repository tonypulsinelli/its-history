// Deterministic exp/log/pow for the sim. The C runtimes of GCC (glibc), Clang
// and MSVC may round std::exp/std::pow/std::log differently in the last bit,
// which over millions of chance rolls would split histories between platforms.
// These use only +, -, *, / and exact frexp/ldexp/floor, which IEEE 754 makes
// identical everywhere (with FP contraction off, see CLAUDE.md).
#pragma once
#include <cmath>

namespace ih {
namespace det {

constexpr double kLn2Hi = 6.93147180369123816490e-01;
constexpr double kLn2Lo = 1.90821492927058770002e-10;
constexpr double kInvLn2 = 1.44269504088896338700e+00;

inline double exp(double x) {
  if (x > 700.0) x = 700.0;
  if (x < -700.0) return 0.0;
  const double k = std::floor(x * kInvLn2 + 0.5);
  const double r = (x - k * kLn2Hi) - k * kLn2Lo; // |r| <= ~0.35
  // Taylor series, Horner form, to r^16.
  double sum = 1.0;
  for (int n = 16; n >= 1; --n) sum = 1.0 + sum * r / double(n);
  return std::ldexp(sum, int(k));
}

inline double log(double x) {
  if (!(x > 0.0)) return -1e300;
  int e = 0;
  double m = std::frexp(x, &e); // x = m * 2^e, m in [0.5, 1)
  if (m < 0.70710678118654752440) {
    m *= 2.0;
    e -= 1;
  }
  const double s = (m - 1.0) / (m + 1.0); // |s| <= 0.1716
  const double s2 = s * s;
  double sum = 0.0;
  for (int n = 41; n >= 1; n -= 2) sum = 1.0 / double(n) + s2 * sum;
  return 2.0 * s * sum + double(e) * kLn2Hi + double(e) * kLn2Lo;
}

inline double pow(double base, double exponent) {
  if (base <= 0.0) return 0.0;
  return det::exp(exponent * det::log(base));
}

inline double powi(double base, int n) {
  double r = 1.0;
  for (int i = 0; i < n; ++i) r *= base;
  return r;
}

} // namespace det
} // namespace ih
