// IT'S HISTORY - a game by Apoth/TP. Cinematics studio (CIN-01).
//
// The time-skip sequence between two lives, as plain numbers: a plan built
// once when the sim has resolved the gap, then sampled every frame. Unreal
// (Game/Source/ItsHistoryCinematics) turns a sample into a camera, a grade
// blend, building wear and cues for UI, Audio and VFX. Nothing here reads the
// sim: the game copies what it needs from FIHTimeSkipView into SkipInput.
//
// Shape of a normal gap (SkipKind::Gap):
//   Lift     the camera rises from where the life ended to a high view of town
//   Years    the counter rolls from the death year to the birth year; seasons
//            race past, buildings wear (each on its own window), up to three
//            headlines get a card while the counter slows on their year
//   Title    "N years later" holds over the town as it is now
//   Descend  the camera drops to the house the new life is born into
// A causal loop (gap 0, SkipKind::Loop) skips the years: an Echo pulse at the
// place of death, then straight to the birth. When nobody is left to be born
// as (SkipKind::RunEnd), the years roll for the epilogue and the picture fades.
//
// Rules: deterministic (no randomness at all: per-building variety comes from
// a hash of the building id), no exp/pow/log/trig, no exceptions or RTTI.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ihcine {

struct Vec3 {
  double x = 0, y = 0, z = 0;
};

enum class SkipKind { Gap, Loop, RunEnd };

// Beats in play order. Loop replaces Lift/Years/Title; Epilogue follows Title
// when the run ends (and there is no Descend).
enum class Beat { Lift, Years, Title, Descend, Loop, Epilogue, Done };
const char* beatName(Beat b);

struct SkipHeadline {
  int64_t fact = -1;        // FIHFactView::Id
  int year = 0;             // FIHFactView::Year
  double significance = 0;  // 0..1
};

struct SkipBuilding {
  int id = -1;              // sim building id
  double wearBefore = 0;    // 0 new .. 1 ruin (1 - condition/100 before the gap)
  double wearAfter = 0;     // after the gap
};

// What the camera sees: where it is, what it looks at, lens.
struct CameraPose {
  Vec3 position;
  Vec3 target;
  double fovDeg = 40;
  double fstop = 4;
  double focusCm = 1000;    // |position - target|
};

struct SkipInput {
  SkipKind kind = SkipKind::Gap;
  int fromYear = 0, toYear = 0;            // gap = toYear - fromYear (forced to 0 for Loop)
  int populationBefore = 0, populationAfter = 0;
  int startSeason = 0, endSeason = 0;      // 0 spring .. 3 winter, at the death and at the birth
  std::vector<SkipHeadline> headlines;     // any order; the plan picks and sorts
  std::vector<SkipBuilding> buildings;
  // World positions in cm (Unreal axes, Z up).
  Vec3 deathPlace;                         // where the life ended (the camera's focus)
  Vec3 birthPlace;                         // the new life's home door (ignored for RunEnd)
  Vec3 townCentre;
  double townRadiusCm = 30000;
  // The gameplay camera when Dying ended, so the lift starts exactly there.
  bool hasStartPose = false;
  CameraPose startPose;
  // Seconds the lift already played while the sim resolved the gap (see liftPose).
  double preRollSeconds = 0;
  // Settings > Reduce motion: no orbit, fades instead of camera moves.
  bool reduceMotion = false;
};

// Every tunable number. Data/Cinematics/timeskip.json is tuningToJson(defaultSkipTuning()).
struct SkipTuning {
  // Years beat length by gap: piecewise linear through these points, clamped at
  // both ends. Matches the Audio bible's "The Years" cue: grows with the log of
  // the gap, about 5 s for 2 years and 14 s for 80.
  std::vector<std::pair<double, double>> yearsSecondsByGap = {
      {2, 5.0}, {5, 7.2}, {10, 8.9}, {20, 10.6}, {40, 12.3}, {80, 14.0}};
  double liftSeconds = 2.5;
  double titleSeconds = 2.6;
  double descendSeconds = 3.2;
  double loopHoldSeconds = 2.6;
  double loopDescendSeconds = 2.2;
  double epilogueSeconds = 5.0;
  double preRollMaxFraction = 0.6;   // the lift plays at most this far while the sim resolves
  // Headline cards.
  int maxCards = 3;                  // UI rule: at most 3 headlines
  double cardSeconds = 2.4;
  double cardGapSeconds = 0.2;
  double headlineDwellSeconds = 0.8; // the counter crawls through a headline's year this long
  double dwellMaxShare = 0.12;       // ...but never more than this share of the years beat each
  // Seasons racing past: at most this many years of seasons are shown.
  double seasonYearsCap = 12;
  // Buildings: each wears over its own window; 0 = all at once, 0.5 = windows start across the first half.
  double wearSpread = 0.35;
  // Grade: Echo weight held through the years (the skip blends through Echo, Art bible 8).
  double echoDuringYears = 0.65;
  // Camera.
  double startBoomCm = 650, startHeightCm = 320;   // used when there is no start pose
  double endBoomCm = 900, endHeightCm = 420;
  double targetHeightCm = 100;
  double overviewDistance = 1.0;   // x town radius, horizontal
  double overviewHeight = 0.55;    // x town radius
  double titlePushIn = 0.06;       // the overview creeps in this share during the title
  double orbitDegreesPerYear = 1.2;
  double orbitDegreesMin = 12, orbitDegreesMax = 70;
  double fovClose = 40, fovOverview = 28;
  double fstopClose = 4, fstopOverview = 8;
  // Audio: bell strikes, one per decade of the gap (rounded), 1..8, at least this far apart.
  double bellMinSpacingSeconds = 0.9;
};

