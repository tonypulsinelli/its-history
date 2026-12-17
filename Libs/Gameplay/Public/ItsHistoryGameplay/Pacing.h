// The pacing director: picks the speed a player would want so a life reads as
// chapters, offers "Skip ahead" in calm stretches and "Live out the years" in
// old age, holds the clock for moments, and never lets a causal-loop day slip
// by at Ultra. A manual speed holds until the next moment.
#pragma once

#include "ItsHistoryGameplay/Actions.h"
#include "ItsHistoryGameplay/SeasonClock.h"

#include <string>
#include <vector>

namespace ihg {

struct PacingInput {
  Stage stage = Stage::Adult;
  Activity activity = Activity::Awake;
  bool queueEmpty = true;
  bool beatPending = false;      // a school/work beat card is waiting
  MoodBand mood = MoodBand::Okay;
  bool notableNearby = false;    // a friend, family, an echo of a past life
  double calmHours = 0.0;        // played hours since anything happened
  bool moment = false;           // a milestone or other moment is happening now
  bool momentPauses = false;     // that moment's MilestoneDef::pause
  bool markedDay = false;        // a causal-loop day (isMarkedPlayedDay)
  bool playerOverride = false;   // the player picked a speed since the last moment
  Speed playerSpeed = Speed::Normal;
};

struct PacingOutput {
  Speed speed = Speed::Normal;   // in effect (Ultra already folded to Fast when awake)
  bool pause = false;            // hold the clock until the player continues
  bool offerSkip = false;        // show "Skip ahead"
  bool offerLiveOut = false;     // show "Live out the years"
};

PacingOutput direct(const PacingConfig& cfg, const PacingInput& in);

// Ultra only runs while asleep or at school/work; awake it acts as Fast.
Speed effectiveSpeed(Speed requested, Activity a);
double speedMultiplier(const PacingConfig& cfg, Speed s); // Paused = 0

// "Skip ahead" goes to the earliest target still ahead (played hours from
// dawn, may be past 24 for tomorrow). Returns the index, or -1.
struct SkipTarget {
  double playedHour = 0.0;
  std::string why; // "School", "Mara gets off work", "The baby is due"
};
int pickSkip(double nowPlayedHour, const std::vector<SkipTarget>& targets);

// Age milestones crossed going from `fromAge` (exclusive) to `toAge`
// (inclusive), in config order; and the milestone an engine event names.
std::vector<const MilestoneDef*> ageMilestonesCrossed(const GameplayConfig& cfg, double fromAge, double toAge);
const MilestoneDef* milestoneForEvent(const GameplayConfig& cfg, const std::string& event);

// Is the played day containing `today` a causal-loop day? dueDays are the sim
// days an unborn child of the player's is due (or any loop's deadline day).
// The whole played day containing a due day is marked, plus any played day
// within markDaysBefore sim days before it.
bool isMarkedPlayedDay(const SeasonClock& clock, int64_t today, const std::vector<int64_t>& dueDays,
                       double markDaysBefore);

// --- Brief cards (GPL-04) ---------------------------------------------------

// Real hours a brief.referenceLifeYears life takes at this pace (the preset's
// realHoursPerLife, read back from ih::realSecondsPerSimDay).
double presetHoursPerLife(const PacingConfig& cfg, double realSecondsPerSimDay);
// Is this pace short enough for brief cards (the sim's Demo preset)?
bool briefCards(const PacingConfig& cfg, double realSecondsPerSimDay);
// The pacing in effect at this pace: cfg itself for the normal presets; for a
// brief one, card seconds scaled or zeroed and brief.normalScale as normalScale.
// simDaysPerPlayedDay > 0: the player presets get the normalScale that makes a
// played day last pacing.normalDay's minutes at Normal (GPL-14).
PacingConfig paceFor(const PacingConfig& cfg, double realSecondsPerSimDay, int simDaysPerPlayedDay = 0);
// Real minutes one played day lasts at Normal for this pace (0 if unknown).
double normalDayMinutes(const PacingConfig& pace, double realSecondsPerSimDay, int simDaysPerPlayedDay);

// --- Life-length estimate (the headless prototype and calibration) ----------

// Ages where the sim changes stage and schedule (mirrors ih::World::stageOf and
// SimConfig::population; the UE glue fills it from the live config).
struct LifeModel {
  double childFrom = 4, adolescentFrom = 13, adultFrom = 18, elderFrom = 61;
  double schoolFrom = 5, schoolUntil = 18, workFrom = 18, retireAt = 65;
  int ageMilestones = 5;   // age milestones in a full life
  int eventMilestones = 12; // a typical life's event milestones
  Stage stageAt(double age) const;
};

enum class PlayStyle : uint8_t {
  LeanBack, // never touches speed: the director's picks only
  Skipper,  // also takes every "Skip ahead" (about 40% of free hours)
};

struct LifeEstimate {
  double realHours = 0.0;
  double normalHours = 0.0, fastHours = 0.0, ultraHours = 0.0, cardHours = 0.0;
  double playedDays = 0.0;
};

// Uses paceFor(cfg.pacing, realSecondsPerSimDay, cfg.clock.simDaysPerPlayedDay):
// the Normal day's minutes, or brief cards at a Demo pace.
LifeEstimate estimateLife(const GameplayConfig& cfg, const LifeModel& life, double realSecondsPerSimDay,
                          double lifeYears, PlayStyle style);

// One played day's clock, hour by hour from dawn (QA-05 pacing report): the
// real seconds each played hour takes at the director's speeds for `style`
// (infancy at Fast, sleep and the school or work block at Ultra, free hours at
// Normal; a Skipper takes Ultra for 40% of free hours, as estimateLife does).
// Cards are not included: the caller adds dawn, beat and milestone seconds.
struct DayPace {
  double hourSeconds[24] = {};
  double clockSeconds() const;               // the whole day
  double secondsAt(double playedHour) const; // from dawn to this played hour (0..24)
};
// secPerNormalHour: real seconds of one played hour at Normal, normalScale included
// (SeasonClock::realSecondsPerPlayedHour x pace.normalScale).
DayPace dayPace(const GameplayConfig& cfg, const PacingConfig& pace, double secPerNormalHour, Stage stage,
                const Obligation& ob, PlayStyle style);

// normalScale that makes a LeanBack life of `lifeYears` last `presetHours`
// (for a brief pace, the brief.normalScale that does).
double calibrateNormalScale(const GameplayConfig& cfg, const LifeModel& life, double realSecondsPerSimDay,
                            double lifeYears, double presetHours);

} // namespace ihg
