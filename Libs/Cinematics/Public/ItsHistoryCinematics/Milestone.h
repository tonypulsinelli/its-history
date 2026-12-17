// IT'S HISTORY - a game by Apoth/TP. Cinematics studio (CIN-04).
//
// Milestone scenes: when a milestone fires (Narrative's beats.json
// "milestones"; Unreal hears it as UIHGameplaySubsystem::OnMoment), the camera
// leaves the gameplay follow camera for a short composed shot while life plays
// on, holds while UI shows Narrative's line, then eases back exactly onto the
// gameplay camera. Letterbox in and out. 3 to 7 seconds, never a cutscene.
//
//   EaseIn   gameplay camera -> the composed shot; letterbox and slow-mo come in
//   Hold     the shot, with a small drift of its own; UI shows the line (showText)
//   EaseOut  the shot -> the gameplay camera; letterbox and slow-mo go out
//   Done     the gameplay camera, untouched
//
// Like the time-skip: a plan built once when the milestone fires, then sampled
// every frame. Deterministic: no randomness at all (variety, such as which side
// of the subject the camera takes, comes from a hash of the person id and the
// milestone id), no exp/pow/log/trig, no exceptions or RTTI.
//
// Camera rules the plan keeps for every recipe (tests check them):
//   - the first frame is exactly startPose and the last exactly returnPose (or
//     the live gameplay pose passed to sampleMilestone);
//   - the camera never comes within minDistanceCm of the subject's body (a
//     vertical segment from subjectPlace up subjectHeightCm), nor within
//     otherMinDistanceCm of the other person's;
//   - the camera never goes below subjectPlace.z + groundMarginCm.
//   (Near the very first and last frame these yield to the gameplay camera if
//   the gameplay camera itself breaks them; it is handed back untouched.)
//
// Reduce motion: letterbox and text only. The camera never leaves the gameplay
// camera (cameraActive = false; `camera` just carries startPose -> returnPose
// linearly so it is still exact at both ends), and nothing moves that the
// player didn't move. Letterbox, the line, the Echo accent and slow-mo still play.
#pragma once

#include "ItsHistoryCinematics/TimeSkip.h"  // Vec3, CameraPose, Cue

#include <cstdint>
#include <string>
#include <vector>

