// Translation checker (LOC-05a). It's History, a game by Apoth/TP.
#include "ItsHistoryLocalization/Translation.h"

#include "ItsHistoryLocalization/Measure.h"
#include "ItsHistoryLocalization/Plural.h"
#include "Parse.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <string>

namespace ih {
namespace loc {

using detail::Form;
using detail::Node;
using detail::NodeKind;

namespace {

const char kCredit[] = "Apoth/TP";

enum : unsigned { kCountSelector = 1, kGenderSelector = 2 };

void collectSelectors(const std::vector<Node>& nodes, std::map<std::string, unsigned>& out) {
  for (const Node& n : nodes) {
    if (n.kind == NodeKind::Plural || n.kind == NodeKind::Ordinal) out[n.text] |= kCountSelector;
    if (n.kind == NodeKind::Gender) out[n.text] |= kGenderSelector;
    for (const Form& f : n.forms) collectSelectors(f.nodes, out);
  }
}

// True when any literal text (outside args and the credit) holds a letter:
// an ASCII letter or any non-ASCII byte.
bool hasLetters(const std::vector<Node>& nodes) {
  for (const Node& n : nodes) {
    if (n.kind == NodeKind::Literal) {
      std::string t = n.text;
      for (size_t at = t.find(kCredit); at != std::string::npos; at = t.find(kCredit, at))
        t.replace(at, sizeof kCredit - 1, " ");
      for (char c : t) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u >= 0x80 || (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z')) return true;
      }
    }
    for (const Form& f : n.forms)
      if (hasLetters(f.nodes)) return true;
  }
  return false;
}

std::string joinCategories(const std::vector<PluralCategory>& cats) {
  std::string s;
  for (size_t k = 0; k < cats.size(); ++k) {
    if (k) s += ", ";
    s += categoryName(cats[k]);
  }
  return s;
}

void checkBlocks(const std::vector<Node>& nodes, size_t base, const char* culture, std::vector<Issue>& out) {
  for (const Node& n : nodes) {
    const size_t at = base + n.begin;
    if (n.kind == NodeKind::Plural || n.kind == NodeKind::Ordinal) {
      const bool ordinal = n.kind == NodeKind::Ordinal;
      const char* mod = ordinal ? "ordinal" : "plural";
      const std::vector<PluralCategory> need = requiredCategories(culture, ordinal);
      for (PluralCategory c : need) {
        const bool found = std::any_of(n.forms.begin(), n.forms.end(),
                                       [&](const Form& f) { return f.key == categoryName(c); });
        if (!found)
          out.push_back(Issue{at, true,
                              std::string("|") + mod + " on {" + n.text + "} has no '" + categoryName(c) +
                                  "' form (" + culture + " needs " + joinCategories(need) + ")"});
      }
      for (const Form& f : n.forms) {
        PluralCategory c;
        if (!parseCategory(f.key, c)) continue;  // validate() reports it
        if (std::find(need.begin(), need.end(), c) == need.end())
          out.push_back(Issue{base + f.begin, false,
                              std::string("|") + mod + " form '" + f.key + "' on {" + n.text + "} is never used in " +
                                  culture});
      }
    }
    // |gender: validate() already requires exactly 3 forms (neuter is mandatory).
    for (const Form& f : n.forms) checkBlocks(f.nodes, base + f.begin, culture, out);
  }
}

} // namespace

std::vector<Issue> checkTranslation(std::string_view source, std::string_view target, std::string_view culture) {
  std::vector<Issue> out;
  if (!isSupportedCulture(culture)) {
    out.push_back(Issue{0, true, "unsupported culture '" + std::string(culture) + "'"});
    return out;
  }
  const char* canon = resolveCulture(culture);
  if (target.empty()) {
    if (!source.empty()) out.push_back(Issue{0, true, "translation is empty"});
    return out;
  }

  for (const Issue& is : validate(target)) out.push_back(is);
  const detail::Parsed tp = detail::parse(target, false);
  const detail::Parsed sp = detail::parse(source, false);

  const std::vector<std::string> sNames = argNames(source), tNames = argNames(target);
  for (const std::string& n : sNames)
    if (!std::binary_search(tNames.begin(), tNames.end(), n))
      out.push_back(Issue{0, true, "argument {" + n + "} of the source is missing"});
  for (const std::string& n : tNames)
    if (!std::binary_search(sNames.begin(), sNames.end(), n))
      out.push_back(Issue{0, true, "argument {" + n + "} is not in the source"});

  std::map<std::string, unsigned> sSel, tSel;
  collectSelectors(sp.nodes, sSel);
  collectSelectors(tp.nodes, tSel);
  for (const auto& [name, t] : tSel) {
    const auto it = sSel.find(name);
    const unsigned s = it == sSel.end() ? 0u : it->second;
    if ((t & kCountSelector) && (s & kGenderSelector) && !(s & kCountSelector))
      out.push_back(Issue{0, true, "{" + name + "} is a gender in the source but a plural/ordinal count here"});
    if ((t & kGenderSelector) && (s & kCountSelector) && !(s & kGenderSelector))
      out.push_back(Issue{0, true, "{" + name + "} is a plural/ordinal count in the source but a gender here"});
    if (s == 0 && std::binary_search(sNames.begin(), sNames.end(), name))
      out.push_back(Issue{0, false,
                          "{" + name + "} is used as a " + ((t & kCountSelector) ? "plural/ordinal count" : "gender") +
                              " here but only as plain text in the source; the game may pass it as text and the "
                              "selector would then fail. Ask LOC to add the selector to the English first"});
  }

  checkBlocks(tp.nodes, 0, canon, out);

  if (source.find(kCredit) != std::string_view::npos && target.find(kCredit) == std::string_view::npos)
    out.push_back(Issue{0, true, "the credit \"Apoth/TP\" must appear verbatim"});

  if (source == target && hasLetters(sp.nodes))
    out.push_back(Issue{0, false, "identical to the English source (untranslated?)"});

  std::stable_sort(out.begin(), out.end(), [](const Issue& a, const Issue& b) { return a.offset < b.offset; });
  return out;
}

size_t TableCheck::errors() const {
  size_t n = 0;
  for (const RowIssue& r : issues) n += r.issue.error ? 1 : 0;
  return n;
}

size_t TableCheck::warnings() const { return issues.size() - errors(); }

TableCheck checkTranslationTable(const StringTable& english, const StringTable& translated,
                                 std::string_view culture, const Glossary* glossary) {
  TableCheck tc;
  tc.total = english.size();
  for (const StringRow& en : english.rows()) {
    const StringRow* tr = translated.find(en.key);
    if (!tr) continue;
    ++tc.translated;
    for (Issue& is : checkTranslation(en.source, tr->source, culture)) tc.issues.push_back(RowIssue{en.key, std::move(is)});
    if (en.maxChars > 0 && !tr->source.empty()) {
      const Fit f = fits(tr->source, en.maxChars, 100);
      const std::string len = std::to_string(f.visible) + " chars (args as 8), MaxChars " + std::to_string(en.maxChars);
      if (!f.fits)
        tc.issues.push_back(RowIssue{en.key, Issue{0, true, "too long: " + len}});
      else if (uint64_t(f.visible) * 10 > uint64_t(en.maxChars) * 9)
        tc.issues.push_back(RowIssue{en.key, Issue{0, false, "over 90% of MaxChars: " + len}});
    }
    if (glossary)
      for (Issue& is : checkGlossary(en.source, tr->source, *glossary)) tc.issues.push_back(RowIssue{en.key, std::move(is)});
  }
  for (const StringRow& tr : translated.rows()) {
    if (english.find(tr.key)) continue;
    ++tc.stale;
    tc.issues.push_back(RowIssue{tr.key, Issue{0, false, "stale: key is not in the English table"}});
  }
  return tc;
}

} // namespace loc
} // namespace ih
