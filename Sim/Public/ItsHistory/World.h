#pragma once
// The complete simulation state. Everything a save file needs is in here.
#include "ItsHistory/Config.h"
#include "ItsHistory/Model.h"
#include "ItsHistory/Random.h"

#include <functional>
#include <memory>
#include <map>
#include <unordered_map>
#include <vector>

namespace ih {

class PlayerAgent;
namespace save { struct Access; } // Sim/Private/Save.cpp
struct NarrativeBank; // Sim/Private/NarrativeText.h

struct Courtship {
  Day since = 0;
  SoulId sabotagedBy = kNone; // last soul to sabotage this pair
};

// What happens to the player's soul after death, decided at the moment of death.
struct RebirthPlan {
  bool active = false;
  SoulId soul = kNone;
  PersonId previous = kNone;  // the incarnation that died
  Day deathDay = 0;
  int gapYears = 0;           // rolled gap (0 for causal loops)
  Day earliestBirth = 0;      // candidate births must be on/after this
  Day latestBirth = 0;        // give up after this (death + max gap)
  // Causal loop: forced into this mother's current pregnancy.
  std::string causalRule;
  PersonId forcedMother = kNone;
  PersonId forcedNewborn = kNone; // child already born on the death day
  // Normal roll: the chosen pregnancy, once picked.
  PersonId chosenMother = kNone;
  bool choiceUnlocked = false; // the player picks among candidates (omens met)
  bool chosenByPlayer = false;
  // Your Own Heir (relation "born_in_house"): the house the will left to the first
  // child born in it. The loop holds while kin live there; the first birth to its
  // household between earliestBirth and latestBirth takes the soul.
  BuildingId heirHouse = kNone;
  // Haunting (relation "enemy_household"): the sworn enemies alive at the death,
  // and the last day a birth into one of their households can take the soul.
  std::vector<PersonId> enemies;
  Day hauntUntil = kNone;
  // Return to Sender: the sealed dead letter whose delivery day the soul waits for.
  RecordId letter = kNone;
  // Family Resemblance: the killer whose child or grandchild the soul waits for.
  PersonId killer = kNone;
  // Nobody is left to be born as; the town plays out unseen before the run ends.
  bool epilogue = false;
};

// A wedding the yearly roll has set (wedding.scheduled, wedding.attending). Held
// on `day` (a weekly tick) if the two are still together and present.
struct Wedding {
  PersonId a = kNone;
  PersonId b = kNone;
  Day day = 0;
};

// Per-year counters feeding town culture and the history graph.
struct YearCounters {
  int births = 0, deaths = 0, bonds = 0, weddings = 0, breakups = 0;
  int failedBonds = 0, sabotages = 0, feuds = 0, friendships = 0;
  int immigrants = 0, emigrants = 0, recordsWritten = 0;
};

struct YearSnapshot {
  int year = 0;
  int population = 0;
  YearCounters counters;
  TownCulture culture;
  int standingHouses = 0;
  int ruinedBuildings = 0;
};

struct WorldStats {
  int births = 0;
  int deaths = 0;
  int bonds = 0;
  int weddings = 0;
  int immigrants = 0;
  int emigrants = 0;
  Day lastBirth = 0;
  // SIM-06
  int adoptions = 0;          // all adoptions (orphans in town and babies from away)
  int adoptionsFromAway = 0;  // babies from away (also counted as immigrants)
};

// Declared (and exported) before the class so the friend below matches it.
class World;
IH_API uint64_t hashWorld(const World& w);

// One life event that fired (World::onLifeEvent), for the game to show.
struct LifeEventReport {
  std::string eventId;
  std::string choiceId; // empty if the event had no choices
  PersonId subject = kNone;
  PersonId other = kNone;
  Day day = 0;
  std::string text;       // the moment, rendered
  std::string choiceLabel;
  std::string resultText; // what came of the choice, rendered
  bool died = false;      // a risky choice went wrong
};

// --- Event feed (SIM-04) ----------------------------------------------------
// One ordered list of what happened, for the game layer (cinematics, UI, audio,
// world art, NPC staging). Opt-in (Simulation::enableEventFeed), transient: not
// saved, not hashed, and recording it never touches `rng` or `textRng`, so a run
// with the feed on has the same history and State hash as one without.
enum class SimEventKind : uint8_t {
  Fact,          // every new fact (fact, factKind, text; subject = first actor)
  LifeEvent,     // a life event fired (id = event id, other, text = the moment, choice in `choice`)
  Achievement,   // the player's soul earned one (id = achievement, subject = current self or kNone)
  Birth,         // subject = child, other = mother, household
  Death,         // subject, deathKind, text = cause, household
  Moved,         // household moved: building = new home (kNone = homeless), fromBuilding = old home
  LeftTown,      // subject emigrated
  BuildingStage, // building changed stage (stageBefore -> stageAfter; either direction)
  Rebirth,       // the player's soul returned: subject = new self, other = previous self, id = causal rule
  RunEnded,      // the run is over (id = "extinction" or "no_births")
};
IH_API const char* toString(SimEventKind k);

struct SimEvent {
  SimEventKind kind = SimEventKind::Fact;
  Day day = 0;
  PersonId subject = kNone;
  PersonId other = kNone;
  HouseholdId household = kNone;
  BuildingId building = kNone;
  BuildingId fromBuilding = kNone;
  FactId fact = kNone;
  FactKind factKind = FactKind::Town;
  DeathKind deathKind = DeathKind::None;
  BuildingStage stageBefore = BuildingStage::Pristine;
  BuildingStage stageAfter = BuildingStage::Pristine;
  std::string id;     // life event id, achievement name, causal rule, run end
  std::string choice; // LifeEvent: the choice taken (empty if none)
  std::string text;
};

// What the time-skip changed, from the player's death to the rebirth (or the end
// of the run). Filled when the feed is on. Built from the town's state, so a save
// loaded mid-gap still gets births/deaths/moves; only the buildings' "before"
// state is lost then (beforeKnown = false, and before = after).
struct GapSummary {
  bool valid = false;
  SoulId soul = kNone;
  PersonId previous = kNone; // the self who died
  PersonId rebornAs = kNone; // kNone: the run ended
  Day deathDay = 0;
  Day endDay = 0;            // rebirth (or run end) day
  int gapYears = 0;          // whole years between them
  std::string causalRule;    // the loop that placed the soul, if any
  bool beforeKnown = false;
  struct BuildingChange {
    BuildingId building = kNone;
    double conditionBefore = 0, conditionAfter = 0;
    BuildingStage stageBefore = BuildingStage::Pristine, stageAfter = BuildingStage::Pristine;
    int generationBefore = 0, generationAfter = 0; // differs = rebuilt in the gap
    HouseholdId occupantBefore = kNone, occupantAfter = kNone;
  };
  std::vector<BuildingChange> buildings; // every building; new ones have stageBefore = EmptyLot
  std::vector<PersonId> births;          // born from the death day on (excluding rebornAs), in id order
  std::vector<PersonId> deaths;          // died in the gap (excluding previous), in id order
  std::vector<FactId> moves;             // MovedIn/MovedOut facts of the gap, in order
  std::vector<FactId> remembered;        // what the soul carries over (Soul::pastLifeFacts)
};

class IH_API World {
public:
  SimConfig cfg;
  Rng rng;
  Day today = 0;

