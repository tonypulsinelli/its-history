// Narrative text banks: rendering records, stones, papers, stories and gossip
// from Data/Narrative (legacy_templates.json, gossip.json). See SCHEMA.md there.
#include "NarrativeText.h"
#include "Systems.h"

#include <algorithm>

namespace ih {
namespace sys {

using json::JVal;

namespace {

const JVal* path(const JVal* v, std::initializer_list<const char*> keys) {
  for (const char* k : keys) {
    if (!v || v->type != JVal::Obj) return nullptr;
    v = v->get(k);
  }
  return v;
}

const JVal* legacyT(const World& w, const char* name) {
  if (!w.narrative || !w.narrative->hasLegacy()) return nullptr;
  return path(&w.narrative->legacy, {"templates", name});
}

const JVal* gossipBank(const World& w) {
  if (!w.narrative || !w.narrative->hasGossip()) return nullptr;
  return &w.narrative->gossip;
}

// One string from a string, an array of strings, or an array of {"text": ...}.
bool pick(World& w, const JVal* v, std::string& out) {
  if (!v) return false;
  if (v->type == JVal::Str) {
    out = v->str;
    return true;
  }
  if (v->type != JVal::Arr || v->arr.empty()) return false;
  std::vector<const std::string*> opts;
  for (const auto& e : v->arr) {
    if (e.type == JVal::Str) opts.push_back(&e.str);
    else if (e.type == JVal::Obj)
      if (const JVal* t = e.get("text"))
        if (t->type == JVal::Str) opts.push_back(&t->str);
  }
  if (opts.empty()) return false;
  out = *opts[size_t(w.textRng.range(0, int(opts.size()) - 1))];
  return true;
}

std::string pickOr(World& w, const JVal* v, const std::string& fallback) {
  std::string s;
  return pick(w, v, s) ? s : fallback;
}

// Fills [[slot]] markers from `slots` (name -> chosen text). Lines left empty
// by an empty slot are dropped.
std::string fillSlots(const std::string& format, const std::vector<std::pair<std::string, std::string>>& slots) {
  std::string out;
  size_t i = 0;
  while (i < format.size()) {
    const size_t open = format.find("[[", i);
    if (open == std::string::npos) {
      out += format.substr(i);
      break;
    }
    out += format.substr(i, open - i);
    const size_t close = format.find("]]", open);
    if (close == std::string::npos) {
      out += format.substr(open);
      break;
    }
    const std::string name = format.substr(open + 2, close - open - 2);
    for (const auto& s : slots)
      if (s.first == name) {
        out += s.second;
        break;
      }
    i = close + 2;
  }
  // Tidy: drop blank lines and double spaces left by empty slots.
  std::string tidy;
  size_t start = 0;
  while (start <= out.size()) {
    size_t end = out.find('\n', start);
    if (end == std::string::npos) end = out.size();
    std::string line = out.substr(start, end - start);
    while (!line.empty() && line.back() == ' ') line.pop_back();
    while (!line.empty() && line.front() == ' ') line.erase(line.begin());
    for (size_t p; (p = line.find("  ")) != std::string::npos;) line.erase(p, 1);
    if (!line.empty()) {
      if (!tidy.empty()) tidy += '\n';
      tidy += line;
    }
    start = end + 1;
  }
  return tidy;
}

const char* bandFor(double v, const JVal* bands) {
  static const char* order[] = {"loved", "liked", "neutral", "disliked", "hated"};
  for (const char* b : order) {
    const JVal* d = bands ? bands->get(b) : nullptr;
    if (!d) continue;
    const JVal* mn = d->get("min");
    const JVal* mx = d->get("max");
    if (!mn || !mx) continue;
    const JVal* mi = d->get("minInclusive");
    const JVal* ma = d->get("maxInclusive");
    const bool lo = (mi && mi->b) ? v >= mn->num : v > mn->num;
    const bool hi = (ma && ma->b) ? v <= mx->num : v < mx->num;
    if (lo && hi) return b;
  }
  // Fallback bands, matching Legacy.cpp's epitaph thresholds.
  if (v > 0.45) return "loved";
  if (v > 0.15) return "liked";
  if (v > -0.15) return "neutral";
  if (v >= -0.3) return "disliked";
  return "hated";
}

const JVal* causeItem(const World& w, const Person& p) {
  const JVal* items = w.narrative && w.narrative->hasLegacy() ? path(&w.narrative->legacy, {"causeKeys", "items"}) : nullptr;
  if (!items || items->type != JVal::Arr) return nullptr;
  const bool suicide = p.suicide || p.deathKind == DeathKind::Suicide;
  const std::string kind = suicide ? "suicide" : toString(p.deathKind);
  const JVal* fallback = nullptr;
  const JVal* kindOnly = nullptr;
  for (const auto& it : items->arr) {
    const JVal* key = it.get("key");
    const JVal* dk = it.get("deathKind");
    const JVal* sc = it.get("simCause");
    const JVal* match = it.get("match");
    if (key && key->str == "other") fallback = &it;
    if (suicide) {
      if (key && key->str == "self_chosen") return &it;
      continue;
    }
    if (dk && dk->type == JVal::Str && dk->str != kind) continue;
    if (!sc || sc->type != JVal::Str) continue;
    const bool prefix = match && match->str == "prefix";
    const std::string want = causeIdOf(sc->str);
    if (prefix ? p.causeId.compare(0, want.size(), want) == 0 : p.causeId == want) return &it;
    if (dk && dk->type == JVal::Str && !kindOnly) kindOnly = &it;
  }
  return kindOnly ? kindOnly : fallback;
}

std::string causeKey(const World& w, const Person& p) {
  const JVal* it = causeItem(w, p);
  const JVal* k = it ? it->get("key") : nullptr;
  return k && k->type == JVal::Str ? k->str : "other";
}

bool isSuicide(const Person& p) { return p.suicide || p.deathKind == DeathKind::Suicide; }

std::string firstChild(const World& w, const Person& p) {
  for (PersonId c : p.children)
    if (w.person(c).alive()) return w.person(c).firstName;
  return p.children.empty() ? std::string() : w.person(p.children.front()).firstName;
}

// The living child who most recently arrived (SIM-26 {newest_child}): born to self, or
// adopted (SIM-06: on its adoptedOn day); the newest of all if none live.
std::string newestChild(const World& w, const Person& p) {
  PersonId best = kNone, newest = kNone;
  Day bestDay = 0, newestDay = 0;
  auto consider = [&](PersonId c, Day arrived) {
    if (newest == kNone || arrived >= newestDay) {
      newest = c;
      newestDay = arrived;
    }
    if (w.person(c).alive() && (best == kNone || arrived >= bestDay)) {
      best = c;
      bestDay = arrived;
    }
  };
  for (PersonId c : p.children) consider(c, w.person(c).birthDay);
  for (PersonId c : p.adoptedChildren) consider(c, w.person(c).adoptedOn);
  if (best == kNone) best = newest;
  return best == kNone ? std::string() : w.person(best).firstName;
}

} // namespace

std::string causePhrase(const World& w, const Person& dead, bool shortForm) {
  if (isSuicide(dead)) return "suicide"; // never a method
  const JVal* it = causeItem(w, dead);
  if (it) {
    const JVal* ph = it->get(shortForm ? "short" : "phrase");
    if (ph && ph->type == JVal::Str) return ph->str;
  }
  std::string c = dead.causeOfDeath;
  for (auto& ch : c) ch = char(std::tolower(static_cast<unsigned char>(ch)));
  return c;
}

std::string relationWord(const World& w, PersonId teller, PersonId subject, int hops) {
  if (teller == kNone || subject == kNone) return "somebody";
  const Person& t = w.person(teller);
  const Person& s = w.person(subject);
  const bool f = s.sex == Sex::Female;
  if (t.mother == subject || t.father == subject) return f ? "my mother" : "my father";
  for (PersonId par : {t.mother, t.father})
    if (par != kNone && (w.person(par).mother == subject || w.person(par).father == subject))
      return f ? "my grandmother" : "my grandfather";
  if (s.mother == teller || s.father == teller) return f ? "my daughter" : "my son";
  if (t.partner == subject) return f ? "my wife" : "my husband";
  if (t.mother != kNone && (t.mother == s.mother || (t.father != kNone && t.father == s.father)))
    return f ? "my sister" : "my brother";
  if (hops >= 2) return "somebody from the old days";
  if (hops == 1) return "somebody my folks knew";
  return f ? "a woman I knew" : "a man I knew";
}

std::string expandText(World& w, const std::string& tmpl, const TextCtx& c) {
  const Person* s = c.subject != kNone ? &w.person(c.subject) : nullptr;
  const Person* o = c.other != kNone ? &w.person(c.other) : nullptr;
  auto ageOf = [&]() -> int {
    if (c.age >= 0) return c.age;
    if (!s) return 0;
    return int(s->ageYears(s->deathDay != kNone ? s->deathDay : w.today));
  };
  auto houseName = [&]() -> std::string {
    if (c.house != kNone) return w.building(c.house).name;
    if (s && s->household != kNone && w.household(s->household).home != kNone)
      return w.building(w.household(s->household).home).name;
    return "the old place";
  };
  const bool female = s && s->sex == Sex::Female;
  std::string out;
  size_t i = 0;
  while (i < tmpl.size()) {
    const char ch = tmpl[i];
    if (ch != '{') {
      out += ch;
      ++i;
      continue;
    }
    const size_t close = tmpl.find('}', i);
    if (close == std::string::npos) {
      out += tmpl.substr(i);
      break;
    }
    const std::string t = tmpl.substr(i + 1, close - i - 1);
    i = close + 1;
    std::string v;
    if (t == "name") v = s ? s->fullName() : "someone";
    else if (t == "first") v = s ? s->firstName : "someone";
    else if (t == "surname") v = s ? s->lastName : "";
    else if (t == "other") v = o ? o->fullName() : "someone";
    else if (t == "other_first") v = o ? o->firstName : "someone";
    else if (t == "teller") v = c.teller != kNone ? w.person(c.teller).fullName() : "someone";
    else if (t == "author") v = c.author != kNone ? w.person(c.author).fullName() : "someone";
    else if (t == "player") v = (w.playerSoul != kNone && w.soul(w.playerSoul).current != kNone)
                                     ? w.person(w.soul(w.playerSoul).current).firstName : "you";
    else if (t == "age") v = std::to_string(ageOf());
    else if (t == "year") v = c.yearDay != kNone ? w.yearLabel(c.yearDay) : w.yearLabel();
    else if (t == "born") v = s ? w.yearLabel(s->birthDay) : w.yearLabel();
    else if (t == "died") v = s && s->deathDay != kNone ? w.yearLabel(s->deathDay) : w.yearLabel();
    else if (t == "cause") v = !c.cause.empty() ? c.cause : (s ? causePhrase(w, *s, false) : "");
    else if (t == "house") v = houseName();
    else if (t == "place") v = !c.place.empty() ? c.place : houseName();
    else if (t == "job") v = s && s->workplace != kNone ? w.building(s->workplace).name : "work";
    else if (t == "father") v = c.father != kNone ? w.person(c.father).fullName() : "not stated";
    else if (t == "child") v = s ? firstChild(w, *s) : "";
    else if (t == "newest_child") v = s ? newestChild(w, *s) : "";
    else if (t == "children_count") v = s ? std::to_string(s->children.size()) : "0";
    else if (t == "gap") v = w.playerSoul != kNone ? std::to_string(w.soul(w.playerSoul).lastGapYears) : "0";
    else if (t == "he_she") v = female ? "she" : "he";
    else if (t == "him_her") v = female ? "her" : "him";
    else if (t == "his_her") v = female ? "her" : "his";
    else if (t == "He_She") v = female ? "She" : "He";
    else if (t == "His_Her") v = female ? "Her" : "His";
    else if (t == "relation") v = !c.relation.empty() ? c.relation : relationWord(w, c.teller, c.subject, 0);
    else if (t == "deed") v = c.deed;
    out += v; // unknown tokens render as nothing rather than as braces
  }
  return out;
}

// ---- records ----------------------------------------------------------------

bool narrDeathRecord(World& w, PersonId deadId, std::string& out) {
  const JVal* t = legacyT(w, "DeathRecord");
  if (!t) return false;
  const Person& p = w.person(deadId);
  std::string body;
  if (isSuicide(p)) body = "Deceased: {name}. Born {born}. Died {died}, aged {age}."; // no {cause}: never a method
  else if (!pick(w, t->get("body"), body)) return false;
  std::string note;
  const JVal* byCause = t->get("byCause");
  if (!pick(w, byCause ? byCause->get(causeKey(w, p).c_str()) : nullptr, note)) note = pickOr(w, t->get("clerkNote"), "");
  const std::string format = pickOr(w, t->get("format"), "[[body]]\n[[clerkNote]]");
  TextCtx c;
  c.subject = deadId;
  out = expandText(w, fillSlots(format, {{"body", body}, {"clerkNote", note}}), c);
  return true;
}

bool narrBirthRecord(World& w, PersonId child, PersonId mother, PersonId father, std::string& out) {
  const JVal* t = legacyT(w, "BirthRecord");
  if (!t) return false;
  std::string body;
  if (!pick(w, t->get("body"), body)) return false;
  const std::string note = pickOr(w, t->get("clerkNote"), "");
  const std::string format = pickOr(w, t->get("format"), "[[body]]\n[[clerkNote]]");
  // SCHEMA: the sim appends the father line after the body.
  body += father != kNone ? " Father: {father}." : " Father: not stated.";
  TextCtx c;
  c.subject = child;
  c.other = mother;
  c.father = father;
  out = expandText(w, fillSlots(format, {{"body", body}, {"clerkNote", note}}), c);
  return true;
}

bool narrMarriageRecord(World& w, PersonId a, PersonId b, std::string& out) {
  const JVal* t = legacyT(w, "MarriageRecord");
  if (!t) return false;
  std::string body;
  if (!pick(w, t->get("body"), body)) return false;
  const std::string note = pickOr(w, t->get("clerkNote"), "");
  const std::string format = pickOr(w, t->get("format"), "[[body]]\n[[clerkNote]]");
  TextCtx c;
  c.subject = a;
  c.other = b;
  out = expandText(w, fillSlots(format, {{"body", body}, {"clerkNote", note}}), c);
  return true;
}

bool narrDeed(World& w, BuildingId house, PersonId head, std::string& out) {
  const JVal* t = legacyT(w, "Deed");
  if (!t || head == kNone) return false;
  std::string body;
  if (!pick(w, t->get("body"), body)) return false;
  const std::string note = pickOr(w, t->get("clerkNote"), "");
  const std::string format = pickOr(w, t->get("format"), "[[body]]\n[[clerkNote]]");
  // The core doesn't track how a house changed hands yet, so [[byOrigin]] stays empty.
  TextCtx c;
  c.subject = head;
  c.house = house;
  out = expandText(w, fillSlots(format, {{"body", body}, {"byOrigin", ""}, {"clerkNote", note}}), c);
  return true;
}

// ---- wills (SIM-07) ----------------------------------------------------------

namespace {
const JVal* willClauseT(const JVal* t, const std::string& id) {
  const JVal* clauses = t ? t->get("clauses") : nullptr;
  if (!clauses || clauses->type != JVal::Arr) return nullptr;
  for (const auto& c : clauses->arr) {
    const JVal* cid = c.get("id");
    if (cid && cid->type == JVal::Str && cid->str == id) return &c;
  }
  return nullptr;
}

bool hasHome(const World& w, PersonId p) {
  const Person& x = w.person(p);
  return x.household != kNone && w.household(x.household).home != kNone;
}

// Lines that name {house} only fit someone with a home.
bool pickFitting(World& w, const JVal* v, bool home, std::string& out) {
  if (!v || v->type != JVal::Arr) return pick(w, v, out);
  JVal fit;
  fit.type = JVal::Arr;
  for (const auto& e : v->arr)
    if (home || e.type != JVal::Str || e.str.find("{house}") == std::string::npos) fit.arr.push_back(e);
  return pick(w, &fit, out);
}

// Player text goes in last, so braces in it are never read as tokens.
std::string withEpitaph(std::string s, const std::string& epitaph) {
  const std::string slot = "[[epitaph]]";
  // One pass: an epitaph that itself says [[epitaph]] is not expanded again.
  std::string out;
  size_t from = 0;
  for (size_t p; (p = s.find(slot, from)) != std::string::npos; from = p + slot.size()) out += s.substr(from, p - from) + epitaph;
  return out + s.substr(from);
}
} // namespace

bool narrWill(World& w, PersonId testator, const std::vector<WillClause>& clauses, std::string& out) {
  const JVal* t = legacyT(w, "Will");
  if (!t) return false;
  const bool home = hasHome(w, testator);
  TextCtx c;
  c.subject = testator;
  std::string opening, closing, body;
  pickFitting(w, t->get("opening"), home, opening);
  pickFitting(w, t->get("closing"), home, closing);
  for (const auto& cl : clauses) {
    const JVal* ct = willClauseT(t, cl.id);
    std::string line;
    if (!ct || !pick(w, ct->get("text"), line)) continue;
    TextCtx cc = c;
    cc.other = cl.beneficiary;
    body += (body.empty() ? "" : "\n") + withEpitaph(expandText(w, line, cc), w.person(testator).epitaph);
  }
  const std::string format =
      expandText(w, pickOr(w, t->get("format"), "THE LAST WILL OF {name}\n[[opening]]\n[[clauses]]\n[[closing]]"), c);
  out = fillSlots(format, {{"opening", expandText(w, opening, c)}, {"clauses", body}, {"closing", expandText(w, closing, c)}});
  return true;
}

bool narrWillReading(World& w, PersonId testator, const std::vector<WillClause>& clauses, std::string& out) {
  const JVal* t = legacyT(w, "Will");
  if (!t) return false;
  const bool home = hasHome(w, testator);
  TextCtx c;
  c.subject = testator;
  std::string opening;
  pickFitting(w, path(t, {"reading", "opening"}), home, opening);
  out = expandText(w, opening, c);
  for (const auto& cl : clauses) {
    const JVal* ct = willClauseT(t, cl.id);
    std::string line;
    if (!ct || !pick(w, ct->get("readingReaction"), line)) continue;
    TextCtx cc = c;
    cc.other = cl.beneficiary;
    out += (out.empty() ? "" : "\n") + expandText(w, line, cc);
  }
  return true;
}

bool narrHeadstone(World& w, PersonId deadId, double rep, int mourners, bool kinAlive, std::string& out) {
  const JVal* t = legacyT(w, "Headstone");
  if (!t) return false;
  const Person& p = w.person(deadId);
  const int age = int(p.ageYears(p.deathDay != kNone ? p.deathDay : w.today));
  const std::string band = bandFor(rep, path(&w.narrative->legacy, {"reputationBands"}));
  TextCtx c;
  c.subject = deadId;
  if (band == "hated") {
    out = expandText(w, pickOr(w, t->get("formatNoEpitaph"), "{name}\n{born} - {died}"), c);
    return true;
  }
  // Epitaph priority (SCHEMA notes): legacy condition > fixed-tone cause > band.
  std::string epitaph;
  const std::string key = causeKey(w, p);
  if (const JVal* legacy = t->get("epitaphsByLegacy")) {
    bool partnerAlive = p.partner != kNone && w.person(p.partner).alive();
    bool feud = false;
    for (const auto& kv : w.feuds) {
      const PersonId a = PersonId(kv.first >> 32), b = PersonId(kv.first & 0xFFFFFFFFu);
      const PersonId other = a == deadId ? b : (b == deadId ? a : kNone);
      const Opinion* mine = other != kNone ? w.opinion(deadId, other) : nullptr;
      const Opinion* theirs = other != kNone ? w.opinion(other, deadId) : nullptr;
      const double enemy = w.cfg.social.enemyThreshold;
      if (other != kNone && w.person(other).alive() && mine && theirs && mine->affinity <= enemy &&
          theirs->affinity <= enemy) { // still unresolved
        feud = true;
        c.other = other;
        break;
      }
    }
    for (const auto& e : legacy->arr) {
      const JVal* id = e.get("id");
      if (!id) continue;
      const std::string& s = id->str;
      const bool ok = (s == "epitaph_many_children" && p.children.size() >= 5) ||
                      (s == "epitaph_died_young" && age < 25 && key != "infant_illness") ||
                      (s == "epitaph_died_alone" && !kinAlive && mourners == 0) ||
                      (s == "epitaph_old_and_tough" && age >= 90) || (s == "epitaph_feud" && feud) ||
                      (s == "epitaph_married_long" && p.married && partnerAlive);
      if (!ok) continue;
      if (s == "epitaph_many_children") {
        // Its lines include gendered ones; keep the ones that fit.
        JVal fit;
        fit.type = JVal::Arr;
        if (const JVal* lines = e.get("lines"))
          for (const auto& l : lines->arr) {
            const bool mother = l.str.find("Mother") != std::string::npos;
            const bool father = l.str.find("Father") != std::string::npos;
            if ((mother && p.sex != Sex::Female) || (father && p.sex != Sex::Male)) continue;
            fit.arr.push_back(l);
          }
        if (pick(w, &fit, epitaph)) break;
        continue;
      }
      if (pick(w, e.get("lines"), epitaph)) break;
    }
  }
  static const char* fixedTone[] = {"infant_illness", "childbirth", "drowning", "self_chosen", "violence"};
  if (epitaph.empty())
    for (const char* k : fixedTone)
      if (key == k && pick(w, path(t, {"epitaphsByCause", k}), epitaph)) break;
  if (epitaph.empty())
    pick(w, path(t, {"epitaphsByBand", band.c_str(), p.children.empty() ? "noChildren" : "withChildren"}), epitaph);
  const std::string format = pickOr(w, t->get("format"), "HERE LIES {name}\n{born} - {died}\n[[epitaph]]");
  out = expandText(w, fillSlots(format, {{"epitaph", epitaph}}), c);
  return true;
}

// ---- the newspaper ------------------------------------------------------------

static std::string factLine(World& w, const Fact& f, const JVal* bank) {
  std::string line;
  if (!pick(w, bank ? bank->get(toString(f.kind)) : nullptr, line)) return std::string();
  TextCtx c;
  c.subject = f.actors.empty() ? kNone : f.actors[0];
  c.other = f.actors.size() > 1 ? f.actors[1] : kNone;
  if (c.subject != kNone && w.person(c.subject).deathDay != kNone) c.age = int(w.person(c.subject).ageYears(w.person(c.subject).deathDay));
  return expandText(w, line, c);
}

static std::string obituary(World& w, PersonId deadId) {
  const JVal* ob = path(legacyT(w, "Newspaper"), {"obituary"});
  if (!ob) return std::string();
  const Person& p = w.person(deadId);
  const std::string band = bandFor(w.reputation(deadId), path(&w.narrative->legacy, {"reputationBands"}));
  const size_t kids = p.children.size();
  std::string causeClause;
  if (const JVal* cc = ob->get("causeClause")) {
    const std::string key = isSuicide(p) ? "self_chosen" : causeKey(w, p);
    if (!pick(w, cc->get(key.c_str()), causeClause) && !isSuicide(p)) pick(w, cc->get("other"), causeClause);
  }
  int mourners = 0;
  for (PersonId c : w.contacts(deadId)) {
    const Opinion* o = w.opinion(c, deadId);
    if (o && o->affinity >= 0.3 && o->familiarity >= 0.45) ++mourners;
  }
  std::string closing;
  if (const JVal* cl = ob->get("closingByMourners"))
    for (const auto& kv : cl->obj) {
      const JVal* mn = kv.second.get("min");
      const JVal* mx = kv.second.get("max");
      if (mn && mx && mourners >= int(mn->num) && mourners <= int(mx->num)) {
        pick(w, kv.second.get("lines"), closing);
        break;
      }
    }
  std::string job;
  const LifeStage st = w.stageOf(p);
  const char* jobKey = st <= LifeStage::Adolescent ? "child"
                       : p.workplace != kNone  ? "employed"
                       : st == LifeStage::Elder ? "retired"
                                                : "unemployed";
  if (const JVal* jc = ob->get("jobClause")) pick(w, jc->get(jobKey), job);
  const std::string slotsFmt = pickOr(w, ob->get("format"), "[[opening]] [[children]] [[job]] [[cause]] [[closing]]");
  const std::string text = fillSlots(
      slotsFmt, {{"opening", pickOr(w, path(ob, {"openingByBand", band.c_str()}), "")},
                 {"children", pickOr(w, path(ob, {"childrenClause", kids == 0 ? "none" : kids == 1 ? "one" : "many"}), "")},
                 {"job", job},
                 {"cause", causeClause},
                 {"closing", closing}});
  TextCtx c;
  c.subject = deadId;
  return expandText(w, text, c);
}

bool narrNewspaper(World& w, const std::vector<FactId>& items, Day yearStart, std::string& out) {
  const JVal* t = legacyT(w, "Newspaper");
  if (!t) return false;
  TextCtx none;
  none.yearDay = yearStart; // {year} means the year in review, not the day it went to print
  std::string head = expandText(w, pickOr(w, t->get("masthead"), "THE TOWN COURIER"), none);
  head += "\n" + expandText(w, pickOr(w, t->get("yearInReviewHeader"), "{year} in review"), none);
  head += "\n" + expandText(w, pickOr(w, t->get(items.size() <= 1 ? "quietYearIntro" : "yearInReviewIntro"), ""), none);
  out = head;
  const JVal* headlines = t->get("headlines");
  const std::string itemFormat = pickOr(w, t->get("itemFormat"), "- [[headline]]");
  for (FactId id : items) {
    const Fact& f = w.fact(id);
    std::string line = factLine(w, f, headlines);
    if (line.empty()) line = f.text;
    out += "\n" + fillSlots(itemFormat, {{"headline", line}});
    if (f.kind == FactKind::Death && !f.actors.empty()) {
      const std::string ob = obituary(w, f.actors[0]);
      if (!ob.empty()) out += "\n  " + ob;
    }
  }
  return true;
}

// ---- stories and gossip ---------------------------------------------------------

static std::string deedFor(World& w, const Fact& f) {
  const JVal* g = gossipBank(w);
  std::string phrase;
  if (!pick(w, g ? path(g, {"deedPhrases", toString(f.kind)}) : nullptr, phrase)) return std::string();
  TextCtx c;
  c.subject = f.actors.empty() ? kNone : f.actors[0];
  c.other = f.actors.size() > 1 ? f.actors[1] : kNone;
  return expandText(w, phrase, c);
}

bool narrStory(World& w, PersonId teller, PersonId listener, const Memory& m, bool volunteered, std::string& out) {
  const JVal* g = gossipBank(w);
  if (!g) return false;
  const Person& subj = w.person(m.subject);
  const std::string band = bandFor(m.impression, g->get("impressionBands"));
  const JVal* gates = path(g, {"impressionBands", "strengthGates"});
  auto gate = [&](const char* k, double def) {
    const JVal* v = path(gates, {k, "min"});
    return v ? v->num : def;
  };
  const bool withDeed = m.strength >= gate("detailStrength", 0.3);
  const bool withName = m.strength >= gate("nameStrength", 0.18);

  TextCtx c;
  c.subject = m.subject;
  c.teller = teller;
  c.relation = relationWord(w, teller, m.subject, m.hops);
  // The deed: the most significant thing the memory is about, said as a phrase.
  const Fact* best = nullptr;
  for (FactId f : m.facts)
    if (!best || w.fact(f).significance > best->significance) best = &w.fact(f);
  if (best && withDeed) c.deed = deedFor(w, *best);

  std::string line;
  if (subj.deathDay != kNone && isSuicide(subj)) {
    pick(w, path(g, {"bySuicide", "story"}), line); // never a {cause}
  } else {
    const JVal* rungs = path(g, {"fadingLadder", "rungs"});
    if (rungs)
      for (const auto& r : rungs->arr) {
        const JVal* mn = path(&r, {"hops", "min"});
        const JVal* mx = path(&r, {"hops", "max"});
        if (!mn || !mx || m.hops < int(mn->num) || m.hops > int(mx->num)) continue;
        // Respect the strength gates: prefer lines the memory can still fill.
        const JVal* pool = path(&r, {"byBand", band.c_str()});
        if (!pool || pool->type != JVal::Arr) break;
        JVal fit;
        fit.type = JVal::Arr;
        for (const auto& l : pool->arr) {
          if (l.type != JVal::Str) continue;
          if (c.deed.empty() && l.str.find("{deed}") != std::string::npos) continue;
          if (!withName && (l.str.find("{name}") != std::string::npos || l.str.find("{first}") != std::string::npos)) continue;
          if (subj.deathDay == kNone && l.str.find("{cause}") != std::string::npos) continue;
          fit.arr.push_back(l);
        }
        pick(w, &fit, line);
        break;
      }
  }
  if (line.empty()) return false;
  std::string opener;
  if (volunteered) {
    const Person& t = w.person(teller);
    if (listener != kNone && w.stageOf(w.person(listener)) <= LifeStage::Child &&
        (w.person(listener).mother == teller || w.person(listener).father == teller))
      opener = "Once upon a time, before you were born, before I was born even...";
    else
      pick(w, path(g, {"storyOpeners", "byBand", band.c_str()}), opener);
    (void)t;
  }
  out = expandText(w, opener.empty() ? line : opener + " " + line, c);
  return true;
}

bool narrGossip(World& w, FactId id, PersonId teller, std::string& out) {
  const JVal* g = gossipBank(w);
  if (!g || id < 0 || id >= FactId(w.facts.size())) return false;
  const Fact& f = w.fact(id);
  TextCtx c;
  c.subject = f.actors.empty() ? kNone : f.actors[0];
  c.other = f.actors.size() > 1 ? f.actors[1] : kNone;
  c.teller = teller;
  std::string line;
  const bool suicideDeath = f.kind == FactKind::Death && c.subject != kNone && isSuicide(w.person(c.subject));
  if (suicideDeath) {
    if (!pick(w, path(g, {"bySuicide", "gossip"}), line)) return false;
  } else {
    const JVal* pool = path(g, {"gossip", toString(f.kind)});
    if (!pool || pool->type != JVal::Arr) return false;
    JVal fit;
    fit.type = JVal::Arr;
    bool shortCause = false;
    for (const auto& e : pool->arr) fit.arr.push_back(e);
    // Lines may ask for the short cause form ("the fall").
    size_t idx = fit.arr.empty() ? 0 : size_t(w.textRng.range(0, int(fit.arr.size()) - 1));
    if (fit.arr.empty()) return false;
    const JVal& e = fit.arr[idx];
    if (e.type == JVal::Str) line = e.str;
    else if (const JVal* t = e.get("text")) {
      line = t->str;
      const JVal* cf = e.get("causeForm");
      shortCause = cf && cf->str == "short";
    }
    if (c.subject != kNone && w.person(c.subject).deathDay != kNone)
      c.cause = causePhrase(w, w.person(c.subject), shortCause);
  }
  out = expandText(w, line, c);
  return !out.empty();
}

// ---- loading ---------------------------------------------------------------

static bool parseBank(const std::string& text, const char* file, const char* schemaStem, JVal& out, std::string& error) {
  if (text.empty()) return true; // not supplied: keep the built-in text
  json::Parser parser(text);
  JVal root;
  std::string err;
  if (!parser.parse(root, err)) {
    error = std::string(file) + ": " + err;
    return false;
  }
  if (root.type != JVal::Obj) {
    error = std::string(file) + ": top level must be an object";
    return false;
  }
  const JVal* schema = root.get("schema");
  const std::string want = std::string("its-history/narrative/") + schemaStem + "@";
  if (!schema || schema->type != JVal::Str || schema->str.compare(0, want.size(), want) != 0) {
    error = std::string(file) + ": schema must start with \"" + want + "\"";
    return false;
  }
  out = std::move(root);
  return true;
}

static bool loadSimLines(NarrativeBank& bank, const std::string& text, std::string& error) {
  JVal root;
  if (!parseBank(text, "sim_fallbacks.json", "sim_fallbacks", root, error)) return false;
  if (root.type != JVal::Obj) return true; // not supplied
  const JVal* lines = root.get("lines");
  if (!lines || lines->type != JVal::Arr) {
    error = "sim_fallbacks.json: missing \"lines\" array";
    return false;
  }
  for (const auto& l : lines->arr) {
    const JVal* id = l.type == JVal::Obj ? l.get("id") : nullptr;
    const JVal* tx = l.type == JVal::Obj ? l.get("text") : nullptr;
    if (!id || id->type != JVal::Str || !tx || tx->type != JVal::Str) {
      error = "sim_fallbacks.json: every line needs a string id and text";
      return false;
    }
    if (!bank.simLines.emplace(id->str, tx->str).second) {
      error = "sim_fallbacks.json: duplicate id " + id->str;
      return false;
    }
  }
  return true;
}

static std::string argValue(const World& w, const TextArg& a) {
  switch (a.kind) {
    case TextArgKind::Person:
      return a.id >= 0 && a.id < int64_t(w.people.size()) ? w.nameOf(PersonId(a.id)) : w.nameOf(kNone);
    case TextArgKind::Building:
      return a.id >= 0 && a.id < int64_t(w.buildings.size()) ? w.buildings[size_t(a.id)].name : std::string();
    case TextArgKind::Day: return w.yearLabel(Day(a.id));
    case TextArgKind::Number: return std::to_string(a.number);
    case TextArgKind::Key: return a.key;
    case TextArgKind::Fact:
      return a.id >= 0 && a.id < int64_t(w.facts.size()) ? w.facts[size_t(a.id)].text : std::string();
    case TextArgKind::Record:
      return a.id >= 0 && a.id < int64_t(w.records.size()) ? w.records[size_t(a.id)].text : std::string();
    case TextArgKind::Soul:
    case TextArgKind::Template: return std::string();
  }
  return std::string();
}

static bool renderLine(const World& w, const std::string& t, const std::vector<TextArg>& args, int depth,
                       std::string& out);

// False when the arg can't be rendered here (a Template this file lacks).
static bool argText(const World& w, const TextArg& a, const std::vector<TextArg>& args, int depth, std::string& out) {
  static const std::string prefix = "Narrative_SimFallbacks/";
  if (a.kind == TextArgKind::Template) {
    // An omen's Almanac line: the sim's own copy of it (Config.h omenPool).
    static const std::string omenPrefix = "Narrative_RareEvents/almanacOmens.omens.", omenSuffix = ".almanac";
    if (a.key.size() > omenPrefix.size() + omenSuffix.size() && a.key.compare(0, omenPrefix.size(), omenPrefix) == 0 &&
        a.key.compare(a.key.size() - omenSuffix.size(), omenSuffix.size(), omenSuffix) == 0) {
      const std::string id = a.key.substr(omenPrefix.size(), a.key.size() - omenPrefix.size() - omenSuffix.size());
      for (const OmenDef& o : w.cfg.rebirthChoice.omenPool)
        if (o.id == id) {
          out = o.text;
          return true;
        }
      return false;
    }
    if (!w.narrative || depth >= 3 || a.key.compare(0, prefix.size(), prefix) != 0) return false;
    auto it = w.narrative->simLines.find(a.key.substr(prefix.size()));
    if (it == w.narrative->simLines.end()) return false;
    out.clear();
    return renderLine(w, it->second, args, depth + 1, out); // a sub-line sees the same args
  }
  out = argValue(w, a);
  return true;
}

// A gender selector's value: Key "<name>" (masculine/feminine/neuter), else for
// "<x>_g" the sex of Person arg "<x>". -1 = unknown.
static int genderOf(const World& w, const std::string& name, const std::vector<TextArg>& args) {
  for (const auto& a : args)
    if (a.name == name && a.kind == TextArgKind::Key)
      return a.key == "masculine" ? 0 : a.key == "feminine" ? 1 : a.key == "neuter" ? 2 : -1;
  if (name.size() > 2 && name.compare(name.size() - 2, 2, "_g") == 0) {
    const std::string who = name.substr(0, name.size() - 2);
    for (const auto& a : args)
      if (a.name == who && a.kind == TextArgKind::Person && a.id >= 0 && a.id < int64_t(w.people.size()))
        return w.people[size_t(a.id)].sex == Sex::Female ? 1 : 0;
  }
  return -1;
}

// Fills {tokens} from args. Supports lists ("{x}" from args x.0, x.1, ...; "{x:bullets}")
// and "{g}|gender(masculine form,feminine form,neuter form)". False = can't render here.
static bool renderLine(const World& w, const std::string& t, const std::vector<TextArg>& args, int depth,
                       std::string& out) {
  for (size_t i = 0; i < t.size();) {
    if (t[i] != '{') {
      out += t[i++];
      continue;
    }
    const size_t close = t.find('}', i);
    if (close == std::string::npos) return false;
    std::string name = t.substr(i + 1, close - i - 1);
    i = close + 1;
    static const std::string genderTag = "|gender(";
    if (t.compare(i, genderTag.size(), genderTag) == 0) {
      const size_t end = t.find(')', i);
      if (end == std::string::npos) return false;
      std::vector<std::string> forms;
      const std::string body = t.substr(i + genderTag.size(), end - i - genderTag.size());
      for (size_t at = 0;;) {
        const size_t comma = body.find(',', at);
        forms.push_back(body.substr(at, comma == std::string::npos ? std::string::npos : comma - at));
        if (comma == std::string::npos) break;
        at = comma + 1;
      }
      const int g = genderOf(w, name, args);
      if (g < 0 || size_t(g) >= forms.size()) return false;
      out += forms[size_t(g)];
      i = end + 1;
      continue;
    }
    // "{name:bullets}": a list, one "- item" per line (the Almanac's Signs).
    const std::string bulletsTag = ":bullets";
    const bool bullets = name.size() > bulletsTag.size() &&
                         name.compare(name.size() - bulletsTag.size(), bulletsTag.size(), bulletsTag) == 0;
    if (bullets) name.resize(name.size() - bulletsTag.size());
    bool found = false;
    for (const auto& a : args)
      if (a.name == name) {
        std::string v;
        if (!argText(w, a, args, depth, v)) return false;
        out += v;
        found = true;
        break;
      }
    if (!found) {
      // A list: args "<name>.0", "<name>.1", ... joined "a, b and c".
      std::vector<std::string> items;
      for (;;) {
        const std::string key = name + "." + std::to_string(items.size());
        const TextArg* hit = nullptr;
        for (const auto& a : args)
          if (a.name == key) hit = &a;
        if (!hit) break;
        std::string v;
        if (!argText(w, *hit, args, depth, v)) return false;
        items.push_back(v);
      }
      for (size_t k = 0; k < items.size(); ++k)
        out += bullets ? (k == 0 ? "- " : "\n- ") + items[k]
                       : (k == 0 ? "" : k + 1 == items.size() ? " and " : ", ") + items[k];
      found = !items.empty();
    }
    if (!found) return false; // the file names a token this line doesn't fill
  }
  return true;
}

std::string sayLine(const World& w, const TextRef& ref, const std::string& english) {
  static const std::string prefix = "Narrative_SimFallbacks/";
  if (!w.narrative || ref.templateId.compare(0, prefix.size(), prefix) != 0) return english;
  auto it = w.narrative->simLines.find(ref.templateId.substr(prefix.size()));
  if (it == w.narrative->simLines.end()) return english;
  std::string out;
  return renderLine(w, it->second, ref.args, 0, out) ? out : english;
}

bool loadNarrativeBank(NarrativeBank& bank, const NarrativeSources& src, const SimConfig& cfg, std::string& error) {
  if (!parseBank(src.legacyTemplates, "legacy_templates.json", "legacy_templates", bank.legacy, error)) return false;
  if (!parseBank(src.gossip, "gossip.json", "gossip", bank.gossip, error)) return false;
  if (!loadLandmarks(bank, src.town, error)) return false;
  if (!loadLifeEvents(bank, src.lifeEvents, cfg, error)) return false;
  if (!loadAchievementRules(bank, src.achievements, cfg, error)) return false;
  if (!loadSimLines(bank, src.simFallbacks, error)) return false;
  bank.sources = src;
  return true;
}

} // namespace sys
} // namespace ih
