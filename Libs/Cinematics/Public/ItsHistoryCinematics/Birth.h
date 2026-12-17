// IT'S HISTORY - a game by Apoth/TP. Cinematics studio (CIN-03).
//
// The birth and first look: the Reborn phase, after the time-skip's descent
// lands at the new home's front door (SkipPlan::landAt). The player sees their
// new family for the first time, then control goes back to the gameplay
// follow camera with no jump. Same shape as the time-skip: a plan built once,
// sampled every frame; Unreal turns a frame into a camera, post-process
// weights (blur, vignette, exposure, letterbox, fade), Echo highlights and cues.
//
// Beats:
//   Approach   the camera pushes in from where the descent ended towards the
//              door; the picture goes soft and bright (blur 0 -> 1). Ends on a
//              declared cut, hidden by the blur, to the newborn's eyes.
//   FirstLook  the newborn's point of view on the family; the eyes open
//              (blur 1 -> 0, the exposure lift falls back).
//   Faces      at most maxFaces people framed in turn: the mother first, then
//              people who knew a past self (Echo amber pulse while framed),
//              then the others; ties by family index. Omitted when nobody is framed.
//   Handoff    the camera pulls back to the gameplay pose and ends exactly on it.
// A causal loop (Your Own Father) is shorter and its Echo is stronger. Nothing
// intimate: the birth is the family at home, never a delivery.
//
// Rules: deterministic (no randomness: variety is a hash of personId), no
// exp/pow/log/trig, no exceptions or RTTI.
#pragma once

#include "ItsHistoryCinematics/TimeSkip.h"  // Vec3, CameraPose, Cue

#include <cstdint>
#include <string>
#include <vector>