  std::vector<Person> people;
  std::vector<Household> households;
  std::vector<Building> buildings;
  std::vector<Landmark> landmarks; // one per cfg.town.landmarks, same order
  std::vector<Record> records;
  std::vector<Fact> facts;
  std::vector<Soul> souls;
  TownCulture culture;
  double treasury = 0.0;
  int peakPopulation = 0; // the most people the town has held at a yearly count (QA-23 hard times)
  Day townHallFellOn = kNone; // when Town Hall last fell (burned or ruined); kNone while it stands
  BuildingId school = kNone, townHall = kNone, cemetery = kNone;
  bool clinicOpen = true; // refreshed yearly with the other openings
  Day playerRiskDay = kNone; // last day the player took a risk (health.riskCooldownDays)
  // Calendar and weather (NAR-11, Town.cpp weeklyTownLife).
  std::map<std::string, Day> townEventsHeld; // calendar event name -> first day of its last holding
  Day stormUntil = kNone; // weather.storm holds while today < stormUntil
  Day floodUntil = kNone; // town.flood holds while today < floodUntil
  std::vector<Wedding> weddings; // upcoming, in the order they were set

  std::map<uint64_t, Courtship> courtships; // ordered: deterministic iteration
  std::map<uint64_t, Day> feuds;            // pairs who became enemies (pair key -> day)
  std::vector<FailedBond> failedBonds;
  std::map<uint64_t, Day> lastFailedBond; // pair -> day, so one pair counts once a year
  struct SabotageHeat { int repeats = 0; Day last = 0; };
  std::map<uint64_t, SabotageHeat> sabotageHeat; // pair -> how wary they are of rumors
  RebirthPlan rebirth;
  RunState runState = RunState::NotStarted;
  RunEnd runEnd = RunEnd::None;
  WorldStats stats;
  YearCounters thisYear;
  std::vector<YearSnapshot> history;
  bool extinct = false;
  SoulId playerSoul = kNone;
  PlayerAgent* agent = nullptr; // not owned, not saved
  int playerActionsUsed = 0;

