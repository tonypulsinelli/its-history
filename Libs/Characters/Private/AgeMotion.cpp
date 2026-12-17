#include "ItsHistoryCharacters/AgeMotion.h"

namespace ihc {

namespace {

float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
bool isNan(float x) { return x != x; }
bool isFinite(float x) { return x == x && x - x == 0.0f; }

Motion lerp(const Motion& a, const Motion& b, float t) {
  Motion m;
  m.walkSpeedScale = a.walkSpeedScale + (b.walkSpeedScale - a.walkSpeedScale) * t;
  m.strideScale = a.strideScale + (b.strideScale - a.strideScale) * t;
  m.stoop = a.stoop + (b.stoop - a.stoop) * t;
  m.armSwing = a.armSwing + (b.armSwing - a.armSwing) * t;
  m.bounce = a.bounce + (b.bounce - a.bounce) * t;
  m.toddleWobble = a.toddleWobble + (b.toddleWobble - a.toddleWobble) * t;
  m.idleFidgetPerMin = a.idleFidgetPerMin + (b.idleFidgetPerMin - a.idleFidgetPerMin) * t;
  m.canRun = a.canRun + (b.canRun - a.canRun) * t;
  return m;
}

const char* const kFieldNames[kMotionFieldCount] = {"walkSpeedScale", "strideScale", "stoop",           "armSwing",
                                                     "bounce",         "toddleWobble", "idleFidgetPerMin", "canRun"};

} // namespace

const char* motionFieldName(int i) { return i >= 0 && i < kMotionFieldCount ? kFieldNames[i] : ""; }

float motionField(const Motion& m, int i) {
  switch (i) {
    case 0: return m.walkSpeedScale;
    case 1: return m.strideScale;
    case 2: return m.stoop;
    case 3: return m.armSwing;
    case 4: return m.bounce;
    case 5: return m.toddleWobble;
    case 6: return m.idleFidgetPerMin;
    case 7: return m.canRun;
    default: return 0.0f;
  }
}

const AgeMotionTable& defaultAgeMotion() {
  // Keep identical to Data/Characters/age_motion.json (test_age_motion.py parses this block).
  // clang-format off
  static const AgeMotionTable table = {
    {
      //        walk   stride stoop  arms   bounce wobble fidget canRun
      {0.0f,  {0.00f, 0.50f, 0.00f, 0.10f, 0.00f, 0.00f,  4.0f, 0.00f}}, // lying, carried
      {0.75f, {0.00f, 0.50f, 0.00f, 0.15f, 0.10f, 0.90f,  8.0f, 0.00f}}, // crawls, sits wobbly; no walking yet
      {1.0f,  {0.60f, 0.55f, 0.00f, 0.20f, 0.30f, 1.00f, 10.0f, 0.00f}}, // first steps, arms up
      {2.0f,  {0.85f, 0.70f, 0.00f, 0.35f, 0.45f, 0.70f, 12.0f, 0.00f}},
      {4.0f,  {0.95f, 0.85f, 0.00f, 0.60f, 0.60f, 0.30f, 12.0f, 0.80f}},
      {8.0f,  {1.00f, 0.95f, 0.00f, 0.80f, 0.70f, 0.05f, 10.0f, 1.00f}},
      {13.0f, {1.00f, 1.00f, 0.00f, 0.75f, 0.75f, 0.00f,  8.0f, 1.00f}}, // bouncy teens
      {18.0f, {1.00f, 1.00f, 0.00f, 0.70f, 0.60f, 0.00f,  5.0f, 1.00f}},
      {30.0f, {1.00f, 1.00f, 0.00f, 0.65f, 0.45f, 0.00f,  3.0f, 1.00f}},
      {50.0f, {0.95f, 0.98f, 0.00f, 0.60f, 0.35f, 0.00f,  2.5f, 0.85f}},
      {65.0f, {0.95f, 0.93f, 0.10f, 0.50f, 0.25f, 0.00f,  2.0f, 0.40f}}, // stoop starts to show
      {75.0f, {0.88f, 0.86f, 0.35f, 0.40f, 0.15f, 0.05f,  2.0f, 0.15f}},
      {85.0f, {0.76f, 0.78f, 0.55f, 0.30f, 0.10f, 0.12f,  1.5f, 0.00f}},
      {95.0f, {0.62f, 0.70f, 0.70f, 0.20f, 0.05f, 0.20f,  1.0f, 0.00f}},
    },
    MotionModifiers(),
  };
  // clang-format on
  return table;
}

bool valid(const AgeMotionTable& t) {
  if (t.knots.empty()) return false;
  for (size_t i = 0; i < t.knots.size(); ++i) {
    const AgeMotionKnot& k = t.knots[i];
    if (!isFinite(k.ageYears)) return false;
    if (i > 0 && !(k.ageYears > t.knots[i - 1].ageYears)) return false;
    for (int f = 0; f < kMotionFieldCount; ++f)
      if (!isFinite(motionField(k.motion, f)) || motionField(k.motion, f) < 0.0f) return false;
    const Motion& m = k.motion;
    if (m.stoop > 1.0f || m.armSwing > 1.0f || m.bounce > 1.0f || m.toddleWobble > 1.0f || m.canRun > 1.0f)
      return false;
    if (m.walkSpeedScale > t.modifiers.walkSpeedScaleMax || m.strideScale > t.modifiers.strideScaleMax) return false;
  }
  const MotionModifiers& md = t.modifiers;
  return isFinite(md.fitnessNeutral) && isFinite(md.fitnessWalkGain) && isFinite(md.fitnessRunGain) &&
         isFinite(md.massNeutral) && isFinite(md.massBounceGain) && isFinite(md.massStrideGain) && isFinite(md.massMin) &&
         isFinite(md.massMax) && md.massMin <= md.massMax && md.walkSpeedScaleMax >= 0.0f && md.strideScaleMax >= 0.0f;
}

Motion motionFor(const AgeMotionTable& t, float ageYears, float fitness, float bodyMass) {
  if (t.knots.empty()) return Motion{0, 0, 0, 0, 0, 0, 0, 0};
  const MotionModifiers& md = t.modifiers;
  if (isNan(ageYears)) ageYears = 0.0f;
  if (isNan(fitness)) fitness = md.fitnessNeutral;
  if (isNan(bodyMass)) bodyMass = md.massNeutral;
  fitness = clampf(fitness, 0.0f, 1.0f);
  bodyMass = clampf(bodyMass, md.massMin, md.massMax);

  // Age curve: clamp outside, linear between knots (an exact knot age returns that knot).
  Motion m = t.knots.front().motion;
  if (ageYears >= t.knots.back().ageYears) {
    m = t.knots.back().motion;
  } else if (ageYears > t.knots.front().ageYears) {
    for (size_t i = 1; i < t.knots.size(); ++i) {
      const AgeMotionKnot& hi = t.knots[i];
      if (ageYears > hi.ageYears) continue;
      const AgeMotionKnot& lo = t.knots[i - 1];
      if (ageYears == hi.ageYears) m = hi.motion;
      else m = lerp(lo.motion, hi.motion, (ageYears - lo.ageYears) / (hi.ageYears - lo.ageYears));
      break;
    }
  }

  // Modifiers (multiplicative, so an age that cannot walk or run still cannot).
  const float fit = (fitness - md.fitnessNeutral) * 2.0f;
  const float mass = (bodyMass - md.massNeutral) * 2.0f;
  m.walkSpeedScale *= clampf(1.0f + md.fitnessWalkGain * fit, 0.0f, 10.0f);
  m.canRun *= clampf(1.0f + md.fitnessRunGain * fit, 0.0f, 10.0f);
  m.bounce *= clampf(1.0f - md.massBounceGain * mass, 0.0f, 10.0f);
  m.strideScale *= clampf(1.0f - md.massStrideGain * mass, 0.0f, 10.0f);

  m.walkSpeedScale = clampf(m.walkSpeedScale, 0.0f, md.walkSpeedScaleMax);
  m.strideScale = clampf(m.strideScale, 0.0f, md.strideScaleMax);
  m.stoop = clampf(m.stoop, 0.0f, 1.0f);
  m.armSwing = clampf(m.armSwing, 0.0f, 1.0f);
  m.bounce = clampf(m.bounce, 0.0f, 1.0f);
  m.toddleWobble = clampf(m.toddleWobble, 0.0f, 1.0f);
  m.idleFidgetPerMin = m.idleFidgetPerMin < 0.0f ? 0.0f : m.idleFidgetPerMin;
  m.canRun = clampf(m.canRun, 0.0f, 1.0f);
  return m;
}

float fitnessFromLifestyle(float lifestyleFitness) {
  if (lifestyleFitness != lifestyleFitness) return 0.5f;
  const float f = 0.5f + 0.5f * lifestyleFitness;
  return f < 0.0f ? 0.0f : (f > 1.0f ? 1.0f : f);
}

} // namespace ihc
