#pragma once
// Maps a resolved Appearance onto MetaHuman controls. Both art-style options
// (Natural and Stylised, see LookProfile) are MetaHuman-based, so this is the
// one contract between the genetics code and the Unreal character pipeline.
//
// How each value is used (details in SourceArt/Characters/Docs/CHARACTERS.md):
// - Offline, a MetaHuman Creator Python script bakes a face bank: each face
//   shape value is a landmark recipe (translate_face_landmarks), so a person's
//   values become a real MetaHuman face. Body measurements go to
//   set_body_constraints. Hair values go to the groom's Melanin / Redness /
//   Whiteness instance parameters.
// - At runtime, Unreal picks the nearest baked face (faceKey) and adds the
//   remaining difference with shared morph targets (all MetaHuman heads share
//   one topology), then sets material and groom parameters every in-game day.
// - MetaHuman has no official child bodies, so ages under 13 use our own
//   child body shapes on the MetaHuman skeleton (bodyBand says which).
#include "ItsHistoryCharacters/Appearance.h"

#include <string>

namespace ihc {

// Which body source a character needs at this age.
enum class BodyBand : uint8_t {
  Adult,   // 18+: MetaHuman parametric body
  Teen,    // 13-17: MetaHuman body at teen measurements, smaller head scale-down
  Child,   // 4-12: studio-built child body on the MetaHuman skeleton
  Toddler, // 1-3:  studio-built
  Baby,    // 0-1:  studio-built, mostly carried or in a cot
};
const char* toString(BodyBand b);

// Hair groom families, chosen by curl. Each family holds several lengths and cuts.
enum class GroomFamily : uint8_t { Straight, Wavy, Curly, Coily };
const char* toString(GroomFamily g);

struct MetaHumanLook {
  BodyBand bodyBand = BodyBand::Adult;
  // Body measurement targets in cm (MetaHuman body constraints).
  double heightCm = 170.0;
  double chestCm = 90.0;
  double waistCm = 75.0;
  double hipsCm = 95.0;
  // Stylised profile only: uniform head scale over a natural head (1 = natural).
  double headScale = 1.0;
  double posture = 0.0; // elder stoop, drives an additive pose

  // Skin material
  double skinTone = 0.5;      // 0 lightest .. 1 deepest (skin tone picker, light-dark axis)
  double skinUndertone = 0.5; // 0 cool .. 1 warm (picker's second axis)
  double freckles = 0.0;
  double wrinkles = 0.0;      // our age-line mask strength
  double ageSpots = 0.0;

  // Hair (groom instance parameters)
  GroomFamily groom = GroomFamily::Straight;
  double hairMelanin = 0.5;
  double hairRedness = 0.0;
  double hairWhiteness = 0.0;  // grey
  double hairDensity = 0.5;
  double baldness = 0.0;       // scalp mask; 0.6+ swaps to a balding cut
  double beardPotential = 0.0; // 0 = no beard grooms offered

  // Eyes (iris preset names)
  std::string irisLeft;
  std::string irisRight;

  // Face: one landmark-recipe weight per face trait, -1..1 (0 = average face),
  // in Trait order FaceLength .. EarOutward, plus how babyish the face is.
  double face[kMorphCount];
  double youth = 0.0;
  // Coarse key for the nearest baked face: quantised face values, stable across runs.
  uint64_t faceKey = 0;
};

// Uses the profile the Appearance was resolved with.
MetaHumanLook toMetaHuman(const Appearance& a);

} // namespace ihc