  // Living (present) people, rebuilt each tick, ordered by id.
  std::vector<PersonId> living;

  // Hook for engine/UI: called for every new fact.
  std::function<void(const Fact&)> onFact;
  // Hook for engine/UI: called for every life event that fires.
  std::function<void(const LifeEventReport&)> onLifeEvent;
  // Physical likeness, plugged in by the game layer (the character library's
  // sharedFeatures over its Lineage); the sim never computes faces itself.
  // Fill `features` with what a and b visibly share, most striking first, as
  // lowercase words ("eyes", "jaw"). Unset = nobody looks like anybody, and the
  // sim draws nothing for it. When set it feeds history, so it must be a pure
  // function of the two people (their ids, Person::seed, parents).
  std::function<void(PersonId a, PersonId b, std::vector<std::string>& features)> likeness;
  // Hook for engine/UI: called when the player's soul earns an achievement.
  std::function<void(SoulId, const std::string&)> onAchievement;

  // Event feed (SIM-04): transient, see SimEvent. Off by default.
  bool eventFeed = false;
  std::vector<SimEvent> events;
  GapSummary lastGap;
  std::vector<GapSummary::BuildingChange> gapStart; // building states at the player's death
  void emit(SimEvent e) {
    if (!eventFeed) return;
    e.day = today;
    events.push_back(std::move(e));
  }
  void beginGap();                   // at the player's death
  void endGap(PersonId rebornAs, const std::string& causalRule); // at rebirth or run end

  explicit World(const SimConfig& c, uint64_t worldSeed)
      : cfg(c), rng(worldSeed), seed(worldSeed), textRng(mix64(worldSeed ^ 0x7E47B4A1C0DE5EEDull)) {}
  uint64_t seed = 0; // the world seed, for derived per-entity seeds
  // Narrative text banks (Simulation::loadNarrative); null = plain fallback text.
  std::shared_ptr<const NarrativeBank> narrative;
  // Picks wording only. Kept apart from `rng` so text never changes history.
  Rng textRng;

  PersonId addPerson(Person p); // assigns the id
  HouseholdId addHousehold(const std::string& familyName, BuildingId home, double wealth);

  // --- lookups -----------------------------------------------------------
  Person& person(PersonId id) { return people[size_t(id)]; }
  const Person& person(PersonId id) const { return people[size_t(id)]; }
  Household& household(HouseholdId id) { return households[size_t(id)]; }
  const Household& household(HouseholdId id) const { return households[size_t(id)]; }
  Building& building(BuildingId id) { return buildings[size_t(id)]; }
  const Building& building(BuildingId id) const { return buildings[size_t(id)]; }
  Record& record(RecordId id) { return records[size_t(id)]; }
  const Record& record(RecordId id) const { return records[size_t(id)]; }
  Fact& fact(FactId id) { return facts[size_t(id)]; }
  const Fact& fact(FactId id) const { return facts[size_t(id)]; }
  Soul& soul(SoulId id) { return souls[size_t(id)]; }
  const Soul& soul(SoulId id) const { return souls[size_t(id)]; }

