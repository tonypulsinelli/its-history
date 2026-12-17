// The life-event director: authored moments from Data/Narrative/life_events.json.
//
// Weekly, each present person may meet one moment of their life stage (chance
// narrative.eventChancePerWeek, higher for the player). Eligible events are
// those whose every trigger condition holds; one is picked by weight with
// World::rng. Its choice is made by PlayerAgent::chooseLifeEvent for the player
// and by the character's nature for everyone else. Effects use the sim's own
// fields (opinions, culture, wealth, facts, records), as SCHEMA.md lists them.
//
// Conditions understood (anything else keeps the event from firing, and
// Simulation::lifeEventCoverage reports it):
//   <value> <op> <number | config.path | none | word | 'text'>   op: >= <= == != > <
//   <truthy value>, !<truthy value>
//   cause == 'X', cause startsWith 'X', cause in ['X', 'Y']
//   other.age within N of self.age
// Values: self.|other.|partner.|mother.|father. + age, ageDays, education,
//   uncanny, married, suicide, present, partner, workplace, killedBy,
//   household.home, household.wealth, household.members.count, flag.<name>,
//   traits.<trait>, deathKind;  soul.lives;  culture.<value>;
//   school.open, town_hall.open;  opinion(a->b).affinity|familiarity|romance;
//   today == self.birthday.
// Town life (NAR-11): weather.storm, town.flood, town.event == '<calendar event>',
//   wedding.scheduled, wedding.attending, wedding.family == '<family name>',
//   pet.died, <role>.household.flag.<name>, <role>.classmates.remaining|count,
//   all classmates of self are dead or gone,
//   any(fact in last N days, kind in [Kind, ...], actors contains <self|partner|mother|father>).
#include "NarrativeText.h"
#include "Systems.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace ih {
namespace sys {

using json::JVal;

namespace {

std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t')) ++a;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t')) --b;
  return s.substr(a, b - a);
}

bool parseNumber(const std::string& s, double& out) {
  if (s.empty()) return false;
  char* end = nullptr;
  out = std::strtod(s.c_str(), &end);
  return end && *end == '\0';
}

const JVal* configValue(const JVal& cfgJson, const std::string& dotted) {
  const JVal* v = &cfgJson;
  size_t start = 0;
  while (start <= dotted.size()) {
    size_t dot = dotted.find('.', start);
    if (dot == std::string::npos) dot = dotted.size();
    if (!v || v->type != JVal::Obj) return nullptr;
    v = v->get(dotted.substr(start, dot - start));
    start = dot + 1;
  }
  return v;
}

std::string unquote(const std::string& s) {
  if (s.size() >= 2 && (s.front() == '\'' || s.front() == '"') && s.back() == s.front()) return s.substr(1, s.size() - 2);
  return s;
}

// A LedgerTotals counter by name (soul.life.X / soul.ledger.X).
double ledgerField(const LedgerTotals& l, const std::string& f, bool& ok) {
  ok = true;
  if (f == "bondsPrevented") return l.bondsPrevented;
  if (f == "bondsBroken") return l.bondsBroken;
  if (f == "sabotages") return l.sabotages;
  if (f == "insults") return l.insults;
  if (f == "childrenTotal") return l.childrenTotal;
  if (f == "diariesWritten") return l.diariesWritten;
  if (f == "slips") return l.slips;
  if (f == "pastHeadstonesVisited") return l.pastHeadstonesVisited;
  if (f == "pastRecordsRead") return l.pastRecordsRead;
  if (f == "pastStoriesHeard") return l.pastStoriesHeard;
  if (f == "factsTold") return l.factsTold;
  if (f == "factsInked") return l.factsInked;
  if (f == "feuds") return l.feuds;
  if (f == "friendships") return l.friendships;
  if (f == "choicesUnlocked") return l.choicesUnlocked;
  if (f == "peakWealthRank") return l.peakWealthRank;
  if (f == "matchesMade") return l.matchesMade;
  if (f == "recordsCorrected") return l.recordsCorrected;
  ok = false;
  return 0.0;
}

bool knownValue(const std::string& v) {
  if (v == "soul.previous.headstone.legible" || v == "soul.previous.will.legible" || v == "soul.lastCausalRule") return true;
  {
    // "<role>.memoryOf(soul.previous).impression|strength|hops": what someone holds of your last life.
    const size_t at = v.find(".memoryOf(soul.previous).");
    if (at != std::string::npos) {
      const std::string who = v.substr(0, at), field = v.substr(at + 25);
      return (who == "self" || who == "other" || who == "partner" || who == "mother" || who == "father") &&
             (field == "impression" || field == "strength" || field == "hops" || field == "wrong");
    }
  }
  static const char* roots[] = {"self.", "other.", "partner.", "mother.", "father."};
  static const char* fields[] = {"age", "ageDays", "education", "uncanny", "married", "suicide", "present",
                                 "partner", "workplace", "killedBy", "household.home", "household.wealth",
                                 "household.members.count", "deathKind", "mother.present", "father.present",
                                 "friends.count", "headstone.ownEpitaph", "classmates.remaining",
                                 "classmates.count", "business.growth", "friends.pastEnemies",
                                 "enemies.pastEnemies"};
  for (const char* r : roots) {
    const std::string rs(r);
    if (v.compare(0, rs.size(), rs) != 0) continue;
    const std::string f = v.substr(rs.size());
    for (const char* k : fields)
      if (f == k) return true;
    if (f.compare(0, 5, "flag.") == 0 && f.size() > 5) return true;
    if (f.compare(0, 15, "household.flag.") == 0 && f.size() > 15) return true;
    if (f.compare(0, 7, "traits.") == 0) {
      static const char* traits[] = {"sociability", "kindness", "ambition", "intelligence",
                                     "conscientiousness", "romanticism", "familyDesire", "frailty"};
      for (const char* t : traits)
        if (f.substr(7) == t) return true;
    }
    return false;
  }
  if (v == "soul.lives" || v == "school.open" || v == "town_hall.open" || v == "cause") return true;
  if (v == "soul.pastFactsAboutLiving") return true;
  static const char* extras[] = {"soul.livingPastFacts", "soul.rebirthChoiceUnlocked", "soul.lastBirthChosen",
                                 "soul.homes.lost", "soul.homes.standingElsewhere", "soul.pastHeadstones.legible",
                                 "soul.loopStreak", "soul.loopsFired.count", "soul.life.omensMet",
                                 "town.population", "record.kind", "record.author", "record.subject",
                                 "record.defaced", "record.mentionsPastSelf", "record.subject.yearsSinceBirth",
                                 "record.subject.birthdayToday", "record.subject.birthdayThisSeason", "story.subject", "story.tellerIsSubjectsChild",
                                 "act.witnesses", "birth.parentMemoryOfPastSelf", "birth.attendantRemembersPastSelf"};
  for (const char* e : extras)
    if (v == e) return true;

  if (v.compare(0, 10, "soul.life.") == 0 || v.compare(0, 12, "soul.ledger.") == 0) {
    bool ok = false;
    ledgerField(LedgerTotals{}, v.substr(v.find('.', 5) + 1), ok);
    return ok;
  }
  if (v.compare(0, 8, "culture.") == 0) {
    const std::string c = v.substr(8);
    return c == "trust" || c == "romance" || c == "prosperity" || c == "fear" || c == "memory";
  }
  if (v.compare(0, 8, "opinion(") == 0) {
    const size_t close = v.find(").");
    if (close == std::string::npos) return false;
    const std::string inner = v.substr(8, close - 8);
    const size_t arrow = inner.find("->");
    if (arrow == std::string::npos) return false;
    const std::string field = v.substr(close + 2);
    auto who = [](const std::string& s) {
      return s == "self" || s == "other" || s == "partner" || s == "mother" || s == "father";
    };
    return who(inner.substr(0, arrow)) && who(inner.substr(arrow + 2)) &&
           (field == "affinity" || field == "familiarity" || field == "romance");
  }
  return false;
}

bool recordKindFrom(const std::string& s, RecordKind& out);

// True if lhs is opinion(a->b).field and a or b is exactly "other". Roles are
// compared whole: opinion(mother->father) names no other, though "mother->"
// ends in "other->".
bool opinionNamesOther(const std::string& lhs) {
  if (lhs.compare(0, 8, "opinion(") != 0) return false;
  const size_t close = lhs.find(").");
  if (close == std::string::npos) return false;
  const std::string inner = lhs.substr(8, close - 8);
  const size_t arrow = inner.find("->");
  if (arrow == std::string::npos) return false;
  return inner.substr(0, arrow) == "other" || inner.substr(arrow + 2) == "other";
}


// Compiles one condition string. Returns false if the director can't read it.
// What a condition may name besides config values: landmark ids from town.json.
struct CondEnv {
  const JVal& cfg;
  const std::map<std::string, std::string>* landmarks;
  const std::map<std::string, std::string>* streets = nullptr; // town.json street id -> address suffix
};

// A TownConfig::landmarks name: a place, never anyone's workplace.
bool landmarkDefNamed(const JVal& cfgJson, const std::string& name) {
  const JVal* list = configValue(cfgJson, "town.landmarks");
  if (list && list->type == JVal::Arr)
    for (const JVal& l : list->arr)
      if (const JVal* n = l.type == JVal::Obj ? l.get("name") : nullptr)
        if (n->type == JVal::Str && n->str == name) return true;
  return false;
}