SkipTuning defaultSkipTuning();
std::string tuningToJson(const SkipTuning& t);
// Reads a JSON object written like tuningToJson. Unknown keys are an error,
// missing keys keep their value. On failure returns false, sets error and
// leaves `t` unchanged.
bool applyTuningJson(const std::string& text, SkipTuning& t, std::string& error);

struct Segment {
  Beat beat = Beat::Done;
  double start = 0, end = 0;
};

// The counter's progress through the gap (0..1) at absolute times; linear
// between keys, eased into the first and out of the last.
struct YearKey {
  double t = 0, progress = 0;
};

struct HeadlineCard {
  double start = 0, end = 0;
  int headline = -1;  // index into SkipInput::headlines
  int64_t fact = -1;
  int year = 0;
};

struct BuildingTrack {
  int id = -1;
  double start = 0, end = 0;  // wear moves from before to after across this window
  double stageAt = 0;         // swap stage-driven dressing here (window midpoint)
  double wearBefore = 0, wearAfter = 0;
};

// Cue ids: skip.lift, skip.years (arg = years beat ms), skip.bell (arg = strike
// index), skip.headline (arg = card index), skip.title (arg = gap years),
// skip.descend, skip.land, skip.loop, skip.nobody_left, skip.end.
struct Cue {
  double time = 0;
  std::string id;
  int arg = 0;
};

struct SkipPlan {
  SkipKind kind = SkipKind::Gap;
  int fromYear = 0, toYear = 0, gapYears = 0;
  int populationBefore = 0, populationAfter = 0;
  int startSeason = 0, endSeason = 0;
  bool reduceMotion = false;
  double duration = 0;
  double liftSkipped = 0;          // lift seconds already played before the plan began
  std::vector<Segment> beats;      // in order, covering [0, duration]
  std::vector<YearKey> yearKeys;   // empty when no years roll
  std::vector<HeadlineCard> cards; // in time order
  std::vector<BuildingTrack> buildings;
  std::vector<Cue> cues;           // in time order
  double titleStart = 0, titleEnd = 0;
  double skipToTime = 0;           // where "skip" jumps (start of Descend / Epilogue)
  // Camera anchors.
  CameraPose liftFrom, overviewFrom, overviewTo, landAt;
  Vec3 orbitCentre;
  double orbitDegrees = 0;
  double seasonSpan = 0;           // seasons shown across the years (capped)
  SkipTuning tuning;
};

struct SkipFrame {
  double time = 0;
  Beat beat = Beat::Done;
  double beatAlpha = 0;        // 0..1 through the current beat
  double sequenceAlpha = 0;    // 0..1 through the whole plan
  double yearsProgress = 0;    // 0..1 through the gap (0 in Lift, 1 from Title on)
  int yearShown = 0;           // what the counter reads
  int populationShown = 0;
  double seasonPhase = 0;      // 0..4 wrapping; 0 spring, 1 summer, 2 autumn, 3 winter
  // Grade weights (sum 1): the old life's grade, Echo, the new life's grade.
  double oldGrade = 1, echo = 0, newGrade = 0;
  double fade = 0;             // 0 picture .. 1 black
  int card = -1;               // index into SkipPlan::cards on screen, or -1
  double cardAlpha = 0;        // 0..1 in/out
  bool titleVisible = false;
  CameraPose camera;
};

// Built once when the gap is resolved.
SkipPlan planTimeSkip(const SkipInput& in, const SkipTuning& t);
// Any time; clamped to [0, duration].
SkipFrame sampleTimeSkip(const SkipPlan& plan, double t);
// A building's wear (0..1) at time t; index into plan.buildings.
double buildingWearAt(const SkipPlan& plan, size_t index, double t);
// Cues with t0 < time <= t1 (t0 < 0 includes cues at 0).
std::vector<Cue> cuesBetween(const SkipPlan& plan, double t0, double t1);

// While the sim resolves the gap the plan does not exist yet: play the lift
// from here (s seconds since Dying ended). It stops rising at
// preRollMaxFraction of the lift and holds there; pass the same s as
// SkipInput::preRollSeconds and the plan continues seamlessly. With reduced
// motion the lift is a cut under a dip to black: `fade` (if given) gets it.
CameraPose liftPose(const SkipInput& in, const SkipTuning& t, double s, double* fade = nullptr);

// Helpers shared with tests and Unreal.
double yearsSeconds(const SkipTuning& t, int gapYears);
int bellStrikes(int gapYears);
double wearWindowHash(int buildingId);  // 0..1, stable per id

}  // namespace ihcine
