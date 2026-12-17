#pragma once
// Plain data for everything the town holds. Entities are stored in vectors
// and their id is their index, which keeps iteration order (and so the whole
// simulation) deterministic.
#include "ItsHistory/Types.h"

#include <array>
#include <map>
#include <string>
#include <vector>

namespace ih {

struct Traits {
  double sociability = 0.5;
  double kindness = 0.5;
  double ambition = 0.5;
  double intelligence = 0.5;
  double conscientiousness = 0.5;
  double romanticism = 0.5; // drive to court and bond
  double familyDesire = 0.5;
  double frailty = 0.5;     // propensity to get diseases
};

// One fact a character holds, and how they learned it.
struct KnownFact {
  FactId fact = kNone;
  KnowledgeSource source = KnowledgeSource::Lived;
  Day learnedOn = 0;
};

// What a person carries about someone who is gone (dead or moved away), or
// about someone they only heard of through stories.
struct Memory {
  PersonId subject = kNone;
  double impression = 0.0; // -1 hated .. +1 loved
  double strength = 0.0;   // 0 forgotten .. 1 vivid
  int hops = 0;            // 0 = knew them; 1 = heard from a parent; ...
  PersonId toldBy = kNone;
  std::vector<FactId> facts; // what the story is about (fades with retelling)
  Day formedOn = 0;
};

// One clause of a will (SIM-07). `id` is a clause id from Narrative's
// templates.Will (legacy_templates.json); `beneficiary` is the clause's {other}:
// required by house_to_person, savings_to_person, to_enemy_nothing and keepsake,
// kNone for the rest.
struct WillClause {
  std::string id;
  PersonId beneficiary = kNone;
  // Set by the sim: the house a house clause names (the home when it was written).
  // At death the clause holds only if that is still the home they died in.
  BuildingId house = kNone;
};

struct Person {
  PersonId id = kNone;
  std::string firstName;
  std::string lastName;
  std::string middleName; // The Same Name: a past self's name that is the other sex's
  Sex sex = Sex::Female;
  Day birthDay = 0;
  Day deathDay = kNone;
  std::string causeOfDeath; // English, for show (a cache); compare causeId instead
  std::string causeId;      // SIM-28: the cause as an id ("old_age", "car_accident", "killed_by")
  uint64_t seed = 0; // stable per-person seed (appearance); with mother/father ids
  DeathKind deathKind = DeathKind::None; // set by the sim at death
  bool suicide = false; // the player chose to end this life (deathKind == Suicide)
  PersonId killedBy = kNone; // someone else caused this death (accident or violence)
  std::string deathPlace;     // where a risk death happened (a town.json place id), "" if unknown
  PersonId daredBy = kNone;   // who dared them into the risk that killed them
  Day medicineUntil = kNone; // the player is taking medicine until this day
  bool emigrated = false;
  Traits traits;

  PersonId mother = kNone;
  PersonId father = kNone;
  std::vector<PersonId> children;
  PersonId partner = kNone;
  bool married = false;
  HouseholdId household = kNone;
  BuildingId workplace = kNone;
  double education = 0.0;

  // Pregnancy (carried by the mother).
  Day pregnancyDue = kNone;
  PersonId pregnancyFather = kNone;

  SoulId soul = kNone; // set when this person is a player incarnation
  RecordId headstone = kNone;