namespace ihcine {

enum class BirthBeat { Approach, FirstLook, Faces, Handoff, Done };
const char* birthBeatName(BirthBeat b);

enum class FamilyRole : int { Mother = 0, Father = 1, Sibling = 2, Other = 3 };

struct BirthFamilyMember {
  Vec3 place;                         // where they stand (feet, cm)
  FamilyRole role = FamilyRole::Other;
  bool pastLife = false;              // knew one of the player's past selves: Echo highlight
};

struct BirthInput {
  CameraPose startPose;               // where the time-skip's descent ended (SkipPlan::landAt)
  Vec3 homeDoor;                      // the new home's front door (SkipInput::birthPlace)
  Vec3 newbornPlace;                  // where the newborn is; may equal homeDoor if unknown
  std::vector<BirthFamilyMember> family;
  bool pastLifeHome = false;          // born into a house a past self lived in
  bool yourBlood = false;             // born into a past self's bloodline
  bool loop = false;                  // a causal loop (Your Own Father): straight from the death
  // The pose the follow camera will take when control returns. Without one the
  // plan derives it: gameplayBoomCm from the newborn, gameplayPitchDeg down.
  bool hasGameplayPose = false;
  CameraPose gameplayPose;
  double secondsAvailable = 0;        // the Reborn phase length; <= 0 = the nominal length
  bool reduceMotion = false;          // Settings > Reduce motion: no moves, cuts under dips, no pulses
  int64_t personId = -1;              // the new life's sim person id (variety via hash only)
};

// Every tunable number. Data/Cinematics/birth.json is birthTuningToJson(defaultBirthTuning()).
struct BirthTuning {
  // Nominal beat lengths (seconds).
  double approachSeconds = 1.4;
  double firstLookSeconds = 1.8;
  double faceSeconds = 1.5;           // per framed face
  double handoffSeconds = 1.6;
  int maxFaces = 3;
  int loopMaxFaces = 2;
  double loopTimeScale = 0.7;         // a loop's beats are this share of the normal ones
  // Fitting into secondsAvailable: stretch at most this much; when squeezed,
  // drop faces (from the back) while a face would get less than minFaceSeconds.
  double maxStretch = 1.3;
  double minFaceSeconds = 0.9;
  // Approach.
  double approachPush = 0.55;         // share of the way from the start pose to its target
  double approachBlurShare = 0.55;    // blur and exposure rise over this last share of the approach
  double letterboxInShare = 0.4;      // letterbox in over this first share of the approach
  // The newborn's view.
  double eyeHeightCm = 105;           // held in arms
  double faceHeightCm = 155;
  double emptyLookCm = 400;           // nobody there: look this far into the house
  double firstLookFocusShare = 0.8;   // the eyes finish opening at this share of FirstLook
  double firstLookPushCm = 20;
  double swayCm = 12;                 // sideways drift, side from the person hash
  double facePushCm = 25;
  double panShare = 0.35;             // a face window opens with a pan over this share
  double fovApproachEnd = 36;
  double fovFirstLook = 50;
  double fovFace = 40;
  double fstopNewborn = 2;
  // Grade (0..1 weights; exposure in EV).
  double exposurePeakEv = 1.2;
  double vignettePeak = 0.55;
  double vignetteFaces = 0.3;
  // Echo.
  double echoHome = 0.5;              // accent for pastLifeHome
  double echoBlood = 0.35;            // accent for yourBlood
  double echoLoop = 0.9;              // accent for a causal loop
  double highlightPeak = 0.85;        // a past-life face's amber at the top of its pulse
  double loopHighlightPeak = 1.0;
  double highlightFadeSeconds = 0.3;
  double pulseSeconds = 1.2;          // one Echo pulse
  double pulseDepth = 0.3;            // the pulse dips this far below the peak
  // Reduced motion: cuts under a dip to black this long.
  double dipSeconds = 0.4;
  // Derived gameplay pose (when Unreal gives none): third-person follow.
  double gameplayBoomCm = 900;
  double gameplayPitchDeg = 32;
  double gameplayTargetHeightCm = 100;
  double gameplayFovDeg = 45;
  double gameplayFstop = 5.6;
  double gameplayYawVarietyDeg = 15;  // +- around the side the descent came from
};

BirthTuning defaultBirthTuning();
std::string birthTuningToJson(const BirthTuning& t);
// Reads a JSON object written like birthTuningToJson. Unknown keys are an error,
// missing keys keep their value. On failure returns false, sets error and
// leaves `t` unchanged.
bool applyBirthTuningJson(const std::string& text, BirthTuning& t, std::string& error);

struct BirthSegment {
  BirthBeat beat = BirthBeat::Done;
  double start = 0, end = 0;
};

struct BirthFace {
  int member = -1;           // index into BirthInput::family
  double start = 0, end = 0; // the window it is framed in
  bool pastLife = false;
};

// Cue ids: birth.motif (arg 1 for a loop: Audio's palindrome tail), birth.breath
// (the eyes open), birth.face (arg = family index), birth.echo (arg = family
// index of a past-life face, or -1 for the scene accent), birth.handoff.
struct BirthPlan {
  bool loop = false;
  bool reduceMotion = false;
  double duration = 0;
  std::vector<BirthSegment> beats;   // in order, covering [0, duration]
  std::vector<BirthFace> faces;      // in framing order
  std::vector<double> cuts;          // times where the camera cuts on purpose
  std::vector<Cue> cues;             // in time order
  size_t familySize = 0;
  std::vector<char> pastLife;        // per family index
  double echoAccent = 0;             // 0..1 strength of the scene accent
  int swaySide = 1;                  // +1 / -1 from the person hash
  double dipHalfSeconds = 0;         // reduced motion: half a dip (0 without reduced motion)
  // Camera anchors.
  CameraPose startPose, approachEnd, gameplayPose;
  Vec3 eye;                          // the newborn's eyes
  Vec3 lookAt;                       // FirstLook's target (the family's middle)
  std::vector<Vec3> faceTargets;     // per faces entry
  BirthTuning tuning;
};

struct BirthFrame {
  double time = 0;
  BirthBeat beat = BirthBeat::Done;
  double beatAlpha = 0;
  double sequenceAlpha = 0;
  CameraPose camera;                 // focusCm and fstop drive the depth of field
  double blur = 0;                   // 0 sharp .. 1 soft (the eyes opening)
  double vignette = 0;               // 0..1
  double exposureLift = 0;           // EV added
  double letterbox = 0;              // 0..1 bars in
  double fade = 0;                   // 0 picture .. 1 black (reduced-motion cuts)
  double echo = 0;                   // 0..1 accent (past-life home, your blood, loop)
  std::vector<double> echoHighlight; // per family index, 0..1, past-life people only
  int face = -1;                     // family index framed now, or -1
};

BirthPlan planBirth(const BirthInput& in, const BirthTuning& t);
// Any time; clamped to [0, duration]. At and after duration: Done, exactly gameplayPose.
BirthFrame sampleBirth(const BirthPlan& plan, double t);
// Cues with t0 < time <= t1 (t0 < 0 includes cues at 0).
std::vector<Cue> cuesBetween(const BirthPlan& plan, double t0, double t1);

// Helpers shared with tests and Unreal.
double birthNominalSeconds(const BirthTuning& t, bool loop, int faces);
CameraPose deriveGameplayPose(const BirthInput& in, const BirthTuning& t);
// Family indices in framing order (all of them; the plan keeps the first few).
std::vector<int> birthFaceOrder(const std::vector<BirthFamilyMember>& family);
double birthPersonHash(int64_t personId);  // 0..1, stable per id

}  // namespace ihcine