bool compileCond(const std::string& raw, const CondEnv& env, EventCond& c) {
  const JVal& cfgJson = env.cfg;
  std::string s = trim(raw);
  {
    // "<role>.household.home on <street id> [or <street id> ...]": town.json street ids.
    const std::string mid = ".household.home on ";
    const size_t at = s.find(mid);
    const std::string role = at != std::string::npos ? s.substr(0, at) : std::string();
    // Only when the condition starts with the role; "x or self.household.home on y" splits first.
    if (role == "self" || role == "other" || role == "partner" || role == "mother" || role == "father") {
      c.kind = EventCond::Special;
      c.lhs = "homeOnStreet";
      c.list = {role};
      const std::string rest = s.substr(at + mid.size());
      size_t start = 0;
      while (start <= rest.size()) {
        size_t sep = rest.find(" or ", start);
        if (sep == std::string::npos) sep = rest.size();
        const std::string id = trim(rest.substr(start, sep - start));
        if (!env.streets) return false;
        const auto it = env.streets->find(id);
        if (it == env.streets->end() || it->second.empty()) return false; // not a street the sim names houses on
        c.list.push_back(it->second);
        start = sep + 4;
      }
      return c.list.size() >= 2;
    }
  }
  if (s == "all classmates of self are dead or gone") { // before "a or b" splits it
    c.kind = EventCond::Special;
    c.lhs = "lastOfClass";
    return true;
  }
  // "a or b": any of them.
  if (s.find(" or ") != std::string::npos && s.compare(0, 4, "any(") != 0) {
    c.kind = EventCond::Or;
    size_t start = 0;
    while (start <= s.size()) {
      size_t at = s.find(" or ", start);
      if (at == std::string::npos) at = s.size();
      EventCond part;
      if (!compileCond(s.substr(start, at - start), env, part)) return false;
      c.any.push_back(part);
      start = at + 4;
    }
    return c.any.size() >= 2;
  }
  if (!s.empty() && s[0] == '!' && s.compare(0, 2, "!=") != 0) {
    // "!<condition>": any form, negated.
    if (!compileCond(trim(s.substr(1)), env, c)) return false;
    c.negate = !c.negate;
    return true;
  }
  {
    const size_t p = s.find("soul.incarnations.size");
    if (p != std::string::npos) s.replace(p, 22, "soul.lives");
  }
  // Forms that read the town's state rather than a value (seasons, recent facts).
  {
    double n = 0;
    auto special = [&](const char* key, double param) {
      c.kind = EventCond::Special;
      c.lhs = key;
      c.rhs = param;
      return true;
    };
    if (s == "season.spring") return special("season", 0);
    if (s == "season.summer") return special("season", 1);
    if (s == "season.autumn") return special("season", 2);
    if (s == "season.winter") return special("season", 3);
    if (s == "week == last of year") return special("lastWeek", 0);
    if (s == "newborn.alive") return special("newbornAlive", 0);
    if (s == "fact.Birth with self as parent today") return special("childBornToday", 0);
    if (s == "other in self.grandchildren") return special("otherIsGrandchild", 0);
    if (s == "self.household.home in soul.homes") return special("homeAgain", 0);
    if (s == "other != self.partner") return special("otherNotPartner", 0);
    if (s == "record.addressedSoul == soul") return special("recordToMe", 0);
    if (s == "today >= record.deliverOn") return special("recordDue", 0);
    {
      // "soul.previous.will.has(<clause id>, <role>)": your last life's will has that clause for them.
      const std::string head = "soul.previous.will.has(";
      if (s.compare(0, head.size(), head) == 0 && s.back() == ')') {
        const std::string body = s.substr(head.size(), s.size() - head.size() - 1);
        const size_t comma = body.find(',');
        if (comma == std::string::npos) return false;
        const std::string clause = unquote(trim(body.substr(0, comma))), role = trim(body.substr(comma + 1));
        if (clause.empty() || (role != "self" && role != "other" && role != "partner" && role != "mother" && role != "father"))
          return false;
        special("previousWillHas", 0);
        c.rhsPath = clause;
        c.list = {role};
        return true;
      }
    }
    if (s == "other == self.partner") return special("otherIsPartner", 0);
    // Town life (NAR-11): weather, the calendar, weddings, pets, classmates, rumors.
    if (s == "weather.storm") return special("storm", 0);
    if (s == "town.flood") return special("flood", 0);
    if (s == "wedding.scheduled") return special("weddingScheduled", 0);
    if (s == "wedding.attending") return special("weddingAttending", 0);
    if (s == "pet.died") return special("petDied", 0);
    for (const char* op : {" == ", " != "}) {
      // town.event == '<name>': a calendar.events name. wedding.family == '<family>': a last name.
      for (const char* lhs : {"town.event", "wedding.family", "birth.attendant.family"}) {
        const std::string head = std::string(lhs) + op;
        if (s.compare(0, head.size(), head) != 0) continue;
        const std::string word = unquote(trim(s.substr(head.size())));
        if (word.empty()) return false;
        if (lhs[0] == 't') {
          bool known = false;
          if (const JVal* list = configValue(cfgJson, "calendar.events"))
            if (list->type == JVal::Arr)
              for (const JVal& e : list->arr)
                if (const JVal* nm = e.type == JVal::Obj ? e.get("name") : nullptr) known = known || (nm->type == JVal::Str && nm->str == word);
          if (!known) return false; // not an event the sim holds
        }
        special(lhs[0] == 't' ? "townEvent" : lhs[0] == 'w' ? "weddingFamily" : "attendantFamily", 0);
        c.rhsPath = word;
        c.negate = op[1] == '!';
        return true;
      }
    }
    if (s.compare(0, 17, "any(fact in last ") == 0 && s.back() == ')') {
      // any(fact in last N days, kind in [A, B], actors contains self): a recent fact.
      const std::string body = s.substr(4, s.size() - 5);
      std::vector<std::string> parts;
      int depth = 0;
      size_t start = 0;
      for (size_t i = 0; i <= body.size(); ++i) {
        const char ch = i < body.size() ? body[i] : ',';
        if (ch == '[') ++depth;
        if (ch == ']') --depth;
        if (ch == ',' && depth == 0) {
          parts.push_back(trim(body.substr(start, i - start)));
          start = i + 1;
        }
      }
      const std::string head = "fact in last ";
      const std::string& first = parts[0];
      if (first.size() < head.size() + 6 || first.compare(first.size() - 5, 5, " days") != 0) return false;
      if (!parseNumber(first.substr(head.size(), first.size() - head.size() - 5), n) || n < 0) return false;
      special("recentFact", n);
      for (size_t i = 1; i < parts.size(); ++i) {
        const std::string& p = parts[i];
        if (p.compare(0, 8, "kind in ") == 0) {
          std::string list = trim(p.substr(8));
          if (list.size() < 2 || list.front() != '[' || list.back() != ']') return false;
          list = list.substr(1, list.size() - 2);
          size_t at = 0;
          while (at <= list.size()) {
            size_t comma = list.find(',', at);
            if (comma == std::string::npos) comma = list.size();
            const std::string kind = unquote(trim(list.substr(at, comma - at)));
            bool ok = false;
            for (int k = 0; k <= int(FactKind::Adoption) && !ok; ++k) ok = kind == toString(FactKind(k));
            if (!ok) return false;
            c.list.push_back(kind);
            at = comma + 1;
          }
        } else if (p.compare(0, 16, "actors contains ") == 0) {
          const std::string role = trim(p.substr(16));
          if (role != "self" && role != "partner" && role != "mother" && role != "father") return false;
          c.rhsPath = role;
        } else {
          return false;
        }
      }
      return true;
    }
    static const char* stages[] = {"Pristine", "Worn", "Shabby", "Derelict", "Ruin", "EmptyLot"};
    const std::string homeStage = "building(self.household.home).stage == ";
    if (s.compare(0, homeStage.size(), homeStage) == 0)
      for (int i = 0; i < 6; ++i)
        if (s.substr(homeStage.size()) == stages[i]) return special("homeStage", i);
    if (s == "other was partner of soul.previous") return special("otherWasPreviousPartner", 0);
    // Places by town.json landmark id: landmark(<id>) / workplace(<id>) .exists, .open, .stage OP <Stage>.
    // (No "workplace(self.workplace).open": the yearly job market lets everyone at a
    // closed workplace go in the same tick, so it could never hold. Use the layoff window.)
    for (const char* fn : {"landmark(", "workplace("}) {
      const std::string f(fn);
      if (s.compare(0, f.size(), f) != 0) continue;
      const size_t close = s.find(')');
      if (close == std::string::npos || !env.landmarks) return false;
      const auto it = env.landmarks->find(s.substr(f.size(), close - f.size()));
      if (it == env.landmarks->end() || it->second.empty()) return false; // not a sim building (yet)
      if (f == "workplace(" && landmarkDefNamed(cfgJson, it->second)) return false; // nobody works there
      const std::string rest = s.substr(close + 1);
      c.rhsPath = it->second;
      if (rest == ".exists") return special("placeExists", 0) && (c.rhsPath = it->second, true);
      if (rest == ".open") return special("placeOpen", 0) && (c.rhsPath = it->second, true);
      static const char* stageOps[] = {" <= ", " >= ", " == ", " != ", " < ", " > "};
      if (rest.compare(0, 6, ".stage") != 0) return false;
      for (const char* op : stageOps) {
        const std::string o(op);
        if (rest.compare(6, o.size(), o) != 0) continue;
        const std::string word = rest.substr(6 + o.size());
        for (int i = 0; i < 6; ++i)
          if (word == stages[i]) {
            special("placeStage", i);
            c.rhsPath = it->second;
            c.op = trim(o);
            return true;
          }
      }
      return false;
    }
    {
      // "<role>.workplace == <landmark id>"
      static const char* roles[] = {"self", "other", "partner", "mother", "father"};
      for (const char* r : roles)
        for (const char* op : {" == ", " != "}) {
          const std::string head = std::string(r) + ".workplace" + op;
          if (s.compare(0, head.size(), head) != 0 || !env.landmarks) continue;
          const auto it = env.landmarks->find(s.substr(head.size()));
          if (it == env.landmarks->end()) continue; // not a landmark id: the usual compare ("== none")
          if (it->second.empty() || landmarkDefNamed(cfgJson, it->second)) return false; // no sim workplace
          special("workplaceIs", 0);
          c.list = {r};
          c.rhsPath = it->second;
          c.negate = op[1] == '!';
          return true;
        }
    }
    const std::string hallStage = "building(town_hall).stage == ";
    if (s.compare(0, hallStage.size(), hallStage) == 0)
      for (int i = 0; i < 6; ++i)
        if (s.substr(hallStage.size()) == stages[i]) return special("townHallStage", i);
    auto within = [&](const std::string& prefix, const char* key) {
      if (s.compare(0, prefix.size(), prefix) != 0) return false;
      const std::string rest = s.substr(prefix.size());
      if (rest.size() < 6 || rest.compare(rest.size() - 5, 5, " days") != 0) return false;
      if (!parseNumber(rest.substr(0, rest.size() - 5), n)) return false;
      return special(key, n);
    };
    if (within("fact.Death of other within ", "otherDiedWithin")) return true;
    if (within("fact.Death of self.partner within ", "partnerDiedWithin")) return true;
    if (within("fact.Birth in self.household within ", "householdBirthWithin")) return true;
    if (within("fact.Birth of self.child within ", "childBornWithin")) return true;
    if (within("fact.Birth of a living self.child within ", "livingChildBornWithin")) return true;
    if (within("fact.Adoption of a living self.child within ", "livingChildAdoptedWithin")) return true; // SIM-06
    if (within("fact.Layoff of self within ", "laidOffWithin")) return true;
    if (within("fact.MovedOut of self within ", "leftHomeWithin")) return true; // left a parent's home (SIM-26)
    if (within("fact.MovedIn next door within ", "movedInNextDoorWithin")) return true;
    if (within("fact.MovedIn of other within ", "otherMovedInWithin")) return true;
    if (within("fact.MovedIn of self within ", "selfMovedInWithin")) return true;
    // A deed for a house the household moved into (not a bare lot, not an inheritance).
    if (within("deed.boughtBy(self.household) within ", "householdBoughtHomeWithin")) return true;
  }
  if (s == "today == self.birthday") {
    c.kind = EventCond::Truthy;
    c.lhs = "self.birthday";
    return true;
  }
  if (s.compare(0, 4, "any(") == 0 && s.back() == ')') {
    // any(<set>, v => <condition on v>): v is read as `other` for each member.
    const std::string body = s.substr(4, s.size() - 5);
    const size_t comma = body.find(',');
    const size_t arrow = body.find("=>");
    if (comma == std::string::npos || arrow == std::string::npos || arrow < comma) return false;
    const std::string set = trim(body.substr(0, comma));
    const std::string var = trim(body.substr(comma + 1, arrow - comma - 1));
    std::string inner = trim(body.substr(arrow + 2));
    if (set != "self.household.members" && set != "self.children" && set != "self.parents") return false;
    if (var.empty() || var == "other" || inner.find("other") != std::string::npos) return false;
    for (char ch : var)
      if (!std::isalpha(static_cast<unsigned char>(ch))) return false;
    std::string out;
    for (size_t i = 0; i < inner.size();) {
      const bool start = i == 0 || !(std::isalnum(static_cast<unsigned char>(inner[i - 1])) || inner[i - 1] == '_' || inner[i - 1] == '.');
      if (start && inner.compare(i, var.size() + 1, var + ".") == 0) {
        out += "other.";
        i += var.size() + 1;
      } else {
        out += inner[i++];
      }
    }
    EventCond part;
    if (!compileCond(out, env, part)) return false;
    c.kind = EventCond::AnyOf;
    c.lhs = set;
    c.any.push_back(part);
    return true;
  }
  if (s.compare(0, 9, "cause in ") == 0) {
    c.kind = EventCond::CauseIn;
    std::string body = trim(s.substr(9));
    if (body.size() < 2 || body.front() != '[' || body.back() != ']') return false;
    body = body.substr(1, body.size() - 2);
    size_t start = 0;
    while (start <= body.size()) {
      size_t comma = body.find(',', start);
      if (comma == std::string::npos) comma = body.size();
      const std::string item = unquote(trim(body.substr(start, comma - start)));
      if (!item.empty()) c.list.push_back(causeIdOf(item)); // compared as ids (SIM-28)
      start = comma + 1;
    }
    return !c.list.empty();
  }
  {
    // "<person> in <set>": sets of people the soul has a stake in.
    const size_t in = s.find(" in ");
    if (in != std::string::npos) {
      c.kind = EventCond::InSet;

      c.lhs = trim(s.substr(0, in));
      c.rhsPath = trim(s.substr(in + 4));
      static const char* people[] = {"self", "other", "partner", "mother", "father",
                                     "record.author", "record.subject", "story.subject"};
      bool who = false;
      for (const char* p : people) who = who || c.lhs == p;
      return who && (c.rhsPath == "soul.pastSelves" || c.rhsPath == "soul.pastSelves.descendants");
    }
  }
  if (s.compare(0, 17, "cause startsWith ") == 0) {
    c.kind = EventCond::CausePrefix;
    c.rhsPath = causeIdOf(unquote(trim(s.substr(17))));
    return !c.rhsPath.empty();
  }
  {
    const size_t within = s.find(" within ");
    const size_t of = s.find(" of ");
    if (within != std::string::npos && of != std::string::npos && of > within) {
      c.kind = EventCond::AgeWithin;
      c.lhs = trim(s.substr(0, within));
      c.rhsPath = trim(s.substr(of + 4));
      if (!parseNumber(trim(s.substr(within + 8, of - within - 8)), c.rhs)) return false;
      return (c.lhs == "other.age" || c.lhs == "partner.age") && c.rhsPath == "self.age";
    }
  }
  static const char* ops[] = {">=", "<=", "==", "!=", ">", "<"};
  for (const char* op : ops) {
    const size_t at = s.find(std::string(" ") + op + " ");
    if (at == std::string::npos) continue;
    c.kind = EventCond::Compare;
    c.op = op;
    c.lhs = trim(s.substr(0, at));
    const std::string rhs = trim(s.substr(at + std::string(op).size() + 2));
    if (!knownValue(c.lhs)) return false;
    if (parseNumber(rhs, c.rhs)) {
      c.rhsIsNumber = true;
      return true;
    }
    if (rhs.find('.') != std::string::npos && !knownValue(rhs)) {
      const JVal* v = configValue(cfgJson, rhs);
      if (!v || v->type != JVal::Num) return false;
      c.rhs = v->num;
      c.rhsIsNumber = true;
      return true;
    }
    c.rhsPath = unquote(rhs);
    if (c.rhsPath == "none" || knownValue(c.rhsPath)) return true;
    // A bare word is only meaningful against text the sim keeps (cause, deathKind);
    // anything else ("self.workplace == newspaper") would silently never hold.
    if (c.lhs == "record.kind") {
      RecordKind k;
      return (c.op == "==" || c.op == "!=") && recordKindFrom(c.rhsPath, k) && (c.rhsPath = toString(k), true);
    }
    const bool stringy = c.lhs == "cause" || c.lhs == "soul.lastCausalRule" ||
                         (c.lhs.size() > 10 && c.lhs.compare(c.lhs.size() - 10, 10, ".deathKind") == 0);
    return stringy && (c.op == "==" || c.op == "!=");
  }
  c.kind = EventCond::Truthy;
  if (!s.empty() && s[0] == '!') {
    c.negate = true;
    s = trim(s.substr(1));
  }
  c.lhs = s;
  return knownValue(s);
}

