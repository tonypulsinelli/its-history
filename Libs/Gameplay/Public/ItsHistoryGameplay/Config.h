// IT'S HISTORY - gameplay rules (a game by Apoth/TP)
// Every tunable gameplay number. Data/Gameplay/gameplay.json is a dump of
// these defaults (regenerate with `its_history_gameplay_proto --dump-config`);
// the game loads it with applyGameplayJson. Each field is listed once, in the
// struct's visit(), which both the JSON reader and writer use.
#pragma once

#include "ItsHistoryGameplay/Types.h"

#include <string>
#include <vector>

namespace ihg {

// One number per life stage (Infant, Child, Adolescent, Adult, Elder).
struct PerStage {
  double infant = 0, child = 0, adolescent = 0, adult = 0, elder = 0;
  double at(Stage s) const;
  template <class V> void visit(V& v) {
    v.num("infant", infant);
    v.num("child", child);
    v.num("adolescent", adolescent);
    v.num("adult", adult);
    v.num("elder", elder);
  }
};

// The season-day clock. One played day (one visual day/night cycle) stands for
// simDaysPerPlayedDay sim days: 364 = one year of life (Tony, 17 Dec, GPL-14:
// a played day lasts 15-20 real minutes at Normal, one day per year of life).
// It was 91 (one season, four played days a year) before GPL-14.
// Must equal UIHSettings::VisualDaySimDays. Played hour 0 is dawnHour on the
// clock face, matching FIHDate::Hour (5 AM + DayAlpha * 24).
struct ClockConfig {
  int simDaysPerPlayedDay = 364;
  double dawnHour = 5.0;
  PerStage bedtimeHour{19.5, 20.5, 23.0, 23.0, 22.0};
  PerStage wakeHour{7.0, 7.0, 7.0, 6.5, 6.0};
  template <class V> void visit(V& v) {
    v.integer("simDaysPerPlayedDay", simDaysPerPlayedDay);
    v.num("dawnHour", dawnHour);
    v.object("bedtimeHour", bedtimeHour);
    v.object("wakeHour", wakeHour);
  }
};

// A need: weight in mood, drain per played hour by stage, critical level.
struct NeedDef {
  std::string need; // "hunger" .. "purpose", in Need order
  double weight = 1.0;
  PerStage decayPerHour;
  template <class V> void visit(V& v) {
    v.str("need", need);
    v.num("weight", weight);
    v.object("decayPerHour", decayPerHour);
  }
};

struct MoodletDef {
  std::string id;
  std::string label;
  double value = 0.0; // added to mood (-1..1 scale) while active
  double hours = 4.0; // played hours it lasts
  template <class V> void visit(V& v) {
    v.str("id", id);
    v.str("label", label);
    v.num("value", value);
    v.num("hours", hours);
  }
};

struct MoodConfig {
  double criticalBelow = 0.2;     // a need under this adds criticalPenalty
  double criticalPenalty = -0.12; // per critical need
  double moodletCap = 0.6;        // moodlets together add at most +-this
  double sleepDrain = 0.3;        // asleep, every need but Energy drains at this share
  // Band upper edges on the -1..1 mood scale.
  double miserableBelow = -0.5, lowBelow = -0.15, okayBelow = 0.2, goodBelow = 0.55;
  // Added to verb success odds and school/work performance, per band.
  double modMiserable = -0.15, modLow = -0.06, modOkay = 0.0, modGood = 0.05, modGlowing = 0.10;
  template <class V> void visit(V& v) {
    v.num("criticalBelow", criticalBelow);
    v.num("criticalPenalty", criticalPenalty);
    v.num("moodletCap", moodletCap);
    v.num("sleepDrain", sleepDrain);
    v.num("miserableBelow", miserableBelow);
    v.num("lowBelow", lowBelow);
    v.num("okayBelow", okayBelow);
    v.num("goodBelow", goodBelow);
    v.num("modMiserable", modMiserable);
    v.num("modLow", modLow);
    v.num("modOkay", modOkay);
    v.num("modGood", modGood);
    v.num("modGlowing", modGlowing);
  }
};

// Something to do that changes needs. Deltas are per played hour, on top of
// the need's normal drain. Autopilot only ever picks autopilot activities, and
// none of them spends a sim action: anything that changes the town is the
// player's choice.
struct ActivityDef {
  std::string id;
  std::string label;
  std::string place = "home"; // home, tavern, park, school, work, anywhere
  std::string minStage = "infant";
  double hours = 1.0;
  bool autopilot = true;
  bool sleep = false;
  bool simAction = false; // a sim verb dressed as an activity: never Autopilot
  double hunger = 0, energy = 0, hygiene = 0, social = 0, fun = 0, purpose = 0;
  std::string moodlet; // granted when finished, "" = none
  double delta(Need n) const;
  template <class V> void visit(V& v) {
    v.str("id", id);
    v.str("label", label);
    v.str("place", place);
    v.str("minStage", minStage);
    v.num("hours", hours);
    v.boolean("autopilot", autopilot);
    v.boolean("sleep", sleep);
    v.boolean("simAction", simAction);
    v.num("hunger", hunger);
    v.num("energy", energy);
    v.num("hygiene", hygiene);
    v.num("social", social);
    v.num("fun", fun);
    v.num("purpose", purpose);
    v.str("moodlet", moodlet);
  }
};

struct StanceDef {
  std::string id; // headDown, shine, makeFriends, coast, skip
  std::string label;
  double performance = 0.0; // added to the season's performance
  double variance = 0.0;    // +- this, rolled once per season
  double social = 0.0;      // Social need per obligation hour
  double energyDrain = 1.0; // multiplies Energy drain while there
  double funDrain = 1.0;    // multiplies Fun drain while there
  double attendance = 1.0;  // share of the block actually spent there
  template <class V> void visit(V& v) {
    v.str("id", id);
    v.str("label", label);
    v.num("performance", performance);
    v.num("variance", variance);
    v.num("social", social);
    v.num("energyDrain", energyDrain);
    v.num("funDrain", funDrain);
    v.num("attendance", attendance);
  }
};

// School and work as played seasons (one played day = one season).
struct CareerConfig {
  double schoolStartHour = 8.0, schoolEndHour = 15.0; // clock-face hours
  double workStartHour = 9.0, workEndHour = 17.0;
  double basePerformance = 0.5;
  double goodAtOrAbove = 0.65;
  double poorBelow = 0.35;
  int promoteAfterGood = 2;     // good seasons in a row
  int demoteAfterPoor = 2;      // poor seasons in a row
  int fireAfterPoorAtFloor = 3; // poor seasons in a row while on level 1
  int levels = 5;
  double wagePerLevel = 0.15;   // each level above 1 adds this to the wage
  double eduMultAtZero = 0.6, eduMultAtOne = 1.4; // sim education gain multiplier
  double gradeA = 0.85, gradeB = 0.7, gradeC = 0.5, gradeD = 0.35;
  int dropOutAge = 16;
  int beatNoRepeatPlayedDays = 8; // a beat card is not dealt again within this many played days
  template <class V> void visit(V& v) {
    v.num("schoolStartHour", schoolStartHour);
    v.num("schoolEndHour", schoolEndHour);
    v.num("workStartHour", workStartHour);
    v.num("workEndHour", workEndHour);
    v.num("basePerformance", basePerformance);
    v.num("goodAtOrAbove", goodAtOrAbove);
    v.num("poorBelow", poorBelow);
    v.integer("promoteAfterGood", promoteAfterGood);
    v.integer("demoteAfterPoor", demoteAfterPoor);
    v.integer("fireAfterPoorAtFloor", fireAfterPoorAtFloor);
    v.integer("levels", levels);
    v.num("wagePerLevel", wagePerLevel);
    v.num("eduMultAtZero", eduMultAtZero);
    v.num("eduMultAtOne", eduMultAtOne);
    v.num("gradeA", gradeA);
    v.num("gradeB", gradeB);
    v.num("gradeC", gradeC);
    v.num("gradeD", gradeD);
    v.integer("dropOutAge", dropOutAge);
    v.integer("beatNoRepeatPlayedDays", beatNoRepeatPlayedDays);
  }
};

// Looking for work (GPL-12). An adult of working age with no job and not in
// school asks the sim for one (PlayerApi::applyForJob, SIM-23) at most once a
// season, in this share of seasons. The workplace is picked by pickOpening
// (Career.h): a free place first, best wage; else, with outdoWeakest, a full
// place whose weakest worker the player outperforms. The sim decides the hire.
struct JobHuntConfig {
  double autopilotChance = 1.0; // Unreal: Autopilot applies in this share of seasons
  // The sim run's scripted styles (its_history_gameplay_simrun).
  double leanChance = 1.0;
  double diligentChance = 1.0;
  double slackerChance = 0.1;
  double daredevilChance = 1.0;
  bool outdoWeakest = true; // also try a full place when the player outperforms its weakest worker
  template <class V> void visit(V& v) {
    v.num("autopilotChance", autopilotChance);
    v.num("leanChance", leanChance);
    v.num("diligentChance", diligentChance);
    v.num("slackerChance", slackerChance);
    v.num("daredevilChance", daredevilChance);
    v.boolean("outdoWeakest", outdoWeakest);
  }
};

// Job titles per sim workplace name, level 1 first.
struct LadderDef {
  std::string workplace;
  std::vector<std::string> titles;
  template <class V> void visit(V& v) {
    v.str("workplace", workplace);
    v.strings("titles", titles);
  }
};

struct DareDef {
  std::string id;
  std::string label;
  std::string place;
  std::string tier = "thrill"; // thrill, reckless, deadly
  double fun = 0.3;            // Fun gained
  double respect = 0.02;       // peers' affinity nudge (sim verb side, via the engine)
  // Reckless/Deadly: the danger passed to the sim's takeRisk(what, danger), 0..1.
  // The sim turns it into the death chance (riskDeathChance); Thrill ignores it.
  double danger = 0.0;
  template <class V> void visit(V& v) {
    v.str("id", id);
    v.str("label", label);
    v.str("place", place);
    v.str("tier", tier);
    v.num("fun", fun);
    v.num("respect", respect);
    v.num("danger", danger);
  }
};

struct DareConfig {
  int thrillMinAge = 8, recklessMinAge = 14, deadlyMinAge = 16;
  double thrillHurtChance = 0.15;    // a Hurt moodlet, never death
  // Reckless dares need the sim's per-dare danger (asked as a SIM card); until
  // the sim has it they stay hidden, so the shown danger is never a lie.
  int perPlayedDay = 2; // a played day is a year since GPL-14 (was 1 a season); the sim's risk cooldown still holds
  template <class V> void visit(V& v) {
    v.integer("thrillMinAge", thrillMinAge);
    v.integer("recklessMinAge", recklessMinAge);
    v.integer("deadlyMinAge", deadlyMinAge);
    v.num("thrillHurtChance", thrillHurtChance);
    v.integer("perPlayedDay", perPlayedDay);
  }
};

struct HabitDef {
  std::string id;
  std::string label;
  double healthPerSeason = 0.0;
  int minAge = 0;
  double performance = 0.0; // added to work/school performance
  // A harmful habit stops pushing once the score is at or below this floor, so
  // it only shortens life a little (Tony, 2026-12-16).
  double scoreFloor = -100.0;
  // A way of living rather than a vice (Keep to yourself, SIM-22):
  double socialDrain = 1.0;  // multiplies the Social need's drain while active
  bool avoidCompany = false; // Autopilot skips social activities away from home
  std::string seasonMoodlet; // started at every season close while active, "" = none
  std::string simLever;      // the sim lever the engine switches with it, "" = none ("keepToYourself")
  template <class V> void visit(V& v) {
    v.str("id", id);
    v.str("label", label);
    v.num("healthPerSeason", healthPerSeason);
    v.num("scoreFloor", scoreFloor);
    v.integer("minAge", minAge);
    v.num("performance", performance);
    v.num("socialDrain", socialDrain);
    v.boolean("avoidCompany", avoidCompany);
    v.str("seasonMoodlet", seasonMoodlet);
    v.str("simLever", simLever);
  }
};

struct HealthConfig {
  double scoreMin = -100.0, scoreMax = 100.0;
  double illnessMultAtMin = 1.5, illnessMultAtMax = 0.6; // 1.0 at score 0
  double hardLivingShare = 0.5;     // share of a season spent Miserable
  double hardLivingPerSeason = -8.0;   // per played day (a year since GPL-14; was -2 a season)
  double recoveryPerSeason = 2.0;   // drift back toward 0 when no habit pushes (per played day; was 0.5)
  template <class V> void visit(V& v) {
    v.num("scoreMin", scoreMin);
    v.num("scoreMax", scoreMax);
    v.num("illnessMultAtMin", illnessMultAtMin);
    v.num("illnessMultAtMax", illnessMultAtMax);
    v.num("hardLivingShare", hardLivingShare);
    v.num("hardLivingPerSeason", hardLivingPerSeason);
    v.num("recoveryPerSeason", recoveryPerSeason);
  }
};

struct MilestoneDef {
  std::string id;
  std::string label;
  std::string kind = "age"; // age (fires when the age is crossed) or event
  double age = 0.0;
  std::string event;        // for kind event: an engine/sim event name, e.g. "Fact.Wedding"
  bool pause = true;        // hold the clock until the player continues
  template <class V> void visit(V& v) {
    v.str("id", id);
    v.str("label", label);
    v.str("kind", kind);
    v.num("age", age);
    v.str("event", event);
    v.boolean("pause", pause);
  }
};

struct ChapterDef {
  std::string stage; // infant .. elder
  // The whole English title, kept for older readers. Unreal builds the card from
  // `name` with a localized pattern ("Chapter {Number}: {Name}"), see chapterName.
  std::string title;
  std::string name; // "First Light"; empty = taken from title (chapterName)
  template <class V> void visit(V& v) {
    v.str("stage", stage);
    v.str("title", title);
    v.str("name", name);
  }
};

// Brief cards (GPL-04): a pace preset that fits a whole life into under an
// hour (the sim's "Demo", 0.625 h) can't spend 2 s on every dawn card and 15 s
// on every school or work beat: those fixed cards alone add about an hour.
// Below `belowHoursPerLife` (real hours for a referenceLifeYears life at the
// preset's pace) the cards shrink and the clock gets its own normalScale.
// The three player presets (12, 18, 24 h) are far above it and don't change.
struct BriefCardsConfig {
  double belowHoursPerLife = 4.0;
  double referenceLifeYears = 80.0; // the sim's pacing.referenceLifeYears
  double cardScale = 0.5;           // milestone (and any kept dawn/beat) card seconds x this
  bool skipDawnCards = true;        // the season summary shows as a toast, no card
  bool skipBeats = true;            // no school/work beat card (performance from stance and mood)
  bool skipStance = true;           // keep last season's stance, no picker
  double normalScale = 2.0;         // replaces pacing.normalScale for these presets
  template <class V> void visit(V& v) {
    v.num("belowHoursPerLife", belowHoursPerLife);
    v.num("referenceLifeYears", referenceLifeYears);
    v.num("cardScale", cardScale);
    v.boolean("skipDawnCards", skipDawnCards);
    v.boolean("skipBeats", skipBeats);
    v.boolean("skipStance", skipStance);
    v.num("normalScale", normalScale);
  }
};

// Quiet seasons (QA-05, GPL-13). School and work days bring a stance picker
// and a beat card, but a life with neither (waiting for a first job, between
// jobs, retired) could go a real hour with nothing in front of the player. On a
// played day without school or work, once afterPlayedDays played days have
// passed since the last beat (a milestone, chapter card, stance picker, beat
// card, Sign band, dare), a beat card is dealt at atHour (dealQuietBeat in
// Beats.h). Never before minAge: infancy keeps its milestones only. Decks, the
// first with a card that fits: homeDeck (no school or work, before the Elder
// stage) or elderDeck, once Narrative writes them in beats.json; the deck of
// this life's last school or work day (lastDeckFallback: "back at the old
// place"); for an adult or elder, odd jobs: one of oddJobDecks at level
// oddJobLevel, picked with the gameplay rng (a shift picked up around town).
struct QuietConfig {
  int afterPlayedDays = 1;  // 0 = off (3 when a played day was a season)
  double minAge = 5.0;
  double atHour = 16.0;     // clock-face hour, in free time
  std::string homeDeck = "Home";
  std::string elderDeck = "Retired";
  bool lastDeckFallback = true;
  std::vector<std::string> oddJobDecks{"Hollow Creek Farms", "Corner Store", "Diner", "Auto Shop", "Lumber Mill"};
  int oddJobLevel = 1;
  // The sim run's --pacing-report --check: the lean style's longest quiet
  // stretch between beats at the Standard preset, real minutes, every life.
  double targetMinutes = 20.0;
  template <class V> void visit(V& v) {
    v.integer("afterPlayedDays", afterPlayedDays);
    v.num("minAge", minAge);
    v.num("atHour", atHour);
    v.str("homeDeck", homeDeck);
    v.str("elderDeck", elderDeck);
    v.boolean("lastDeckFallback", lastDeckFallback);
    v.strings("oddJobDecks", oddJobDecks);
    v.integer("oddJobLevel", oddJobLevel);
    v.num("targetMinutes", targetMinutes);
  }
};

// How long one played day lasts at Normal, real minutes (Tony, 17 Dec, GPL-14:
// "one day in the game should last 15-20 minutes"). Interpolated on the
// preset's real hours per referenceLifeYears life, clamped: Brisk (12 h) gets
// minMinutes, Unhurried (24 h) maxMinutes, Standard (18 h) halfway. This sets
// the Normal-speed scale for the player presets; brief presets (Demo) keep
// brief.normalScale, and minMinutes <= 0 falls back to pacing.normalScale.
struct NormalDayConfig {
  double minMinutes = 15.0;
  double maxMinutes = 20.0;
  double fromHours = 12.0;
  double toHours = 24.0;
  template <class V> void visit(V& v) {
    v.num("minMinutes", minMinutes);
    v.num("maxMinutes", maxMinutes);
    v.num("fromHours", fromHours);
    v.num("toHours", toHours);
  }
};

struct PacingConfig {
  double fastMultiplier = 3.0;
  double ultraMultiplier = 10.0;
  double calmHoursForSkip = 2.0;  // played hours with nothing happening
  bool pauseOnMoments = true;
  bool infancyFast = true;
  // Real seconds the player spends on cards and moments (prototype estimates).
  double dawnCardSeconds = 2.0;
  double beatSeconds = 15.0;
  double milestoneSeconds = 20.0;
  // Calibration: Normal speed is slowed by this factor so a player who leaves
  // the director alone lives a life close to the preset's hours (Apoth: 12-24
  // real hours). 1.0 = the sim's raw pace; 2.0 puts a lean-back Standard life
  // at about 18 h (its_history_gameplay_proto). See Docs/Studios/gameplay.md.
  double normalScale = 2.0;
  NormalDayConfig normalDay; // real minutes per played day at Normal (GPL-14)
  BriefCardsConfig brief; // very short presets (Demo): see BriefCardsConfig
  QuietConfig quiet;      // quiet seasons (QA-05): see QuietConfig
  template <class V> void visit(V& v) {
    v.num("fastMultiplier", fastMultiplier);
    v.num("ultraMultiplier", ultraMultiplier);
    v.num("calmHoursForSkip", calmHoursForSkip);
    v.boolean("pauseOnMoments", pauseOnMoments);
    v.boolean("infancyFast", infancyFast);
    v.num("dawnCardSeconds", dawnCardSeconds);
    v.num("beatSeconds", beatSeconds);
    v.num("milestoneSeconds", milestoneSeconds);
    v.num("normalScale", normalScale);
    v.object("normalDay", normalDay);
    v.object("brief", brief);
    v.object("quiet", quiet);
  }
};

struct SignsConfig {
  double signsFrom = 0.75;   // omen progress where the world starts hinting
  double strongFrom = 0.5;   // Sign intensity where a hint turns from Faint to Strong (SignBand)
  double markDaysBefore = 0; // loop day marking starts this many sim days before the due day
  double hintsFromAge = 7;   // Narrative's hint lines play from this age (read in the Almanac or not)
  template <class V> void visit(V& v) {
    v.num("signsFrom", signsFrom);
    v.num("strongFrom", strongFrom);
    v.num("markDaysBefore", markDaysBefore);
    v.num("hintsFromAge", hintsFromAge);
  }
};

struct GameplayConfig {
  std::string schema = "its-history/gameplay@1";
  std::string credit = "Apoth/TP";
  ClockConfig clock;
  std::vector<NeedDef> needs;
  MoodConfig mood;
  std::vector<MoodletDef> moodlets;
  std::vector<ActivityDef> activities;
  std::vector<StanceDef> stances;
  CareerConfig career;
  std::vector<LadderDef> ladders;
  JobHuntConfig jobHunt;
  DareConfig dare;
  std::vector<DareDef> dares;
  std::vector<HabitDef> habits;
  HealthConfig health;
  PacingConfig pacing;
  std::vector<MilestoneDef> milestones;
  std::vector<ChapterDef> chapters;
  SignsConfig signs;

