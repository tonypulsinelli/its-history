#pragma once
// The public face of the simulation core. An engine (UE5) or the headless
// runner owns one Simulation, calls step() on its clock, and drives the
// player's character through PlayerApi.
#include "ItsHistory/World.h"

#include <memory>
#include <string>
#include <vector>

namespace ih {

class Simulation;

// The Narrative studio's data files (Data/Narrative/*.json), as text. The engine
// or the runner reads the files; the core never touches the file system. Leave
// a field empty to keep the core's plain built-in text for it.
struct NarrativeSources {
  std::string legacyTemplates; // legacy_templates.json: records, stones, the paper
  std::string gossip;          // gossip.json: gossip lines and how stories fade
  std::string lifeEvents;      // life_events.json: authored moments (the director)
  std::string achievements;    // achievements.json: its "grant" rules (who earns what, when)
  std::string town;            // town.json: landmark ids -> sim buildings (landmark(<id>), workplace(<id>))
  std::string simFallbacks;    // sim_fallbacks.json: the sim's own lines by id (SIM-27); empty = built-in English
};
class PlayerApi;

// Decides for the player's current character. In the game this is backed by
// player input and free will; in the headless runner by a scripted policy.
// A life event's choice, as offered to PlayerAgent::chooseLifeEvent.
struct LifeEventOffer {
  std::string eventId;
  PersonId subject = kNone;
  PersonId other = kNone;
  std::string text; // the moment, rendered
  std::vector<std::string> choiceIds;
  std::vector<std::string> choiceLabels;
  std::vector<bool> risky; // the choice can kill (an accident, never suicide)
};

class PlayerAgent {
public:
  virtual ~PlayerAgent() = default;
  // Called once per simulated week while the player's character is alive.
  virtual void takeTurn(PlayerApi& api) { (void)api; }
  // Called every simulated day, after the day's births and deaths, while the
  // character is alive. For things that must happen on an exact day (a real
  // player can act at any moment; the runner's policies use this).
  virtual void onDay(PlayerApi& api) { (void)api; }
  // Would the character accept a pair bond with `other`?
  virtual bool acceptsBond(const World& w, const Person& self, const Person& other) = 0;
  // Is the character trying for a child this week?
  virtual bool wantsChild(const World& w, const Person& self) = 0;
  // A life event (Data/Narrative/life_events.json) offers the character a choice.
  // Return an index into offer.choiceIds, or -1 to let the character's nature decide.
  virtual int chooseLifeEvent(const World& w, const LifeEventOffer& offer) {
    (void)w;
    (void)offer;
    return -1;
  }
  // Only when this life's omens were all fulfilled: pick the next birth. The
  // candidates are expecting mothers; return an index, or -1 to leave it to fate.
  virtual int chooseBirth(const World& w, const std::vector<PersonId>& mothers) {
    (void)w;
    (void)mothers;
    return -1;
  }
};

// One entry of the Notebook: ink (usable in dialogue) or pencil (past life only).
struct NotebookEntry {
  FactId fact = kNone;
  bool ink = false;
  KnowledgeSource source = KnowledgeSource::Lived; // valid when ink
  std::string text;
};

// A story an NPC tells about someone who is gone.
struct Story {
  bool exists = false;
  PersonId teller = kNone;
  PersonId subject = kNone;
  double impression = 0.0; // as the teller holds it
  double truth = 0.0;      // the subject's actual reputation at death
  int hops = 0;
  bool wrong = false;      // the story's feeling contradicts the truth
  std::string text;
};

// Traces of the player's past lives present in the town right now.
struct Echoes {
  struct Rememberer { PersonId who; PersonId remembers; double impression; double strength; int hops; };
  std::vector<Rememberer> rememberers;
  std::vector<RecordId> records;     // legible records about or by past selves
  std::vector<RecordId> headstones;
  std::vector<BuildingId> homes;     // houses past selves lived in, still standing
  std::vector<PersonId> livingDescendants;
};

// A pregnancy the player's current self is a parent of (PlayerApi::unbornChildren).
struct UnbornChild {
  PersonId mother = kNone;
  PersonId father = kNone; // kNone if not known
  Day dueDay = kNone;
};

class IH_API PlayerApi {
public:
  PlayerApi(Simulation& sim) : sim_(sim) {}
  World& world();
  Person& self();
  bool alive() const;
  // Actions left in this action period (player.actionsPerPeriod, refilled every
  // player.actionPeriodDays; SIM-34), and days until the next refill.
  int actionsLeft() const;
  int actionsRefillInDays() const;

