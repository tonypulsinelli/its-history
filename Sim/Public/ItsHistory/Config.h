#pragma once
// Every tunable number in the simulation lives here, so the design crew can
// tune from data (Config/*.json) without code changes. Defaults follow the
// design bible's Proposal values where it gives one.
#include "ItsHistory/Types.h"

#include <string>
#include <vector>

namespace ih {

struct WorkplaceDef {
  std::string name = "General Store";
  int jobSlots = 4;
  double wageMultiplier = 1.0;
  double minEducation = 0.0;   // 0..1
  int minPopulationToOpen = 20; // a shrinking town loses shops first
};

// A place in town that isn't a home or a workplace (town.json landmarks with a
// simName): a bar, a church, a drive-in, the falls. Built ones wear and get
// repaired from the treasury like other public buildings, and close when the
// town is too small to keep them; natural ones (the falls, a lake) never change.
struct LandmarkDef {
  std::string name = "Landmark";
  int minPopulationToOpen = 0;
  bool natural = false;
};

// A yearly town event (town.event == '<name>' in life events): held from
// startDayOfYear for lengthDays (day 0 = the first day of spring; seasons are 91
// days), if the town has at least minPopulation people when the window opens.
// Windows should start on a week boundary (a multiple of 7) and last at least
// 7 days, or no weekly tick falls inside them.
struct TownEventDef {
  std::string name = "event";
  std::string title = "The event"; // for the fact ("The Pike Derby was held")
  int startDayOfYear = 0;
  int lengthDays = 7;
  int minPopulation = 0;
};

struct GapBucket {
  int minYears = 2;
  int maxYears = 80;
  double weight = 1.0;
};

// A data-driven causal loop: "condition set plus an override" (design bible).
// When the player's incarnation dies, each enabled rule is checked in order.
// The first rule whose conditions hold forces the next incarnation.
struct CausalRuleDef {
  std::string id = "own_father";
  std::string achievement = "Your Own Father";
  bool enabled = true;
  // How the deceased relates to the parents of the target unborn child:
  //   "parent"      - the deceased is a biological parent of the unborn child
  //   "grandparent" - the deceased is a biological grandparent
  //   "any_birth"   - no family tie (see fixedGapYears)
  //   "born_in_house" - Your Own Heir: the deceased's will has the clause
  //                   first_child_born_in_house and they had a home; the first
  //                   child born to that house's household takes the soul, if kin
  //                   still hold it and the birth falls in the normal gap window
  std::string relation = "parent";
  // Required sex of the deceased: "any", "male" or "female".
  std::string deceasedSex = "male";
  // The deceased must die this many days before the birth (inclusive range).
  // 0 means "died the day the child was born" (e.g. in childbirth).
  int minDaysBeforeBirth = 0;
  int maxDaysBeforeBirth = 90;
  // Death causes that never satisfy the rule.
  std::vector<std::string> excludedCauses{};
  // Suicide never satisfies the rule, so it isn't rewarded (bible Proposal).
  bool excludeSuicide = true;
  // If set, the death must be of this kind, as the sim decided it (toString of
  // DeathKind, e.g. "childbirth" for Your Own Mother). Cause text can't fake it.
  std::string requiredDeathKind;
  // Death-place loops (e.g. Marrow's Bet): the cause must start with requiredCause,
  // the death must be at requiredPlace (Person::deathPlace), and, with
  // requiresDareWitness, someone living must have dared them (Person::daredBy).
  std::string requiredCause;
  std::string requiredPlace;
  bool requiresDareWitness = false;
  // relation "any_birth": no family tie; the gap is exactly fixedGapYears and the
  // soul takes the first birth due on or after that day (no player choice).
  int fixedGapYears = 0;
  // relation "enemy_household" (Haunting): checked after the gap roll, only when no
  // other rule held. The deceased had a living sworn enemy (their affinity at or
  // below social.enemyThreshold); the rolled gap must be at most windowYears, and
  // the soul takes the first birth from then until death + windowYears into a
  // household with a living sworn enemy in it, or with one as a parent.
  int windowYears = 0;
  // Rarity (QA-16, Tony: "make Came Up Laughing rare"). The deceased must be at
  // least this old (0 = any age); with oncePerRun the soul can fire the rule only
  // once a run; and once every other condition is met the sim rolls `chance`
  // (World::rng). A failed roll means the normal gap roll, as if it never applied.
  int minAgeYears = 0;
  bool oncePerRun = false;
  double chance = 1.0;
  // relation "any_birth" with gapFrom "dead_letter" (Return to Sender): the deceased
  // left a sealed dead letter to their soul, due at least minGapYears and at most
  // maxGapYears after the death; the soul takes the first birth on or after the
  // earliest such delivery day, as long as the letter survives in the archive.
  // relation "killer_child_or_grandchild" (Family Resemblance): the deceased was
  // killed (DeathKind Killed) by someone they held at or below social.enemyThreshold;
  // after the minimum gap the soul takes the first child born to the killer or to
  // one of the killer's children. Breaks when the killer is gone and no such child
  // is on the way.
  std::string gapFrom;
  // Every other met rule skips the gap: it is the only way past the 2-year minimum.
};

struct TownConfig {
  // The era is one blended look (modern with 80s-90s elements), not an advancing
  // calendar, so years are counted from the town's founding: "Year 1", "Year 34".
  int startYear = 1;
  std::string yearPrefix = "Year ";
  int initialHouseholds = 34;
  int houses = 46;
  int maxHouses = 120;
  // House addresses from the town plan (Data/Town/lots.json, via applyTownLots):
  // founding houses in order, then houses the town builds as it grows.
  // Empty, or run out: the built-in names ("2 Elm Street", "94 New Road").
  std::vector<std::string> houseAddresses;
  std::vector<std::string> newHouseAddresses;
  std::vector<WorkplaceDef> workplaces{
      {"Hollow Creek Farms", 20, 0.85, 0.0, 0},
      {"Lumber Mill", 12, 1.0, 0.1, 25},
      {"Corner Store", 6, 0.95, 0.2, 30},
      {"Diner", 5, 0.9, 0.0, 35},
      {"Clinic", 4, 1.5, 0.7, 60},
      {"Newspaper", 3, 1.2, 0.6, 70},
      {"Auto Shop", 8, 1.1, 0.3, 45},
  };
  // Names are town.json simName values (Data/Narrative/town.json landmarks).
  std::vector<LandmarkDef> landmarks{
      {"The Undertow", 40, false},    {"The Falls", 0, true},   {"St. Agnes", 15, false},
      {"Rivoli Drive-In", 80, false}, {"Quarry Lake", 0, true}, {"Water Tower", 0, false},
      {"Riverbend Mall", 70, false},  {"Iron Bridge", 0, false},
  };

