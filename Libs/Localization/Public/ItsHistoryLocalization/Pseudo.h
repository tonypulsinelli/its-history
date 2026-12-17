// Pseudo-localization, identical to Tools/Localization (Python). It's History,
// a game by Apoth/TP. Rules (Data/Localization/pseudo_vectors.json):
//   1. wrap in "[" ... "]";
//   2. ASCII letters in visible text -> accented look-alikes (pseudoMap());
//   3. pad with '~' before the "]": L = visible code points (args and format
//      syntax excluded, the longest form of a plural/ordinal/gender block),
//      add ceil(L*0.4) if L <= 20 else ceil(L*0.3);
//   4. {args}, modifier names, keys ("one="), quotes, separators and escapes are
//      copied verbatim, form texts are pseudo-localized;
//   5. "Apoth/TP" is copied verbatim (it still counts toward L).
#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace ih {
namespace loc {

std::string pseudoLocalize(std::string_view pattern);

// The accent for an ASCII letter (UTF-8), or nullptr for any other byte.
const char* pseudoMap(char c);
// Tildes added for a visible length L.
size_t pseudoPadding(size_t visibleLength);

} // namespace loc
} // namespace ih