  // --- social verbs (each costs one action) ------------------------------
  bool befriend(PersonId target);
  bool insult(PersonId target);
  bool flirt(PersonId target);
  // Spread rumors between a couple or courting pair. The player must know one of them.
  bool sabotage(PersonId a, PersonId b);
  // Talk about a fact. Fails (no action spent) unless the character holds it
  // from a this-life source: knowledge gating.
  bool tellFact(PersonId target, FactId fact);
  // Introduce two people the character knows to each other (Cupid, Unlicensed:
  // if they marry while this life lasts, it counts as a match).
  bool introduce(PersonId a, PersonId b);

  // --- life verbs ---------------------------------------------------------
  // Keep taking medicine for health.playerMedicineDays (cuts illness risk).
  // A course of medicine (health.playerMedicineDays) for one action and
  // health.medicineCourseCost from the household (x noClinicMedicineCostFactor
  // with the clinic closed). False, and nothing spent, if the household can't pay,
  // no action is left, or the current course has over medicineRenewDays to run.
  bool takeMedicine();
  double medicineCost() const;
  RecordId writeDiary(const std::string& text);              // kept at home
  RecordId writeDeadLetter(const std::string& text, int deliverYear); // town archive
  // Inks a record's facts if it is legible. Private papers in a house can only
  // be read by its residents, or by anyone once it is abandoned. Whether the
  // character is physically there is the engine's call.
  bool readRecord(RecordId record);
  // Ask `teller` about `subject`. Only works for someone the character has
  // heard of in this life. May earn "Wrong About Me".
  Story hearStory(PersonId teller, PersonId subject);
  // Let `teller` tell the story they most want to tell (how a new life first
  // hears about past selves).
  Story hearStoryFrom(PersonId teller);
  void visitHeadstone(RecordId headstone);                    // may earn "Here Lies Me"
  // Act on past-life knowledge the character can't explain (a "slip").
  bool actOnPastLife(FactId fact, const std::vector<PersonId>& witnesses);
  // Do something dangerous (climb the mill roof, swim the quarry): a dare at
  // health.plainRiskDanger. The sim rolls it and, if it goes wrong, the
  // character dies in an accident (DeathKind::Accident), which a causal loop
  // accepts. After any risk the next is refused for health.riskCooldownDays
  // (one season). Returns true if it killed the character; the outcome is the
  // sim's. Like die(), may create a person (a near-term birth): don't hold a Person&.
  bool takeRisk(const std::string& what);
  // A dare with a danger level (SIM-10): 0 = harmless .. 1 = reckless. The sim
  // rolls riskDeathChance(danger); same cooldown and accident death.
  // With a place (a town.json place id, e.g. "the_falls") the dare is recorded:
  // on a death as Person::deathPlace and Person::daredBy, otherwise as a fact.
  // daredBy kNone: the sim names your closest living friend of about your age
  // (health.dareFriendMaxAgeGap), or nobody. Without a place nothing is recorded.
  bool takeRisk(const std::string& what, double danger, const std::string& place = "", PersonId daredBy = kNone);
  // The exact chance takeRisk(what, danger) kills, for the dare card.
  double riskDeathChance(double danger) const;
  // Days until the next risk is allowed (0 = ready), for the dare card.
  int riskCooldownDaysLeft() const;