// ---- evaluation ---------------------------------------------------------------

struct Scene {
  PersonId self = kNone;
  PersonId other = kNone;
  const HookCtx* ctx = nullptr; // achievement hooks: the record, story or slip at hand
};

SoulId soulOf(const World& w, const Scene& sc) { return sc.self != kNone ? w.person(sc.self).soul : kNone; }

// Past selves: the soul's incarnations other than the current one.
bool isPastSelfOf(const World& w, SoulId s, PersonId p) {
  return s != kNone && p != kNone && w.person(p).soul == s && w.soul(s).current != p;
}

// A descendant (child .. depth 8 generations down) of any past self.
bool descendsFromPastSelf(const World& w, SoulId s, PersonId p) {
  if (s == kNone || p == kNone) return false;
  std::vector<PersonId> line{p};
  for (int depth = 0; depth < 8 && !line.empty(); ++depth) {
    std::vector<PersonId> up;
    for (PersonId q : line)
      for (PersonId par : {w.person(q).mother, w.person(q).father}) {
        if (par == kNone) continue;
        if (isPastSelfOf(w, s, par)) return true;
        if (std::find(up.begin(), up.end(), par) == up.end()) up.push_back(par);
      }
    line.swap(up);
  }
  return false;
}

// The incarnation just before the current one (during the gap: the last one).
PersonId previousSelf(const World& w, SoulId s) {
  if (s == kNone) return kNone;
  const Soul& soul = w.soul(s);
  const auto& inc = soul.incarnations;
  if (soul.current == kNone) return inc.empty() ? kNone : inc.back();
  for (size_t i = inc.size(); i-- > 1;)
    if (inc[i] == soul.current) return inc[i - 1];
  return kNone;
}

BuildingId buildingNamed(const World& w, const std::string& name) {
  for (const Building& b : w.buildings)
    if (b.name == name) return b.id;
  return kNone;
}

// A town.json landmark the sim keeps outside `buildings` (TownConfig::landmarks).
int landmarkNamed(const World& w, const std::string& name) {
  for (size_t i = 0; i < w.landmarks.size(); ++i)
    if (w.landmarks[i].name == name) return int(i);
  return -1;
}

// "12 Elm Street" -> 12, "Elm Street". False for names that aren't addresses.
bool addressParts(const std::string& name, int& number, std::string& street) {
  size_t i = 0;
  while (i < name.size() && std::isdigit(static_cast<unsigned char>(name[i]))) ++i;
  if (i == 0 || i > 6 || i + 1 >= name.size() || name[i] != ' ') return false;
  number = std::atoi(name.substr(0, i).c_str());
  street = name.substr(i + 1);
  return true;
}

bool onStreet(const std::string& address, const std::string& street) {
  int n = 0;
  std::string st;
  return addressParts(address, n, st) && st == street;
}

// Same street, house numbers close (either side, or across the road).
bool nextDoor(const World& w, BuildingId a, BuildingId b) {
  if (a == kNone || b == kNone || a == b) return false;
  int na = 0, nb = 0;
  std::string sa, sb;
  if (!addressParts(w.building(a).name, na, sa) || !addressParts(w.building(b).name, nb, sb)) return false;
  return sa == sb && std::abs(na - nb) <= w.cfg.narrative.nextDoorNumberGap;
}

BuildingId homeOf(const World& w, PersonId id) {
  if (id == kNone) return kNone;
  const Person& p = w.person(id);
  return p.household != kNone ? w.household(p.household).home : kNone;
}

// People present whose household moved in next door to `self` in the last `days`
// days (MovedIn facts), by id. Only grown-ups if `adultsOnly`.
std::vector<PersonId> newNeighbors(const World& w, PersonId self, Day days, bool adultsOnly) {
  std::vector<PersonId> out;
  const BuildingId mine = homeOf(w, self);
  if (mine == kNone) return out;
  for (size_t i = w.facts.size(); i-- > 0;) {
    const Fact& f = w.facts[i];
    if (w.today - f.day > days) break; // facts are written in day order
    if (f.kind != FactKind::MovedIn) continue;
    for (PersonId a : f.actors) {
      if (a == kNone || a == self || !w.person(a).present()) continue;
      if (w.person(a).household == w.person(self).household) continue;
      if (!nextDoor(w, mine, homeOf(w, a))) continue;
      if (adultsOnly && w.person(a).ageYears(w.today) < w.cfg.population.adultAge) continue;
      if (std::find(out.begin(), out.end(), a) == out.end()) out.push_back(a);
    }
  }
  std::sort(out.begin(), out.end());
  return out;
}

// Weddings this week (day in [today, today + 7)) that `self` goes to as a guest:
// not their own, and they know one of the couple (narrative.weddingGuestMinFamiliarity).
std::vector<const Wedding*> attendedWeddings(const World& w, PersonId self) {
  std::vector<const Wedding*> out;
  if (self == kNone) return out;
  const double t = w.cfg.narrative.weddingGuestMinFamiliarity;
  for (const Wedding& wd : w.weddings) {
    if (wd.day < w.today || wd.day >= w.today + kDaysPerWeek || wd.a == self || wd.b == self) continue;
    if (!weddingOn(w, wd)) continue;
    bool knows = false;
    for (PersonId q : {wd.a, wd.b}) {
      const Opinion* o = w.opinion(self, q);
      knows = knows || (o && o->familiarity >= t);
    }
    if (knows) out.push_back(&wd);
  }
  return out;
}

// Classmates: everyone the town has known (World::people, living or not) born
// within one year (364 days) either side of `id`'s birth, `id` excluded. A
// stand-in for the school year, which the sim doesn't keep.
void classmatesOf(const World& w, PersonId id, int& total, int& present) {
  total = present = 0;
  const Day born = w.person(id).birthDay;
  for (const Person& q : w.people) {
    if (q.id == id || std::abs(q.birthDay - born) > kDaysPerYear) continue;
    ++total;
    present += q.present() ? 1 : 0;
  }
}

// The newest fact matching a recentFact condition (in its window, of its kinds,
// naming its role) whose first actor (the one who did it) is present and not
// `notBy`; kNone if none. `want` is the role's person.
FactId recentFactMatch(const World& w, const EventCond& c, PersonId want, bool roleNeeded, PersonId notBy) {
  for (size_t i = w.facts.size(); i-- > 0;) {
    const Fact& f = w.facts[i];
    if (w.today - f.day > Day(c.rhs)) break; // facts are written in day order
    if (!c.list.empty() && std::find(c.list.begin(), c.list.end(), std::string(toString(f.kind))) == c.list.end()) continue;
    if (roleNeeded && std::find(f.actors.begin(), f.actors.end(), want) == f.actors.end()) continue;
    if (notBy != kNone && (f.actors.empty() || f.actors[0] == notBy || f.actors[0] == kNone || !w.person(f.actors[0]).present()))
      continue;
    return f.id;
  }
  return kNone;
}

PersonId roleOf(const World& w, const Scene& sc, const std::string& role) {
  if (role == "self") return sc.self;
  if (role == "other") return sc.other;
  if (role == "record.author" || role == "record.subject") {
    if (!sc.ctx || sc.ctx->record == kNone) return kNone;
    const Record& r = w.records[size_t(sc.ctx->record)];
    return role == "record.author" ? r.author : r.subject;
  }
  if (role == "story.subject") return sc.ctx ? sc.ctx->storySubject : kNone;
  if (sc.self == kNone) return kNone;
  const Person& p = w.person(sc.self);
  if (role == "partner") return p.partner;
  if (role == "mother") return p.mother;
  if (role == "father") return p.father;
  return kNone;
}

