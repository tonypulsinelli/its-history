#pragma once
// ANM-05: baby-to-elder movement. Turns the Characters studio's age motion
// (ihc::Motion from motionFor(table, ageYears, fitness, bodyMass), Libs/Characters)
// into the speed and gait a person should move at, plus the body values the anim
// blueprint reads. It's History, a game by Apoth/TP. Animation studio.
//
// Mirrors ihc::Motion field for field instead of including Libs/Characters, so the
// two libraries stay independent. Pure, deterministic (no RNG, no transcendental
// math), same answer on every compiler.
#include "ItsHistoryAnimation/Catalog.h"
#include "ItsHistoryAnimation/Router.h"

namespace ihanim {

// ihc::Motion, plus the look's posture (FIHCharacterLook::Posture).
struct AgeMotionIn {
  double walkSpeedScale = 1.0;  // x the stage's walk_mps x legScale. 0 = cannot walk yet (baby under 0.75 y: crawls)
  double strideScale = 1.0;     // stride length vs the stage's authored clip (toddlers < 1)
  double stoop = 0.0;           // 0..1 from age
  double armSwing = 1.0;        // 0..1, 1 = full adult swing
  double bounce = 0.0;          // 0..1 vertical bounce per step (children)
  double toddleWobble = 0.0;    // 0..1 side-to-side wobble (toddlers, cruising babies)
  double idleFidgetPerMin = 0;  // idle fidgets per minute
  bool canRun = true;           // false: walk only (a 0 in gait.csv already forbids jog/run)
  double posture = 0.0;         // 0..1 the look's posture (FIHCharacterLook::Posture)
  bool preferCrawl = false;     // Baby stage only: crawl even though walkSpeedScale > 0
};

// Babies' upright cruising (0.75..1 y) uses the baby row's walk_mps x walkSpeedScale,
// without legScale: gait.csv's baby row is already authored at baby size.
struct AgeGait {
  bool idle = false;            // desired speed below kIdleSpeed: stand (or sit, for a crawler)
  GaitKind gait = GaitKind::Walk;
  bool crawl = false;           // walkSpeedScale == 0, or a baby with preferCrawl
  double desiredSpeed = 0;      // m/s to move at (0 when idle)
  double topSpeed = 0;          // m/s fastest gait this person may use now
  double walkSpeed = 0;         // m/s this person's own walk (walk_mps x legScale x walkSpeedScale)
  bool canJog = false, canRun = false;  // after canRun, the cane and gait.csv zeros
  double stoop = 0;             // max(motion stoop, look posture), 0..1
  double armSwing = 1, bounce = 0, toddleWobble = 0, idleFidgetPerMin = 0;
  double strideScale = 1;
  // Clip play-rate multiplier from stride: at one speed, shorter strides mean more steps,
  // so cadence (and the clip rate on non-MM tiers) goes as 1 / strideScale, kept to 0.7..1.4.
  double playRateScale = 1;
};

// speedRequestMps: the director's pace (CharacterMovement MaxWalkSpeed / 100); < 0 =
// this person's natural walk. The gait is the fastest allowed one whose midpoint to the
// next slower gait the request reaches (as chooseGait), and the desired speed is the
// request capped at that gait's speed for this person, so a walking elder moves at
// walk_mps x legScale x walkSpeedScale however fast the town walks.
AgeGait desiredGait(const Gait& stageGait, Stage stage, double legScale, const AgeMotionIn& motion,
                    double speedRequestMps, bool hasCane);
// Convenience: reads the stage's row from the loaded gait.csv.
AgeGait desiredGait(const Catalog& cat, Stage stage, double legScale, const AgeMotionIn& motion,
                    double speedRequestMps, bool hasCane);

}  // namespace ihanim
