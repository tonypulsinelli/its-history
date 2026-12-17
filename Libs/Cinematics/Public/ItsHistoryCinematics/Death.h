// IT'S HISTORY - a game by Apoth/TP. Cinematics studio (CIN-02).
//
// The death scene: the Dying phase (UE's DyingSeconds, 5 s by default) right
// before the time-skip, as plain numbers. A plan built once when Dying starts,
// then sampled every frame. Unreal turns a sample into a camera, a grade
// (saturation, vignette, fade, letterbox), a world time dilation and cues.
//
//   Settle   the camera takes over: eases from the gameplay camera (gentle
//            deaths) or cuts under a short dip to a wide (violent deaths,
//            suicide); the world slows, colour starts to drain
//   Linger   the long held moment; gentle deaths drift up and away, kin framed
//   Release  the camera comes to rest; the pose the time-skip's lift rises from
//
// Never graphic, never any text: violent deaths never show the act or the body
// up close; a suicide never frames the body or the place. The scene ends still,
// mostly desaturated and never black.
//
// Rules: deterministic (variety from a hash of the person id only), no
// exp/pow/log/trig, no exceptions or RTTI.
#pragma once

#include "ItsHistoryCinematics/TimeSkip.h"  // Vec3, CameraPose, Cue

#include <string>
#include <vector>

