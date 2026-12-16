// CLDR plural rules (CLDR 44, plurals.xml / ordinals.xml), integer operands only.
// Operands: n = i = |count|, v = visible fraction digits (all zero), f = t = 0, e = 0.
#include "ItsHistoryLocalization/Plural.h"

#include <cstddef>

namespace ih {
namespace loc {
namespace {

enum class Cardinal : uint8_t {
  OneIV0,     // en de nl sv fi:  one: i = 1 and v = 0
  NIs1,       // da nb tr:        one: n = 1   (da: n = 1 or t != 0 and i = 0,1; t = 0 here)
  Es,         // es:              one: n = 1; many: e = 0 and i != 0 and i % 1000000 = 0 and v = 0 or e != 0..5
  ItPtPT,     // it pt-PT:        one: i = 1 and v = 0; many: (as es)
  FrPt,       // fr pt(-BR):      one: i = 0,1; many: (as es)
  Pl,         // pl
  RuUk,       // ru uk
  Cs,         // cs
  Ar,         // ar
  OtherOnly,  // ja ko zh:        other
};

enum class Ordinal : uint8_t {
  En,         // en: one: n % 10 = 1 and n % 100 != 11; two: n % 10 = 2 and n % 100 != 12;
              //     few: n % 10 = 3 and n % 100 != 13
  Fr,         // fr: one: n = 1
  It,         // it: many: n = 11,8,80,800
  Sv,         // sv: one: n % 10 = 1,2 and n % 100 != 11,12
  Uk,         // uk: few: n % 10 = 3 and n % 100 != 13
  OtherOnly,  // de es pt nl da nb fi pl ru cs tr ja ko zh ar: other
};

struct CultureRules {
  const char* tag;        // lower case, '-' separated, for matching
  const char* canonical;  // what resolveCulture returns
  Cardinal cardinal;
  Ordinal ordinal;
};

// Order: canonical cultures first (supportedCultures() lists them), then aliases.
const CultureRules kCultures[] = {
    {"en", "en", Cardinal::OneIV0, Ordinal::En},
    {"de", "de", Cardinal::OneIV0, Ordinal::OtherOnly},
    {"fr", "fr", Cardinal::FrPt, Ordinal::Fr},
    {"es", "es", Cardinal::Es, Ordinal::OtherOnly},
    {"it", "it", Cardinal::ItPtPT, Ordinal::It},
    {"pt-br", "pt-BR", Cardinal::FrPt, Ordinal::OtherOnly},
    {"pt-pt", "pt-PT", Cardinal::ItPtPT, Ordinal::OtherOnly},
    {"nl", "nl", Cardinal::OneIV0, Ordinal::OtherOnly},
    {"sv", "sv", Cardinal::OneIV0, Ordinal::Sv},
    {"da", "da", Cardinal::NIs1, Ordinal::OtherOnly},
    {"nb", "nb", Cardinal::NIs1, Ordinal::OtherOnly},
    {"fi", "fi", Cardinal::OneIV0, Ordinal::OtherOnly},
    {"pl", "pl", Cardinal::Pl, Ordinal::OtherOnly},
    {"ru", "ru", Cardinal::RuUk, Ordinal::OtherOnly},
    {"uk", "uk", Cardinal::RuUk, Ordinal::Uk},
    {"cs", "cs", Cardinal::Cs, Ordinal::OtherOnly},
    {"tr", "tr", Cardinal::NIs1, Ordinal::OtherOnly},
    {"ja", "ja", Cardinal::OtherOnly, Ordinal::OtherOnly},
    {"ko", "ko", Cardinal::OtherOnly, Ordinal::OtherOnly},
    {"zh-hans", "zh-Hans", Cardinal::OtherOnly, Ordinal::OtherOnly},
    {"zh-hant", "zh-Hant", Cardinal::OtherOnly, Ordinal::OtherOnly},
    {"ar", "ar", Cardinal::Ar, Ordinal::OtherOnly},
    // Aliases.
    {"pt", "pt-BR", Cardinal::FrPt, Ordinal::OtherOnly},  // CLDR "pt" is Brazilian
    {"zh", "zh-Hans", Cardinal::OtherOnly, Ordinal::OtherOnly},
    {"zh-cn", "zh-Hans", Cardinal::OtherOnly, Ordinal::OtherOnly},
    {"zh-sg", "zh-Hans", Cardinal::OtherOnly, Ordinal::OtherOnly},
    {"zh-tw", "zh-Hant", Cardinal::OtherOnly, Ordinal::OtherOnly},
    {"zh-hk", "zh-Hant", Cardinal::OtherOnly, Ordinal::OtherOnly},
    {"zh-mo", "zh-Hant", Cardinal::OtherOnly, Ordinal::OtherOnly},
    {"no", "nb", Cardinal::NIs1, Ordinal::OtherOnly},
    {"nn", "nb", Cardinal::NIs1, Ordinal::OtherOnly},
};
constexpr size_t kCanonicalCount = 22;

char lower(char c) { return (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c; }

bool tagEquals(std::string_view a, const char* b) {
  size_t k = 0;
  for (; k < a.size(); ++k) {
    if (b[k] == '\0') return false;
    char c = lower(a[k]);
    if (c == '_') c = '-';
    if (c != b[k]) return false;
  }
  return b[k] == '\0';
}

const CultureRules* lookup(std::string_view tag) {
  while (!tag.empty()) {
    for (const CultureRules& r : kCultures)
      if (tagEquals(tag, r.tag)) return &r;
    const size_t cut = tag.find_last_of("-_");
    if (cut == std::string_view::npos) break;
    tag = tag.substr(0, cut);
  }
  return nullptr;
}

const CultureRules& rulesFor(std::string_view tag) {
  const CultureRules* r = lookup(tag);
  return r ? *r : kCultures[0];
}

uint64_t absU(int64_t n) { return n < 0 ? uint64_t(0) - uint64_t(n) : uint64_t(n); }

// CLDR "many" for es/it/pt/fr: e = 0 and i != 0 and i % 1000000 = 0 and v = 0.
bool millions(uint64_t i, int v) { return v == 0 && i != 0 && i % 1000000 == 0; }

} // namespace

const char* categoryName(PluralCategory c) {
  switch (c) {
    case PluralCategory::Zero: return "zero";
    case PluralCategory::One: return "one";
    case PluralCategory::Two: return "two";
    case PluralCategory::Few: return "few";
    case PluralCategory::Many: return "many";
    case PluralCategory::Other: return "other";
  }
  return "other";
}

bool parseCategory(std::string_view name, PluralCategory& out) {
  static const PluralCategory all[] = {PluralCategory::Zero, PluralCategory::One, PluralCategory::Two,
                                       PluralCategory::Few,  PluralCategory::Many, PluralCategory::Other};
  for (PluralCategory c : all)
    if (name == categoryName(c)) {
      out = c;
      return true;
    }
  return false;
}

const char* resolveCulture(std::string_view tag) { return rulesFor(tag).canonical; }
bool isSupportedCulture(std::string_view tag) { return lookup(tag) != nullptr; }

const std::vector<const char*>& supportedCultures() {
  static const std::vector<const char*> list = [] {
    std::vector<const char*> v;
    for (size_t k = 0; k < kCanonicalCount; ++k) v.push_back(kCultures[k].canonical);
    return v;
  }();
  return list;
}

PluralCategory pluralCategory(std::string_view culture, int64_t count, int v) {
  using P = PluralCategory;
  const uint64_t i = absU(count);  // n = i since f = 0
  const uint64_t m10 = i % 10, m100 = i % 100;
  if (v < 0) v = 0;
  switch (rulesFor(culture).cardinal) {
    case Cardinal::OneIV0:  // one: i = 1 and v = 0
      return (i == 1 && v == 0) ? P::One : P::Other;
    case Cardinal::NIs1:  // one: n = 1
      return i == 1 ? P::One : P::Other;
    case Cardinal::Es:  // one: n = 1; many: millions
      if (i == 1) return P::One;
      return millions(i, v) ? P::Many : P::Other;
    case Cardinal::ItPtPT:  // one: i = 1 and v = 0; many: millions
      if (i == 1 && v == 0) return P::One;
      return millions(i, v) ? P::Many : P::Other;
    case Cardinal::FrPt:  // one: i = 0,1; many: millions
      if (i <= 1) return P::One;
      return millions(i, v) ? P::Many : P::Other;
    case Cardinal::Pl:
      // one: i = 1 and v = 0
      // few: v = 0 and i % 10 = 2..4 and i % 100 != 12..14
      // many: v = 0 and i != 1 and i % 10 = 0..1 or v = 0 and i % 10 = 5..9 or v = 0 and i % 100 = 12..14
      if (v != 0) return P::Other;
      if (i == 1) return P::One;
      if (m10 >= 2 && m10 <= 4 && !(m100 >= 12 && m100 <= 14)) return P::Few;
      return P::Many;
    case Cardinal::RuUk:
      // one: v = 0 and i % 10 = 1 and i % 100 != 11
      // few: v = 0 and i % 10 = 2..4 and i % 100 != 12..14
      // many: v = 0 and i % 10 = 0 or v = 0 and i % 10 = 5..9 or v = 0 and i % 100 = 11..14
      if (v != 0) return P::Other;
      if (m10 == 1 && m100 != 11) return P::One;
      if (m10 >= 2 && m10 <= 4 && !(m100 >= 12 && m100 <= 14)) return P::Few;
      return P::Many;
    case Cardinal::Cs:
      // one: i = 1 and v = 0; few: i = 2..4 and v = 0; many: v != 0
      if (v != 0) return P::Many;
      if (i == 1) return P::One;
      if (i >= 2 && i <= 4) return P::Few;
      return P::Other;
    case Cardinal::Ar:
      // zero: n = 0; one: n = 1; two: n = 2; few: n % 100 = 3..10; many: n % 100 = 11..99
      if (i == 0) return P::Zero;
      if (i == 1) return P::One;
      if (i == 2) return P::Two;
      if (m100 >= 3 && m100 <= 10) return P::Few;
      if (m100 >= 11) return P::Many;
      return P::Other;
    case Cardinal::OtherOnly:
      return P::Other;
  }
  return P::Other;
}

PluralCategory ordinalCategory(std::string_view culture, int64_t count) {
  using P = PluralCategory;
  const uint64_t n = absU(count);
  const uint64_t m10 = n % 10, m100 = n % 100;
  switch (rulesFor(culture).ordinal) {
    case Ordinal::En:
      if (m10 == 1 && m100 != 11) return P::One;
      if (m10 == 2 && m100 != 12) return P::Two;
      if (m10 == 3 && m100 != 13) return P::Few;
      return P::Other;
    case Ordinal::Fr:  // one: n = 1
      return n == 1 ? P::One : P::Other;
    case Ordinal::It:  // many: n = 11,8,80,800
      return (n == 11 || n == 8 || n == 80 || n == 800) ? P::Many : P::Other;
    case Ordinal::Sv:  // one: n % 10 = 1,2 and n % 100 != 11,12
      return ((m10 == 1 || m10 == 2) && m100 != 11 && m100 != 12) ? P::One : P::Other;
    case Ordinal::Uk:  // few: n % 10 = 3 and n % 100 != 13
      return (m10 == 3 && m100 != 13) ? P::Few : P::Other;
    case Ordinal::OtherOnly:
      return P::Other;
  }
  return P::Other;
}

std::vector<PluralCategory> requiredCategories(std::string_view culture, bool ordinal) {
  using P = PluralCategory;
  const CultureRules& r = rulesFor(culture);
  if (ordinal) {
    switch (r.ordinal) {
      case Ordinal::En: return {P::One, P::Two, P::Few, P::Other};
      case Ordinal::Fr: return {P::One, P::Other};
      case Ordinal::It: return {P::Many, P::Other};
      case Ordinal::Sv: return {P::One, P::Other};
      case Ordinal::Uk: return {P::Few, P::Other};
      case Ordinal::OtherOnly: return {P::Other};
    }
    return {P::Other};
  }
  switch (r.cardinal) {
    case Cardinal::OneIV0: return {P::One, P::Other};
    case Cardinal::NIs1: return {P::One, P::Other};
    case Cardinal::Es: return {P::One, P::Many, P::Other};
    case Cardinal::ItPtPT: return {P::One, P::Many, P::Other};
    case Cardinal::FrPt: return {P::One, P::Many, P::Other};
    case Cardinal::Pl: return {P::One, P::Few, P::Many, P::Other};
    case Cardinal::RuUk: return {P::One, P::Few, P::Many, P::Other};
    case Cardinal::Cs: return {P::One, P::Few, P::Other};  // many: v != 0 only
    case Cardinal::Ar: return {P::Zero, P::One, P::Two, P::Few, P::Many, P::Other};
    case Cardinal::OtherOnly: return {P::Other};
  }
  return {P::Other};
}

} // namespace loc
} // namespace ih
