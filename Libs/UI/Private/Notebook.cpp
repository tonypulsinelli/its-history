// The Notebook: ink (this life, usable), pencil (past lives only), omens.
#include "UICommon.h"

namespace ih {
namespace ui {

const char* inkHint(FactKind k) {
  switch (k) {
    case FactKind::Birth: return "Birth records are kept at the town hall.";
    case FactKind::Death: return "Find the headstone, or the death record at the town hall.";
    case FactKind::Wedding: return "Marriage records are kept at the town hall.";
    case FactKind::Adoption: return "Adoption records are kept at the town hall.";
    case FactKind::Bond:
    case FactKind::Breakup:
    case FactKind::Conception: return "Ask someone who knew them. Family remembers.";
    case FactKind::Friendship:
    case FactKind::Feud: return "Ask around. Someone who was there may tell the story.";
    case FactKind::Sabotage:
    case FactKind::Insult: return "Scandals travel. Listen to the gossip, or ask the people involved.";
    case FactKind::MovedIn:
    case FactKind::MovedOut: return "Deeds are kept at the town hall. Or visit the house.";
    case FactKind::Building: return "Go and look at the place.";
    case FactKind::Diary: return "Find the diary. It may still be in the house.";
    case FactKind::Slip: return "Someone saw it happen. Ask around.";
    case FactKind::Town: return "Old newspapers at the town hall may mention it.";
    case FactKind::Killing: return "The whole town heard. Ask around, or look in the old newspapers.";
    case FactKind::Omen: return "The Almanac at the town hall keeps every sign.";
    case FactKind::Resemblance: return "People talk about who has whose face. Ask around.";
    case FactKind::Achievement:
    case FactKind::Reincarnation: return "Only you will ever know this.";
  }
  return "Find someone, or something, that remembers.";
}

std::vector<OmenVM> buildOmens(const World& w, SoulId soul) {
  std::vector<OmenVM> out;
  if (!detail::validSoulId(w, soul)) return out;
  const Soul& s = w.soul(soul);
  const auto& pool = w.cfg.rebirthChoice.omenPool;
  // The Almanac's facts are written in the same order as Soul::omens.
  const Record* almanac =
      s.almanac >= 0 && s.almanac < RecordId(w.records.size()) ? &w.records[size_t(s.almanac)] : nullptr;
  const PersonId cur = detail::currentSelf(w, soul);
  for (size_t i = 0; i < s.omens.size(); ++i) {
    const OmenState& st = s.omens[i];
    OmenVM o;
    o.index = int(i);
    o.def = st.def;
    if (st.def >= 0 && size_t(st.def) < pool.size()) {
      const OmenDef& d = pool[size_t(st.def)];
      o.id = d.id;
      o.kind = d.kind;
      o.text = safeText(d.text);
    }
    o.fulfilled = st.met;
    if (almanac && i < almanac->facts.size()) o.almanacFact = almanac->facts[i];
    o.bReadInAlmanac = cur != kNone && o.almanacFact != kNone && w.knows(cur, o.almanacFact);
    o.hint = o.bReadInAlmanac ? kAlmanacReadHint : kAlmanacHint;
    out.push_back(o);
  }
  return out;
}

OmenMeterVM buildOmenMeter(const World& w, SoulId soul) {
  OmenMeterVM m;
  m.place = kAlmanacPlace;
  m.birthChoices = w.cfg.rebirthChoice.choices;
  if (!detail::validSoulId(w, soul)) return m;
  const Soul& s = w.soul(soul);
  m.almanac = s.almanac;
  m.total = int(s.omens.size());
  for (const OmenState& o : s.omens) m.met += o.met ? 1 : 0;
  m.bBirthChoiceUnlocked = s.rebirthChoiceUnlocked;
  m.enabled = w.cfg.rebirthChoice.enabled && m.total > 0;
  return m;
}

NotebookVM buildNotebook(const World& w, SoulId soul) {
  NotebookVM vm;
  if (!detail::validSoulId(w, soul)) return vm;
  vm.valid = true;
  vm.omens = buildOmens(w, soul);
  vm.omenMeter = buildOmenMeter(w, soul);

  // Same split as PlayerApi::notebook(): ink = what the current character
  // holds; pencil = past-life facts the character doesn't hold.
  const Soul& s = w.soul(soul);
  // Only a living, valid incarnation has ink (soul.current is cleared at death).
  const PersonId cur = detail::currentSelf(w, soul);
  if (cur != kNone) {
    const auto& knowledge = w.person(cur).knowledge;
    for (size_t i = knowledge.size(); i-- > 0;) {
      const KnownFact& k = knowledge[i];
      const Fact& f = w.fact(k.fact);
      NotebookEntryVM e;
      e.fact = f.id;
      e.ink = true;
      e.kind = f.kind;
      e.source = k.source;
      e.stamp = sourceStamp(k.source);
      e.text = displayFactText(w, f);
      e.learnedOn = k.learnedOn;
      e.learnedDate = formatMonthYear(w, k.learnedOn);
      e.bSelectable = true;
      vm.ink.push_back(e);
    }
  }
  for (FactId id : s.pastLifeFacts) {
    if (cur != kNone && w.knows(cur, id)) continue;
    const Fact& f = w.fact(id);
    NotebookEntryVM e;
    e.fact = id;
    e.ink = false;
    e.kind = f.kind;
    e.stamp = "PAST LIFE";
    e.text = displayFactText(w, f);
    e.learnedOn = f.day;
    e.learnedDate = formatMonthYear(w, f.day);
    e.hint = inkHint(f.kind);
    e.bSelectable = false;
    vm.pencil.push_back(e);
  }
  std::stable_sort(vm.pencil.begin(), vm.pencil.end(), [&](const NotebookEntryVM& a, const NotebookEntryVM& b) {
    const double sa = w.fact(a.fact).significance, sb = w.fact(b.fact).significance;
    if (sa != sb) return sa > sb;
    return a.fact > b.fact;
  });
  return vm;
}

} // namespace ui
} // namespace ih