  std::vector<KnownFact> knowledge;   // in learning order
  std::vector<Memory> memories;
  double uncanny = 0.0;               // others' sense this one "knows things"
  // Life-event director (Data/Narrative/life_events.json): flags its choices set,
  // and when each event last fired for this person (for cooldowns).
  std::vector<std::string> flags;
  Day laidOffOn = kNone; // last time a workplace closed under them (the yearly job market)
  std::map<std::string, Day> lifeEventsFired;
  // People who have said this person has a past self's face (once each).
  std::vector<PersonId> recognizedBy;
  // An inscription the character chose and paid for (life events); it goes on the stone.
  std::string epitaph;
  // The partner who died most recently (Person::partner is cleared at a death).
  PersonId latePartner = kNone;
  // The will this person wrote last (PlayerApi::writeWill): its clauses, and the
  // record at Town Hall. Read aloud at death if that record is still legible.
  std::vector<WillClause> will;
  RecordId willRecord = kNone;
  BuildingId homeAtDeath = kNone; // the household's home on the day they died
  // Gameplay levers (SIM-11, SIM-12). Defaults are neutral, so NPCs live as before.
  double lifestyle = 0.5;         // 0 unhealthy .. 1 healthy: illness risk multiplier
  double educationEffort = 1.0;   // school learning rate multiplier
  double workPerformance = -1.0;  // 0..1 set by the player; < 0 = judged from traits
  BuildingId careerWorkplace = kNone; // where careerLevel was earned
  int careerLevel = 0;            // 1..career.maxLevel while employed there
  Day careerSince = kNone;        // day of the last promotion (or hiring)
  Day jobBarredUntil = kNone;     // quit or fired: no new job before this day
  // SIM-22: the player keeps to themselves (PlayerApi::keepToYourself). Nobody
  // outside the household starts anything with them, and they fade from memory.
  bool keepsToSelf = false;
  // SIM-26: the last day they left a parent's household for one of their own
  // (with a MovedOut fact and the leftHome flag); kNone if they never have.
  Day leftHomeOn = kNone;
  // Who attended this birth (Nana Bell Knew): a clinic worker, the family midwife
  // (narrative.midwifeFamily) or the mother's mother; kNone if nobody did.
  PersonId deliveredBy = kNone;
  // SIM-06: adoption. Kept apart from mother/father/children, which stay biological
  // (births, heirs, own-father loops); World::closeKin counts both.
  std::array<PersonId, 2> adoptiveParents{{kNone, kNone}}; // the couple who adopted this child
  std::vector<PersonId> adoptedChildren;                  // children this person adopted, in order
  Day adoptedOn = kNone;   // the day this person was adopted
  Day partneredOn = kNone; // the day the current partnership began (bond, founding or arrival)
  bool hasFlag(const std::string& f) const {
    for (const auto& x : flags)
      if (x == f) return true;
    return false;
  }

