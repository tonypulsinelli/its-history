// Text length estimates for overflow checks. It's History, a game by Apoth/TP.
#pragma once

#include <cstddef>
#include <string_view>

namespace ih {
namespace loc {

// UTF-8 code points (continuation bytes are not counted).
size_t codePoints(std::string_view utf8);

// Visible length of a format pattern in code points: literal text after escapes,
// each {arg} counted as placeholderWidth (a worst-case name), and for a
// plural/ordinal/gender block its longest form.
size_t visibleLength(std::string_view pattern, size_t placeholderWidth = 8);

struct Fit {
  size_t visible = 0;    // visibleLength(pattern, placeholderWidth)
  size_t estimated = 0;  // ceil(visible * expansionPercent / 100)
  bool fits = true;      // estimated <= maxChars (always true when maxChars <= 0)
};

// expansionPercent 100 = source as is, 130 = German-ish growth.
Fit fits(std::string_view pattern, int maxChars, int expansionPercent = 100, size_t placeholderWidth = 8);

} // namespace loc
} // namespace ih