namespace ihcine {

// Mirrors ih::DeathKind (Sim/Public/ItsHistory/Types.h), same order.
enum class DeathKind { None, Illness, OldAge, Childbirth, Accident, Killed, Suicide };

enum class DeathBeat { Settle, Linger, Release, Done };
const char* deathBeatName(DeathBeat b);

struct DeathPerson {
  Vec3 place;        // cm, UE axes
  bool kin = false;  // family of the one who died
};

struct DeathInput {
  DeathKind kind = DeathKind::Illness;
  double ageYears = 60;
  Vec3 bodyPlace;                  // where the life ended (cm, UE axes, Z up)
  CameraPose startPose;            // the gameplay camera when Dying starts
  std::vector<DeathPerson> people; // people present (any order)
  bool hasNewborn = false;         // Childbirth: the baby's place
  Vec3 newbornPlace;
  bool hasHomeDoor = false;        // the dead's home front door
  Vec3 homeDoor;
  double night = 0;                // 0 day .. 1 night
  double secondsAvailable = 5;     // the plan lasts exactly this (<= 0: the kind's natural length)
  bool reduceMotion = false;       // Settings > Reduce motion: no moves, cuts under dips
  int personId = 0;                // variety by hash only
};

// Every tunable number. Data/Cinematics/death.json is deathTuningToJson(defaultDeathTuning()).
struct DeathTuning {
  // Natural beat lengths by kind group (scaled to fit secondsAvailable; extra time goes to Linger).
  double gentleSettleSeconds = 1.6, gentleLingerSeconds = 2.4, gentleReleaseSeconds = 1.0;
  double birthSettleSeconds = 1.4, birthLingerSeconds = 2.6, birthReleaseSeconds = 1.0;
  double violentSettleSeconds = 0.8, violentLingerSeconds = 3.0, violentReleaseSeconds = 1.2;
  double suicideSettleSeconds = 0.6, suicideLingerSeconds = 3.2, suicideReleaseSeconds = 1.2;
  double releaseStillShare = 0.5;     // the camera is at rest for this last share of Release
  // World and grade.
  double slowTimeScale = 0.3;         // world time dilation reached at the end of Settle, then held
  double gentleSaturation = 0.3, birthSaturation = 0.45, violentSaturation = 0.2, suicideSaturation = 0.25;
  double endVignette = 0.4, nightVignette = 0.15;
  double letterbox = 1.0;
  // Cuts: a dip to `dipDepth` (never 1) lasting dipSeconds on each side of the cut.
  double dipDepth = 0.85, dipSeconds = 0.35;
  // Gentle camera (Illness, OldAge, None, Childbirth).
  double targetHeightCm = 90;
  double settleBoomCm = 420, settleHeightCm = 240;
  double endBoomCm = 900, endHeightCm = 650;
  double awayGrowth = 1.3;            // the end pose is at least this much further and higher than the settle pose
  double childAgeYears = 14, childBoomScale = 1.5;  // children's deaths are framed further away
  double varietyDegrees = 25;         // the away direction turns up to this either way (hash of person id)
  double kinRadiusCm = 2500, kinFrameWeight = 0.4;
  double newbornSettleWeight = 0.4, newbornEndWeight = 0.85;
  // Accident / Killed: a still wide of the place.
  double wideDistanceCm = 3200, wideHeightCm = 1400, wideRiseCm = 120, wideMinDistanceCm = 2000;
  // Suicide: an exterior of the home, else a high wide of the sky.
  double homeBoomCm = 2400, homeHeightCm = 450;
  double suicideMinDistanceCm = 1500; // camera and target stay at least this far from the body
  double suicideBodyMaxCos = 0.6;     // the body stays outside the frame: cos(view, to body) below this
  double skyBoomCm = 2500, skyHeightCm = 3500, skyLookCm = 10000, skyLookUpCm = 3000;
  // Lens.
  double fovClose = 35, fovWide = 50;
  double fstopClose = 2.8, fstopWide = 8;
  // Audio bible: the music stops on the next beat at death, then about two seconds of silence.
  double musicToSilenceSeconds = 0.5, silenceSeconds = 2.0;
};

DeathTuning defaultDeathTuning();
std::string deathTuningToJson(const DeathTuning& t);
// Like applyTuningJson: unknown keys are an error, missing keys keep their
// value; on failure returns false, sets error and leaves `t` unchanged.
bool applyDeathTuningJson(const std::string& text, DeathTuning& t, std::string& error);

struct DeathSegment {
  DeathBeat beat = DeathBeat::Done;
  double start = 0, end = 0;
};

// A camera keyframe: eased from the previous key, or (cut) jumped to at `time`.
struct DeathCameraKey {
  double time = 0;
  CameraPose pose;
  bool cut = false;
};

enum class DeathShot { Gentle, Newborn, Wide, Home, Sky };

struct DeathPlan {
  DeathKind kind = DeathKind::None;
  DeathShot shot = DeathShot::Gentle;
  bool reduceMotion = false;
  double duration = 0;
  std::vector<DeathSegment> beats;     // Settle, Linger, Release covering [0, duration]
  std::vector<DeathCameraKey> keys;    // in time order; the camera holds the last key
  std::vector<double> cuts;            // times of camera cuts (each under a dip)
  // Cue ids: death.settle (arg = kind), death.music_stop (Audio stops on the
  // next beat), death.silence (arg = silence ms), death.release (arg = release ms).
  std::vector<Cue> cues;
  double saturationEnd = 1, saturationAt = 0;  // reached at saturationAt, then held
  double vignetteEnd = 0;
  double settleEnd = 0;
  DeathTuning tuning;
};

struct DeathFrame {
  double time = 0;
  DeathBeat beat = DeathBeat::Done;
  double beatAlpha = 0;        // 0..1 through the current beat
  CameraPose camera;           // includes fovDeg, fstop, focusCm
  double saturation = 1;       // 1 full colour .. 0 grey
  double vignette = 0;         // 0..1
  double fade = 0;             // 0 picture .. 1 black (only in dips; never 1)
  double worldTimeScale = 1;   // world time dilation: 1 -> slowTimeScale, then held
  double letterbox = 0;        // 0..1 bars in
};

DeathPlan planDeath(const DeathInput& in, const DeathTuning& t);
// Any time; clamped to [0, duration].
DeathFrame sampleDeath(const DeathPlan& plan, double t);
// Cues with t0 < time <= t1 (t0 < 0 includes cues at 0).
std::vector<Cue> cuesBetween(const DeathPlan& plan, double t0, double t1);

}  // namespace ihcine