  bool alive() const { return deathDay == kNone && !emigrated; }
  bool present() const { return alive(); }
  double ageYears(Day today) const { return daysToYears(today - birthDay); }
  std::string fullName() const { return firstName + (middleName.empty() ? "" : " " + middleName) + " " + lastName; }
};

// Directed opinion of `from` about `to`. Relationships are two-sided.
struct Opinion {
  double affinity = 0.0;    // -1..1
  double familiarity = 0.0; // 0..1
  double romance = 0.0;     // 0..1
  Day lastContact = 0;
};

struct Household {
  HouseholdId id = kNone;
  std::string familyName;
  BuildingId home = kNone; // kNone = no home of their own (lodging)
  std::vector<PersonId> members;
  double wealth = 0.0;
  bool dissolved = false;
  // self.household.flag.<name>. The sim sets "pet" when the household first gets
  // a pet (and keeps it: a pet household); life-event choices set others with
  // setsFlag "household.<name>".
  std::vector<std::string> flags;
  Day petDiesOn = kNone; // the living pet's last day (kNone: no pet now)
  Day petDiedOn = kNone; // when the last pet died (pet.died)
  bool hasFlag(const std::string& f) const {
    for (const auto& x : flags)
      if (x == f) return true;
    return false;
  }
};

struct Building {
  BuildingId id = kNone;
  BuildingKind kind = BuildingKind::House;
  std::string name;
  int workplaceDef = -1;      // index into TownConfig::workplaces
  double condition = 100.0;   // 0..100
  HouseholdId occupant = kNone;
  bool open = true;           // workplaces/school: operating
  Day builtOn = 0;
  int generation = 0;         // bumps when an empty lot is rebuilt
  std::vector<PersonId> pastOwners; // people who lived here, in order
  // A household that bought this lot (BLD-06) and may not live here (yet). The
  // town never gives an owned lot to anyone else or rebuilds it. kNone = the
  // occupants, if any, own it.
  HouseholdId owner = kNone;
  // Build mode's lot plan (Libs/Build ihb::Plan save text). Opaque to the sim and
  // kept in the save, also across a rebuild (remnants and history stay; build
  // mode tells a new house by `generation`).
  std::string planText;
  // A business the player started (PlayerApi::startBusiness): who, and the town's
  // population that day (Boom Town). kNone = the town's own.
  PersonId foundedBy = kNone;
  int foundedPopulation = 0;
  BuildingStage stage(double ruinBelow, double lotBelow) const;
};

// The state of one TownConfig::landmarks place (same index). Natural places
// stay at 100 and always open.
struct Landmark {
  std::string name;
  double condition = 100.0; // 0..100, like a building
  bool open = true;         // kept up and in use (the bar pours, the drive-in runs)
};

// SIM-27 (localization): what a line of in-world text says, as ids, so it can be
// rendered again in any language. `text` on a Fact or Record is the English cache.
// templateId names a string-table row "<Table>/<key>" (Narrative_* tables);
// variant picks its ".vN" (-1 = none). Args fill the template's {tokens} by name.
// A person is an id only: the renderer looks up names and gender; a Key arg
// "<name>_g" = "x" hides the gender. Years are Day args; ages and counts are
// Numbers. Lists are separate args plus a count, never joined in English.
// A Fact or Record arg means that entry's own line: render its ref, not its English.
// A defaced headstone's scratched note is not in its ref: show it from Record::defaced.
enum class TextArgKind : uint8_t { Person, Building, Day, Number, Key, Soul, Record, Fact, Template };
struct TextArg {
  std::string name; // the token it fills, e.g. "name", "other", "place"
  TextArgKind kind = TextArgKind::Key;
  int64_t id = -1;     // Person/Building/Soul/Record/Fact id, a Day, or a Template's variant
  int64_t number = 0;  // Number
  std::string key;     // Key value, or a Template's templateId
};
struct TextRef {
  std::string templateId;
  int variant = -1;
  std::vector<TextArg> args;
  bool empty() const { return templateId.empty(); }
};

// Builders for the sim's own lines (Data/Narrative/sim_fallbacks.json).
inline TextArg textPerson(const char* name, int32_t id) { return TextArg{name, TextArgKind::Person, id, 0, {}}; }
inline TextArg textBuilding(const char* name, int32_t id) { return TextArg{name, TextArgKind::Building, id, 0, {}}; }
inline TextArg textDay(const char* name, int32_t day) { return TextArg{name, TextArgKind::Day, day, 0, {}}; }
inline TextArg textNumber(const char* name, int64_t n) { return TextArg{name, TextArgKind::Number, -1, n, {}}; }
inline TextArg textKey(const char* name, const std::string& key) { return TextArg{name, TextArgKind::Key, -1, 0, key}; }
inline TextArg textFact(const char* name, int32_t id) { return TextArg{name, TextArgKind::Fact, id, 0, {}}; }
inline TextArg textTemplate(const char* name, const std::string& templateId) {
  return TextArg{name, TextArgKind::Template, -1, 0, templateId};
}
// A line from sim_fallbacks.json, by its id there ("fact.friendship").
inline TextRef simLine(const std::string& id, std::vector<TextArg> args = {}) {
  return TextRef{"Narrative_SimFallbacks/" + id, -1, std::move(args)};
}
// A list as separate args "<name>.0", "<name>.1", ... plus Number "<name>_count".
// The template's {<name>} token stands for the whole list.
inline TextRef textList(TextRef ref, const std::string& name, const std::vector<int32_t>& people) {
  for (size_t i = 0; i < people.size(); ++i)
    ref.args.push_back(TextArg{name + "." + std::to_string(i), TextArgKind::Person, people[i], 0, {}});
  ref.args.push_back(TextArg{name + "_count", TextArgKind::Number, -1, int64_t(people.size()), {}});
  return ref;
}
inline TextRef textKeys(TextRef ref, const std::string& name, const std::vector<std::string>& keys) {
  for (size_t i = 0; i < keys.size(); ++i)
    ref.args.push_back(TextArg{name + "." + std::to_string(i), TextArgKind::Key, -1, 0, keys[i]});
  ref.args.push_back(TextArg{name + "_count", TextArgKind::Number, -1, int64_t(keys.size()), {}});
  return ref;
}

struct Record {
  RecordId id = kNone;
  bool permanent = false; // never decays or burns (the Almanac)
  RecordKind kind = RecordKind::Diary;
  PersonId subject = kNone;
  PersonId author = kNone;
  BuildingId location = kNone;
  Day writtenOn = 0;
  std::string text;
  std::vector<FactId> facts;
  double condition = 100.0;
  bool destroyed = false;
  bool defaced = false;
  // Dead letters: delivered to the author's soul's incarnation on this day.
  Day deliverOn = kNone;
  SoulId addressedSoul = kNone;
  bool delivered = false;
  TextRef ref; // SIM-27: `text` as ids (empty = not yet described)
};

// A chronicle entry. Every event in town is a fact characters can know.
struct Fact {
  FactId id = kNone;
  Day day = 0;
  FactKind kind = FactKind::Town;
  double significance = 0.0; // 0..1, drives gossip and fading
  std::string text;
  std::vector<PersonId> actors;
  SoulId causedBySoul = kNone; // player attribution
  TextRef ref; // SIM-27: `text` as ids (empty = not yet described)
};

// Town-wide slow values that carry a culture across generations.
struct TownCulture {
  double trust = 0.5;
  double romance = 0.5;
  double prosperity = 0.5;
  double fear = 0.2;
  double memory = 0.5;
};

struct FailedBond {
  Day day = 0;
  PersonId a = kNone;
  PersonId b = kNone;
  SoulId causedBySoul = kNone; // kNone = natural causes
};

struct LedgerTotals {
  int bondsPrevented = 0;
  int bondsBroken = 0;
  int sabotages = 0;
  int insults = 0;
  int childrenTotal = 0;
  int diariesWritten = 0;
  int slips = 0;
  int pastHeadstonesVisited = 0;
  int pastRecordsRead = 0;
  int pastStoriesHeard = 0;
  // Achievement counters (narrative's group B).
  int factsTold = 0;          // tellFact successes
  int factsInked = 0;         // past-life (pencil) facts this life learned for real
  int feuds = 0;              // the player's self became sworn enemies with someone
  int friendships = 0;        // the player's self became friends with someone
  int choicesUnlocked = 0;    // lives whose omens all came to pass (rebirth choice earned)
  int peakWealthRank = 0;     // best yearly rank of the household by wealth (1 = richest; 0 = never ranked)
  int matchesMade = 0;        // couples the player introduced (PlayerApi::introduce) who married this life
  int recordsCorrected = 0;   // wrong stories about a past self answered with a fact read in a record
};

struct OmenState {
  int def = -1; // index into RebirthChoiceConfig::omenPool
  bool met = false;
  // SIM-26: this incarnation has read its own Almanac (PlayerApi::readRecord on
  // Soul::almanac), so it knows this sign. Cleared when new omens are drawn.
  bool readInAlmanac = false;
};

struct HomeRef {
  BuildingId building = kNone;
  int generation = 0;
  PersonId incarnation = kNone;
};

struct Soul {
  SoulId id = kNone;
  std::vector<PersonId> incarnations;
  PersonId current = kNone;
  LedgerTotals ledger; // across all lives
  LedgerTotals life;   // this life only
  std::vector<std::string> achievements;
  // Everything any past self knew: the Notebook's pencil sketches.
  std::vector<FactId> pastLifeFacts;
  // Buildings any incarnation lived in.
  std::vector<HomeRef> homes;
  int lastGapYears = 0;
  std::string lastCausalRule;
  std::vector<OmenState> omens;     // this life's omens
  RecordId almanac = kNone;         // where this life's omens are written
  bool rebirthChoiceUnlocked = false; // earned this life, used at the next rebirth
  bool lastBirthChosen = false;     // the current life was picked by the player
  int loopStreak = 0;               // consecutive lives entered through own_father/own_mother
  std::vector<std::string> loopsFired; // distinct causal loops fired this run (sorted)
  std::vector<PersonId> pastEnemies;   // sworn enemies of past selves, at each death (sorted)
  std::vector<uint64_t> lifeFriendPairs, lifeFeudPairs; // pairs already counted this life (sorted)
  std::vector<uint64_t> lifeIntroductions; // pairs this life introduced, not yet married (sorted; pairKey)
  std::vector<uint64_t> lifeWrongStories;  // (teller << 32 | past self) wrong stories heard this life (sorted)
  bool hasAchievement(const std::string& name) const;
};

} // namespace ih