// Numeric value of a path; `ok` false if it can't be resolved in this scene.
double valueOf(const World& w, const Scene& sc, const std::string& v, bool& ok) {
  ok = true;
  if (v == "soul.previous.will.legible") {
    const PersonId prev = previousSelf(w, soulOf(w, sc));
    if (prev == kNone || w.person(prev).willRecord == kNone) return 0.0;
    const Record& r = w.records[size_t(w.person(prev).willRecord)];
    return !r.destroyed && r.condition >= w.cfg.knowledge.recordLegibleBelowCondition ? 1.0 : 0.0;
  }
  if (v == "soul.previous.headstone.legible") {
    const PersonId prev = previousSelf(w, soulOf(w, sc));
    if (prev == kNone || w.person(prev).headstone == kNone) return 0.0;
    const Record& r = w.records[size_t(w.person(prev).headstone)];
    return !r.destroyed && r.condition >= w.cfg.knowledge.recordLegibleBelowCondition ? 1.0 : 0.0;
  }
  {
    const size_t at = v.find(".memoryOf(soul.previous).");
    if (at != std::string::npos) {
      const PersonId who = roleOf(w, sc, v.substr(0, at));
      const PersonId prev = previousSelf(w, soulOf(w, sc));
      const std::string field = v.substr(at + 25);
      if (who != kNone && prev != kNone)
        for (const Memory& m : w.person(who).memories)
          if (m.subject == prev) {
            if (field == "wrong") { // as PlayerApi::tellStory judges a story: the feeling contradicts the truth
              const double truth = w.reputation(prev);
              return (m.impression >= 0) != (truth >= 0) && std::fabs(m.impression - truth) > 0.5 ? 1.0 : 0.0;
            }
            return field == "strength" ? m.strength : field == "hops" ? double(m.hops) : m.impression;
          }
      ok = false; // no memory of your last life: the condition can't hold
      return 0.0;
    }
  }
  if (v == "soul.lives") {
    if (w.playerSoul == kNone || sc.self == kNone || w.person(sc.self).soul == kNone) return 1.0; // NPCs: one life
    return double(w.soul(w.person(sc.self).soul).incarnations.size());
  }
  {
    const bool life = v.compare(0, 10, "soul.life.") == 0 && v != "soul.life.omensMet",
               ledger = v.compare(0, 12, "soul.ledger.") == 0;
    if (life || ledger || v == "soul.pastFactsAboutLiving") {
      const SoulId s = sc.self != kNone ? w.person(sc.self).soul : kNone;
      if (s == kNone) return 0.0; // an NPC has no soul ledger
      if (v == "soul.pastFactsAboutLiving") return double(pastFactsAboutLiving(w, s));
      const Soul& soul = w.soul(s);
      const std::string field = v.substr(life ? 10 : 12);
      const double value = ledgerField(life ? soul.life : soul.ledger, field, ok);
      if (field == "peakWealthRank" && value == 0.0) ok = false; // never ranked: no rank to compare
      return value;
    }
  }
  if (v.compare(0, 5, "soul.") == 0) {
    const SoulId s = soulOf(w, sc);
    if (v == "soul.livingPastFacts") return s == kNone ? 0.0 : double(pastFactsAboutLiving(w, s));
    if (s == kNone) return 0.0; // an NPC: no omens, loops or homes
    const Soul& soul = w.soul(s);
    if (v == "soul.rebirthChoiceUnlocked") return soul.rebirthChoiceUnlocked ? 1.0 : 0.0;
    if (v == "soul.lastBirthChosen") return soul.lastBirthChosen ? 1.0 : 0.0;
    if (v == "soul.loopStreak") return double(soul.loopStreak);
    if (v == "soul.loopsFired.count") return double(soul.loopsFired.size());
    if (v == "soul.life.omensMet") {
      int n = 0;
      for (const auto& o : soul.omens) n += o.met ? 1 : 0;
      return double(n);
    }
    if (v == "soul.homes.standingElsewhere") {
      // Houses past selves lived in, still the same house and standing, that you don't live in now.
      const BuildingId mine = homeOf(w, sc.self);
      std::vector<BuildingId> seen;
      for (const HomeRef& h : soul.homes) {
        const Building& b = w.building(h.building);
        if (!isPastSelfOf(w, s, h.incarnation) || h.generation != b.generation || h.building == mine) continue;
        if (stageOf(w, b) == BuildingStage::EmptyLot) continue;
        if (std::find(seen.begin(), seen.end(), h.building) == seen.end()) seen.push_back(h.building);
      }
      return double(seen.size());
    }
    if (v == "soul.pastHeadstones.legible") {
      int n = 0;
      for (const Record& r : w.records)
        n += r.kind == RecordKind::Headstone && !r.destroyed && isPastSelfOf(w, s, r.subject) &&
             r.condition >= w.cfg.knowledge.recordLegibleBelowCondition;
      return double(n);
    }
    if (v == "soul.homes.lost") {
      int n = 0;
      for (const HomeRef& h : soul.homes)
        if (isPastSelfOf(w, s, h.incarnation) && stageOf(w, w.building(h.building)) == BuildingStage::EmptyLot) ++n;
      return double(n);
    }
  }
  if (v == "town.population") {
    int n = 0;
    for (PersonId id : w.living) n += w.person(id).alive() ? 1 : 0;
    return double(n);
  }
  if (v.compare(0, 7, "record.") == 0) {
    if (!sc.ctx || sc.ctx->record == kNone) {
      ok = false;
      return 0.0;
    }
    const Record& r = w.records[size_t(sc.ctx->record)];
    const SoulId s = soulOf(w, sc);
    if (v == "record.author") return r.author != kNone ? 1.0 : 0.0;
    if (v == "record.subject") return r.subject != kNone ? 1.0 : 0.0;
    if (v == "record.defaced") return r.defaced ? 1.0 : 0.0;
    if (v == "record.mentionsPastSelf") {
      for (FactId f : r.facts)
        for (PersonId a : w.fact(f).actors)
          if (isPastSelfOf(w, s, a)) return 1.0;
      return 0.0;
    }
    if (r.subject == kNone) {
      ok = false;
      return 0.0;
    }
    const Day since = w.today - w.person(r.subject).birthDay;
    if (v == "record.subject.yearsSinceBirth") return double(since / kDaysPerYear);
    if (v == "record.subject.birthdayToday") return since > 0 && since % kDaysPerYear == 0 ? 1.0 : 0.0;
    if (v == "record.subject.birthdayThisSeason") {
      // Which birthday (1st, 2nd, ... 100th) falls in the season being played, or 0.
      // A played day is a whole season, so "today" alone would almost never match.
      const Day quarter = kDaysPerYear / 4;
      const Day dayOfYear = ((w.today % kDaysPerYear) + kDaysPerYear) % kDaysPerYear;
      const Day start = w.today - dayOfYear % quarter, end = start + quarter; // [start, end)
      const Day born = w.person(r.subject).birthDay;
      const Day gap = start - born;
      Day n = gap <= 0 ? 0 : (gap + kDaysPerYear - 1) / kDaysPerYear; // first birthday on or after start
      if (n < 1) n = 1;
      return born + n * kDaysPerYear < end && born + n * kDaysPerYear >= start ? double(n) : 0.0;
    }
    ok = false; // record.kind is text
    return 0.0;
  }
  if (v == "story.subject" || v == "story.tellerIsSubjectsChild") {
    if (!sc.ctx || sc.ctx->storySubject == kNone) {
      ok = false;
      return 0.0;
    }
    if (v == "story.subject") return 1.0;
    const PersonId t = sc.ctx->storyTeller;
    return t != kNone && (w.person(t).mother == sc.ctx->storySubject || w.person(t).father == sc.ctx->storySubject)
               ? 1.0
               : 0.0;
  }
  if (v == "act.witnesses") {
    if (!sc.ctx || sc.ctx->witnesses < 0) {
      ok = false;
      return 0.0;
    }
    return double(sc.ctx->witnesses);
  }
  if (v == "birth.parentMemoryOfPastSelf") {
    // The lowest impression either parent holds of any past self; none: not answerable.
    const SoulId s = soulOf(w, sc);
    bool any = false;
    double low = 0.0;
    if (s != kNone)
      for (PersonId par : {w.person(sc.self).mother, w.person(sc.self).father}) {
        if (par == kNone) continue;
        for (const Memory& m : w.person(par).memories)
          if (isPastSelfOf(w, s, m.subject) && (!any || m.impression < low)) {
            low = m.impression;
            any = true;
          }
      }
    ok = any;
    return low;
  }
  if (v == "birth.attendantRemembersPastSelf") {
    // Whoever attended self's birth holds a memory of one of the soul's past selves.
    const SoulId s = soulOf(w, sc);
    const PersonId at = sc.self != kNone ? w.person(sc.self).deliveredBy : kNone;
    if (s == kNone || at == kNone) {
      ok = false;
      return 0.0;
    }
    for (const Memory& m : w.person(at).memories)
      if (isPastSelfOf(w, s, m.subject)) return 1.0;
    return 0.0;
  }
  if (v == "school.open") return w.school != kNone && w.building(w.school).open ? 1.0 : 0.0;
  if (v == "town_hall.open") return w.townHall != kNone && w.building(w.townHall).open ? 1.0 : 0.0;
  if (v.compare(0, 8, "culture.") == 0) {
    const std::string c = v.substr(8);
    if (c == "trust") return w.culture.trust;
    if (c == "romance") return w.culture.romance;
    if (c == "prosperity") return w.culture.prosperity;
    if (c == "fear") return w.culture.fear;
    return w.culture.memory;
  }
  if (v.compare(0, 8, "opinion(") == 0) {
    const size_t close = v.find(").");
    const std::string inner = v.substr(8, close - 8);
    const size_t arrow = inner.find("->");
    const PersonId a = roleOf(w, sc, inner.substr(0, arrow));
    const PersonId b = roleOf(w, sc, inner.substr(arrow + 2));
    if (a == kNone || b == kNone) {
      ok = false;
      return 0.0;
    }
    const Opinion* o = w.opinion(a, b);
    const std::string field = v.substr(close + 2);
    if (!o) return 0.0;
    return field == "affinity" ? o->affinity : field == "familiarity" ? o->familiarity : o->romance;
  }
  if (v == "self.birthday") {
    if (sc.self == kNone) return 0.0;
    const Day d = w.today - w.person(sc.self).birthDay;
    return d > 0 && d % kDaysPerYear == 0 ? 1.0 : 0.0;
  }
  const size_t dot = v.find('.');
  const std::string role = v.substr(0, dot);
  std::string f = v.substr(dot + 1);
  PersonId id = roleOf(w, sc, role);
  if (f == "mother.present" || f == "father.present") {
    if (id == kNone) {
      ok = false;
      return 0.0;
    }
    id = f[0] == 'm' ? w.person(id).mother : w.person(id).father;
    f = "present";
  }
  if (id == kNone) {
    if (f == "present") return 0.0;
    ok = false;
    return 0.0;
  }
  const Person& p = w.person(id);
  const Day at = p.deathDay != kNone ? p.deathDay : w.today;
  if (f == "age") return std::floor(p.ageYears(at));
  if (f == "ageDays") return double(at - p.birthDay);
  if (f == "education") return p.education;
  if (f == "uncanny") return p.uncanny;
  if (f == "married") return p.married ? 1.0 : 0.0;
  if (f == "suicide") return (p.suicide || p.deathKind == DeathKind::Suicide) ? 1.0 : 0.0;
  if (f == "present") return p.present() ? 1.0 : 0.0;
  if (f == "partner") return p.partner != kNone ? 1.0 : 0.0;
  if (f == "workplace") return p.workplace != kNone ? 1.0 : 0.0;
  if (f == "killedBy") return p.killedBy != kNone ? 1.0 : 0.0;
  if (f == "household.home") return p.household != kNone && w.households[size_t(p.household)].home != kNone ? 1.0 : 0.0;
  if (f == "household.wealth") return p.household != kNone ? w.households[size_t(p.household)].wealth : 0.0;
  if (f == "friends.count") {
    if (!p.alive()) return 0.0;
    const double t = w.cfg.social.friendThreshold;
    int n = 0;
    for (PersonId c : w.contacts(id)) {
      if (!w.person(c).alive()) continue;
      const Opinion* mine = w.opinion(id, c);
      const Opinion* theirs = w.opinion(c, id);
      if (mine && theirs && mine->affinity >= t && theirs->affinity >= t) ++n;
    }
    return double(n);
  }
  if (f == "friends.pastEnemies" || f == "enemies.pastEnemies") {
    // Living people who were sworn enemies of a past self (Soul::pastEnemies) and are
    // now friends both ways / at or below social.enemyThreshold in this self's eyes.
    if (!p.alive() || p.soul == kNone) return 0.0;
    const auto& past = w.soul(p.soul).pastEnemies;
    int n = 0;
    for (PersonId c : past) {
      if (c == id || !w.person(c).alive()) continue;
      const Opinion* mine = w.opinion(id, c);
      const Opinion* theirs = w.opinion(c, id);
      if (f[0] == 'f') n += mine && theirs && mine->affinity >= w.cfg.social.friendThreshold &&
                            theirs->affinity >= w.cfg.social.friendThreshold;
      else n += mine && mine->affinity <= w.cfg.social.enemyThreshold;
    }
    return double(n);
  }
  if (f == "business.growth") {
    // The best open business this person started: population now / population the day it opened.
    double best = 0.0;
    const double pop = double(w.population());
    for (const auto& b : w.buildings)
      if (b.foundedBy == id && b.open && b.foundedPopulation > 0) best = std::max(best, pop / double(b.foundedPopulation));
    return best;
  }
  if (f == "headstone.ownEpitaph") return p.headstone != kNone && !p.epitaph.empty() ? 1.0 : 0.0;
  if (f == "household.members.count")
    return p.household != kNone ? double(w.households[size_t(p.household)].members.size()) : 0.0;
  if (f.compare(0, 5, "flag.") == 0) return p.hasFlag(f.substr(5)) ? 1.0 : 0.0;
  if (f.compare(0, 15, "household.flag.") == 0)
    return p.household != kNone && w.households[size_t(p.household)].hasFlag(f.substr(15)) ? 1.0 : 0.0;
  if (f == "classmates.remaining" || f == "classmates.count") {
    int total = 0, present = 0;
    classmatesOf(w, id, total, present);
    return double(f == "classmates.count" ? total : present);
  }
  if (f.compare(0, 7, "traits.") == 0) {
    const std::string t = f.substr(7);
    const Traits& tr = p.traits;
    if (t == "sociability") return tr.sociability;
    if (t == "kindness") return tr.kindness;
    if (t == "ambition") return tr.ambition;
    if (t == "intelligence") return tr.intelligence;
    if (t == "conscientiousness") return tr.conscientiousness;
    if (t == "romanticism") return tr.romanticism;
    if (t == "familyDesire") return tr.familyDesire;
    return tr.frailty;
  }
  ok = false;
  return 0.0;
}

std::string stringOf(const World& w, const Scene& sc, const std::string& v) {
  if (v == "record.kind")
    return sc.ctx && sc.ctx->record != kNone ? std::string(toString(w.records[size_t(sc.ctx->record)].kind)) : std::string();
  if (v == "cause") return sc.self != kNone ? w.person(sc.self).causeId : std::string(); // an id (SIM-28)
  if (v == "soul.lastCausalRule") {
    const SoulId s = soulOf(w, sc);
    return s != kNone ? w.soul(s).lastCausalRule : std::string();
  }
  if (v.size() > 10 && v.compare(v.size() - 10, 10, ".deathKind") == 0) {
    const PersonId id = roleOf(w, sc, v.substr(0, v.size() - 10));
    return id != kNone ? toString(w.person(id).deathKind) : std::string();
  }
  return std::string();
}