namespace ihcine {

enum class ShotKind {
  PushIn,        // in front of the subject, slowly closing in
  TwoShot,       // subject and other side on, both in frame
  Wide,          // establishing wide of the place (placeDoor), the subject small in it
  LowHero,       // low, looking up at the subject
  OverShoulder,  // from behind the other person toward the subject
  HighLonely,    // high and distant, the subject alone; drifts away during the hold
};
const char* shotName(ShotKind s);                          // "push_in", "two_shot", ...
bool shotFromName(const std::string& name, ShotKind& out);  // false if unknown

enum class MilestoneBeat { EaseIn, Hold, EaseOut, Done };
const char* milestoneBeatName(MilestoneBeat b);

struct MilestoneRecipe {
  std::string id;                 // beats.json milestone id
  ShotKind shot = ShotKind::PushIn;
  double seconds = 4.5;           // whole scene, before clamping to [minSeconds, maxSeconds]
  double letterbox = 1;           // 0..1 bar weight at full (UI maps 1 to its bar height)
  double slowMo = 1;              // world time scale while held (0.1..1, 1 = none)
  double echo = 0;                // 0..1 amber Echo accent at full (omen_met, all_omens_met)
  double distance = 1;            // 0.25..4, scales the shot's boom (first_love 1.8: at a distance)
  std::string cue;                // Audio cue id: plays as "milestone.<cue>" when the hold starts
};

// Every tunable number. Data/Cinematics/milestones.json is milestoneTuningToJson(defaultMilestoneTuning()).
struct MilestoneTuning {
  double easeInSeconds = 1.1;
  double easeOutSeconds = 1.2;
  double minSeconds = 3.0, maxSeconds = 7.0;  // a recipe's length is clamped to this
  double minHoldSeconds = 0.8;                // a secondsAvailable cap shortens the eases before the hold
  double fallbackSeconds = 4.0;               // the PushIn played for an id with no recipe
  // Bodies.
  double subjectHeightCm = 170;   // used when MilestoneInput::subjectHeightCm is 0
  double lookHeightShare = 0.8;   // the shot looks at this share of the subject's height
  double minDistanceCm = 110;     // never closer to the subject's body than this
  double otherMinDistanceCm = 40; // nor to the other person's (over-the-shoulder sits near them)
  double groundMarginCm = 25;     // never lower than subject z + this
  double minSeparationCm = 40;    // other closer than this to the subject counts as absent
  // PushIn: in front of the subject, a little to one side.
  double pushInBoomCm = 360, pushInHeightCm = 160, pushInYawDeg = 18, pushInFov = 32;
  double pushInCreep = 0.12;      // the hold closes this share of the distance
  // TwoShot: perpendicular to the line between the two, from the gameplay camera's side.
  double twoShotBoomCm = 420, twoShotSpread = 1.1, twoShotHeightCm = 150, twoShotFov = 36;
  double twoShotDriftCm = 40;     // slow sideways drift along the pair during the hold
  // Wide: out in front of the place's door, looking back at the door with the subject between.
  double wideBoomCm = 2200, wideHeightCm = 800, wideYawDeg = 20, wideFov = 40, wideTargetHeightCm = 250;
  double wideCreep = 0.05;
  // LowHero: low and close, looking up.
  double lowHeroBoomCm = 280, lowHeroHeightCm = 40, lowHeroYawDeg = 25, lowHeroFov = 38;
  double lowHeroRiseCm = 15;      // the camera rises this much during the hold
  // OverShoulder: behind the other person, off one shoulder, at their eye height.
  double overShoulderBackCm = 70, overShoulderSideCm = 45, overShoulderHeightShare = 0.95, overShoulderFov = 34;
  double overShoulderDriftCm = 12;
  // HighLonely: high and distant, then further away.
  double highLonelyBoomCm = 1300, highLonelyHeightCm = 1000, highLonelyYawDeg = 30, highLonelyFov = 30;
  double highLonelyRecede = 0.10; // the hold pulls back this share of the distance
  // Lens.
  double fstopClose = 2.8, fstopWide = 8;
  // Ease: the target leads the body by this factor (1 = together).
  double targetLead = 1.3;
  std::vector<MilestoneRecipe> recipes;  // one per beats.json milestone id
};

MilestoneTuning defaultMilestoneTuning();
std::string milestoneTuningToJson(const MilestoneTuning& t);
// Reads a JSON object written like milestoneTuningToJson. Unknown keys (also in
// a recipe), unknown shot names, out-of-range numbers and duplicate or empty
// recipe ids are errors; missing keys keep their value ("recipes", if given,
// replaces the whole list). On failure returns false, sets error and leaves `t` unchanged.
bool applyMilestoneTuningJson(const std::string& text, MilestoneTuning& t, std::string& error);
// The recipe for `id`, or nullptr.
const MilestoneRecipe* findRecipe(const MilestoneTuning& t, const std::string& id);

struct MilestoneInput {
  std::string id;                 // the milestone id (OnMoment's Id)
  int64_t personId = -1;          // the life's person (variety only)
  // World positions in cm (Unreal axes, Z up). Places are at the feet.
  Vec3 subjectPlace;              // the player's pawn
  double subjectHeightCm = 0;     // the pawn's height (a toddler is ~80); 0 = tuning default
  bool hasOther = false;          // partner, child, friend, the one lost
  Vec3 otherPlace;
  bool hasPlaceDoor = false;      // the building the milestone is about (school, workplace)
  Vec3 placeDoor;
  // The gameplay camera when the milestone fired, and where it will be when
  // the scene ends (if not given: the same as startPose). See also sampleMilestone's gameplayNow.
  CameraPose startPose;
  bool hasReturnPose = false;
  CameraPose returnPose;
  double secondsAvailable = 0;    // > 0 caps the scene (e.g. another moment is due)
  bool reduceMotion = false;
};

struct MilestonePlan {
  std::string id;
  bool known = false;             // false: no recipe for id, the fallback PushIn plays
  MilestoneRecipe recipe;         // the one played (the fallback when !known)
  ShotKind shot = ShotKind::PushIn;  // what was framed (TwoShot/OverShoulder without an other fall back to PushIn)
  bool reduceMotion = false;
  int side = 1;                   // +1 / -1, from the hash
  double duration = 0;
  double easeInEnd = 0, holdEnd = 0;  // EaseIn [0, easeInEnd), Hold [easeInEnd, holdEnd), EaseOut [holdEnd, duration)
  CameraPose startPose, returnPose, holdFrom, holdTo;
  Vec3 subjectFeet, otherFeet;
  bool hasOther = false;
  double subjectHeightCm = 170;
  std::vector<Cue> cues;          // milestone.in (arg = duration ms), milestone.<cue>, milestone.out; in time order
  MilestoneTuning tuning;         // numbers only (recipes cleared)
};

struct MilestoneFrame {
  double time = 0;
  MilestoneBeat beat = MilestoneBeat::Done;
  double beatAlpha = 0;           // 0..1 through the current beat
  double weight = 0;              // 0..1 the scene's envelope: 0 at both ends, 1 through the hold
  bool cameraActive = false;      // false: keep the gameplay camera (reduce motion, Done)
  CameraPose camera;              // focusCm = |position - target|
  double letterbox = 0;           // 0..recipe.letterbox
  double worldTimeScale = 1;      // 1..recipe.slowMo
  double echo = 0;                // 0..recipe.echo
  bool showText = false;          // UI shows Narrative's line (during Hold)
};

// Built once when the milestone fires.
MilestonePlan planMilestone(const MilestoneInput& in, const MilestoneTuning& t);
// Any time (clamped to [0, duration]). gameplayNow, if given, is the gameplay
// camera this frame: the ease in leaves from it and the ease out lands on it
// (life plays on, the follow camera moves); otherwise the planned start and return poses.
MilestoneFrame sampleMilestone(const MilestonePlan& plan, double t, const CameraPose* gameplayNow = nullptr);
// Cues with t0 < time <= t1 (t0 < 0 includes cues at 0).
std::vector<Cue> cuesBetween(const MilestonePlan& plan, double t0, double t1);

// Helper shared with tests: +1 or -1, stable per person and milestone.
int milestoneSide(int64_t personId, const std::string& id);

}  // namespace ihcine
