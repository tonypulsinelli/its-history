#pragma once
// View models: plain structs the UI layer renders. Every build* function reads
// a const World and the player's soul and never changes either (they cannot:
// they only see const references). performVerb() is the one function that
// acts, and only through PlayerApi.
//
// Player-only information (echoes of past lives) is marked bPlayerOnly. It is
// for the player's eyes, never something the character can say or use.
#include "ItsHistory/Simulation.h"
#include "ItsHistoryUI/ContentSafety.h"
#include "ItsHistoryUI/LifeLength.h"

#include <string>
#include <vector>

namespace ih {
namespace ui {

// --- shared -------------------------------------------------------------

enum class RelationLabel : uint8_t {
  Parent, Child, Partner, Sibling, Friend, Crush, Rival, Enemy, Acquaintance,
};
const char* toString(RelationLabel l);

// Something about this person only the player knows, from a past life.
struct EchoNote {
  bool present = false;
  bool bPlayerOnly = true;       // always true: never shown as character knowledge
  PersonId pastSelf = kNone;     // which past incarnation it concerns
  bool remembersPastSelf = false; // they carry a memory of that past self
  std::string text;              // "Walter's grandson. Ines can't know that."
};

// One of this life's omens, exactly as the sim dealt it (Soul::omens, with its
// OmenDef from RebirthChoiceConfig::omenPool). Omens are written in one place in
// the world, the Almanac at the town hall (Soul::almanac), and shown in one
// place in the UI, the Notebook's Omens tab. Nothing else invents or edits them.
struct OmenVM {
  int index = 0;               // position in Soul::omens
  int def = -1;                // index into RebirthChoiceConfig::omenPool
  std::string id;              // OmenDef::id ("vows")
  std::string kind;            // OmenDef::kind ("married")
  std::string text;            // "Take vows before the whole town."
  bool fulfilled = false;      // OmenState::met
  FactId almanacFact = kNone;  // the Almanac's line for it (an Omen fact)
  bool bReadInAlmanac = false; // the current character has read it there
  std::string hint;            // where it is written (almanacHint() / almanacReadHint())
};

// This life's omens and the birth choice they unlock.
struct OmenMeterVM {
  bool enabled = false;          // rebirthChoice.enabled and omens were dealt
  int met = 0;                   // omens met
  int total = 0;                 // omens dealt (rebirthChoice.omensPerLife unless the pool ran short)
  bool bBirthChoiceUnlocked = false; // Soul::rebirthChoiceUnlocked: next time, you choose
  int birthChoices = 0;          // rebirthChoice.choices: births offered when unlocked
  RecordId almanac = kNone;      // Soul::almanac
  std::string place;             // almanacPlace()
};

std::vector<OmenVM> buildOmens(const World& w, SoulId soul);
OmenMeterVM buildOmenMeter(const World& w, SoulId soul);

// "Oct, Year 34" for a sim day: the town's own calendar (World::yearLabel).
// The sim year is 52 weeks; months are 1/12 of it.
std::string formatMonthYear(const World& w, Day d);
std::string stageLabel(LifeStage s);
// What the player reads for these enums (UI-LOC-4; toString() stays an id).
std::string relationLabelText(RelationLabel l);
// A building's state in plain words, lower case ("well kept", "a ruin").
std::string buildingStageText(BuildingStage s);
// Stamp for an ink entry: "LIVED IT", "TOLD", "READ IT", "PUBLIC RECORD".
std::string sourceStamp(KnowledgeSource s);

// --- HUD ------------------------------------------------------------------

enum class NeedKind : uint8_t { Hunger, Energy, Hygiene, Social, Fun, Purpose };
const char* toString(NeedKind k);
std::string needLabelText(NeedKind k); // the HUD's word for it
constexpr float kNeedCriticalBelow = 0.2f;

// The sim core has no needs yet; the engine owns them and passes them in (0..1).
struct NeedsInput {
  float hunger = 1.0f, energy = 1.0f, hygiene = 1.0f, social = 1.0f, fun = 1.0f, purpose = 1.0f;
};

// The sim ticks weekly; the engine runs the hour-by-hour clock inside a week.
struct ClockInput {
  int weekday = 0;       // 0 = Monday .. 6 = Sunday
  int minuteOfDay = 480; // 0..1439
};

struct HudInput {
  NeedsInput needs;
  ClockInput clock;
  TimeSpeed speed = TimeSpeed::Normal;
  Activity activity = Activity::Awake;
  std::vector<PersonId> nearby; // people near the character, nearest first
  // The newest FactKind::Omen fact the engine heard (World::onFact) and hasn't
  // dismissed, or kNone. The toast is built from the sim's fact, never from
  // engine text.
  FactId omenFact = kNone;
  std::string townName = "Town";
};

struct NeedVM {
  NeedKind kind = NeedKind::Hunger;
  std::string label;
  float value = 1.0f;
  bool critical = false;
};

struct NearbyPersonVM {
  PersonId id = kNone;
  std::string name;
  RelationLabel label = RelationLabel::Acquaintance;
  std::string labelText;
  bool known = false; // the character has met them in this life
  EchoNote echo;
};

struct HudVM {
  bool valid = false; // false when no character is alive
  PersonId person = kNone;
  std::string name;
  int age = 0;
  int lifeNumber = 0;
  int birthYear = 0;
  LifeStage stage = LifeStage::Infant;
  std::string stageLabel;
  std::string date;      // "Oct, Year 34"
  std::string yearLabel; // "Year 34"
  std::string weekday;   // "Tuesday"
  std::string timeOfDay; // "7:40 AM"
  std::string townName;
  int population = 0;
  int birthsThisYear = 0;
  TimeSpeed requestedSpeed = TimeSpeed::Normal;
  TimeSpeed speed = TimeSpeed::Normal; // in effect
  int actionsLeft = 0;
  std::vector<NeedVM> needs; // always six, in NeedKind order
  bool anyNeedCritical = false;
  std::vector<NearbyPersonVM> nearby;
  bool echoNearby = false; // a nearby person carries a past-life echo
  OmenMeterVM omens;     // the birth-choice meter: omens met of omens dealt
  bool hasOmenToast = false;
  OmenToastVM omenToast;
};

HudVM buildHud(const World& w, SoulId soul, const HudInput& in);
// The toast for one Omen fact of this soul (empty for any other fact).
OmenToastVM buildOmenToast(const World& w, SoulId soul, FactId fact);

// --- People -----------------------------------------------------------------

struct PersonVM {
  PersonId id = kNone;
  std::string name;
  int age = 0;
  bool alive = true;
  RelationLabel label = RelationLabel::Acquaintance;
  std::string labelText;
  double affinity = 0.0;    // the character's view of them, -1..1
  double familiarity = 0.0; // 0..1
  double romance = 0.0;     // 0..1 (always 0 shown for minors and kin)
  double closeness = 0.0;   // familiarity * |affinity|, the sort key
  EchoNote echo;
};

struct PeopleVM {
  bool valid = false;
  std::vector<PersonVM> people; // closeness desc, then id
};

RelationLabel relationLabel(const World& w, PersonId self, PersonId other);
PeopleVM buildPeople(const World& w, SoulId soul);

// --- Notebook ---------------------------------------------------------------

struct NotebookEntryVM {
  FactId fact = kNone;
  bool ink = false;
  FactKind kind = FactKind::Town;
  KnowledgeSource source = KnowledgeSource::Lived; // ink only
  std::string stamp;       // ink: "LIVED IT" etc.; pencil: "PAST LIFE"
  std::string text;
  Day learnedOn = 0;       // ink: when learned; pencil: when it happened
  std::string learnedDate; // "Mar, Year 34"
  std::string hint;        // pencil: how to ink it
  bool bSelectable = false; // can be used in dialogue (ink only)
};

struct NotebookVM {
  bool valid = false;
  std::vector<NotebookEntryVM> ink;    // newest first
  std::vector<NotebookEntryVM> pencil; // most significant first
  std::vector<OmenVM> omens;           // the Omens tab: Soul::omens, in the Almanac's order
  OmenMeterVM omenMeter;               // met of dealt, and whether the next birth is yours to choose
};

// Hint for turning a pencil fact into ink, chosen from its kind.
std::string inkHint(FactKind k);
NotebookVM buildNotebook(const World& w, SoulId soul);

// --- Interaction wheel --------------------------------------------------------

enum class Verb : uint8_t { Talk, Joke, Flirt, Comfort, Argue, Gossip, Insult, Introduce, Sabotage };
const char* toString(Verb v);
std::string verbLabelText(Verb v); // the wheel's word for it
constexpr int kVerbCount = 9;

struct WheelVerbVM {
  Verb verb = Verb::Talk;
  std::string label;
  bool enabled = false;
  std::string reason; // why disabled, or a warning for risky verbs
  bool bRisky = false;
};

struct WheelTopicVM {
  FactId fact = kNone;
  std::string text;
  KnowledgeSource source = KnowledgeSource::Lived;
  std::string stamp;
  std::string lead;    // "I heard that..." etc.
  bool aboutTarget = false;
  bool bGated = false; // past-life only: shown, never selectable
  bool bSelectable = false;
  std::string reason;
};

struct WheelVM {
  bool valid = false;
  PersonId target = kNone;
  std::string targetName;
  RelationLabel label = RelationLabel::Acquaintance;
  std::string labelText;
  int actionsLeft = 0;
  std::vector<WheelVerbVM> verbs; // Flirt is omitted entirely for minors and close kin
  // One page of topics: at most kInkTopicsPerPage ink ones, then at most
  // kGatedTopicsPerPage gated past-life ones (kMaxTopicsPerPage in all).
  std::vector<WheelTopicVM> topics;
  int topicPage = 0;       // which page `topics` is (clamped to the last page)
  int topicPageCount = 1;  // pages of topics (always at least 1)
  int inkTopicTotal = 0;   // ink topics over all pages
  int gatedTopicTotal = 0; // gated topics over all pages
  PersonId sabotagePartner = kNone; // whom Sabotage would split them from
  EchoNote echo;
};

// The wheel's topic list is paged so it stays readable on a radial menu:
// a page has at most 8 ink topics and 2 gated (pencil) ones.
constexpr int kInkTopicsPerPage = 8;
constexpr int kGatedTopicsPerPage = 2;
constexpr int kMaxTopicsPerPage = kInkTopicsPerPage + kGatedTopicsPerPage;
constexpr int kMaxInkTopics = 24;  // over all pages (3 pages)
constexpr int kMaxGatedTopics = 6; // over all pages (3 pages)
// Who counts as an adult (romance, people labels) is the sim's
// SimConfig::population.adultAge, never a UI constant.
std::string gatedTopicReason();

// topicPage picks which page of topics to return (clamped to the last one).
WheelVM buildWheel(const World& w, SoulId soul, PersonId target, int topicPage = 0);

struct VerbRequest {
  Verb verb = Verb::Talk;
  PersonId target = kNone;
  FactId topic = kNone; // Talk/Gossip: the fact to bring up
};

enum class VerbResult : uint8_t { Done, Refused, Gated, NotAvailable, NoActionsLeft };

struct VerbOutcome {
  VerbResult result = VerbResult::Refused;
  std::string message;
  bool ok() const { return result == VerbResult::Done; }
};

// The only mutating entry point: re-validates against buildWheel (so the UI
// can't bypass gating) and then calls PlayerApi.
VerbOutcome performVerb(Simulation& sim, const VerbRequest& req);

// --- Death ------------------------------------------------------------------

struct LegacyLedgerVM {
  bool hadHome = false;
  std::string houseName;
  bool houseStanding = false;
  std::string houseStage;
  int childrenAlive = 0;
  int childrenTotal = 0;
  int rememberedBy = 0; // living people holding a memory of them
  int recordsAuthored = 0;
  bool hasHeadstone = false;
  bool headstoneDefaced = false;
  std::vector<std::string> achievementsThisLife;
};

struct DeathVM {
  bool valid = false;
  PersonId person = kNone;
  std::string name;
  int lifeNumber = 0;
  int birthYear = 0, deathYear = 0, age = 0;
  std::string birthYearLabel, deathYearLabel; // "Year 3", "Year 71"
  DeathKind deathKind = DeathKind::None;      // Person::deathKind, as the sim decided it
  std::string deathKindLabel;                 // "Accident"
  // Plain words (deathCauseText): never the method for a suicide.
  std::string cause;
  PersonId killedBy = kNone;   // Person::killedBy
  std::string killedByName;    // shown only inside `cause`, as plain text
  bool bSuicide = false;
  // Suicide: the screen shows a short, calm support line instead of any detail.
  std::string careNote;
  std::string epitaph; // empty if no stone or no epitaph
  LegacyLedgerVM ledger;
  bool bRunEnded = false;
  // Nobody is left to be born as: the town plays out its last years unseen
  // (RebirthPlan::epilogue) before the run ends.
  bool bEpilogue = false;
  std::string epilogueText;
  RunEnd runEnd = RunEnd::None;
  std::string runEndTitle; // "Extinction"
  std::string runEndText;
};

// The incarnation that died most recently (soul.current is cleared at death).
PersonId lastIncarnation(const World& w, SoulId soul);
DeathVM buildDeath(const World& w, SoulId soul);

// --- Time-skip --------------------------------------------------------------

struct TownSnapshot {
  bool valid = false;
  SoulId soul = kNone;
  PersonId self = kNone;
  Day day = 0;
  int year = 0;
  int population = 0;
  size_t factCount = 0;
  size_t historyCount = 0;
  YearCounters thisYear;
  TownCulture culture;
  struct BuildingState {
    BuildingId id = kNone;
    BuildingKind kind = BuildingKind::House;
    std::string name;
    BuildingStage stage = BuildingStage::Pristine;
    bool open = true;
    int generation = 0;
    bool pastHome = false;
  };
  std::vector<BuildingState> buildings;
  struct KnownPerson {
    PersonId id = kNone;
    double familiarity = 0.0, affinity = 0.0;
    RelationLabel label = RelationLabel::Acquaintance; // to the dying self, at death
  };
  std::vector<KnownPerson> known; // the dying self's people, alive at death
};

constexpr double kKnewFamiliarity = 0.3;
TownSnapshot captureTownSnapshot(const World& w, SoulId soul, double knewFamiliarity = kKnewFamiliarity);

enum class BuildingChangeKind : uint8_t { StageChanged, Rebuilt, Opened, Closed, Built };

struct BuildingChangeVM {
  BuildingId id = kNone;
  BuildingChangeKind kind = BuildingChangeKind::StageChanged;
  bool pastHome = false;
  std::string text;
  int significance = 0;
};

struct KnewPersonVM {
  PersonId id = kNone;
  std::string name;
  RelationLabel label = RelationLabel::Acquaintance; // to the previous self
  std::string labelText;
  bool alive = false;
  bool leftTown = false;
  int birthYear = 0;
  int deathYear = 0; // 0 if alive
  int ageNow = 0;    // or age at death
  std::string line;  // "Ruth Hale (Friend). Died in Year 61, aged 70."
};

struct CultureDeltaVM {
  std::string name; // "Trust"
  double before = 0, after = 0, delta = 0;
  std::string text; // "The town trusts more than it did." (empty if small)
};

struct HeadlineVM {
  FactId fact = kNone;
  int year = 0;
  std::string text;
};

struct TimeSkipVM {
  bool valid = false;
  int gapYears = 0;
  std::string title; // "34 years later"
  int startYear = 0, endYear = 0;
  int populationBefore = 0, populationAfter = 0;
  int birthsInGap = 0, deathsInGap = 0;
  std::vector<BuildingChangeVM> buildingChanges; // <= kMaxBuildingChanges
  std::vector<KnewPersonVM> peopleYouKnew;       // <= kMaxPeopleYouKnew
  std::vector<CultureDeltaVM> culture;           // five values
  std::vector<HeadlineVM> headlines;             // <= kMaxHeadlines
};

constexpr int kMaxBuildingChanges = 5; // the town is discovered, not listed
constexpr int kMaxPeopleYouKnew = 8;
constexpr int kMaxHeadlines = 3;

TimeSkipVM buildTimeSkip(const TownSnapshot& before, const World& after, SoulId soul);

// --- Rebirth ----------------------------------------------------------------

struct BirthCandidateVM {
  PersonId mother = kNone, father = kNone;
  std::string familyName;
  std::string motherName, fatherName;
  std::string home;
  Day due = kNone;
  bool bTiedToPastLife = false;
  std::string tieNote; // player-only
};

struct RebirthVM {
  bool valid = false;
  PersonId person = kNone;
  std::string name;
  std::string birthDate;
  int birthYear = 0;
  PersonId mother = kNone, father = kNone;
  std::string motherName, fatherName;
  std::string houseName;
  int lifeNumber = 0;
  int gapYears = 0;
  std::string gapTitle; // "34 years later"; empty for the first life
  bool bCausalLoop = false;
  std::string causalRuleId;   // "own_father"
  std::string causalTitle;    // "Your Own Father"
  std::vector<BirthCandidateVM> candidates;
  // The omens of the life that ended were all met, so the player picks the
  // birth (RebirthPlan::choiceUnlocked while the afterlife runs).
  bool bChoiceUnlocked = false;
  // There is a real pick to make: unlocked and at least one candidate (the
  // player may also leave it to fate: PlayerAgent::chooseBirth returns -1).
  bool bHasChoice = false;
  // This life was picked by the player (Soul::lastBirthChosen).
  bool bChosenByPlayer = false;
};

// Women expecting within the next `windowDays` (by due date, then id): a
// preview of who might be next. The real birth choice is the `mothers` list
// the sim passes to PlayerAgent::chooseBirth; pass that to buildRebirth.
std::vector<PersonId> expectingMothers(const World& w, int windowDays);
BirthCandidateVM buildBirthCandidate(const World& w, SoulId soul, PersonId mother);
RebirthVM buildRebirth(const World& w, SoulId soul, const std::vector<PersonId>& candidateMothers = {});

// --- Achievements -----------------------------------------------------------

enum class AchievementCategory : uint8_t { Life, Legacy, Knowledge, CausalLoop, TownFate };
const char* toString(AchievementCategory c);

struct AchievementDef {
  const char* id;          // exactly the string the sim grants
  // Narrative's id: the text is the string table ItsHistory.Narrative_Achievements,
  // rows achievements.<textKey>.name / .description / .hiddenDescription (UI-28).
  const char* textKey;
  AchievementCategory category;
  bool bHiddenUntilEarned;
  bool bInSim;             // the sim can grant it today
};

const std::vector<AchievementDef>& achievementCatalog();
const AchievementDef* findAchievement(const std::string& id);
// The shown text, from Narrative's table (the id when the table is missing).
std::string achievementName(const AchievementDef& d);
std::string achievementDescription(const AchievementDef& d);
// Shown while a hidden achievement is not yet earned: Narrative's teaser, else
// a plain line. achievementHiddenName() is the "???" for its name.
std::string achievementHiddenDescription(const AchievementDef& d);
std::string achievementHiddenName();

struct AchievementVM {
  std::string id;
  std::string name;
  std::string description;
  AchievementCategory category = AchievementCategory::Life;
  bool earned = false;
  bool hidden = false; // show as a locked mystery
};

struct AchievementsVM {
  std::vector<AchievementVM> items; // catalog order, then designer-added rules, then unknowns
  int earned = 0;
  int total = 0;
};

AchievementsVM buildAchievements(const World& w, SoulId soul);

} // namespace ui
} // namespace ih