bool holds(const World& w, const Scene& sc, const EventCond& c) {
  bool r = false;
  switch (c.kind) {
    case EventCond::CauseIn: {
      const std::string cause = stringOf(w, sc, "cause");
      r = std::find(c.list.begin(), c.list.end(), cause) != c.list.end();
      break;
    }
    case EventCond::CausePrefix:
      r = causeIdStartsWith(stringOf(w, sc, "cause"), c.rhsPath);
      break;
    case EventCond::AgeWithin: {
      bool ok1 = true, ok2 = true;
      const double a = valueOf(w, sc, c.lhs, ok1);
      const double b = valueOf(w, sc, c.rhsPath, ok2);
      r = ok1 && ok2 && std::fabs(a - b) <= c.rhs;
      break;
    }
    case EventCond::AnyOf: {
      const Person* me = sc.self != kNone ? &w.person(sc.self) : nullptr;
      if (!me || c.any.empty()) break;
      std::vector<PersonId> set;
      if (c.lhs == "self.children") set = me->children;
      else if (c.lhs == "self.parents") {
        for (PersonId par : {me->mother, me->father})
          if (par != kNone) set.push_back(par);
      }
      else if (me->household != kNone) set = w.households[size_t(me->household)].members;
      for (PersonId m : set) {
        if (m == sc.self) continue;
        Scene inner = sc;
        inner.other = m;
        if (holds(w, inner, c.any[0])) {
          r = true;
          break;
        }
      }
      break;
    }
    case EventCond::InSet: {
      const PersonId p = roleOf(w, sc, c.lhs);
      const SoulId s = soulOf(w, sc);
      r = c.rhsPath == "soul.pastSelves" ? isPastSelfOf(w, s, p) : descendsFromPastSelf(w, s, p);
      break;
    }
    case EventCond::Or:
      for (const auto& part : c.any)
        if (holds(w, sc, part)) {
          r = true;
          break;
        }
      break;
    case EventCond::Special: {
      const Person* me = sc.self != kNone ? &w.person(sc.self) : nullptr;
      const Person* other = sc.other != kNone ? &w.person(sc.other) : nullptr;
      const int dayOfYear = int(((w.today % kDaysPerYear) + kDaysPerYear) % kDaysPerYear);
      const std::string& k = c.lhs;
      if (k == "season") r = dayOfYear / (kDaysPerYear / 4) == int(c.rhs); // spring, summer, autumn, winter
      else if (k == "lastWeek") r = dayOfYear >= kDaysPerYear - kDaysPerWeek;
      else if (k == "newbornAlive" || k == "childBornToday") {
        if (me)
          for (PersonId ch : me->children)
            if (w.person(ch).birthDay == w.today && (k == "childBornToday" || w.person(ch).alive())) r = true;
      } else if (k == "otherIsGrandchild") {
        if (me && other)
          for (PersonId ch : me->children)
            if (other->mother == ch || other->father == ch) r = true;
      } else if (k == "homeAgain") {
        r = me && me->soul != kNone && sys::livesInPastHome(w, me->soul);
      } else if (k == "otherNotPartner") r = me && sc.other != kNone && sc.other != me->partner;
      else if (k == "otherIsPartner") r = me && sc.other != kNone && sc.other == me->partner;
      else if (k == "homeStage") {
        if (me && me->household != kNone && w.households[size_t(me->household)].home != kNone)
          r = int(stageOf(w, w.building(w.households[size_t(me->household)].home))) == int(c.rhs);
      } else if (k == "townHallStage") {
        // QA-23: parsed since NAR-11 but never evaluated, so "Allegedly" could never be granted.
        r = w.townHall != kNone && int(stageOf(w, w.building(w.townHall))) == int(c.rhs);
      } else if (k == "otherDiedWithin") r = other && other->deathDay != kNone && w.today - other->deathDay <= Day(c.rhs);
      else if (k == "partnerDiedWithin") {
        const PersonId pid = me ? me->latePartner : kNone;
        r = pid != kNone && w.person(pid).deathDay != kNone && w.today - w.person(pid).deathDay <= Day(c.rhs);
      } else if (k == "childBornWithin" || k == "livingChildBornWithin") {
        const bool living = k == "livingChildBornWithin"; // SIM-26: not after an infant death
        if (me)
          for (PersonId ch : me->children)
            if (w.today - w.person(ch).birthDay >= 0 && w.today - w.person(ch).birthDay <= Day(c.rhs) &&
                (!living || w.person(ch).alive()))
              r = true;
      } else if (k == "livingChildAdoptedWithin") {
        if (me)
          for (PersonId ch : me->adoptedChildren) {
            const Person& c2 = w.person(ch);
            if (c2.alive() && c2.adoptedOn != kNone && w.today - c2.adoptedOn >= 0 && w.today - c2.adoptedOn <= Day(c.rhs))
              r = true;
          }
      } else if (k == "leftHomeWithin") {
        r = me && me->leftHomeOn != kNone && w.today - me->leftHomeOn <= Day(c.rhs);
      } else if (k == "laidOffWithin") {
        r = me && me->laidOffOn != kNone && w.today - me->laidOffOn <= Day(c.rhs);
      } else if (k == "otherWasPreviousPartner") {
        const PersonId prev = previousSelf(w, soulOf(w, sc));
        if (!other || prev == kNone) return false; // nobody to ask about: never holds, negated or not
        r = w.person(prev).partner == sc.other || w.person(prev).latePartner == sc.other;
      } else if (k == "placeExists" || k == "placeOpen" || k == "placeStage") {
        const BuildingId b = buildingNamed(w, c.rhsPath);
        const int lm = b == kNone ? landmarkNamed(w, c.rhsPath) : -1;
        if (b != kNone || lm >= 0) {
          const int st = int(b != kNone ? stageOf(w, w.building(b)) : landmarkStage(w, w.landmarks[size_t(lm)]));
          const bool open = b != kNone ? w.building(b).open : w.landmarks[size_t(lm)].open;
          if (k == "placeExists") r = st != int(BuildingStage::EmptyLot);
          else if (k == "placeOpen") r = open && st != int(BuildingStage::EmptyLot);
          else {
            const int want = int(c.rhs);
            const std::string& op = c.op;
            r = op == "<=" ? st <= want : op == ">=" ? st >= want : op == "==" ? st == want
              : op == "!=" ? st != want : op == "<" ? st < want : st > want;
          }
        }
      } else if (k == "workplaceIs") {
        const PersonId who = roleOf(w, sc, c.list.empty() ? std::string() : c.list[0]);
        r = who != kNone && w.person(who).workplace != kNone && w.building(w.person(who).workplace).name == c.rhsPath;
      } else if (k == "recordToMe" || k == "recordDue") {
        if (sc.ctx && sc.ctx->record != kNone) {
          const Record& rec = w.records[size_t(sc.ctx->record)];
          r = k == "recordDue" ? rec.deliverOn != kNone && w.today >= rec.deliverOn
                               : rec.addressedSoul != kNone && rec.addressedSoul == soulOf(w, sc);
        }
      } else if (k == "previousWillHas") {
        const PersonId prev = previousSelf(w, soulOf(w, sc));
        const PersonId who = roleOf(w, sc, c.list[0]);
        if (prev != kNone && who != kNone)
          for (const WillClause& wc : w.person(prev).will) r = r || (wc.id == c.rhsPath && wc.beneficiary == who);
      } else if (k == "homeOnStreet") {
        const BuildingId h = homeOf(w, roleOf(w, sc, c.list[0]));
        if (h != kNone)
          for (size_t i = 1; i < c.list.size() && !r; ++i) r = onStreet(w.building(h).name, c.list[i]);
      } else if (k == "otherMovedInWithin") {
        // A MovedIn fact naming other, at most N days old: they arrived where they live now.
        if (other)
          for (size_t i = w.facts.size(); i-- > 0 && w.today - w.facts[i].day <= Day(c.rhs);) {
            const Fact& f = w.facts[i];
            if (f.kind == FactKind::MovedIn && std::find(f.actors.begin(), f.actors.end(), sc.other) != f.actors.end()) {
              r = true;
              break;
            }
          }
      } else if (k == "selfMovedInWithin") {
        // A MovedIn fact naming self, at most N days old.
        if (me)
          for (size_t i = w.facts.size(); i-- > 0 && w.today - w.facts[i].day <= Day(c.rhs);) {
            const Fact& f = w.facts[i];
            if (f.kind == FactKind::MovedIn && std::find(f.actors.begin(), f.actors.end(), sc.self) != f.actors.end()) {
              r = true;
              break;
            }
          }
      } else if (k == "householdBoughtHomeWithin") {
        // A Deed at most N days old for a move into a house that self was part of
        // (self is on its MovedIn fact). Bare lots and the heir-house deed have no MovedIn fact.
        if (me) {
          for (size_t i = w.records.size(); i-- > 0 && w.today - w.records[i].writtenOn <= Day(c.rhs);) {
            const Record& rec = w.records[i];
            if (rec.kind != RecordKind::Deed || rec.facts.empty()) continue;
            const Fact& moved = w.facts[size_t(rec.facts[0])];
            if (moved.kind != FactKind::MovedIn) continue;
            if (std::find(moved.actors.begin(), moved.actors.end(), sc.self) != moved.actors.end()) {
              r = true;
              break;
            }
          }
        }
      } else if (k == "movedInNextDoorWithin") {
        r = me && !newNeighbors(w, sc.self, Day(c.rhs), false).empty();
      } else if (k == "storm") r = w.stormUntil != kNone && w.today < w.stormUntil;
      else if (k == "flood") r = w.floodUntil != kNone && w.today < w.floodUntil;
      else if (k == "townEvent") r = townEventOn(w, c.rhsPath);
      else if (k == "weddingScheduled") {
        if (me)
          for (const Wedding& wd : w.weddings)
            if ((wd.a == sc.self || wd.b == sc.self) && wd.day >= w.today && weddingOn(w, wd)) r = true;
      } else if (k == "weddingAttending") r = me && !attendedWeddings(w, sc.self).empty();
      else if (k == "weddingFamily") {
        if (me)
          for (const Wedding* wd : attendedWeddings(w, sc.self))
            if (w.person(wd->a).lastName == c.rhsPath || w.person(wd->b).lastName == c.rhsPath) r = true;
      } else if (k == "attendantFamily") {
        const PersonId at = me ? me->deliveredBy : kNone;
        r = at != kNone && w.person(at).lastName == c.rhsPath;
      } else if (k == "petDied") {
        if (me && me->household != kNone) {
          const Day died = w.households[size_t(me->household)].petDiedOn;
          r = died != kNone && w.today >= died && w.today - died <= Day(w.cfg.narrative.petDiedDays);
        }
      } else if (k == "lastOfClass") {
        if (me) {
          int total = 0, present = 0;
          classmatesOf(w, sc.self, total, present);
          r = total > 0 && present == 0;
        }
      } else if (k == "recentFact") {
        const PersonId want = c.rhsPath.empty() ? kNone : roleOf(w, sc, c.rhsPath);
        if (!c.rhsPath.empty() && want == kNone) return false; // nobody in that role: never holds
        r = recentFactMatch(w, c, want, !c.rhsPath.empty(), kNone) != kNone;
      } else if (k == "householdBirthWithin") {
        if (me && me->household != kNone)
          for (PersonId m : w.households[size_t(me->household)].members)
            if (m != sc.self && w.today - w.person(m).birthDay <= Day(c.rhs)) r = true;
      }
      break;
    }
    case EventCond::Truthy: {
      bool ok = true;
      r = valueOf(w, sc, c.lhs, ok) != 0.0;
      if (!ok) return false; // a value that can't be read never holds, negated or not
      break;
    }
    case EventCond::Compare: {
      const bool stringy = c.lhs == "cause" || c.lhs == "record.kind" || c.lhs == "soul.lastCausalRule" || (c.lhs.size() > 10 && c.lhs.compare(c.lhs.size() - 10, 10, ".deathKind") == 0);
      if (stringy) {
        const std::string a = stringOf(w, sc, c.lhs);
        const std::string b = c.lhs == "cause" ? causeIdOf(c.rhsPath) : c.rhsPath; // causes compare as ids
        r = c.op == "==" ? a == b : c.op == "!=" ? a != b : false;
        break;
      }
      bool ok = true;
      const double a = valueOf(w, sc, c.lhs, ok);
      if (!ok) return false;
      double b = c.rhs;
      if (!c.rhsIsNumber) {
        if (c.rhsPath == "none") {
          // "x != none" asks whether x exists; valueOf gives 1/0 for those.
          r = c.op == "!=" ? a != 0.0 : c.op == "==" ? a == 0.0 : false;
          break;
        }
        bool ok2 = true;
        b = valueOf(w, sc, c.rhsPath, ok2);
        if (!ok2) return false;
      }
      r = c.op == ">=" ? a >= b : c.op == "<=" ? a <= b : c.op == "==" ? a == b : c.op == "!=" ? a != b
          : c.op == ">" ? a > b : a < b;
      break;
    }
  }
  return c.negate ? !r : r;
}

bool allHold(const World& w, const Scene& sc, const std::vector<EventCond>& cs) {
  for (const auto& c : cs)
    if (!holds(w, sc, c)) return false;
  return true;
}

// ---- casting {other} ------------------------------------------------------------

bool castUnderstood(const std::string& d) {
  if (d.find("being married") != std::string::npos || d == "the author of the rumor fact") return true;
  if (d.size() > 12 && d.compare(0, 4, "the ") == 0 && d.compare(d.size() - 8, 8, " speaker") == 0) return true;
  if (d.compare(0, 10, "the killer") == 0 || d == "a grandchild" || d == "an adult child" ||
      d.find("former partner of a past incarnation") != std::string::npos)
    return true;
  if (d.find("grandchild of") != std::string::npos || d.find("former partner") != std::string::npos)
    return false; // someone else's grandchild, someone else's ex: not castable yet
  if (d.find("holding a memory of a past incarnation") != std::string::npos || d.find("archivist") != std::string::npos ||
      d.find("current occupant") != std::string::npos)
    return true;
  static const char* keys[] = { "late partner", "partner", "spouse", "classmate", "neighbor", "enemy", "friend", "crush",
                               "someone you like", "coworker", "newborn sibling", "the deceased", "customer",
                               "clerk", "single adult", "new neighbor", "teenager"};
  for (const char* k : keys)
    if (d.find(k) != std::string::npos) return true;
  return false;
}

// Parents, children, siblings and grandparents/grandchildren (adoptive ones too,
// SIM-06): never a romance cast.
bool closeKin(const World& w, PersonId a, PersonId b) {
  const Person& pa = w.person(a);
  const Person& pb = w.person(b);
  if (w.adoptiveKin(a, b)) return true;
  if (pa.mother == b || pa.father == b || pb.mother == a || pb.father == a) return true;
  if ((pa.mother != kNone && pa.mother == pb.mother) || (pa.father != kNone && pa.father == pb.father)) return true;
  for (PersonId g : {pa.mother, pa.father})
    if (g != kNone && (w.person(g).mother == b || w.person(g).father == b)) return true;
  for (PersonId g : {pb.mother, pb.father})
    if (g != kNone && (w.person(g).mother == a || w.person(g).father == a)) return true;
  return false;
}

