#include "ItsHistoryUI/ContentSafety.h"

#include "ItsHistoryUI/UIText.h"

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
  return containsIntimateWording(text) ? tr("ui.safety.private") : text;
}

bool isMetaFact(const Fact& f) { return f.kind == FactKind::Reincarnation || f.kind == FactKind::Achievement; }

std::string displayFactText(const World& w, const Fact& f) {
  if (f.kind == FactKind::Conception) {
    const PersonId mother = f.actors.empty() ? kNone : f.actors[0];
    if (mother >= 0 && mother < PersonId(w.people.size()))
      return safeText(tr("ui.safety.expecting", {{"name", w.person(mother).fullName()}}));
    return tr("ui.safety.expecting_someone");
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

std::string deathKindLabel(DeathKind k) {
  switch (k) {
    case DeathKind::None: return std::string();
    case DeathKind::Illness: return tr("ui.death.kind_illness");
    case DeathKind::OldAge: return tr("ui.death.kind_old_age");
    case DeathKind::Childbirth: return tr("ui.death.kind_childbirth");
    case DeathKind::Accident: return tr("ui.death.kind_accident");
    case DeathKind::Killed: return tr("ui.death.kind_killed");
    case DeathKind::Suicide: return tr("ui.death.kind_suicide");
  }
  return std::string();
}

std::string deathCauseText(DeathKind kind, const std::string& rawCause, const std::string& otherName) {
  switch (kind) {
    case DeathKind::Suicide: return tr("ui.death.cause_suicide");
    case DeathKind::Killed:
      return otherName.empty() ? tr("ui.death.kind_killed") : safeText(tr("ui.death.cause_killed_by", {{"name", otherName}}));
    case DeathKind::Childbirth: return tr("ui.death.cause_childbirth");
    case DeathKind::OldAge: return tr("ui.death.kind_old_age");
    case DeathKind::Accident: {
      const std::string what = rawCause.empty() ? tr("ui.death.cause_accident") : rawCause;
      return safeText(otherName.empty() ? what : tr("ui.death.cause_caused_by", {{"cause", what}, {"name", otherName}}));
    }
    case DeathKind::Illness: return safeText(rawCause.empty() ? tr("ui.death.kind_illness") : rawCause);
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

namespace {
// Rewrites "<name> died (<cause>)" wherever `closeOf` accepts it. closeOf(open)
// gets the index just past "died (" and returns the index of the cause's
// closing ')' if this is the death meant, or npos to leave it alone.
template <typename CloseOf>
std::string rewriteDeaths(const std::string& text, const std::string& fullName, CloseOf closeOf) {
  if (fullName.empty()) return text;
  const std::string head = fullName + " died (";
  std::string out;
  size_t from = 0;
  for (;;) {
    const size_t at = text.find(head, from);
    if (at == std::string::npos) break;
    const size_t open = at + head.size();
    // A name that is the tail of a longer one ("Ann Bell" in "Joann Bell") isn't it.
    const bool wordStart = at == 0 || !safetyIsAlpha(text[at - 1]);
    const size_t close = wordStart ? closeOf(open) : std::string::npos;
    if (close == std::string::npos) {
      out += text.substr(from, open - from);
      from = open;
      continue;
    }
    out += text.substr(from, at - from) + fullName + " died by suicide";
    from = close + 1;
  }
  return out + text.substr(from);
}
} // namespace

std::string withoutSuicideMethodOf(const std::string& text, const std::string& fullName, const std::string& cause,
                                   int age) {
  const std::string ageTail = ") at " + std::to_string(age);
  return rewriteDeaths(text, fullName, [&](size_t open) -> size_t {
    if (text.compare(open, cause.size(), cause) != 0) return std::string::npos;
    const size_t close = open + cause.size();
    if (close >= text.size() || text[close] != ')') return std::string::npos;
    if (age < 0) return close;
    if (text.compare(close, ageTail.size(), ageTail) != 0) return std::string::npos;
    const size_t end = close + ageTail.size();
    const bool ageEnds = end >= text.size() || text[end] < '0' || text[end] > '9'; // "at 3" is not "at 34"
    return ageEnds ? close : std::string::npos;
  });
}

std::string withoutSuicideMethodIfPresent(const std::string& text, const std::string& fullName) {
  // The sim writes "died (<cause>) at <age>": the cause ends at the last ")"
  // before " at ", so a cause with brackets in it is still taken out whole.
  return rewriteDeaths(text, fullName, [&](size_t open) -> size_t {
    const size_t at = text.find(") at ", open);
    const size_t line = text.find('\n', open);
    if (at != std::string::npos && (line == std::string::npos || at < line)) return at;
    return text.find(')', open);
  });
}

std::string suicideCareNote() { return tr("ui.safety.care_note"); }

std::string almanacPlace() { return tr("ui.omen.almanac_place"); }
std::string almanacHint() { return tr("ui.omen.almanac_hint"); }
std::string almanacReadHint() { return tr("ui.omen.almanac_read_hint"); }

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
      t.title = tr("ui.omen.toast_dealt_title");
      t.text = safeText(sign);
      t.hint = almanacHint();
      break;
    case OmenNews::CameToPass:
      t.title = tr("ui.omen.toast_met_title");
      t.text = safeText(sign);
      t.hint = almanacReadHint();
      break;
    case OmenNews::AllMet:
      t.title = tr("ui.omen.toast_all_title");
      t.text = tr("ui.omen.toast_all");
      t.hint = almanacReadHint();
      break;
    case OmenNews::None: return t;
  }
  t.fact = fact;
  return t;
}

} // namespace ui
} // namespace ih
