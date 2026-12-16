#include "ItsHistoryUI/ContentSafety.h"

namespace ih {
namespace ui {

namespace {
// Terms that never appear in UI text. A trailing '*' matches any word ending.
const char* const kIntimateTerms[] = {
    "sex",       "sexual*",    "sexy",      "intercourse", "conceiv*",   "conception", "intimate*", "intimacy",
    "made love", "make love",  "making love", "lovemaking", "slept with", "sleeps with", "sleeping with",
    "sleep with", "in bed with", "naked",    "nude*",      "aroused",    "orgasm*",    "seduc*",    "hooked up",
    "hook up",   "one-night stand", "pregnancy test", "in the act",
};

bool safetyIsAlpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

std::string safetyLower(const std::string& s) {
  std::string out(s);
  for (char& c : out)
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  return out;
}
} // namespace

bool containsIntimateWording(const std::string& text) {
  const std::string t = safetyLower(text);
  for (const char* raw : kIntimateTerms) {
    std::string term(raw);
    const bool prefix = !term.empty() && term.back() == '*';
    if (prefix) term.pop_back();
    size_t pos = t.find(term);
    while (pos != std::string::npos) {
      const bool startOk = pos == 0 || !safetyIsAlpha(t[pos - 1]);
      const size_t end = pos + term.size();
      const bool endOk = prefix || end >= t.size() || !safetyIsAlpha(t[end]);
      if (startOk && endOk) return true;
      pos = t.find(term, pos + 1);
    }
  }
  return false;
}

std::string safeText(const std::string& text) {
  return containsIntimateWording(text) ? std::string("Something private happened.") : text;
}

bool isMetaFact(const Fact& f) { return f.kind == FactKind::Reincarnation || f.kind == FactKind::Achievement; }

std::string displayFactText(const World& w, const Fact& f) {
  if (f.kind == FactKind::Conception) {
    const PersonId mother = f.actors.empty() ? kNone : f.actors[0];
    if (mother >= 0 && mother < PersonId(w.people.size()))
      return safeText(w.person(mother).fullName() + " is expecting a baby");
    return "Someone is expecting a baby";
  }
  return safeText(f.text);
}

} // namespace ui
} // namespace ih