// SIM-33: casts that carry romance only ever pick someone the subject may share romance
// with (sys::romanceAllowed: opposite sex, not close kin). "opposite sex" tags any other cast.
bool romanceCast(const std::string& d) {
  return d.find("crush") != std::string::npos || d.find("single adult") != std::string::npos ||
         d.find("classmate you like") != std::string::npos || d.find("not your partner") != std::string::npos ||
         d.find("opposite sex") != std::string::npos;
}

PersonId castOther(World& w, PersonId self, const std::string& d) {
  const Person& me = w.person(self);
  if (d.compare(0, 10, "the killer") == 0) return me.killedBy;
  if (d.find("former partner of a past incarnation") != std::string::npos) {
    // Your last life's partner, still alive and about.
    const PersonId prev = previousSelf(w, me.soul);
    if (prev == kNone) return kNone;
    for (PersonId p : {w.person(prev).partner, w.person(prev).latePartner})
      if (p != kNone && p != self && w.person(p).present()) return p;
    return kNone;
  }
  if (d == "an adult child") {
    std::vector<PersonId> pool;
    for (PersonId ch : me.children)
      if (w.person(ch).present() && w.person(ch).ageYears(w.today) >= w.cfg.population.adultAge) pool.push_back(ch);
    if (pool.empty()) return kNone;
    return pool[size_t(w.rng.range(0, int(pool.size()) - 1))];
  }
  if (d == "a grandchild") {
    std::vector<PersonId> pool;
    for (PersonId ch : me.children)
      for (PersonId g : w.person(ch).children)
        if (w.person(g).present()) pool.push_back(g);
    if (pool.empty()) return kNone;
    return pool[size_t(w.rng.range(0, int(pool.size()) - 1))];
  }
  if (d.find("holding a memory of a past incarnation") != std::string::npos) {
    // Someone about town who remembers your last life (knew you, or was told).
    const PersonId prev = previousSelf(w, me.soul);
    if (prev == kNone) return kNone;
    std::vector<PersonId> pool;
    for (PersonId id : w.living) {
      if (id == self || !w.person(id).present()) continue;
      for (const Memory& m : w.person(id).memories)
        if (m.subject == prev) {
          pool.push_back(id);
          break;
        }
    }
    if (pool.empty()) return kNone;
    return pool[size_t(w.rng.range(0, int(pool.size()) - 1))];
  }
  if (d.find("current occupant") != std::string::npos) {
    // Someone grown living in a house a past self lived in (the same house, still standing).
    std::vector<PersonId> pool;
    if (me.soul != kNone) {
      const BuildingId mine = homeOf(w, self);
      for (const HomeRef& h : w.soul(me.soul).homes) {
        const Building& b = w.building(h.building);
        if (!isPastSelfOf(w, me.soul, h.incarnation) || h.generation != b.generation || h.building == mine) continue;
        if (b.occupant == kNone) continue;
        for (PersonId m : w.household(b.occupant).members)
          if (m != self && w.person(m).present() && w.person(m).ageYears(w.today) >= w.cfg.population.adultAge &&
              std::find(pool.begin(), pool.end(), m) == pool.end())
            pool.push_back(m);
      }
    }
    if (pool.empty()) return kNone;
    std::sort(pool.begin(), pool.end());
    return pool[size_t(w.rng.range(0, int(pool.size()) - 1))];
  }
  if (d.find("archivist") != std::string::npos) {
    // Whoever keeps the town's papers: someone at the newspaper, else the eldest grown-up in town.
    PersonId best = kNone;
    for (PersonId id : w.living) {
      const Person& p = w.person(id);
      if (id == self || !p.present() || p.ageYears(w.today) < w.cfg.population.adultAge) continue;
      const bool paper = p.workplace != kNone && w.building(p.workplace).name == w.cfg.legacy.newspaperWorkplace;
      const bool bestPaper = best != kNone && w.person(best).workplace != kNone &&
                             w.building(w.person(best).workplace).name == w.cfg.legacy.newspaperWorkplace;
      if (best == kNone || (paper && !bestPaper) ||
          (paper == bestPaper && p.birthDay < w.person(best).birthDay))
        best = id;
    }
    return best;
  }
  if (d.find("new neighbor") != std::string::npos) {
    // Someone grown from a household that moved in next door lately; a child if that's all there is.
    const Day days = Day(w.cfg.narrative.newNeighborDays);
    std::vector<PersonId> pool = newNeighbors(w, self, days, true);
    if (pool.empty()) pool = newNeighbors(w, self, days, false);
    // Someone who keeps to themselves (SIM-22) is left out of this one too, like any social cast.
    std::vector<PersonId> open;
    for (PersonId c : pool)
      if (!((me.keepsToSelf || w.person(c).keepsToSelf) && !w.rng.chance(w.cfg.social.keepToSelfCastChance)))
        open.push_back(c);
    pool.swap(open);
    if (pool.empty()) return kNone;
    return pool[size_t(w.rng.range(0, int(pool.size()) - 1))];
  }
  if (d.find("late partner") != std::string::npos) return me.latePartner;
  if (d.find("partner") != std::string::npos && d.find("not your partner") == std::string::npos) return me.partner;
  if (d.find("spouse") != std::string::npos) return me.married ? me.partner : kNone;
  if (d.find("newborn sibling") != std::string::npos) {
    PersonId best = kNone;
    if (me.mother != kNone)
      for (PersonId c : w.person(me.mother).children)
        if (c != self && w.person(c).alive() && w.today - w.person(c).birthDay <= 30) best = c;
    return best;
  }
  if (d.find("the deceased") != std::string::npos) {
    PersonId best = kNone;
    Day when = kNone;
    for (PersonId c : w.contacts(self))
      if (w.person(c).deathDay != kNone && w.person(c).deathDay > when) {
        best = c;
        when = w.person(c).deathDay;
      }
    return best;
  }
  const double myAge = me.ageYears(w.today);
  const bool romantic = romanceCast(d);
  std::vector<PersonId> pool;
  for (PersonId c : w.contacts(self)) {
    const Person& o = w.person(c);
    if (!o.present() || c == self) continue;
    if (romantic && !sys::romanceAllowed(w, me, o)) continue; // before any draw below
    // Someone who keeps to themselves (SIM-22) turns up in fewer social events,
    // theirs or anyone else's; the household is exempt. Drawn only for them.
    if ((me.keepsToSelf || o.keepsToSelf) && (me.household == kNone || o.household != me.household) &&
        !w.rng.chance(w.cfg.social.keepToSelfCastChance))
      continue;
    const Opinion* mine = w.opinion(self, c);
    const Opinion* theirs = w.opinion(c, self);
    const double age = o.ageYears(w.today);
    bool fits = false;
    if (d.find("classmate") != std::string::npos) {
      fits = std::fabs(age - myAge) <= 1.0 && age < w.cfg.population.schoolEndAge;
      if (d.find("dislikes you") != std::string::npos) fits = fits && theirs && theirs->affinity < 0.0;
      if (d.find("you like") != std::string::npos) fits = fits && mine && mine->affinity >= 0.3;
    } else if (d.find("enemy") != std::string::npos) {
      fits = mine && theirs && mine->affinity <= w.cfg.social.enemyThreshold && theirs->affinity <= w.cfg.social.enemyThreshold;
    } else if (d.find("not your partner") != std::string::npos) {
      fits = c != me.partner && mine && theirs && mine->romance >= 0.3 && theirs->romance >= 0.3 && !closeKin(w, self, c);
    } else if (d.find("single adult") != std::string::npos) {
      // A date: both single, grown, unrelated.
      fits = me.partner == kNone && o.partner == kNone && age >= w.cfg.population.adultAge &&
             myAge >= w.cfg.population.adultAge && mine && mine->affinity >= 0.2 && !closeKin(w, self, c);
    } else if (d.find("crush") != std::string::npos) {
      fits = mine && mine->affinity >= 0.3 && !closeKin(w, self, c);
    } else if (d.find("friend") != std::string::npos || d.find("someone you like") != std::string::npos) {
      fits = mine && mine->affinity >= 0.3;
    } else if (d.find("coworker") != std::string::npos) {
      fits = me.workplace != kNone && o.workplace == me.workplace;
    } else if (d.find("neighbor") != std::string::npos) {
      fits = o.household != me.household && age >= w.cfg.population.adultAge;
    } else if (d.find("teenager") != std::string::npos) {
      fits = age >= 13 && age < w.cfg.population.adultAge;
    } else { // a customer, a clerk: anyone grown the character knows
      fits = age >= w.cfg.population.adultAge;
    }
    if (fits) pool.push_back(c);
  }
  if (pool.empty()) return kNone;
  return pool[size_t(w.rng.range(0, int(pool.size()) - 1))];
}

// Casts that need the event itself (its conditions), then the rest.
PersonId castFor(World& w, PersonId self, const LifeEventDef& ev) {
  const std::string& d = ev.castOther;
  if (d.find("being married") != std::string::npos) {
    // One of the couple at a wedding self attends this week: of ev.castFamily if
    // that family is marrying, else the one self knows better (the first on a tie).
    const std::vector<const Wedding*> ws = attendedWeddings(w, self);
    if (!ev.castFamily.empty())
      for (const Wedding* wd : ws)
        for (PersonId q : {wd->a, wd->b})
          if (w.person(q).lastName == ev.castFamily) return q;
    if (!ev.castFamily.empty() || ws.empty()) return kNone; // "the Calloway being married": a Calloway or nobody
    const Opinion* oa = w.opinion(self, ws[0]->a);
    const Opinion* ob = w.opinion(self, ws[0]->b);
    return (ob ? ob->familiarity : 0.0) > (oa ? oa->familiarity : 0.0) ? ws[0]->b : ws[0]->a;
  }
  if (d == "the author of the rumor fact") {
    // The first actor (who did it) of the newest fact the rumor condition matches,
    // present and not self.
    if (!ev.hasCastFact) return kNone;
    const Scene sc{self, kNone};
    const std::string& role = ev.castFact.rhsPath;
    const PersonId want = role.empty() ? kNone : roleOf(w, sc, role);
    if (!role.empty() && want == kNone) return kNone;
    const FactId f = recentFactMatch(w, ev.castFact, want, !role.empty(), self);
    return f == kNone ? kNone : w.fact(f).actors[0];
  }
  if (d.size() > 12 && d.compare(0, 4, "the ") == 0 && d.compare(d.size() - 8, 8, " speaker") == 0) {
    // "the Whitlock speaker": the eldest present grown-up of that family name, not self.
    const std::string family = d.substr(4, d.size() - 12);
    PersonId best = kNone;
    for (PersonId id : w.living) {
      const Person& q = w.person(id);
      if (id == self || !q.present() || q.lastName != family || q.ageYears(w.today) < w.cfg.population.adultAge) continue;
      if (best == kNone || q.birthDay < w.person(best).birthDay) best = id;
    }
    return best;
  }
  return castOther(w, self, d);
}

// ---- effects ----------------------------------------------------------------------

FactKind factKindFrom(const std::string& s, bool& ok) {
  ok = true;
  for (int k = 0; k <= int(FactKind::Omen); ++k)
    if (s == toString(FactKind(k))) return FactKind(k);
  ok = false;
  return FactKind::Town;
}

bool recordKindFrom(const std::string& s, RecordKind& out) {
  // The enum's own names first ("DeadLetter"), then the display words ("sealed letter").
  static const char* ids[] = {"BirthRecord", "DeathRecord", "MarriageRecord", "Deed", "Newspaper", "Diary",
                              "Letter",      "DeadLetter",  "Headstone",      "Almanac", "Will", "AdoptionRecord"};
  static_assert(sizeof(ids) / sizeof(ids[0]) == size_t(RecordKind::AdoptionRecord) + 1, "one id per RecordKind");
  for (int k = 0; k <= int(RecordKind::AdoptionRecord); ++k)
    if (s == ids[k]) {
      out = RecordKind(k);
      return true;
    }
  for (int k = 0; k <= int(RecordKind::AdoptionRecord); ++k) {
    std::string name = toString(RecordKind(k));
    std::string want = s;
    for (auto& ch : want) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    for (auto& ch : name) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    std::string compact;
    for (char ch : name)
      if (ch != ' ' && ch != '_') compact += ch;
    if (compact == want || name == want) {
      out = RecordKind(k);
      return true;
    }
  }
  return false;
}

std::vector<PersonId> targetsFor(World& w, PersonId self, PersonId other, const std::string& with) {
  const Person& p = w.person(self);
  std::vector<PersonId> out;
  if (with.empty() || with == "other") {
    if (other != kNone) out.push_back(other);
  } else if (with == "partner") {
    if (p.partner != kNone) out.push_back(p.partner);
  } else if (with == "mother") {
    if (p.mother != kNone) out.push_back(p.mother);
  } else if (with == "father") {
    if (p.father != kNone) out.push_back(p.father);
  } else if (with == "child") {
    for (PersonId c : p.children) out.push_back(c);
  } else if (with == "household" || with == "everyone_present") {
    if (p.household != kNone)
      for (PersonId m : w.household(p.household).members)
        if (m != self) out.push_back(m);
  }
  out.erase(std::remove_if(out.begin(), out.end(), [&](PersonId id) { return !w.person(id).present(); }), out.end());
  return out;
}

