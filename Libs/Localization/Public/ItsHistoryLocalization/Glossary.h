// Translator glossary (Data/Localization/glossary.json). It's History, a game by Apoth/TP.
//
//   {"schema": "its-history/localization/glossary@1", "credit": "Apoth/TP",
//    "terms": [{"id": "...", "term": "...", "kind": "doNotTranslate" | "translateConsistently" | "properNoun",
//               "definition": "...", "note": "...", "forms": ["optional", "short forms"]}]}
//
// checkGlossary() compares an English source with its translation:
//   - doNotTranslate: each form present in the English must appear verbatim in
//     the translation (error);
//   - properNoun: likewise, but a warning (a culture's guide may adapt a name);
//   - translateConsistently: not checked by code (a reviewer's job).
// A form is the term itself plus every entry of "forms". A leading "The " is not
// part of a form ("The Undertow" matches "the Undertow"; the article is
// translated). Matching is case-sensitive and on whole words: the bytes before
// and after must not be ASCII letters or digits.
#pragma once

#include "ItsHistoryLocalization/Format.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ih {
namespace loc {

enum class GlossaryKind : uint8_t { DoNotTranslate, TranslateConsistently, ProperNoun };
const char* glossaryKindName(GlossaryKind k);  // "doNotTranslate", ...
bool parseGlossaryKind(std::string_view name, GlossaryKind& out);

struct GlossaryTerm {
  std::string id;
  std::string term;
  GlossaryKind kind = GlossaryKind::TranslateConsistently;
  std::vector<std::string> forms;  // extra surface forms checked like term
};

struct Glossary {
  std::vector<GlossaryTerm> terms;  // file order
};

// False and error set on malformed JSON, a wrong "schema", a term without id,
// term or a valid kind, or a duplicate id. definition and note are not kept.
bool readGlossaryJson(std::string_view json, Glossary& out, std::string& error);

// True when form (after dropping a leading "The ") occurs in text as a whole word.
bool containsTerm(std::string_view text, std::string_view form);

// Issues of one translated row against the glossary (offsets are 0).
std::vector<Issue> checkGlossary(std::string_view source, std::string_view target, const Glossary& glossary);

} // namespace loc
} // namespace ih
