#include "ItsHistoryCharacters/MetaHuman.h"

namespace ihc {

namespace {
double clamp01(double x) { return x < 0.0 ? 0.0 : (x > 1.0 ? 1.0 : x); }
} // namespace

const char* toString(BodyBand b) {
  static const char* names[] = {"adult", "teen", "child", "toddler", "baby"};
  return names[int(b)];
}

const char* toString(GroomFamily g) {
  static const char* names[] = {"straight", "wavy", "curly", "coily"};
  return names[int(g)];
}

MetaHumanLook toMetaHuman(const Appearance& a, LookProfile profile) {
  MetaHumanLook m;
  const double age = a.ageYears;
  if (age < 1.0) m.bodyBand = BodyBand::Baby;
  else if (age < 4.0) m.bodyBand = BodyBand::Toddler;
  else if (age < 13.0) m.bodyBand = BodyBand::Child;
  else if (age < 18.0) m.bodyBand = BodyBand::Teen;
  else m.bodyBand = BodyBand::Adult;

  // Measurements as shares of height: a simple, monotone model that the body
  // constraints solver then makes anatomically consistent.
  const double h = a.heightCm;
  m.heightCm = h;
  m.chestCm = h * (0.47 + 0.10 * a.bodyMass + 0.06 * a.shoulderWidth);
  m.waistCm = h * (0.37 + 0.18 * a.bodyMass);
  m.hipsCm = h * (0.48 + 0.08 * a.bodyMass + 0.08 * a.hipWidth);
  m.posture = a.posture;

  // A natural head at this age would be height / naturalHeads; the stylised
  // profile asks for a bigger head, expressed as a scale on the natural one.
  if (profile == LookProfile::Stylised) {
    // Natural heads-tall at this age, same table as Appearance.cpp's Natural profile.
    static const double ages[10] = {0, 1, 3, 6, 10, 14, 18, 25, 70, 90};
    static const double heads[10] = {4.0, 4.3, 4.9, 5.6, 6.2, 6.9, 7.3, 7.5, 7.4, 7.1};
    double nat = heads[9];
    for (int i = 1; i < 10; ++i) {
      if (age < ages[i]) {
        nat = heads[i - 1] + (heads[i] - heads[i - 1]) * (age - ages[i - 1]) / (ages[i] - ages[i - 1]);
        break;
      }
    }
    m.headScale = nat / a.headsTall;
  }

  m.skinTone = a.skinTone;
  m.skinUndertone = a.skinUndertone;
  m.freckles = a.freckles;
  m.wrinkles = a.wrinkles;
  m.ageSpots = a.ageSpots;

  m.groom = a.hairCurl < 0.3 ? GroomFamily::Straight
          : a.hairCurl < 0.55 ? GroomFamily::Wavy
          : a.hairCurl < 0.78 ? GroomFamily::Curly
                              : GroomFamily::Coily;
  m.hairMelanin = a.hairMelanin;
  m.hairRedness = a.hairRedness;
  m.hairWhiteness = a.greyFraction;
  m.hairDensity = a.hairDensity;
  m.baldness = a.baldness;
  m.beardPotential = a.beardPotential;

  m.irisLeft = std::string("iris_") + toString(a.eyeColour);
  m.irisRight = m.irisLeft;
  if (a.heterochromia) {
    // Appearance already picked a contrasting colour for the right eye; name it by brightness.
    const double l = a.eyeRight.r + a.eyeRight.g + a.eyeRight.b;
    const double r = a.eyeLeft.r + a.eyeLeft.g + a.eyeLeft.b;
    m.irisRight = l > r ? "iris_light_contrast" : "iris_dark_contrast";
  }

  uint64_t key = 0xFACEull;
  for (int i = 0; i < kMorphCount; ++i) {
    m.face[i] = clamp01(a.morphs[i]) * 2.0 - 1.0;
    const uint64_t bucket = uint64_t(clamp01(a.morphs[i]) * 3.999); // 4 buckets per trait
    key = mix64(key ^ (bucket + uint64_t(i) * 8u));
  }
  m.youth = a.youth;
  m.faceKey = key;
  return m;
}

} // namespace ihc
