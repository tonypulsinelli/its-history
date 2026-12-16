// CLDR plural categories for integer counts. It's History, a game by Apoth/TP.
//
// Engine-free, deterministic, integer math only. A count is an integer value n
// shown with v visible fraction digits that are all zero ("1.0" is n = 1, v = 1),
// so in CLDR terms i = |n|, f = t = 0, e = 0. Negative counts use |n|.
#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace ih {
namespace loc {

enum class PluralCategory : uint8_t { Zero, One, Two, Few, Many, Other };

// "zero", "one", "two", "few", "many", "other".
const char* categoryName(PluralCategory c);
// Inverse of categoryName (exact, lower case). False for anything else.
bool parseCategory(std::string_view name, PluralCategory& out);

// The supported culture a tag resolves to ("en-GB" -> "en", "PT_br" -> "pt-BR",
// "zh-TW" -> "zh-Hant"). Case-insensitive, '_' == '-', subtags are stripped from
// the right until one matches. Unknown tags resolve to "en".
const char* resolveCulture(std::string_view tag);
// True when the tag (or a parent of it) is one we have rules for.
bool isSupportedCulture(std::string_view tag);
// The canonical culture ids, in a fixed order.
const std::vector<const char*>& supportedCultures();

// Cardinal category ("1 apple", "5 apples").
PluralCategory pluralCategory(std::string_view culture, int64_t n, int visibleFractionDigits = 0);
// Ordinal category ("1st", "2nd", "3rd", "4th").
PluralCategory ordinalCategory(std::string_view culture, int64_t n);

} // namespace loc
} // namespace ih