  // --- gameplay levers (SIM-11..13); set once a season by the game ----------
  // How healthily the character lives, 0..1 (0.5 = ordinary). Scales illness risk
  // between health.lifestyleWorst and health.lifestyleBest. Free; it persists.
  void setLifestyle(double healthScore);
  // Keep to yourself (SIM-22), a lifestyle setting. While on, nobody outside the
  // household starts an interaction with the character, everyone else forgets
  // them a little each week (social.keepToSelfFadePerWeek), and social life events
  // cast them only at social.keepToSelfCastChance. The player's own social verbs
  // still work. Free; it persists for this life.
  void keepToYourself(bool on);
  bool keepsToSelf() const;
  // How hard the character studies: multiplies school learning, clamped to
  // career.educationEffortMin..Max. Free; it persists.
  void setEducationEffort(double multiplier);
  // How well the character works, 0..1. The sim rolls promotions (above
  // career.promoteAbove) and firings (below career.fireBelow) once a year.
  void setWorkPerformance(double performance);
  // 0 without a job, else 1..career.maxLevel at the current workplace.
  int careerLevel() const;
  // Leave the job (a fact; no new job for career.jobBarDays). Costs an action.
  bool quitJob();
  // Ask for a job at a workplace (SIM-23). Hired if it is open, the character is
  // of working age, not barred (after quitting or a firing), schooled enough
  // (minEducation), and either a place is free or they outdo the weakest worker
  // there by work performance (that worker is let go). Changing jobs starts the
  // career afresh. Costs an action only when it succeeds. The yearly job market
  // also gives the player the first look at openings.
  bool applyForJob(BuildingId workplace);
  // Build mode (BLD-05): pay for building work from the player's household
  // (a negative amount is a refund to it). False, and nothing changes, if the
  // player isn't alive, has no household, the amount isn't finite, or the
  // household can't afford it. Free (no action): build mode decides the time.
  bool spendOnBuilding(double amount);
  // Lots (BLD-06). Buy an empty lot for the player's household: it must be a
  // house lot at the EmptyLot stage that nobody lives on or owns. Pays `price`
  // (build mode's ihb::lotPrice; a negative or missing price means
  // economy.defaultLotPrice) to the town and records a deed. Free (no action).
  bool buyLot(BuildingId building, double price = -1.0);
  // Start a business: reopen a closed, standing workplace under the character's
  // name for economy.startBusinessCost from the household. The character works
  // there, and it stays open while they are around (Boom Town). Costs one action.
  bool startBusiness(BuildingId workplace);
  // Move the player's household into a house it owns that nobody else lives in
  // (build mode checks the plan is habitable first). A lot that was empty or in
  // ruins counts as standing again (condition reset, same generation, so build
  // mode keeps its plan). Free.
  bool moveHome(BuildingId building);
  // Wills (SIM-07). Write (or rewrite) the character's will: clause ids from
  // Narrative's templates.Will, each with its own beneficiary where the clause
  // names one (house_to_person, savings_to_person, to_enemy_nothing, keepsake).
  // Refused (kNone, no action spent) for an unknown or repeated id, a missing,
  // dead or self beneficiary, a clause whose need isn't met (a home for
  // first_child_born_in_house and house_to_person, a living child for
  // savings_split, an Elder with an epitaph for epitaph_request), or a pair
  // that contradicts (both house clauses, both savings clauses), and for a
  // character under population.adultAge. Costs an action. The will is filed at
  // Town Hall (RecordKind::Will), read aloud at death if still legible, and the
  // estate (their share of the household's money) and house follow it.
  // first_child_born_in_house sets up Your Own Heir. A house clause names the
  // home the will was written in and is void if they die somewhere else;
  // house_to_person moves the heir in only if nobody else lives there (otherwise
  // the family stays, and the reading still names the heir).
  RecordId writeWill(const std::vector<WillClause>& clauses);
  // The words for the character's own headstone (Elders only, at most
  // legacy.maxEpitaphChars, not blank). A stone is then always carved at death
  // with exactly these words. Free. Rewrite the will afterwards if it should
  // carry epitaph_request (the will quotes the epitaph as it was then).
  bool writeEpitaph(const std::string& text);
  // Every pregnancy the current self is mother or father of, soonest first:
  // the window for Your Own Father / Mother.
  std::vector<UnbornChild> unbornChildren() const;
  // End this life now, for a death the game itself has already decided (e.g.
  // the character walked into traffic). bySuicide = the player chose it: then it
  // is DeathKind::Suicide and never satisfies a causal loop. Otherwise it is an
  // accident. It can never be "childbirth", which only the sim decides. The game
  // must not report a death the player chose as an accident.
  // A near-term pregnancy is delivered first, which creates a person: don't
  // hold a Person& across this call.
  void die(const std::string& cause, bool bySuicide);

  // --- knowledge ----------------------------------------------------------
  bool canDiscuss(FactId fact) const;
  std::vector<NotebookEntry> notebook() const;
  // Designer/debug view of every trace of past lives, whether or not the
  // character knows of it. Not for gameplay: it ignores knowledge gating.
  Echoes echoes() const;

private:
  Story tellStory(PersonId teller, size_t memoryIndex, bool volunteered);
  bool spend();
  Simulation& sim_;
};

struct StepReport {
  int births = 0, deaths = 0;
};

class IH_API Simulation {
public:
  Simulation(const SimConfig& cfg, uint64_t seed);
  ~Simulation();

  // Builds the founding town (households, houses, institutions).
  void generateTown();
  // Starts a run: the player's first life is the next child born in town.
  // Steps the sim until that birth. Returns the soul id.
  SoulId startRun(PlayerAgent* agent);

