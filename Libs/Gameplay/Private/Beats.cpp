#include "ItsHistoryGameplay/Beats.h"

#include "ItsHistoryGameplay/Rng.h"
#include "Json.h"

namespace ihg {

const BeatDeck* BeatBook::deck(const std::string& name) const {
  for (const BeatDeck& d : decks)
    if (d.deck == name) return &d;
  return nullptr;
}

const BeatCard* BeatBook::card(const std::string& id) const {
  for (const BeatDeck& d : decks)
    for (const BeatCard& c : d.cards)
      if (c.id == id) return &c;
  return nullptr;
}

const MilestoneScene* BeatBook::milestone(const std::string& id) const {
  for (const MilestoneScene& m : milestones)
    if (m.id == id) return &m;
  return nullptr;
}

const ChapterCard* BeatBook::chapter(Stage s) const {
  const std::string name = toString(s);
  for (const ChapterCard& c : chapters)
    if (c.stage == name) return &c;
  return nullptr;
}

const DarePlace* BeatBook::darePlace(const std::string& place) const {
  for (const DarePlace& p : darePlaces)
    if (p.place == place) return &p;
  return nullptr;
}

namespace {

std::string str(const json::Value& o, const char* key) {
  const json::Value* v = o.get(key);
  return v && v->type == json::Value::Type::String ? v->s : std::string();
}

double num(const json::Value& o, const char* key, double fallback) {
  const json::Value* v = o.get(key);
  return v && v->type == json::Value::Type::Number ? v->n : fallback;
}

bool flag(const json::Value& o, const char* key) {
  const json::Value* v = o.get(key);
  return v && v->type == json::Value::Type::Bool && v->b;
}

const std::vector<json::Value>* arr(const json::Value& o, const char* key) {
  const json::Value* v = o.get(key);
  return v && v->type == json::Value::Type::Array ? &v->items : nullptr;
}

} // namespace

bool parseBeatBook(const std::string& text, BeatBook& out, std::string& error) {
  json::Value root;
  if (!json::parse(text, root, error)) return false;
  if (root.type != json::Value::Type::Object || str(root, "schema") != "its-history/narrative/beats@1") {
    error = "not an its-history/narrative/beats@1 file";
    return false;
  }
  BeatBook b;
  if (const auto* decks = arr(root, "decks")) {
    for (const json::Value& d : *decks) {
      BeatDeck deck;
      deck.deck = str(d, "deck");
      deck.kicker = str(d, "kicker");
      deck.quiet = flag(d, "quiet");
      if (const auto* cards = arr(d, "cards")) {
        for (const json::Value& c : *cards) {
          BeatCard card;
          card.id = str(c, "id");
          card.text = str(c, "text");
          card.stage = str(c, "stage");
          card.minLevel = int(num(c, "minLevel", 0.0));
          card.maxLevel = int(num(c, "maxLevel", 0.0));
          card.pastLife = flag(c, "pastLife");
          if (const auto* choices = arr(c, "choices")) {
            for (const json::Value& ch : *choices) {
              BeatChoice choice;
              choice.label = str(ch, "label");
              choice.performance = num(ch, "performance", 0.0);
              choice.moodlet = str(ch, "moodlet");
              choice.result = str(ch, "result");
              card.choices.push_back(choice);
            }
          }
          if (card.id.empty() || card.choices.empty()) {
            error = "beat card '" + card.id + "' in deck '" + deck.deck + "' has no id or no choices";
            return false;
          }
          deck.cards.push_back(card);
        }
      }
      b.decks.push_back(deck);
    }
  }
  if (const auto* ms = arr(root, "milestones")) {
    for (const json::Value& m : *ms) {
      MilestoneScene scene;
      scene.id = str(m, "id");
      if (const auto* texts = arr(m, "text"))
        for (const json::Value& t : *texts)
          if (t.type == json::Value::Type::String) scene.texts.push_back(t.s);
      b.milestones.push_back(scene);
    }
  }
  if (const auto* cs = arr(root, "chapters"))
    for (const json::Value& c : *cs) b.chapters.push_back({str(c, "stage"), str(c, "title"), str(c, "subtitle"), str(c, "name")});
  if (const auto* ps = arr(root, "darePlaces"))
    for (const json::Value& p : *ps)
      b.darePlaces.push_back({str(p, "place"), str(p, "name"), str(p, "landmark"), str(p, "labelOverride")});
  out = b;
  return true;
}

int64_t BeatHistory::lastDealt(const std::string& id) const {
  int64_t last = -1;
  for (const auto& e : dealt)
    if (e.first == id && e.second > last) last = e.second;
  return last;
}

namespace {

bool fits(const BeatCard& c, const BeatAsk& ask, bool school) {
  if (school && !c.stage.empty() && c.stage != toString(ask.stage)) return false;
  if (!school) {
    if (c.minLevel > 0 && ask.careerLevel < c.minLevel) return false;
    if (c.maxLevel > 0 && ask.careerLevel > c.maxLevel) return false;
  }
  if (c.pastLife && ask.lifeNumber < 2) return false;
  return true;
}

} // namespace

const BeatCard* dealBeat(const BeatBook& book, const BeatAsk& ask, const BeatHistory& history, int noRepeatDays) {
  const BeatDeck* d = book.deck(ask.deck);
  if (!d) return nullptr;
  const bool school = ask.deck == "School";
  std::vector<const BeatCard*> fresh, all;
  for (const BeatCard& c : d->cards) {
    if (!fits(c, ask, school)) continue;
    all.push_back(&c);
    const int64_t last = history.lastDealt(c.id);
    if (last < 0 || ask.playedDay - last >= int64_t(noRepeatDays)) fresh.push_back(&c);
  }
  if (all.empty()) return nullptr;
  if (fresh.empty()) {
    // Every fitting card was dealt recently: the one seen longest ago.
    const BeatCard* best = all[0];
    for (const BeatCard* c : all)
      if (history.lastDealt(c->id) < history.lastDealt(best->id)) best = c;
    return best;
  }
  const double r = roll01(ask.personSeed, ask.playedDay, salt("beat"));
  size_t i = size_t(r * double(fresh.size()));
  if (i >= fresh.size()) i = fresh.size() - 1;
  return fresh[i];
}

bool quietBeatDue(const QuietConfig& q, const QuietAsk& a) {
  if (q.afterPlayedDays <= 0 || a.obligation || !(a.ageYears >= q.minAge)) return false;
  return a.lastBeatPlayedDay < 0 || a.playedDay - a.lastBeatPlayedDay >= int64_t(q.afterPlayedDays);
}

QuietDeal dealQuietBeat(const BeatBook& book, const QuietConfig& q, const QuietAsk& when, BeatAsk ask,
                        const std::string& lastDeck, const BeatHistory& history, int noRepeatDays) {
  QuietDeal out;
  if (!quietBeatDue(q, when)) return out;
  ask.playedDay = when.playedDay;
  auto tryDeck = [&](const std::string& deck, int level) {
    if (out.card || deck.empty() || !book.deck(deck)) return;
    BeatAsk a = ask;
    a.deck = deck;
    a.careerLevel = level;
    out.card = dealBeat(book, a, history, noRepeatDays);
    if (out.card) out.deck = deck;
  };
  tryDeck(ask.stage == Stage::Elder ? q.elderDeck : q.homeDeck, ask.careerLevel);
  // A quiet day has no school, so someone who left school doesn't get pupil cards.
  if (q.lastDeckFallback && lastDeck != "School") tryDeck(lastDeck, ask.careerLevel);
  if (!out.card && (ask.stage == Stage::Adult || ask.stage == Stage::Elder)) {
    std::vector<const std::string*> decks;
    for (const std::string& d : q.oddJobDecks)
      if (book.deck(d)) decks.push_back(&d);
    if (!decks.empty()) {
      size_t i = size_t(roll01(ask.personSeed, when.playedDay, salt("quiet.oddjob")) * double(decks.size()));
      if (i >= decks.size()) i = decks.size() - 1;
      tryDeck(*decks[i], q.oddJobLevel);
      out.oddJob = out.card != nullptr;
    }
  }
  return out;
}

namespace {

bool has(const std::vector<int64_t>& v, int64_t x) {
  for (int64_t e : v)
    if (e == x) return true;
  return false;
}

} // namespace

FactMilestone factMilestone(const std::string& kind, const std::vector<int64_t>& actors, const PlayerTies& ties) {
  FactMilestone m;
  if (ties.self < 0) return m;
  if (kind == "Birth") {
    // actors = {newborn, mother, father}; the player's own birth names them first.
    if (actors.size() >= 2 && actors[0] != ties.self &&
        (actors[1] == ties.self || (actors.size() >= 3 && actors[2] == ties.self))) {
      m.fires = true;
      m.child = actors[0];
      m.with = m.child;
    }
    return m;
  }
  if (kind == "Death") {
    if (!actors.empty() && actors[0] != ties.self && has(ties.family, actors[0])) {
      m.fires = true;
      m.with = actors[0]; // the deceased
    }
    return m;
  }
  if (!has(actors, ties.self)) return m; // Omen planting has no actors
  m.fires = true;
  if (kind == "Friendship" || kind == "Bond" || kind == "Wedding")
    for (int64_t a : actors)
      if (a != ties.self) { m.other = a; break; }
  m.with = m.other;
  return m;
}

int chapterNumber(Stage s) { return int(s) + 1; }

std::string chapterName(const std::string& name, const std::string& title) {
  if (!name.empty()) return name;
  static const char kPrefix[] = "Chapter ";
  const size_t n = sizeof(kPrefix) - 1;
  if (title.compare(0, n, kPrefix) != 0) return std::string();
  size_t at = n;
  while (at < title.size() && title[at] >= '0' && title[at] <= '9') ++at;
  if (at == n || title.compare(at, 2, ": ") != 0 || at + 2 >= title.size()) return std::string();
  return title.substr(at + 2);
}

std::string factEventName(const std::string& kind, const std::string& text) {
  // The one place Gameplay tells the "every sign has come to pass" fact by its
  // English text (the Unreal glue calls this too). Mirrors ih::kAllOmensMetFactText
  // (Sim Types.h); Libs can't include Sim/, and the sim run checks the two agree.
  // TODO(SIM ask, LOC): match a fact kind or flag once Sim adds one
  // (e.g. FactKind::OmensAll, or a flag on ih::Fact), not the text.
  static const char kAllSigns[] = "Every sign of this life has come to pass";
  if (kind == "Omen" && text.compare(0, sizeof(kAllSigns) - 1, kAllSigns) == 0) return "Fact.Omen.All";
  return "Fact." + kind;
}

namespace {

void replaceAll(std::string& s, const std::string& from, const std::string& to) {
  for (size_t at = s.find(from); at != std::string::npos; at = s.find(from, at + to.size())) s.replace(at, from.size(), to);
}

bool fillable(const std::string& t, const std::string& first, const std::string& other, const std::string& child) {
  if (first.empty() && t.find("{first}") != std::string::npos) return false;
  if (other.empty() && t.find("{other_first}") != std::string::npos) return false;
  if (child.empty() && t.find("{child}") != std::string::npos) return false;
  return true;
}

} // namespace

std::string milestoneText(const BeatBook& book, const std::string& milestoneId, uint64_t personSeed, int64_t simDay,
                          const std::string& first, const std::string& otherFirst, const std::string& child) {
  const MilestoneScene* m = book.milestone(milestoneId);
  if (!m) return std::string();
  std::vector<const std::string*> ok;
  for (const std::string& t : m->texts)
    if (fillable(t, first, otherFirst, child)) ok.push_back(&t);
  if (ok.empty()) return std::string();
  size_t i = size_t(roll01(personSeed, simDay, salt("milestone")) * double(ok.size()));
  if (i >= ok.size()) i = ok.size() - 1;
  std::string t = *ok[i];
  replaceAll(t, "{other_first}", otherFirst);
  replaceAll(t, "{first}", first);
  replaceAll(t, "{child}", child);
  return t;
}

std::string dareLabel(const BeatBook& book, const std::string& place, const std::string& configLabel) {
  const DarePlace* p = book.darePlace(place);
  return p && !p->labelOverride.empty() ? p->labelOverride : configLabel;
}

} // namespace ihg
