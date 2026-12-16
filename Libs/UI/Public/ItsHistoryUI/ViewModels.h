#pragma once
// View models: plain structs the UI layer renders. Every build* function reads
// a const World and the player's soul and never changes either (they cannot:
// they only see const references). performVerb() is the one function that
// acts, and only through PlayerApi.
//
// Player-only information (echoes of past lives) is marked bPlayerOnly. It is
// for the player's eyes, never something the character can say or use.
#include "ItsHistory/Simulation.h"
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

enum class OmenKind : uint8_t { Dream, Prophecy, Headline, Sign };
const char* toString(OmenKind k);

// Omens are the engine's rare events for this life (bible: always in the same place).
struct OmenInput {
  int id = 0;
  OmenKind kind = OmenKind::Dream;
  std::string text;
  bool fulfilled = false;
};

struct OmenVM {
  int id = 0;
  OmenKind kind = OmenKind::Dream;
  std::string kindLabel;
  std::string text;
  bool fulfilled = false;
};

// "Oct 1932" for a sim day. The sim year is 52 weeks; months are 1/12 of it.
std::string formatMonthYear(const World& w, Day d);
const char* stageLabel(LifeStage s);
// Stamp for an ink entry: "LIVED IT", "TOLD", "READ IT", "PUBLIC RECORD".
const char* sourceStamp(KnowledgeSource s);

// --- HUD ------------------------------------------------------------------

enum class NeedKind : uint8_t { Hunger, Energy, Hygiene, Social, Fun, Purpose };
const char* toString(NeedKind k);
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
  bool hasPendingOmen = false;
  OmenInput pendingOmen;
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
  std::string date;      // "Oct 1932"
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
  bool hasOmenToast = false;
  OmenVM omenToast;
};

HudVM buildHud(const World& w, SoulId soul, const HudInput& in);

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
  std::string learnedDate; // "Mar 1932"
  std::string hint;        // pencil: how to ink it
  bool bSelectable = false; // can be used in dialogue (ink only)
};

struct NotebookOptions {
  int birthChoiceCap = 3; // the bible's "two or three candidate births"
};

struct NotebookVM {
  bool valid = false;
  std::vector<NotebookEntryVM> ink;    // newest first
  std::vector<NotebookEntryVM> pencil; // most significant first
  std::vector<OmenVM> omens;           // input order
  int fulfilledOmens = 0;
  int birthChoiceCount = 0; // min(fulfilled omens, cap); < 2 means no real choice
  int birthChoiceCap = 3;
};

// Hint for turning a pencil fact into ink, chosen from its kind.
const char* inkHint(FactKind k);
NotebookVM buildNotebook(const World& w, SoulId soul, const std::vector<OmenInput>& omens = {},
                         const NotebookOptions& opt = {});

// --- Interaction wheel --------------------------------------------------------

enum class Verb : uint8_t { Talk, Joke, Flirt, Comfort, Argue, Gossip, Insult, Introduce, Sabotage };
const char* toString(Verb v);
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
  std::vector<WheelTopicVM> topics; // ink topics first, then gated past-life ones
  PersonId sabotagePartner = kNone; // whom Sabotage would split them from
  EchoNote echo;
};

constexpr int kMaxInkTopics = 24;
constexpr int kMaxGatedTopics = 8;
constexpr int kAdultAge = 18;
extern const char* const kGatedTopicReason;

WheelVM buildWheel(const World& w, SoulId soul, PersonId target);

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
  std::string cause;
  std::string epitaph; // empty if no stone or no epitaph
  LegacyLedgerVM ledger;
  bool bRunEnded = false;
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
  std::string line;  // "Ruth Hale, your friend. Died 1961, aged 70."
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
  bool bHasChoice = false;    // two or more candidates
};

// Women expecting within the next `windowDays` (by due date, then id): what
// the engine can offer as birth choices before the sim resolves the rebirth.
std::vector<PersonId> expectingMothers(const World& w, int windowDays);
BirthCandidateVM buildBirthCandidate(const World& w, SoulId soul, PersonId mother);
RebirthVM buildRebirth(const World& w, SoulId soul, const std::vector<PersonId>& candidateMothers = {});

// --- Achievements -----------------------------------------------------------

enum class AchievementCategory : uint8_t { Life, Legacy, Knowledge, CausalLoop, TownFate };
const char* toString(AchievementCategory c);

struct AchievementDef {
  const char* id;          // exactly the string the sim grants
  const char* displayName;
  const char* description;
  AchievementCategory category;
  bool bHiddenUntilEarned;
  bool bInSim;             // the sim can grant it today
};

const std::vector<AchievementDef>& achievementCatalog();
const AchievementDef* findAchievement(const std::string& id);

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