  // Advances one day: births on their due day, illness, accidents. Every 7th
  // day also runs the weekly systems (the player's scripted turn, social life,
  // economy, buildings, the afterlife) and every 364th the yearly ones. The
  // live game drives this at the pace of a PacePreset (realSecondsPerSimDay).
  void stepDay();
  // Advances to the end of the current week. The time-skip runs on this.
  void step();
  void stepYears(int years);
  // Load narrative text banks (and the life-event director's events). Wording is
  // picked with a separate RNG, so text alone never changes the history; life
  // events do, by design. Returns false with `error` set if a file is malformed.
  bool loadNarrative(const NarrativeSources& sources, std::string& error);
  // Build mode for townsfolk (BLD-08): spendOnBuilding for any household. Pays
  // `amount` from it (negative = a refund to it). False, and nothing changes, if
  // the household doesn't exist, is dissolved or empty, the amount isn't finite,
  // or it can't afford it. No random draws.
  bool spendForHousehold(HouseholdId household, double amount);
  // A line a townsperson might say about a fact (gossip.json), told by `teller`
  // (kNone for anyone). Empty when no gossip bank is loaded or none fits.
  std::string gossipLine(FactId fact, PersonId teller = kNone);
  // Life events the director can't fire yet, with the first reason (a trigger
  // condition or cast it doesn't understand). Empty when all are live.
  std::vector<std::pair<std::string, std::string>> lifeEventGaps() const;
  int lifeEventCount() const;
  // Achievement grant rules (achievements.json) the sim can't run yet, with the
  // first reason; and how many rules were loaded.
  std::vector<std::pair<std::string, std::string>> achievementRuleGaps() const;
  int achievementRuleCount() const;
  // Save files (SIM-03). save() returns the whole town, every life and the
  // random streams as bytes; load() replaces the current world with them, so
  // the game continues exactly as if it had never stopped. The agent, the
  // hooks (onFact, onLifeEvent, onAchievement, likeness) and the narrative
  // banks belong to the running game and are kept, not saved: load the same
  // narrative files and plug in the same likeness hook (and clear any cache it
  // keeps by person id). world() stays the same object, so references to it
  // remain valid. The config comes from the save; narrative's life events are
  // recompiled under it. On failure load() returns false, sets `error` and
  // changes nothing.
  std::string save() const;
  bool load(const std::string& bytes, std::string& error);
  // Build mode's plan for a building (Libs/Build save text), kept in the save.
  // Empty = no plan yet (build mode seeds one). Unknown ids read as empty and
  // are ignored on set; so is text over kMaxBuildingPlanBytes.
  static constexpr size_t kMaxBuildingPlanBytes = size_t(1) << 20;
  std::string buildingPlanText(BuildingId building) const;
  // Who owns a lot (BLD-06): the household that bought it, else the household
  // living there, else kNone. kNone for an unknown id.
  HouseholdId lotOwner(BuildingId building) const;
  // Build mode finished a house on an empty or ruined lot (its plan is habitable):
  // the sim counts it as standing again (condition 100, built today, same
  // generation so build mode keeps its plan). Ignored for other buildings.
  void markBuilt(BuildingId building);
  void setBuildingPlanText(BuildingId building, const std::string& text);
  // In the afterlife: run the time-skip until the soul is reborn or the run ends.
  // Returns true if reborn.
  bool resolveAfterlife();

  // Event feed (SIM-04): one ordered list of typed events (SimEvent), for the
  // game layer to drain once per tick or frame. Off by default; turning it on
  // changes nothing in the history or the State hash. Not saved: load() keeps the
  // switch and empties the list. lastGap() is the latest time-skip's summary
  // (GapSummary::valid false until one ends with the feed on).
  void enableEventFeed(bool on) {
    world_->eventFeed = on;
    if (!on) {
      world_->events.clear();
      world_->lastGap = GapSummary{};
      world_->gapStart.clear();
    }
  }
  bool eventFeedEnabled() const { return world_->eventFeed; }
  std::vector<SimEvent> takeEvents() {
    std::vector<SimEvent> out;
    out.swap(world_->events);
    return out;
  }
  const GapSummary& lastGap() const { return world_->lastGap; }
  // SIM-25: the sim's weather as town history, for Lighting (LGT-09 Input::simStorm /
  // simFlood) and VFX. Read each played day; no randomness, no state change.
  bool stormingNow() const { return world_->stormUntil != kNone && world_->today < world_->stormUntil; }
  bool floodedNow() const { return world_->floodUntil != kNone && world_->today < world_->floodUntil; }
  // Days until the storm / flood is over (0 when there is none).
  int stormDaysLeft() const { return stormingNow() ? int(world_->stormUntil - world_->today) : 0; }
  int floodDaysLeft() const { return floodedNow() ? int(world_->floodUntil - world_->today) : 0; }

  World& world() { return *world_; }
  const World& world() const { return *world_; }
  RunState state() const { return world_->runState; }
  PlayerAgent* agent() { return world_->agent; }
  void setAgent(PlayerAgent* a) { world_->agent = a; }
  PlayerApi& player() { return *api_; }
  SoulId playerSoul() const { return world_->playerSoul; }
  uint64_t stateHash() const { return hashWorld(*world_); }

private:
  void weekly();
  std::unique_ptr<World> world_;
  std::unique_ptr<PlayerApi> api_;

};

// True if the soul's current incarnation lives in a home one of its past selves
// lived in (same building, same generation). Read-only; for game-side signs.
IH_API bool livesInPastHome(const World& w, SoulId soul);

} // namespace ih