void opinionEffect(World& w, PersonId self, PersonId other, const char* field, const JVal& v) {
  double value = 0.0;
  std::string with;
  bool both = false;
  if (v.type == JVal::Num) value = v.num;
  else if (v.type == JVal::Obj) {
    if (const JVal* x = v.get("value")) value = x->num;
    if (const JVal* x = v.get("with")) with = x->str;
    if (const JVal* x = v.get("dir")) both = x->str == "both";
  } else {
    return;
  }
  for (PersonId t : targetsFor(w, self, other, with)) {
    // SIM-33: romance only ever grows between a man and a woman who aren't close kin.
    if (field[0] == 'r' && !sys::romanceAllowed(w, w.person(self), w.person(t))) continue;
    auto apply = [&](PersonId from, PersonId to) {
      Opinion& o = w.touch(from, to);
      double& f = field[0] == 'a' ? o.affinity : field[0] == 'f' ? o.familiarity : o.romance;
      f = field[0] == 'a' ? clamp11(f + value) : clamp01(f + value);
    };
    apply(t, self); // the cast toward the subject
    if (both) apply(self, t);
  }
}

double clampCulture(double v) { return clamp01(v); }

void applyEffects(World& w, PersonId self, PersonId other, const JVal* effects, const std::string& location) {
  if (!effects || effects->type != JVal::Obj) return;
  for (const auto& kv : effects->obj) {
    const std::string& k = kv.first;
    const JVal& v = kv.second;
    if (k == "affinity" || k == "familiarity" || k == "romance") opinionEffect(w, self, other, k.c_str(), v);
    else if (k == "uncanny" && v.type == JVal::Num) w.person(self).uncanny = std::max(0.0, w.person(self).uncanny + v.num);
    else if (k == "education" && v.type == JVal::Num) w.person(self).education = std::max(0.0, w.person(self).education + v.num);
    else if (k == "wealth" && v.type == JVal::Num) {
      if (w.person(self).household != kNone) {
        double& wealth = w.household(w.person(self).household).wealth;
        wealth = std::max(0.0, wealth + v.num);
      }
    } else if (k.compare(0, 8, "culture.") == 0 && v.type == JVal::Num) {
      const std::string c = k.substr(8);
      double* t = c == "trust" ? &w.culture.trust : c == "romance" ? &w.culture.romance
                : c == "prosperity" ? &w.culture.prosperity : c == "fear" ? &w.culture.fear
                : c == "memory" ? &w.culture.memory : nullptr;
      if (t) *t = clampCulture(*t + v.num);
    } else if (k == "buildingCondition" && v.type == JVal::Num) {
      // Only the subject's own home is a sim building the director can name for now.
      if (location == "home" && w.person(self).household != kNone) {
        const BuildingId b = w.household(w.person(self).household).home;
        if (b != kNone) {
          Building& bd = w.building(b);
          const BuildingStage before = stageOf(w, bd);
          bd.condition = std::min(100.0, std::max(0.0, bd.condition + v.num));
          emitStage(w, bd, before, stageOf(w, bd));
        }
      }
    } else if (k == "fact" && v.type == JVal::Obj) {
      const JVal* kind = v.get("factKind");
      const JVal* sig = v.get("significance");
      const JVal* text = v.get("text");
      bool ok = false;
      const FactKind fk = kind ? factKindFrom(kind->str, ok) : FactKind::Town;
      if (!ok || !text) continue;
      TextCtx c;
      c.subject = self;
      c.other = other;
      std::vector<PersonId> actors{self};
      if (other != kNone) actors.push_back(other);
      const FactId f = w.addFact(fk, sig ? sig->num : 0.3, expandText(w, text->str, c), actors);
      w.witness(f);
    } else if (k == "record" && v.type == JVal::Obj) {
      const JVal* kind = v.get("recordKind");
      const JVal* tmpl = v.get("template");
      RecordKind rk;
      if (!kind || !tmpl || !recordKindFrom(kind->str, rk)) continue;
      // Records the director writes itself; stones and dead letters need their own verbs.
      TextCtx c;
      c.subject = self;
      c.other = other;
      if (rk == RecordKind::Headstone) { // a chosen inscription: carved when they die
        w.person(self).epitaph = expandText(w, tmpl->str, c);
        continue;
      }
      if (rk != RecordKind::Diary && rk != RecordKind::Letter) continue;
      const Person& p = w.person(self);
      const BuildingId where = p.household != kNone ? w.household(p.household).home : w.townHall;
      w.addRecord(rk, self, self, where == kNone ? w.townHall : where, expandText(w, tmpl->str, c), {});
    }
    // learn, unlock, achievementProgress: need sim features that don't exist yet.
  }
}

int npcChoice(World& w, PersonId self, const std::vector<const LifeEventChoice*>& options) {
  std::vector<double> weights;
  const double caution = w.person(self).traits.conscientiousness * w.cfg.narrative.npcRiskAversion;
  for (const auto* c : options) weights.push_back(c->riskCause.empty() ? 1.0 : std::max(0.05, 1.0 - caution));
  return w.rng.weighted(weights);
}

void fire(World& w, const LifeEventDef& ev, PersonId self, PersonId other, bool atDeath, PersonId teller = kNone) {
  LifeEventReport rep;
  rep.eventId = ev.id;
  rep.subject = self;
  rep.other = other;
  rep.day = w.today;
  TextCtx ctx;
  ctx.subject = self;
  ctx.other = other;
  ctx.teller = teller;
  std::string text;
  if (ev.text && ev.text->type == JVal::Str) text = ev.text->str;
  else if (ev.text && ev.text->type == JVal::Arr && !ev.text->arr.empty()) {
    const JVal& t = ev.text->arr[size_t(w.textRng.range(0, int(ev.text->arr.size()) - 1))];
    if (t.type == JVal::Str) text = t.str;
  }
  rep.text = expandText(w, text, ctx);
  w.person(self).lifeEventsFired[ev.id] = w.today;
  applyEffects(w, self, other, ev.effectsOnFire, ev.location);
  // At a death the sim has already written the Death fact; don't print a second.
  if (ev.fact && !atDeath) {
    JVal wrap;
    wrap.type = JVal::Obj;
    wrap.obj.emplace_back("fact", *ev.fact);
    applyEffects(w, self, other, &wrap, ev.location);
  }

  std::vector<const LifeEventChoice*> options;
  Scene sc{self, other};
  for (const auto& c : ev.choices)
    if (c.requiresOk && allHold(w, sc, c.requirements) && !(atDeath && !c.riskCause.empty())) options.push_back(&c);
  int pick = -1;
  if (!options.empty()) {
    const Person& p = w.person(self);
    if (p.soul != kNone && p.soul == w.playerSoul && w.agent) {
      LifeEventOffer offer;
      offer.eventId = ev.id;
      offer.subject = self;
      offer.other = other;
      offer.text = rep.text;
      for (const auto* c : options) {
        offer.choiceIds.push_back(c->id);
        offer.choiceLabels.push_back(expandText(w, c->label, ctx));
        offer.risky.push_back(!c->riskCause.empty());
      }
      pick = w.agent->chooseLifeEvent(w, offer);
      if (pick < 0 || pick >= int(options.size())) pick = npcChoice(w, self, options);
    } else {
      pick = npcChoice(w, self, options);
    }
  }
  if (pick >= 0) {
    const LifeEventChoice& c = *options[size_t(pick)];
    rep.choiceId = c.id;
    rep.choiceLabel = expandText(w, c.label, ctx);
    applyEffects(w, self, other, c.effects, ev.location);
    if (c.setsFlag.compare(0, 10, "household.") == 0 && c.setsFlag.size() > 10) {
      // "household.<name>": a flag on the household (self.household.flag.<name>).
      const HouseholdId hh = w.person(self).household;
      const std::string name = c.setsFlag.substr(10);
      if (hh != kNone && !w.household(hh).hasFlag(name)) w.household(hh).flags.push_back(name);
    } else if (!c.setsFlag.empty() && !w.person(self).hasFlag(c.setsFlag)) {
      w.person(self).flags.push_back(c.setsFlag);
    }
    rep.resultText = expandText(w, c.resultText, ctx);
    // A chosen risk: the sim rolls it, and a death from it is an accident.
    if (!c.riskCause.empty() && w.person(self).alive() && w.rng.chance(c.riskChance)) {
      if (!w.person(self).hasFlag("riskDeath")) w.person(self).flags.push_back("riskDeath");
      kill(w, self, c.riskCause, DeathKind::Accident); // may deliver a baby: no Person& held here
      w.refreshLiving();
      rep.died = true;
    }
  }
  if (w.onLifeEvent) w.onLifeEvent(rep);
  if (w.eventFeed) {
    SimEvent e;
    e.kind = SimEventKind::LifeEvent;
    e.subject = rep.subject;
    e.other = rep.other;
    e.id = rep.eventId;
    e.choice = rep.choiceId;
    e.text = rep.text;
    w.emit(std::move(e));
  }
}

bool eligible(const World& w, const LifeEventDef& ev, PersonId self, const std::string& stage) {
  if (!ev.live) return false;
  if (std::find(ev.stages.begin(), ev.stages.end(), stage) == ev.stages.end()) return false;
  const Person& p = w.person(self);
  const Day at = p.deathDay != kNone ? p.deathDay : w.today;
  const int age = int(p.ageYears(at));
  if (age < ev.minAge || age > ev.maxAge) return false;
  if (ev.pastLife && (p.soul == kNone || w.soul(p.soul).incarnations.size() < 2)) return false;
  auto it = p.lifeEventsFired.find(ev.id);
  if (it != p.lifeEventsFired.end() && double(w.today - it->second) < ev.cooldownYears * kDaysPerYear) return false;
  return true;
}

// Who {other} and {teller} are for `ev`; false if a cast finds nobody.
bool castRoles(World& w, const LifeEventDef& ev, PersonId self, PersonId& other, PersonId& teller) {
  other = teller = kNone;
  if (!ev.castTeller.empty()) {
    teller = castOther(w, self, ev.castTeller);
    if (teller == kNone) return false;
  }
  if (!ev.castOther.empty()) {
    other = ev.castOther == "the teller" ? teller : castFor(w, self, ev);
    if (other == kNone) return false;
  }
  return true;
}

// Picks and fires one event for `self` among those eligible now. With `ctx`, only
// events that need a record in hand; without, only those that don't.
bool rollOne(World& w, PersonId self, const std::string& stage, bool atDeath, const HookCtx* ctx = nullptr) {
  const NarrativeBank& bank = *w.narrative;
  std::vector<const LifeEventDef*> cands;
  std::vector<PersonId> others, tellers;
  std::vector<double> weights;
  for (const auto& ev : bank.events) {
    if (ev.needsRecord != (ctx != nullptr)) continue;
    if (!eligible(w, ev, self, stage)) continue;
    PersonId other = kNone, teller = kNone;
    if (!castRoles(w, ev, self, other, teller)) continue;
    if (!allHold(w, Scene{self, other, ctx}, ev.when)) continue;
    cands.push_back(&ev);
    others.push_back(other);
    tellers.push_back(teller);
    weights.push_back(std::max(0.0, ev.weight));
  }
  const int pick = w.rng.weighted(weights);
  if (pick < 0) return false;
  fire(w, *cands[size_t(pick)], self, others[size_t(pick)], atDeath, tellers[size_t(pick)]);
  return true;
}

const char* stageName(LifeStage s) {
  switch (s) {
    case LifeStage::Infant: return "Infant";
    case LifeStage::Child: return "Child";
    case LifeStage::Adolescent: return "Adolescent";
    case LifeStage::Adult: return "Adult";
    case LifeStage::Elder: return "Elder";
  }
  return "Adult";
}

} // namespace

