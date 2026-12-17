// Narrative text banks (Data/Narrative, owned by the Narrative studio).
// When banks are loaded, records, headstones, the newspaper, stories and gossip
// are written from them; without banks the core keeps its plain fallback text.
//
// Text choices use World::textRng, never World::rng, so loading or editing the
// banks changes the words and never the history.
#pragma once

#include "ItsHistory/Simulation.h" // NarrativeSources
#include "ItsHistory/World.h"
#include "Json.h"

#include <map>
#include <string>
#include <vector>

namespace ih {

// A trigger condition from life_events.json, compiled once at load. The file's
// conditions are written as readable pseudo-code; the director understands the
// forms listed in NarrativeEvents.cpp. An event with any condition it doesn't
// understand never fires (it is reported, so Narrative or Sim can close the gap).
struct EventCond {
  enum Kind { Compare, Truthy, CauseIn, CausePrefix, AgeWithin, Or, Special, InSet, AnyOf } kind = Truthy;
  bool negate = false;
  std::string lhs;           // value path ("self.age", "opinion(other->self).affinity", "cause")
  std::string op;            // ">=", "<=", "==", "!=", ">", "<"
  std::string rhsPath;       // a value path or a string on the right, if not a number (InSet: the set)
  double rhs = 0.0;          // numbers (and config values, resolved at load)
  bool rhsIsNumber = false;
  std::vector<std::string> list; // CauseIn
  std::vector<EventCond> any;     // Or: true if any holds; AnyOf: the body, with the member as `other`
};

struct LifeEventChoice {
  std::string id, label, resultText;
  const json::JVal* effects = nullptr; // into NarrativeBank::lifeEvents
  std::vector<EventCond> requirements;
  bool requiresOk = true; // false: a 'requires' the director can't check (choice hidden)
  std::string setsFlag;
  std::string riskCause;
  double riskChance = 0.0;
};

struct LifeEventDef {
  std::string id;
  std::vector<std::string> stages; // stage plus alsoStages
  int minAge = 0, maxAge = 200;
  double weight = 1.0;
  double cooldownYears = 99.0;
  bool pastLife = false;
  std::string castOther;  // how {other} is chosen ("" = nobody)
  std::string castTeller;  // how {teller} is chosen ("" = nobody); castOther "the teller" = the same person
  bool needsRecord = false; // a condition reads record.*: fires only at a hook carrying a record (a dead letter's delivery)
  std::string location;
  const json::JVal* text = nullptr;
  const json::JVal* fact = nullptr;          // event-level fact, written when it fires
  const json::JVal* effectsOnFire = nullptr;
  std::vector<EventCond> when;
  // Casts that read the event's own conditions (set at load):
  std::string castFamily; // "being married": prefer the partner of this family (wedding.family, or "the X being married")
  EventCond castFact;     // "the author of the rumor fact": the any(fact in last N days, ...) condition
  bool hasCastFact = false;
  std::vector<LifeEventChoice> choices;
  bool live = true;       // every condition and the cast are understood
  std::string notLiveWhy; // first thing the director couldn't understand
};

// One achievements.json grant rule: grant `name` when every `when` holds at `hook`.
struct AchievementRule {
  std::string name;
  std::string hook; // yearly, death, incarnation, birth, readRecord, visitHeadstone, actOnPastLife, hearStory
  std::vector<EventCond> when;
  bool live = true;
  std::string notLiveWhy;
};

struct NarrativeBank {
  json::JVal legacy; // legacy_templates.json (Obj when loaded)
  json::JVal gossip; // gossip.json
  json::JVal lifeEvents; // life_events.json (the defs below point into it)
  std::vector<LifeEventDef> events;
  json::JVal achievements; // achievements.json
  std::vector<AchievementRule> achievementRules;
  std::map<std::string, std::string> landmarks; // town.json landmark id -> sim building name ("" = none yet)
  std::map<std::string, std::string> streets;   // town.json street id -> street name in sim addresses ("" = none)
  std::map<std::string, std::string> simLines;  // sim_fallbacks.json id -> English line with {tokens} (SIM-27)
  NarrativeSources sources; // kept so a loaded save can recompile under its own config
  bool hasLegacy() const { return legacy.type == json::JVal::Obj; }
  bool hasGossip() const { return gossip.type == json::JVal::Obj; }
};

namespace sys {

// SIM-27: the English for a TextRef. Uses sim_fallbacks.json's line (tokens filled
// from the ref's args) when loaded and the ref names one; else `english`.
std::string sayLine(const World& w, const TextRef& ref, const std::string& english);

// Everything a template's {tokens} can refer to. Unset fields render from the
// subject where they can (house = their home, job = their workplace, ...).
struct TextCtx {
  PersonId subject = kNone;
  PersonId other = kNone;
  PersonId teller = kNone;
  PersonId author = kNone;
  PersonId father = kNone;
  BuildingId house = kNone;
  std::string deed;     // already expanded
  std::string relation; // "my grandmother"
  std::string place;
  std::string cause; // overrides the subject's cause phrase
  int age = -1;      // overrides the subject's age
  Day yearDay = kNone; // {year} names this day's year instead of today's
  Day bornDay = kNone; // {born} names this day's year instead of the subject's birth (a house's year built)
};

std::string expandText(World& w, const std::string& tmpl, const TextCtx& c);
// The {cause} phrase for a death ("a fall"), or the short gossip form.
std::string causePhrase(const World& w, const Person& dead, bool shortForm);
// Kin words for {relation}: how `teller` relates to `subject`.
std::string relationWord(const World& w, PersonId teller, PersonId subject, int hops);

bool loadLandmarks(NarrativeBank& bank, const std::string& townJson, std::string& error);
bool loadNarrativeBank(NarrativeBank& bank, const NarrativeSources& src, const SimConfig& cfg, std::string& error);
bool loadLifeEvents(NarrativeBank& bank, const std::string& text, const SimConfig& cfg, std::string& error);
// Weekly: each present person may meet one authored moment of their stage.
void weeklyLifeEvents(World& w);
// At the player's death, before the afterlife: a dying moment (never for suicide).
void deathLifeEvent(World& w, PersonId dead);
// Achievement grant rules: run every rule for `hook` against the player's soul.
// `self` is the incarnation (the dying one at "death"); `other` the hook's other
// person (the newborn, the teller, a record's subject, ...), or kNone.
// What a hook knows beyond its two people (record.*, story.*, act.*).
struct HookCtx {
  RecordId record = kNone;        // readRecord, visitHeadstone
  PersonId storySubject = kNone;  // hearStory
  PersonId storyTeller = kNone;   // hearStory
  int witnesses = -1;             // actOnPastLife: how many saw the slip
};
void achievementHook(World& w, const char* hook, PersonId self, PersonId other, const HookCtx& ctx = HookCtx{});
// A moment that needs a record in hand (record.* conditions): run when the record
// reaches `self` (a dead letter delivered). Fires at most one such event.
void recordLifeEvent(World& w, PersonId self, const HookCtx& ctx);
bool loadAchievementRules(NarrativeBank& bank, const std::string& text, const SimConfig& cfg, std::string& error);
// Pencil facts the soul holds that are about someone alive (actors include them).
int pastFactsAboutLiving(const World& w, SoulId soul);

// Each returns false when no bank covers it: the caller keeps its fallback.
bool narrDeathRecord(World& w, PersonId dead, std::string& out);
bool narrBirthRecord(World& w, PersonId child, PersonId mother, PersonId father, std::string& out);
bool narrMarriageRecord(World& w, PersonId a, PersonId b, std::string& out);
bool narrDeed(World& w, BuildingId house, PersonId head, std::string& out);
bool narrHeadstone(World& w, PersonId dead, double rep, int mourners, bool kinAlive, std::string& out);
bool narrNewspaper(World& w, const std::vector<FactId>& items, Day yearStart, std::string& out);
bool narrStory(World& w, PersonId teller, PersonId listener, const Memory& m, bool volunteered, std::string& out);
bool narrGossip(World& w, FactId f, PersonId teller, std::string& out);
// templates.Will (SIM-07): the will as filed, one clause text per clause, each
// with its own beneficiary as {other}; epitaph_request carries Person::epitaph.
bool narrWill(World& w, PersonId testator, const std::vector<WillClause>& clauses, std::string& out);
// SIM-17: templates.HeritagePlaque for a listed house; {name} = resident, {born} = year built.
bool narrHeritagePlaque(World& w, BuildingId house, PersonId resident, std::string& out);
// The reading at death: reading.opening, then each clause's readingReaction.
bool narrWillReading(World& w, PersonId testator, const std::vector<WillClause>& clauses, std::string& out);

} // namespace sys
} // namespace ih
