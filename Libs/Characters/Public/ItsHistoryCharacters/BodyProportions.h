#pragma once
// Child proportions on the adult skeleton by continuous age (CHR-05), as data
// the game can use at runtime without reading JSON. Identical to the "keys" in
// Data/Characters/body_bands.json (SourceArt/Characters/Tools/tests/test_body_bands_table.py
// keeps them in step). How to apply: body_bands.json "howToApply" -- multiply the
// local translation of each joint in jointsFor(factor, translation) and set a uniform
// local scale on each joint in jointsFor(factor, scale). Stature is kept, so the
// actor scale (HeightCm) still decides the height.
//
// Deterministic: linear interpolation, clamped at both ends; no RNG.
#include <vector>

namespace ihc {

struct BodyProportions {
  float trunk = 1.0f;    // spine_01..05, neck_01/02, head: local translation
  float leg = 1.0f;      // calf_l/r, foot_l/r: local translation
  float arm = 1.0f;      // lowerarm_l/r, hand_l/r: local translation
  float shoulder = 1.0f; // upperarm_l/r: local translation
  float head = 1.0f;     // head: uniform local scale
  float hand = 1.0f;     // hand_l/r: uniform local scale
};

struct BodyProportionKey {
  float ageYears;
  BodyProportions p;
};

// The shipped keys (ascending age).
const std::vector<BodyProportionKey>& defaultBodyProportionKeys();

// Interpolated at ageYears (NaN -> adult). Adults (18+) get all 1.0.
BodyProportions bodyProportionsFor(float ageYears);
BodyProportions bodyProportionsFor(const std::vector<BodyProportionKey>& keys, float ageYears);

// Joint names per factor, for the MetaHuman / UE5 mannequin skeleton.
// translation: true = joints whose local translation the factor multiplies,
// false = joints that take the factor as a uniform local scale.
const std::vector<const char*>& jointsFor(const char* factor, bool translation);

} // namespace ihc
