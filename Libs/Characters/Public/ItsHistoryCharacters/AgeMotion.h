#pragma once
// How a person moves at a given age, baby to elder (ANM-05). Pure data plus a
// lookup: knots by age in years, interpolated linearly and clamped outside the
// first and last knot. Fitness and body mass then nudge the result.
//
// Data: Data/Characters/age_motion.json, identical to defaultAgeMotion()
// (SourceArt/Characters/Tools/tests/test_age_motion.py keeps the two in step).
// Contract with Animation: SourceArt/Characters/Docs/ANIMATION.md section 3.1.
//
// Deterministic: plain float arithmetic, no RNG, no transcendental maths.
#include <vector>

namespace ihc {

struct Motion {
  // Multiplies walk_mps of the person's current stage in Data/Animation/gait.csv
  // (stage from stageForAge), on top of the router's legScale:
  //   desired walk m/s = walk_mps[stage] * legScale * walkSpeedScale.
  // 0 = no upright walking (under 0.75 years): crawl at the baby walk_mps, or be carried.
  float walkSpeedScale;
  float strideScale;      // step length vs the body's natural stride (< 1 = shorter steps, shuffle)
  float stoop;            // 0..1 stoop additive weight while moving
  float armSwing;         // 0..1
  float bounce;           // 0..1 vertical pelvis bounce
  float toddleWobble;     // 0..1 lateral sway amplitude (toddlers high, very old a little)
  float idleFidgetPerMin; // mean fidgets per minute while idle
  float canRun;           // 0..1 jog/run allowance; 0 = cannot run (gait.csv zeros still win)
};
constexpr int kMotionFieldCount = 8;
// Field names in declaration order (the JSON keys).
const char* motionFieldName(int i);
float motionField(const Motion& m, int i);

struct AgeMotionKnot {
  float ageYears;
  Motion motion;
};

// Fitness f and body mass m, both 0..1 with 0.5 = neutral, adjust the age curve:
//   walkSpeedScale *= 1 + fitnessWalkGain * (f - fitnessNeutral) * 2
//   canRun         *= 1 + fitnessRunGain  * (f - fitnessNeutral) * 2
//   bounce         *= 1 - massBounceGain  * (m - massNeutral) * 2   (m clamped to massMin..massMax)
//   strideScale    *= 1 - massStrideGain  * (m - massNeutral) * 2
// m is the game's own body mass scale: FIHCharacterLook.BodyMass / ihc::Appearance::bodyMass
// (0 slight .. 1 heavy). f comes from ihc::Lifestyle::fitness (-1..1) via fitnessFromLifestyle().
struct MotionModifiers {
  float fitnessNeutral = 0.5f;
  float fitnessWalkGain = 0.15f;
  float fitnessRunGain = 0.4f;
  float massNeutral = 0.5f;
  float massMin = 0.0f;
  float massMax = 1.0f;
  float massBounceGain = 0.4f;
  float massStrideGain = 0.08f;
  float walkSpeedScaleMax = 1.5f;
  float strideScaleMax = 1.5f;
};

struct AgeMotionTable {
  std::vector<AgeMotionKnot> knots; // ascending ageYears
  MotionModifiers modifiers;
};

// The shipped table (same numbers as Data/Characters/age_motion.json).
const AgeMotionTable& defaultAgeMotion();

// True if knots are non-empty and strictly ascending in age, and every field is
// finite and in range.
bool valid(const AgeMotionTable& t);

// Motion at a continuous age. Outputs are clamped to valid ranges: weights and
// canRun to 0..1, walkSpeedScale to 0..walkSpeedScaleMax, strideScale to
// 0..strideScaleMax, idleFidgetPerMin >= 0. NaN inputs fall back to age 0,
// neutral fitness and neutral mass. An empty table gives an all-zero Motion.
Motion motionFor(const AgeMotionTable& t, float ageYears, float fitness = 0.5f, float bodyMass = 0.5f);

// ihc::Lifestyle::fitness (-1 unfit .. 0 average .. 1 fit) -> motionFor's 0..1 (0.5 = average).
// The game layer has no fitness yet: pass 0.5 until it does.
float fitnessFromLifestyle(float lifestyleFitness);

} // namespace ihc