bool loadLifeEvents(NarrativeBank& bank, const std::string& text, const SimConfig& cfg, std::string& error) {
  if (text.empty()) return true;
  json::Parser parser(text);
  JVal root;
  std::string err;
  if (!parser.parse(root, err)) {
    error = "life_events.json: " + err;
    return false;
  }
  const JVal* schema = root.type == JVal::Obj ? root.get("schema") : nullptr;
  if (!schema || schema->str.compare(0, 33, "its-history/narrative/life_events") != 0) {
    error = "life_events.json: schema must start with \"its-history/narrative/life_events@\"";
    return false;
  }
  bank.lifeEvents = std::move(root);
  const JVal* events = bank.lifeEvents.get("events");
  if (!events || events->type != JVal::Arr) {
    error = "life_events.json: missing \"events\" array";
    return false;
  }
  // Config values the conditions name (population.elderAge, ...).
  JVal cfgJson;
  {
    std::string e;
    const std::string cfgText = configToJson(cfg); // the parser keeps a reference: keep it alive
    json::Parser p(cfgText);
    p.parse(cfgJson, e);
  }
  const CondEnv env{cfgJson, &bank.landmarks, &bank.streets};
  for (const auto& e : events->arr) {
    if (e.type != JVal::Obj) continue;
    LifeEventDef d;
    auto str = [&](const char* k) -> std::string {
      const JVal* v = e.get(k);
      return v && v->type == JVal::Str ? v->str : std::string();
    };
    d.id = str("id");
    if (d.id.empty()) continue;
    d.stages.push_back(str("stage"));
    if (const JVal* also = e.get("alsoStages"))
      for (const auto& s : also->arr)
        if (s.type == JVal::Str) d.stages.push_back(s.str);
    if (const JVal* ar = e.get("ageRange"))
      if (ar->type == JVal::Arr && ar->arr.size() == 2) {
        d.minAge = int(ar->arr[0].num);
        d.maxAge = int(ar->arr[1].num);
      }
    if (const JVal* v = e.get("weight")) d.weight = v->num;
    if (const JVal* v = e.get("cooldownYears")) d.cooldownYears = v->num;
    if (const JVal* v = e.get("pastLife")) d.pastLife = v->b;
    d.location = str("location");
    d.text = e.get("text");
    d.fact = e.get("fact");
    d.effectsOnFire = e.get("effectsOnFire");
    const JVal* trig = e.get("trigger");
    if (const JVal* when = trig ? trig->get("when") : nullptr)
      for (const auto& c : when->arr) {
        EventCond ec;
        if (c.type != JVal::Str || !compileCond(c.str, env, ec)) {
          if (d.live) d.notLiveWhy = "condition: " + (c.type == JVal::Str ? c.str : std::string("?"));
          d.live = false;
        } else {
          d.when.push_back(ec);
          // Reads the record in hand: only answerable at a hook that carries one.
          if (ec.lhs.compare(0, 7, "record.") == 0 || ec.lhs == "recordToMe" || ec.lhs == "recordDue") d.needsRecord = true;
        }
      }
    if (const JVal* cast = trig ? trig->get("cast") : nullptr) {
      if (const JVal* o = cast->get("other")) {
        d.castOther = o->str;
        if (!(d.castOther == "the teller" && cast->get("teller")) && !castUnderstood(d.castOther) && d.live) {
          d.live = false;
          d.notLiveWhy = "cast: " + d.castOther;
        }
      }
      if (const JVal* t = cast->get("teller")) {
        d.castTeller = t->str;
        if (!castUnderstood(d.castTeller) && d.live) {
          d.live = false;
          d.notLiveWhy = "cast teller: " + d.castTeller;
        }
      }
    }
    // Casts that read the event's own conditions.
    if (d.castOther.find("being married") != std::string::npos) {
      for (const auto& ec : d.when)
        if (ec.kind == EventCond::Special && ec.lhs == "weddingFamily" && !ec.negate) d.castFamily = ec.rhsPath;
      const std::string& o = d.castOther;
      const size_t at = o.find(" being married");
      if (d.castFamily.empty() && o.compare(0, 4, "the ") == 0 && at > 4) {
        const std::string word = o.substr(4, at - 4); // "the Calloway being married"
        if (!word.empty() && std::isupper(static_cast<unsigned char>(word[0])) && word.find(' ') == std::string::npos)
          d.castFamily = word;
      }
    }
    if (d.castOther == "the author of the rumor fact") {
      for (const auto& ec : d.when)
        if (ec.kind == EventCond::Special && ec.lhs == "recentFact" && !ec.negate) {
          d.castFact = ec;
          d.hasCastFact = true;
          break;
        }
      if (!d.hasCastFact && d.live) {
        d.live = false;
        d.notLiveWhy = "cast: " + d.castOther + " needs an any(fact in last N days, ...) condition";
      }
    }
    // Conditions about {other} need someone cast as other.
    if (d.live && d.castOther.empty())
      for (const auto& ec : d.when)
        if (ec.lhs.compare(0, 6, "other.") == 0 || opinionNamesOther(ec.lhs) || ec.lhs == "otherWasPreviousPartner" ||
            ec.lhs == "otherIsGrandchild" || ec.lhs == "otherNotPartner" || ec.lhs == "otherIsPartner" ||
            ec.lhs == "otherDiedWithin" || ec.lhs == "otherMovedInWithin" ||
            ((ec.lhs == "workplaceIs" || ec.lhs == "homeOnStreet" || ec.lhs == "previousWillHas") && !ec.list.empty() &&
             ec.list[0] == "other") ||
            (ec.kind == EventCond::InSet && ec.lhs == "other")) {
          d.live = false;
          d.notLiveWhy = "conditions on other, but no cast for other";
          break;
        }
    if (d.stages.front() == "Death") {
      // Never for a suicide, whatever the file says (SCHEMA suicide rule).
      EventCond ec;
      compileCond("self.deathKind != suicide", env, ec);
      d.when.push_back(ec);
    }
    if (const JVal* choices = e.get("choices"))
      for (const auto& c : choices->arr) {
        LifeEventChoice ch;
        if (const JVal* v = c.get("id")) ch.id = v->str;
        if (const JVal* v = c.get("label")) ch.label = v->str;
        if (const JVal* v = c.get("resultText")) ch.resultText = v->str;
        ch.effects = c.get("effects");
        if (const JVal* v = c.get("setsFlag")) ch.setsFlag = v->str;
        if (const JVal* r = c.get("risk")) {
          if (const JVal* v = r->get("cause")) ch.riskCause = v->str;
          if (const JVal* v = r->get("chancePerUse")) ch.riskChance = v->num;
        }
        if (const JVal* req = c.get("requires"))
          for (const auto& rq : req->arr) {
            EventCond ec;
            if (rq.type == JVal::Str && compileCond(rq.str, env, ec)) ch.requirements.push_back(ec);
            else ch.requiresOk = false;
          }
        d.choices.push_back(ch);
      }
    bank.events.push_back(d);
  }
  return true;
}

int pastFactsAboutLiving(const World& w, SoulId soul) {
  if (soul == kNone) return 0;
  int n = 0;
  for (FactId f : w.soul(soul).pastLifeFacts)
    for (PersonId a : w.fact(f).actors)
      if (a != kNone && w.person(a).alive()) {
        ++n;
        break;
      }
  return n;
}

// record.*, story.* and act.* only mean something at the hooks that carry them.
static bool mentions(const std::string& cond, const char* root) {
  const std::string r(root);
  for (size_t at = cond.find(r); at != std::string::npos; at = cond.find(r, at + 1)) {
    const char before = at == 0 ? ' ' : cond[at - 1];
    if (!std::isalnum(static_cast<unsigned char>(before)) && before != '_' && before != '.') return true;
  }
  return false;
}

static bool hookKnows(const std::string& hook, const std::string& cond) {
  if (mentions(cond, "record.") && hook != "readRecord" && hook != "visitHeadstone") return false;
  if (mentions(cond, "story.") && hook != "hearStory") return false;
  if (mentions(cond, "act.") && hook != "actOnPastLife") return false;
  return true;
}

bool loadLandmarks(NarrativeBank& bank, const std::string& text, std::string& error) {
  bank.landmarks.clear();
  if (text.empty()) return true;
  json::Parser parser(text);
  JVal root;
  std::string err;
  if (!parser.parse(root, err)) {
    error = "town.json: " + err;
    return false;
  }
  const JVal* list = root.type == JVal::Obj ? root.get("landmarks") : nullptr;
  if (!list || list->type != JVal::Arr) {
    error = "town.json: no landmarks array";
    return false;
  }
  for (const JVal& l : list->arr) {
    const JVal* id = l.type == JVal::Obj ? l.get("id") : nullptr;
    const JVal* sim = l.type == JVal::Obj ? l.get("simName") : nullptr;
    if (!id || id->type != JVal::Str || id->str.empty()) continue;
    bank.landmarks[id->str] = sim && sim->type == JVal::Str ? sim->str : std::string();
  }
  bank.streets.clear();
  if (const JVal* streets = root.get("streets"))
    for (const JVal& s : streets->arr) {
      const JVal* id = s.type == JVal::Obj ? s.get("id") : nullptr;
      const JVal* sim = s.type == JVal::Obj ? s.get("simName") : nullptr;
      if (!id || id->type != JVal::Str || id->str.empty()) continue;
      bank.streets[id->str] = sim && sim->type == JVal::Str ? sim->str : std::string();
    }
  return true;
}

bool loadAchievementRules(NarrativeBank& bank, const std::string& text, const SimConfig& cfg, std::string& error) {
  if (text.empty()) return true;
  json::Parser parser(text);
  JVal root;
  std::string err;
  if (!parser.parse(root, err)) {
    error = "achievements.json: " + err;
    return false;
  }
  const JVal* schema = root.type == JVal::Obj ? root.get("schema") : nullptr;
  if (!schema || schema->type != JVal::Str || schema->str.compare(0, 35, "its-history/narrative/achievements@") != 0) {
    error = "achievements.json: schema must start with \"its-history/narrative/achievements@\"";
    return false;
  }
  bank.achievements = std::move(root);
  JVal cfgJson;
  {
    std::string e;
    const std::string cfgText = configToJson(cfg); // the parser keeps a reference: keep it alive
    json::Parser p(cfgText);
    p.parse(cfgJson, e);
  }
  const CondEnv env{cfgJson, &bank.landmarks, &bank.streets};
  static const char* hooks[] = {"yearly", "death", "incarnation", "birth", "readRecord", "visitHeadstone",
                                "actOnPastLife", "hearStory"};
  const JVal* list = bank.achievements.get("achievements");
  if (!list || list->type != JVal::Arr) return true;
  for (const auto& a : list->arr) {
    const JVal* name = a.get("name");
    const JVal* grant = a.get("grant");
    if (!name || name->type != JVal::Str || !grant || grant->type != JVal::Arr) continue;
    for (const auto& g : grant->arr) {
      AchievementRule r;
      r.name = name->str;
      const JVal* hook = g.get("hook");
      r.hook = hook && hook->type == JVal::Str ? hook->str : std::string();
      bool hookOk = false;
      for (const char* h : hooks) hookOk = hookOk || r.hook == h;
      if (!hookOk) {
        r.live = false;
        r.notLiveWhy = "hook: " + (r.hook.empty() ? std::string("(none)") : r.hook);
      }
      if (const JVal* when = g.get("when"))
        for (const auto& c : when->arr) {
          EventCond ec;
          if (c.type != JVal::Str || !compileCond(c.str, env, ec)) {
            if (r.live) r.notLiveWhy = "condition: " + (c.type == JVal::Str ? c.str : std::string("?"));
            r.live = false;
          } else if (!hookKnows(r.hook, c.str)) {
            if (r.live) r.notLiveWhy = "condition needs another hook: " + c.str;
            r.live = false;
          } else {
            r.when.push_back(ec);
          }
        }
      bank.achievementRules.push_back(r);
    }
  }
  return true;
}

void achievementHook(World& w, const char* hook, PersonId self, PersonId other, const HookCtx& ctx) {
  if (!w.narrative || w.narrative->achievementRules.empty() || w.playerSoul == kNone || self == kNone) return;
  if (w.person(self).soul != w.playerSoul) return;
  const Soul& soul = w.soul(w.playerSoul);
  const std::string h(hook);
  // Rules run in file order; each achievement is granted once per soul.
  for (const auto& r : w.narrative->achievementRules) {
    if (!r.live || r.hook != h || soul.hasAchievement(r.name)) continue;
    if (allHold(w, Scene{self, other, &ctx}, r.when)) grant(w, w.playerSoul, r.name);
  }
}

void weeklyLifeEvents(World& w) {
  if (!w.narrative || w.narrative->events.empty()) return;
  const auto& nc = w.cfg.narrative;
  const std::vector<PersonId> people = w.living; // a risky choice can change `living`
  for (PersonId id : people) {
    if (!w.person(id).present()) continue;
    const bool isPlayer = w.person(id).soul != kNone && w.person(id).soul == w.playerSoul;
    if (!w.rng.chance(isPlayer ? nc.playerEventChancePerWeek : nc.eventChancePerWeek)) continue;
    rollOne(w, id, stageName(w.stageOf(w.person(id))), false);
  }
}

void recordLifeEvent(World& w, PersonId self, const HookCtx& ctx) {
  if (!w.narrative || w.narrative->events.empty() || self == kNone || !w.person(self).present()) return;
  rollOne(w, self, stageName(w.stageOf(w.person(self))), false, &ctx);
}

void deathLifeEvent(World& w, PersonId dead) {
  if (!w.narrative || w.narrative->events.empty()) return;
  rollOne(w, dead, "Death", true);
}

// For tests and tools: does `condition` (life_events.json syntax) hold with `self` as self?
// parsed = false when the director doesn't understand it.
bool conditionHolds(const World& w, PersonId self, const std::string& condition, bool& parsed) {
  JVal cfgJson;
  std::string e;
  const std::string cfgText = configToJson(w.cfg);
  json::Parser p(cfgText);
  p.parse(cfgJson, e);
  const std::map<std::string, std::string> none;
  const CondEnv env{cfgJson, &none, &none};
  EventCond c;
  parsed = compileCond(condition, env, c);
  if (!parsed) return false;
  Scene sc;
  sc.self = self;
  return holds(w, sc, c);
}

} // namespace sys
} // namespace ih
