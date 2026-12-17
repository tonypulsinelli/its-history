#include "ItsHistoryCharacters/BodyProportions.h"

#include <cstring>

namespace ihc {

namespace {

float lerpf(float a, float b, float t) { return a + (b - a) * t; }

struct JointList {
  const char* factor;
  std::vector<const char*> joints;
};

} // namespace

const std::vector<BodyProportionKey>& defaultBodyProportionKeys() {
  // Fields: trunk, leg, arm, shoulder, head, hand.
  static const std::vector<BodyProportionKey> keys = {
      {0.0f, {1.0966f, 0.6552f, 0.9195f, 1.0444f, 1.825f, 1.1111f}},
      {1.0f, {1.0638f, 0.7241f, 0.9195f, 1.0444f, 1.6977f, 1.0926f}},
      {3.0f, {0.9684f, 0.8736f, 0.931f, 1.0222f, 1.4898f, 1.0556f}},
      {6.0f, {0.9698f, 0.931f, 0.954f, 1.0f, 1.3036f, 1.037f}},
      {10.0f, {0.9496f, 0.9885f, 0.977f, 0.9778f, 1.1774f, 1.0185f}},
      {14.0f, {0.9662f, 1.0115f, 0.9931f, 0.9867f, 1.058f, 1.0093f}},
      {18.0f, {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f}},
      {25.0f, {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f}},
      {70.0f, {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f}},
      {90.0f, {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f}}
  };
  return keys;
}

BodyProportions bodyProportionsFor(const std::vector<BodyProportionKey>& keys, float ageYears) {
  BodyProportions out;
  if (keys.empty() || ageYears != ageYears) return out;
  if (ageYears <= keys.front().ageYears) return keys.front().p;
  if (ageYears >= keys.back().ageYears) return keys.back().p;
  for (size_t i = 1; i < keys.size(); ++i) {
    const BodyProportionKey& lo = keys[i - 1];
    const BodyProportionKey& hi = keys[i];
    if (ageYears > hi.ageYears) continue;
    const float span = hi.ageYears - lo.ageYears;
    const float t = span > 0.0f ? (ageYears - lo.ageYears) / span : 1.0f;
    out.trunk = lerpf(lo.p.trunk, hi.p.trunk, t);
    out.leg = lerpf(lo.p.leg, hi.p.leg, t);
    out.arm = lerpf(lo.p.arm, hi.p.arm, t);
    out.shoulder = lerpf(lo.p.shoulder, hi.p.shoulder, t);
    out.head = lerpf(lo.p.head, hi.p.head, t);
    out.hand = lerpf(lo.p.hand, hi.p.hand, t);
    return out;
  }
  return keys.back().p;
}

BodyProportions bodyProportionsFor(float ageYears) {
  return bodyProportionsFor(defaultBodyProportionKeys(), ageYears);
}

const std::vector<const char*>& jointsFor(const char* factor, bool translation) {
  static const std::vector<JointList> moves = {
    {"trunk", {"spine_01", "spine_02", "spine_03", "spine_04", "spine_05", "neck_01", "neck_02", "head"}},
    {"leg", {"calf_l", "calf_r", "foot_l", "foot_r"}},
    {"arm", {"lowerarm_l", "lowerarm_r", "hand_l", "hand_r"}},
    {"shoulder", {"upperarm_l", "upperarm_r"}},
    {"head", {}},
    {"hand", {}}
  };
  static const std::vector<JointList> scales = {
    {"trunk", {}},
    {"leg", {}},
    {"arm", {}},
    {"shoulder", {}},
    {"head", {"head"}},
    {"hand", {"hand_l", "hand_r"}}
  };
  static const std::vector<const char*> none;
  if (!factor) return none;
  for (const JointList& l : translation ? moves : scales)
    if (std::strcmp(l.factor, factor) == 0) return l.joints;
  return none;
}

} // namespace ihc