  template <class V> void visit(V& v) {
    v.str("schema", schema);
    v.str("credit", credit);
    v.object("clock", clock);
    v.array("needs", needs);
    v.object("mood", mood);
    v.array("moodlets", moodlets);
    v.array("activities", activities);
    v.array("stances", stances);
    v.object("career", career);
    v.array("ladders", ladders);
    v.object("jobHunt", jobHunt);
    v.object("dare", dare);
    v.array("dares", dares);
    v.array("habits", habits);
    v.object("health", health);
    v.object("pacing", pacing);
    v.array("milestones", milestones);
    v.array("chapters", chapters);
    v.object("signs", signs);
  }

  // Lookups (nullptr when missing).
  const NeedDef* need(Need n) const;
  const MoodletDef* moodlet(const std::string& id) const;
  const ActivityDef* activity(const std::string& id) const;
  const StanceDef* stance(Stance s) const;
  const LadderDef* ladder(const std::string& workplace) const;
  const DareDef* dareDef(const std::string& id) const;
  const HabitDef* habit(const std::string& id) const;
  const ChapterDef* chapter(Stage s) const;
};

// The shipped defaults (also what Data/Gameplay/gameplay.json holds).
GameplayConfig defaultGameplayConfig();

// Reads JSON over `cfg` (keys missing from the JSON keep their value; an
// array in the JSON replaces the whole array). False + error on bad JSON or a
// wrong type. No exceptions.
bool applyGameplayJson(const std::string& json, GameplayConfig& cfg, std::string& error);
std::string gameplayConfigToJson(const GameplayConfig& cfg);
// Checks cross-references (six needs in order, a stance per Stance, known
// stages and tiers, sane ranges). Returns "" when valid.
std::string validate(const GameplayConfig& cfg);

bool stageFromString(const std::string& s, Stage& out);

} // namespace ihg