  int schoolMinChildren = 6; // then the school closes
};

struct PopulationConfig {
  int adultAge = 18;
  int elderAge = 61;
  int schoolStartAge = 5;
  int schoolEndAge = 18;
  int retireAge = 65;
  int maxAge = 105;
  // Annual mortality = base + gompertzA * exp(gompertzB * age)
  double mortalityBase = 0.002;
  double gompertzA = 0.00005;
  double gompertzB = 0.085;
  double infantMortality = 0.02;      // first year
  double maternalMortality = 0.006;   // per birth; baby survives
  double illnessMortalityFearScale = 0.0; // reserved
  double immigrationFamiliesPerYear = 0.9;
  int immigrationMinPopulation = 12;  // nobody moves to a dying town
  int immigrationFullPopulation = 60; // below this, the town attracts proportionally fewer
  double emigrationHomelessPerYear = 0.12;
  double emigrationFearPerYear = 0.02;
  double emigrationPovertyPerYear = 0.03;
};

// Health (Apoth): how long a life lasts depends on medicine, a person's
// propensity for disease, and accidental or intentional deaths caused by others.
struct HealthConfig {
  double frailtyEffect = 1.0;         // illness risk x (1 - effect/2 .. 1 + effect/2) by frailty
  double medicineEffect = 0.4;        // illness risk cut by this much at full medicine use
  double npcMedicineBase = 0.3;       // NPC medicine use = base + conscientiousness * scale
  double npcMedicineScale = 0.5;
  double noClinicMedicineFactor = 0.4; // medicine is less available when the clinic is closed
  int playerMedicineDays = 364;       // how long one takeMedicine() keeps you on medicine
  // QA-08: a course costs one action and this much from the household, and can't
  // be renewed while more than medicineRenewDays of it are left.
  double medicineCourseCost = 50.0;   // about five weeks of a base wage
  double noClinicMedicineCostFactor = 2.0; // dearer when the clinic is closed
  int medicineRenewDays = 30;
  double accidentPerYear = 0.0015;
  double accidentCausedByOtherShare = 0.35; // share of accidents someone else caused
  double violenceThreshold = -0.75;   // mutual hatred at or below this can turn deadly
  double violencePerEnemyPerYear = 0.004; // scaled up by town fear
  double killingOpinionHit = 0.5;     // what hearing of a killing does to your view of the killer
  // Risks (Tony, 2026-12-16: lower odds and a cooldown). The plain takeRisk(what)
  // is a dare at plainRiskDanger (0.6: about 5%). After any risk, the next is
  // refused for riskCooldownDays (91 = one season, one played day).
  double plainRiskDanger = 0.6;
  int riskCooldownDays = 91;
  // A dare at a place with nobody named: the one who dared you is your closest
  // living friend within this many years of your age (else nobody).
  double dareFriendMaxAgeGap = 10.0;
  // takeRisk(what, danger): death chance = deathChanceAtFullDanger x danger^riskDangerExponent,
  // so a low-danger dare is rarely fatal (0.2 -> 0.2%, 0.5 -> 3%, 1.0 -> 25%).
  double deathChanceAtFullDanger = 0.25;
  int riskDangerExponent = 3;
  // setLifestyle(healthScore 0..1): illness risk x lifestyleWorst at 0, x1 at 0.5, x lifestyleBest at 1.
  double lifestyleBest = 0.6;
  double lifestyleWorst = 1.8;
  std::string clinicWorkplace = "Clinic"; // the workplace whose opening makes medicine easy to get
};

// Life-length presets (Apoth): players pick how long a life takes in real time.
struct PacePreset {
  std::string name = "Standard";
  double realHoursPerLife = 18.0;
};

struct PacingConfig {
  double referenceLifeYears = 80.0; // a typical full life the presets are sized for
  std::string defaultPreset = "Standard";
  // "Demo" (SIM-05, for the M1 demo GPL-06): a whole life in about 30-45 real
  // minutes. Not offered on the new-run screen; the demo build picks it by name.
  std::vector<PacePreset> presets{{"Brisk", 12.0}, {"Standard", 18.0}, {"Unhurried", 24.0}, {"Demo", 0.625}};
};

struct SocialConfig {
  int interactionsPerWeek = 2;
  double householdWeight = 4.0;
  double peerWeight = 2.0;    // classmates / coworkers
  double neighborWeight = 1.0;
  double romanceSeekWeight = 2.0; // singles looking for someone (scaled by romanticism)
  double affinityStep = 0.05;
  double familiarityStep = 0.03;
  double compatibilityScale = 1.0;
  double argumentBaseChance = 0.08;
  double enemyThreshold = -0.4;
  double friendThreshold = 0.45;
  double opinionDecayPerYear = 0.04; // toward neutral, for people you no longer see
  // SIM-22 (keepToYourself): each week, everyone outside the household forgets a
  // little of a character who keeps to themselves (familiarity toward them drops
  // by this much), and a social life event casts them only at this chance.
  double keepToSelfFadePerWeek = 0.01;
  double keepToSelfCastChance = 0.25;
};

struct RomanceConfig {
  int minAge = 18;
  int maxAgeGapYears = 12;
  double attractionMinAffinity = 0.2;
  double romanceStep = 0.07;
  double courtingThreshold = 0.35;
  double bondThreshold = 0.7;
  double weddingChancePerYear = 0.35;
  // A couple the yearly roll decides will marry is married this many weeks later
  // (World::weddings holds the date), unless they part, die or leave first.
  int weddingDelayWeeks = 8;
  double breakupAffinity = -0.15;
  double breakupChancePerYear = 0.05;
  int fertileMinAge = 18;
  int fertileMaxAge = 44;
  double conceptionChancePerWeek = 0.025;
  double crowdedConceptionMultiplier = 0.45; // couples without their own home
  int pregnancyDays = 273;
  double baseDesiredChildren = 4.6;          // scaled by familyDesire
  // QA-20 (Long Table): when the player wants a child, a partner who is fond of
  // them (affinity at least partnerYieldMinAffinity) goes along for up to this many
  // more children than they wanted themselves.
  int partnerYieldExtraChildren = 3;
  int partnerYieldMaxChildren = 8; // ...but never past this many in all (QA saw 12)
  double partnerYieldMinAffinity = 0.4;
  double traitInheritanceNoise = 0.12;
  // SIM-06: orientation, fixed at birth from Person::seed (no random draw; see
  // sys::attractedTo). These shares of people are drawn only to their own sex, and
  // to both sexes; everyone else only to the other sex.
  double sameSexOnlyShare = 0.05;
  double bothSexesShare = 0.05;
  // SIM-06 adoption, once a year (sys::yearlyAdoptions). A couple living together in
  // a home, both grown and at most adoptMaxAge, who want a child: same-sex couples,
  // or a man and a woman with no child together after this many years as a couple.
  int adoptAfterYearsTogetherNoChildren = 5;
  int adoptMaxAge = 50;
  double adoptChancePerYear = 0.4; // one roll per such couple a year
  // With no orphan in town to take in, they adopt a baby from away this often.
  double adoptInfantFromAwayChance = 0.8;
  int adoptMaxChildren = 3;  // children of either partner plus adopted, at most
  double adoptionCost = 100; // from household wealth (paid to the town); a couple short of it waits
};

struct EconomyConfig {
  double baseWagePerWeek = 10.0;
  double livingCostPerMemberPerWeek = 2.2;
  double taxRate = 0.15;
  double houseRepairCostPerPoint = 1.5;
  double publicRepairCostPerPoint = 2.0;
  double newHouseCost = 900.0;
  double rebuildHouseCost = 450.0;
  double defaultLotPrice = 800.0; // PlayerApi::buyLot when build mode gives no price
  // A fallen landmark (bar, drive-in, mall) the town has grown back into, paid by the treasury.
  double rebuildLandmarkCost = 1200.0;
  // PlayerApi::startBusiness: reopen a closed workplace under the player's name.
  double startBusinessCost = 800.0;
  double schoolEducationPerWeek = 0.0019; // scaled by intelligence
  double startingWealthPerHousehold = 120.0;
  double startingTreasury = 800.0;
  // QA-23: public buildings and landmarks aren't repaired while the treasury is below this.
  double publicRepairReserve = 400.0;
  // QA-23: hard times = population under this share of its peak, prosperity under
  // hardTimesProsperityBelow, or the treasury under publicRepairReserve. In hard times
  // Town Hall can burn down (chance per year); once times recover the town rebuilds it.
  double hardTimesPopulationShare = 0.5;
  double hardTimesProsperityBelow = 0.3;
  double townHallFireChancePerYear = 0.02;
  double rebuildTownHallCost = 2000.0;
  // A town that shrank for good stays in hard times; it rebuilds a fallen hall
  // anyway once it has been down this long (if prosperity and the treasury allow).
  int townHallRebuildAfterYears = 20;
};

// Careers (SIM-12): levels 1-5 at one workplace, promotions and firings rolled yearly.
struct CareerConfig {
  int maxLevel = 5;
  double wageStepPerLevel = 0.18;    // wage x (1 + step x (level - 1))
  int yearsPerPromotion = 3;          // at least this long at a level
  double promoteAbove = 0.6;          // performance needed to be considered
  double promoteChance = 0.5;         // per year, once considered
  double fireBelow = 0.25;            // performance this low risks the sack
  double fireChance = 0.3;            // per year
  int jobBarDays = 91;                // after quitting or a firing: a season without a job
  // An NPC's performance (the player's comes from setWorkPerformance).
  double npcConscientiousness = 0.5;
  double npcAmbition = 0.3;
  double npcEducation = 0.2;
  double educationEffortMin = 0.25;   // setEducationEffort clamps to this range
  double educationEffortMax = 2.0;
};

struct BuildingConfig {
  // Condition points (0..100) per week. An abandoned house goes from well
  // kept to derelict in about 15 years and to a ruin in about 25.
  double decayOccupiedPerWeek = 0.05;
  double decayEmptyPerWeek = 0.06;
  double repairPerWeek = 0.25;
  double maintainTarget = 85.0;
  double ruinBelow = 20.0;
  double emptyLotBelow = 5.0;
};

struct KnowledgeConfig {
  double gossipChance = 0.35;
  double gossipMinSignificance = 0.35;
  int witnessHouseholdShare = 1;          // household members learn what you live
  double memoryMinFamiliarity = 0.3;      // to remember someone after they die
  double memoryFadePerYear = 0.03;
  double strongEventFadeResist = 0.6;     // strong memories fade this much slower
  double storyChancePerYear = 0.5;
  double storyRetention = 0.65;           // strength kept per retelling
  double storyWarp = 0.35;                // pull toward the teller's own feeling
  double storyMinStrength = 0.08;
  int maxMemoriesPerPerson = 40;
  double recordLegibleBelowCondition = 25.0;
  double slipWitnessSuspicion = 0.15;
  int slipMaxWitnessesCounted = 2;    // suspicion from one slip counts at most this many witnesses
  int deadLetterMaxYears = 1000;      // dead letters can be addressed this far past the founding
  // Hearing that someone sabotaged a couple (or insulted someone) sours you on them.
  double scandalOpinionHit = 0.12;
  double insultOpinionHit = 0.03;
};

struct LegacyConfig {
  double headstoneBaseChance = 0.25;
  // QA-21 (Unmarked): "knew you" = a living person with a first-hand memory of you
  // whose familiarity with you is at least unmarkedMinFamiliarity, or living kin
  // (children, partner, household). Nobody like that left: a stone only this often.
  double unmarkedMinFamiliarity = 0.7;
  double headstoneUnknownChance = 0.1;
  double headstonePerMourner = 0.15;
  double headstoneWealthBonus = 0.2;
  double hatedThreshold = -0.3;
  double defaceChanceIfHated = 0.5;
  double headstoneDecayPerYear = 0.6;   // condition points; faster if cemetery decays
  double archiveRecordDecayPerYear = 0.4;
  double houseRecordDecayPerYear = 1.2;
  double newOccupantDiscardChance = 0.3; // chance new residents throw out old papers
  int maxNewspaperItemsPerYear = 6;
  std::string newspaperWorkplace = "Newspaper"; // workplace that prints the yearly paper
  // Wills (SIM-07). The estate is the testator's share of household wealth.
  double willTownBequestShare = 0.1;  // town_bequest: this share of the estate goes to the town
  double willKeepsakeStrength = 0.6;  // keepsake: the heir's memory of the testator is at least this vivid
  double willKeepsakeWarmth = 0.2;    // ... and this much fonder
  double willSnubImpression = -0.2;   // to_enemy_nothing: the named one thinks this much less of them
  int maxEpitaphChars = 160;          // writeEpitaph refuses longer text
};

struct ReincarnationConfig {
  // Gap roll weighted toward the middle (bible: most land at 15-40 years).
  std::vector<GapBucket> gapBuckets{{2, 14, 18.0}, {15, 40, 60.0}, {41, 60, 14.0}, {61, 80, 8.0}};
  int minGapYears = 2;
  int maxGapYears = 80;
  double unfinishedThreadPull = 0.85; // gap multiplier per strong living bond (max 3)
  double weightDescendant = 2.0;
  double weightRemembersYou = 1.5;
  double birthWindowYears = 1.0; // pregnancies due within this window are candidates
  // Your Own Heir: how many generations down count as kin holding the house.
  int heirKinDepth = 4;
  // The Same Name (Narrative's loop_the_same_name): at a rebirth, a new parent who
  // fondly remembers a past self (impression and strength at least these) whose
  // headstone is still legible and undefaced names the child after them (as the
  // middle name if the name is the other sex's). Never changes which birth.
  bool sameNameEnabled = true;
  double sameNameMinImpression = 0.5;
  double sameNameMinStrength = 0.3;
  std::vector<CausalRuleDef> causalRules{
      // Apoth: the father must die on the day the child is born; it skips the gap.
      {"own_father", "Your Own Father", true, "parent", "male", 0, 0, {}, true, "", "", "", false, 0, 0},
      {"own_mother", "Your Own Mother", true, "parent", "female", 0, 0, {}, true, "childbirth", "", "", false, 0, 0},
      {"own_grandchild", "Your Own Grandchild", true, "grandparent", "any", 0, 0, {}, true, "", "", "", false, 0, 0},
      // Order = Narrative priority: parent loops, then 4 killers_cradle, 5 heir, 6 letter, 7 Falls, 8 haunting.
      // Narrative's loop_killers_cradle (priority 4).
      {"killers_cradle", "Family Resemblance", true, "killer_child_or_grandchild", "any", 0, 0, {}, true, "killed", "",
       "", false, 0, 0},
      // Narrative's loop_your_own_heir (priority 5): leave the house to the first
      // child born in it after you die, and be that child.
      {"your_own_heir", "Your Own Heir", true, "born_in_house", "any", 0, 0, {}, true, "", "", "", false, 0, 0},
      // Narrative's loop_return_to_sender (priority 6): come back when your own dead letter is delivered.
      {"return_to_sender", "Return to Sender", true, "any_birth", "any", 0, 0, {}, true, "", "", "", false, 0, 0,
       0, false, 1.0, "dead_letter"},
      // Apoth/TP kept "Came Up Laughing": go over the Falls on a dare with a living
      // witness who dared you, and come back exactly 26 years later. The place
      // decides (a dare at the Falls is a drowning), not the dare's label.
      // Tony made it rare (QA-16): only an Elder (Marrow was old: "it isn't funny
      // young"), once a run, and the river pays back one time in four.
      {"marrows_bet", "Came Up Laughing", true, "any_birth", "any", 0, 0, {}, true, "", "", "the_falls", true, 26, 0,
       61, true, 0.25},
      // Narrative's loop_haunting (priority 8): die hating someone, and if the gap
      // rolls 20 years or less, be born under their roof.
      {"haunting", "Haunting", true, "enemy_household", "any", 0, 0, {}, true, "", "", "", false, 0, 20},
  };
};

struct CultureConfig {
  double baseline = 0.5;
  double driftToBaselinePerYear = 0.04; // slow, so a culture outlives its maker
  double maxChangePerYear = 0.04;       // events can't swing a value faster than this
  double romancePerWedding = 0.02;
  double romancePerFailedBond = 0.006;
  double fearPerSabotage = 0.006;
  double fearPerFeud = 0.01;
  double prosperityFromEmployment = 0.1;
  double memoryPerRecord = 0.004;
  double trustPerFriendship = 0.0004;
};

struct AchievementConfig {
  double extinctionMinPlayerShare = 0.5; // share of failed bonds you caused
  int extinctionWindowYears = 60;        // "the town's final generations"
  int extinctionMinFailedBonds = 3;
  // When the run ends because no child was born, the town still plays out (unseen)
  // for up to this many years, so a dying town can still earn Extinction.
  int extinctionEpilogueYears = 100;
  double dynastyShare = 0.5;
  int legendHops = 4;
  int ghostTownPopulation = 20;
  int ordinaryLifeAge = 75;
};

struct NameConfig {
  // A mix of names you'd meet in a small town from the 80s to now.
  std::vector<std::string> female{"Amber", "Angela", "Ashley", "Brittany", "Carly", "Dana", "Denise", "Emma", "Erin", "Gina",
                                  "Heather", "Jenny", "Jessica", "Kayla", "Kelly", "Kim", "Lisa", "Maya", "Megan", "Michelle",
                                  "Nicole", "Paige", "Rachel", "Renee", "Sarah", "Shannon", "Stacy", "Tara", "Tina", "Zoe"};
  std::vector<std::string> male{"Aaron", "Brandon", "Brian", "Chad", "Chris", "Cody", "Corey", "Dale", "Derek", "Dustin",
                                "Eric", "Gary", "Jake", "Jason", "Jeff", "Josh", "Kevin", "Kyle", "Luis", "Marcus",
                                "Matt", "Mike", "Nate", "Ryan", "Scott", "Shane", "Travis", "Troy", "Tyler", "Wade"};
  std::vector<std::string> family{"Abernathy", "Bell", "Calloway", "Dunn", "Ellery", "Finch", "Garrow", "Hale",
                                  "Ives", "Jessop", "Kettle", "Lowry", "Marsh", "Nash", "Ortiz", "Pike",
                                  "Quill", "Reyes", "Sutter", "Thorne", "Udall", "Vance", "Whitlock", "Yoder"};
};

struct PlayerConfig {
  int actionsPerWeek = 3;
  double sabotageRomanceHit = 0.2;
  double sabotageAffinityHit = 0.12;
  double sabotageCaughtBase = 0.08; // scaled by the victims' intelligence
  double sabotageBreakupChance = 0.2;
  // Couples grow wary of rumors: each repeat within a year works less well
  // (effect / (1 + repeats * resistance)).
  double sabotageRepeatResistance = 1.0;
};

// Rebirth is random, but each life draws a few rare omens (Apoth). Fulfil all
// of them in that life and you choose your next birth from a few candidates.
// Every life's omens are written in the Almanac kept at the town hall, so
// players always have the same in-world way to find them.
struct OmenDef {
  std::string id;
  // What has to happen: friends (param = how many at once), enemy, married,
  // child, age (param = years), diaries (param = how many), past_headstone,
  // past_record, past_story, home_again.
  std::string kind;
  int param = 0;
  std::string text;
};

struct RebirthChoiceConfig {
  bool enabled = true;
  int omensPerLife = 4;
  int choices = 3; // candidate births offered when unlocked
  std::vector<OmenDef> omenPool{
      // Text = Narrative's almanacOmens[].almanac (rare_events.json), word for word.
      {"beloved", "friends", 8, "Eight at your table at once, and every one of them glad you came."},
      {"sworn_enemy", "enemy", 0, "Someone in this town will hate you, and you'll hate them right back."},
      {"vows", "married", 0, "Say \"I do\" where it counts, and let the clerk write it down."},
      {"heir", "child", 3, "Bring three children into the world, and learn all their names."},
      {"old_bones", "age", 80, "See eighty winters, and complain about most of them."},
      {"ink", "diaries", 25, "Twenty-five diaries in your own hand, kept under your own roof."},
      {"own_grave", "past_headstone", 0, "Stand at a stone on the bluff that has been expecting you."},
      {"own_hand", "past_record", 0, "Read a page in handwriting you'd swear was your own."},
      {"own_name", "past_story", 0, "Hear a secondhand story about someone you'll recognize too well."},
      {"old_roof", "home_again", 0, "Live under a roof that already knows where you keep the spoons."},
  };
};

// The life-event director (only runs once life_events.json is loaded).
struct NarrativeConfig {
  double eventChancePerWeek = 0.012;       // per townsperson: about one moment in 1.6 years
  double playerEventChancePerWeek = 0.08;  // the player's life is the one we watch
  double npcRiskAversion = 1.0;            // NPCs avoid risky choices by conscientiousness x this
  // "the new neighbor" cast: someone whose household moved in next door this many days ago or less.
  int newNeighborDays = 60;
  // Next door: same street, house numbers at most this far apart (4 = two lots either side, or across the road).
  int nextDoorNumberGap = 4;
  // wedding.attending: self knows one of the couple at least this well (familiarity, 0..1).
  double weddingGuestMinFamiliarity = 0.3;
  // pet.died holds this many days after the household's pet died.
  int petDiedDays = 30;
  // Births are attended by a clinic worker, else the eldest grown-up of this family
  // (town.json: "Nurses and midwives"), else the mother's mother.
  std::string midwifeFamily = "Bell";
};

// The town's calendar and weather (NAR-11). The sim owns them because they are
// history: who was at the Derby, whose house the river took.
//
// Storm odds: the Lighting/World data has no storm odds to mirror (checked
// 2026-12-16: Data/World/lighting_presets.json only gives each season a visual
// "wet" level, and IHAtmosphere's Wet/Snow are set from Blueprint, "no weather
// system yet"). These are the sim's own numbers; the atmosphere should read
// World::stormUntil / floodUntil rather than roll its own.
struct CalendarConfig {
  std::vector<TownEventDef> events{
      {"pike_derby", "The Pike Derby", 42, 14, 30},     // spring (days 0-90): weeks 7-8
      {"founders_day", "Founders' Day", 140, 14, 12},  // summer (days 91-181): weeks 21-22
  };
  // Weekly chance of a storm by season. One World::rng draw per week decides both
  // the storm and the flood: storm if u < chance, flood if u < chance x floodShareOfStorms.
  double stormChanceSpring = 0.06;
  double stormChanceSummer = 0.07;
  double stormChanceAutumn = 0.05;
  double stormChanceWinter = 0.03;
  double floodShareOfStorms = 0.06;   // about 2.7 storms a year x 0.06: a flood every 6 years or so
  int floodDays = 14;                  // town.flood holds this long
  double floodHouseDamage = 4.0;       // condition points off each house on a flood street
  std::vector<std::string> floodStreets{"River Street", "Mill Road"}; // house address streets by the river
};

// Household pets (pet.died, self.household.flag.pet).
struct PetConfig {
  double chancePerYear = 0.12;  // a household with a home and no pet gets one
  double lifespanYearsMin = 2.0; // drawn once when the pet arrives
  double lifespanYearsMax = 14.0;
};

// Family resemblance and past-life recognition (only with World::likeness set).
struct LikenessConfig {
  double birthRemarkChance = 0.35;       // a newborn gets looked over for an ancestor's face
  int ancestorGenerations = 3;           // grandparents (2) up to great-grandparents (3)
  int minSharedFeatures = 2;             // a newborn: fewer shared features goes unremarked
  int recognitionMinFeatures = 1;        // a past self's face: one feature is enough to haunt someone
  double recognitionChancePerYear = 0.2; // per person who remembers a past self you resemble
  double recognitionMinMemory = 0.3;     // their memory of that past self must be this vivid
  double recognitionMinFamiliarity = 0.1; // and they must know your current self this well
  double recognitionMinAge = 12.0;       // faces settle: nobody says it of a toddler
  double recognitionUncanny = 0.12;      // added to your uncanny each time
};

struct SimConfig {
  TownConfig town;
  PopulationConfig population;
  SocialConfig social;
  RomanceConfig romance;
  EconomyConfig economy;
  BuildingConfig buildings;
  KnowledgeConfig knowledge;
  LegacyConfig legacy;
  ReincarnationConfig reincarnation;
  CultureConfig culture;
  AchievementConfig achievements;
  NameConfig names;
  PlayerConfig player;
  HealthConfig health;
  PacingConfig pacing;
  RebirthChoiceConfig rebirthChoice;
  NarrativeConfig narrative;
  LikenessConfig likeness;
  CareerConfig career;
  CalendarConfig calendar;
  PetConfig pets;
};

// Applies overrides from a JSON document to cfg. Keys mirror the struct
// fields (e.g. {"romance": {"bondThreshold": 0.65}}). Unknown keys are
// reported as errors so typos are caught. Returns false on any error.
// Real seconds one simulated day should take for a pacing preset, so a
// reference life lasts the preset's hours. Unknown names use the default preset.
IH_API double realSecondsPerSimDay(const SimConfig& cfg, const std::string& preset);

IH_API bool applyConfigJson(const std::string& json, SimConfig& cfg, std::string& error);

// Reads Town's Data/Town/lots.json (schema its-history/town/lots@...) into
// cfg.town: house addresses for founding ("simPhase": "founding") and growth
// ("growth") lots, houses = founding count, maxHouses = founding + growth.
// Also checks that every sim lot for a civic building or workplace names one the
// sim has. Call before the town is generated. Returns false on any error.
IH_API bool applyTownLots(const std::string& lotsJson, SimConfig& cfg, std::string& error);

// Serializes the full config (all defaults) to JSON, for designers to edit.
IH_API std::string configToJson(const SimConfig& cfg);

} // namespace ih
