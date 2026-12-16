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
  // The player's own death by suicide: never the method (only the player's
  // character can die by suicide; the fact's only actor is the dead person).
  if (f.kind == FactKind::Death && f.actors.size() == 1 && f.actors[0] >= 0 &&
      f.actors[0] < PersonId(w.people.size())) {
    const Person& dead = w.person(f.actors[0]);
    if (dead.deathKind == DeathKind::Suicide || dead.suicide) return safeText(withoutSuicideMethod(f.text, dead.fullName()));
  }
  return safeText(f.text);
}

const char* deathKindLabel(DeathKind k) {
  switch (k) {
    case DeathKind::None: return "";
    case DeathKind::Illness: return "Illness";
    case DeathKind::OldAge: return "Old age";
    case DeathKind::Childbirth: return "Childbirth";
    case DeathKind::Accident: return "Accident";
    case DeathKind::Killed: return "Killed";
    case DeathKind::Suicide: return "Suicide";
  }
  return "";
}

std::string deathCauseText(DeathKind kind, const std::string& rawCause, const std::string& otherName) {
  switch (kind) {
    case DeathKind::Suicide: return "Died by suicide";
    case DeathKind::Killed: return otherName.empty() ? std::string("Killed") : safeText("Killed by " + otherName);
    case DeathKind::Childbirth: return "Died in childbirth";
    case DeathKind::OldAge: return "Old age";
    case DeathKind::Accident: {
      const std::string what = rawCause.empty() ? std::string("An accident") : rawCause;
      return safeText(otherName.empty() ? what : what + ", caused by " + otherName);
    }
    case DeathKind::Illness: return safeText(rawCause.empty() ? std::string("Illness") : rawCause);
    case DeathKind::None: break;
  }
  return safeText(rawCause);
}

std::string withoutSuicideMethod(const std::string& text, const std::string& fullName) {
  const std::string head = fullName + " died (";
  const size_t at = text.find(head);
  if (!fullName.empty() && at != std::string::npos) {
    const size_t close = text.find(')', at + head.size());
    if (close != std::string::npos)
      return text.substr(0, at) + fullName + " died by suicide" + text.substr(close + 1);
  }
  return (fullName.empty() ? std::string("Someone") : fullName) + " died by suicide";
}

const char* const kSuicideCareNote =
    "If this touches something in your own life, you don't have to carry it alone. "
    "Reaching out to someone you trust, or to a local support line, can help.";

const char* const kAlmanacPlace = "the Almanac at the town hall";
const char* const kAlmanacHint = "Written in the Almanac at the town hall. Anyone can read it there.";
const char* const kAlmanacReadHint = "Read in the Almanac at the town hall.";

namespace {
const char kOmenDealt[] = "The Almanac's sign: ";
const char kOmenMet[] = "A sign came to pass: ";
const char kOmenAll[] = "Every sign of this life has come to pass";

bool omenStartsWith(const std::string& s, const char* prefix, std::string* rest) {
  const std::string p(prefix);
  if (s.compare(0, p.size(), p) != 0) return false;
  if (rest) *rest = s.substr(p.size());
  return true;
}
} // namespace

OmenNews classifyOmenFact(const std::string& factText, std::string* sign) {
  if (sign) sign->clear();
  if (omenStartsWith(factText, kOmenDealt, sign)) return OmenNews::Dealt;
  if (omenStartsWith(factText, kOmenMet, sign)) return OmenNews::CameToPass;
  if (omenStartsWith(factText, kOmenAll, nullptr)) return OmenNews::AllMet;
  return OmenNews::None;
}

std::vector<std::string> almanacSigns(const std::string& almanacText) {
  std::vector<std::string> out;
  size_t pos = 0;
  while (pos <= almanacText.size()) {
    size_t end = almanacText.find('\n', pos);
    if (end == std::string::npos) end = almanacText.size();
    const std::string line = almanacText.substr(pos, end - pos);
    if (line.size() > 2 && line[0] == '-' && line[1] == ' ') out.push_back(line.substr(2));
    pos = end + 1;
  }
  return out;
}

OmenToastVM omenToastFromText(FactId fact, const std::string& factText) {
  OmenToastVM t;
  std::string sign;
  t.news = classifyOmenFact(factText, &sign);
  switch (t.news) {
    case OmenNews::Dealt:
      t.title = "New signs in the Almanac";
      t.text = safeText(sign);
      t.hint = kAlmanacHint;
      break;
    case OmenNews::CameToPass:
      t.title = "A sign came to pass";
      t.text = safeText(sign);
      t.hint = kAlmanacReadHint;
      break;
    case OmenNews::AllMet:
      t.title = "Next time, you choose";
      t.text = "Every sign of this life has come to pass. When this life ends, you will choose where you are born.";
      t.hint = kAlmanacReadHint;
      break;
    case OmenNews::None: return t;
  }
  t.fact = fact;
  return t;
}

} // namespace ui
} // namespace ih
