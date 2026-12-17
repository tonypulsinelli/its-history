// Translation checker (LOC-05a). It's History, a game by Apoth/TP.
//
// A translation is a string table with the same Key,SourceString,Comment,MaxChars
// columns as the English one, where SourceString holds the translated text:
//
//   Data/Localization/Translations/<culture>/<Table>.csv
//     paired by key with Data/Localization/StringTables/<Table>.csv
//
// checkTranslation() checks one row; checkTranslationTable() pairs a whole
// table. Nothing here formats text: the rules only make sure a translation can
// never fail at run time where the English would not.
#pragma once

#include "ItsHistoryLocalization/Format.h"
#include "ItsHistoryLocalization/StringTable.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace ih {
namespace loc {

// Issues of one translated row. Offsets point into target.
// Errors:
//   - culture is not a supported culture;
//   - target is empty while source is not;
//   - target fails validate();
//   - the argument names of source and target differ (the sets must be equal);
//   - an argument is a plural/ordinal selector in one text and a gender
//     selector in the other;
//   - a |plural block lacks a form for a category in requiredCategories(culture,
//     false), an |ordinal block one in requiredCategories(culture, true);
//   - a |gender block does not have exactly 3 forms (reported by validate());
//   - source contains "Apoth/TP" and target does not (the credit is verbatim).
// Warnings:
//   - target is byte-identical to source (untranslated), unless the source has
//     no letters outside args and "Apoth/TP" (only args, digits, punctuation);
//   - a |plural or |ordinal form the culture never selects (dead text).
std::vector<Issue> checkTranslation(std::string_view source, std::string_view target, std::string_view culture);

struct RowIssue {
  std::string key;  // empty for an issue of the whole file
  Issue issue;
};

struct TableCheck {
  size_t total = 0;       // rows in the English table
  size_t translated = 0;  // English rows that have a translated row
  size_t stale = 0;       // translated rows whose key is not in English (warnings)
  std::vector<RowIssue> issues;  // in English row order, then stale rows
  size_t errors() const;
  size_t warnings() const;
};

// Pairs rows by key. An English row with no translated row only counts as
// untranslated (total - translated); it is not an issue.
TableCheck checkTranslationTable(const StringTable& english, const StringTable& translated,
                                 std::string_view culture);

} // namespace loc
} // namespace ih