  int year() const { return cfg.town.startYear + today / kDaysPerYear; }
  int yearOf(Day d) const { return cfg.town.startYear + (d >= 0 ? d / kDaysPerYear : (d - kDaysPerYear + 1) / kDaysPerYear); }
  std::string yearLabel(Day d) const { return cfg.town.yearPrefix + std::to_string(yearOf(d)); }
  std::string yearLabel() const { return yearLabel(today); }
  LifeStage stageOf(const Person& p) const;
  void refreshLiving();
  int population() const { return int(living.size()); }

  // --- relationships (directed) ------------------------------------------
  Opinion* opinion(PersonId from, PersonId to);             // nullptr if none
  const Opinion* opinion(PersonId from, PersonId to) const;
  Opinion& touch(PersonId from, PersonId to);               // creates if needed
  const std::vector<PersonId>& contacts(PersonId p) const;  // people `p` has an opinion of
  double reputation(PersonId p) const; // familiarity-weighted mean affinity others hold

  // --- facts and knowledge -----------------------------------------------
  FactId addFact(FactKind kind, double significance, const std::string& text,
                 const std::vector<PersonId>& actors, SoulId causedBy = kNone);
  // SIM-27: a fact described as ids. Its text is the line from sim_fallbacks.json
  // when that file is loaded, else `english` (the built-in wording).
  FactId addFact(FactKind kind, double significance, const TextRef& ref, const std::string& english,
                 const std::vector<PersonId>& actors, SoulId causedBy = kNone);
  bool knows(PersonId p, FactId f) const;
  const KnownFact* knowledgeOf(PersonId p, FactId f) const;
  void learn(PersonId p, FactId f, KnowledgeSource src);
  // QA-09: the dead and the departed take what they knew with them. Clears their
  // knowledge and its index (facts themselves stay: ids are stable). Returns the
  // number of entries dropped.
  size_t forgetAll(PersonId p);
  // QA-09: drop what two gone people (neither ever a player's incarnation) thought
  // of each other, and the gone person's own contact list. Living people's lists
  // are left alone: their order drives the RNG. Returns opinions dropped.
  size_t dropGoneTies(PersonId p);
  // Actors and their households learn the fact as lived experience.
  void witness(FactId f, const std::vector<PersonId>& extraWitnesses = {});

  // --- records -----------------------------------------------------------
  RecordId addRecord(RecordKind kind, PersonId subject, PersonId author, BuildingId location,
                     const std::string& text, const std::vector<FactId>& facts);
  RecordId addRecord(RecordKind kind, PersonId subject, PersonId author, BuildingId location, const TextRef& ref,
                     const std::string& english, const std::vector<FactId>& facts);
  // The English for a ref: sim_fallbacks.json's line with its tokens filled, or
  // `english` if the file isn't loaded or lacks the line. Never draws randomness.
  std::string say(const TextRef& ref, const std::string& english) const;

  // --- helpers -----------------------------------------------------------
  std::string nameOf(PersonId id) const;
  bool isDescendantOf(PersonId p, PersonId ancestor, int maxDepth = 6) const;
  // Like isDescendantOf, but through adoptive parents too (SIM-06: Dynasty counts them).
  bool isFamilyDescendantOf(PersonId p, PersonId ancestor, int maxDepth = 6) const;
  bool closeKin(PersonId a, PersonId b) const; // siblings, parent/child, grand; adoptive kin too
  // SIM-06: adoptive parent and child, or children who share a parent through
  // adoption (an adoptive parent of one is a parent, adoptive or not, of the other).
  bool adoptiveKin(PersonId a, PersonId b) const;
  static uint64_t pairKey(PersonId a, PersonId b); // unordered
  static uint64_t dirKey(PersonId from, PersonId to);

private:
  std::unordered_map<uint64_t, Opinion> opinions_;
  std::vector<std::vector<PersonId>> contacts_;
  std::vector<std::unordered_map<FactId, size_t>> knowIndex_;
  friend struct save::Access;
  friend IH_API uint64_t hashWorld(const World& w); // every declaration must carry IH_API (MSVC C4273)
};

IH_API uint64_t hashWorld(const World& w);

} // namespace ih
