#include "ItsHistoryCharacters/Appearance.h"

#include <cmath>

namespace ihc {

namespace {

double clamp01(double x) { return x < 0.0 ? 0.0 : (x > 1.0 ? 1.0 : x); }

// 0 before a, 1 after b, smooth in between.
double ramp(double x, double a, double b) {
  if (b <= a) return x >= b ? 1.0 : 0.0;
  const double t = clamp01((x - a) / (b - a));
  return t * t * (3.0 - 2.0 * t);
}

// Piecewise-linear lookup over sorted x.
template <int N> double table(const double (&xs)[N], const double (&ys)[N], double x) {
  if (x <= xs[0]) return ys[0];
  for (int i = 1; i < N; ++i) {
    if (x < xs[i]) {
      const double t = (x - xs[i - 1]) / (xs[i] - xs[i - 1]);
      return ys[i - 1] + (ys[i] - ys[i - 1]) * t;
    }
  }
  return ys[N - 1];
}

// Colour ramp of evenly spaced swatches.
template <int N> Color ramp(const Color (&cs)[N], double t) {
  t = clamp01(t) * double(N - 1);
  int i = int(t);
  if (i >= N - 1) return cs[N - 1];
  return lerp(cs[i], cs[i + 1], t - double(i));
}

// Small per-person developmental noise so identical genes still differ a touch.
double devNoise(const Genome& g, int salt, double amount) {
  return (unitDraw(g.devSeed, uint64_t(salt) + 1000u) - 0.5) * 2.0 * amount;
}

double trait(const Genome& g, Trait t) { return clamp01(g.additive(t) + devNoise(g, int(t), 0.03)); }

// --- Art-directed swatches (sRGB). Tuned for the warm "Model Town" grade. ---
const Color kSkin[9] = {
    fromHex("#F6DCCB"), fromHex("#EFC9AE"), fromHex("#E3B08E"), fromHex("#D29A72"), fromHex("#B97D57"),
    fromHex("#9A6242"), fromHex("#7C4B32"), fromHex("#5E3826"), fromHex("#47291D"),
};
const Color kHair[7] = {
    fromHex("#EADBB5"), fromHex("#D7B46A"), fromHex("#A9824C"), fromHex("#7A5535"),
    fromHex("#553A26"), fromHex("#34251B"), fromHex("#1C1815"),
};
const Color kCopper = fromHex("#B4512A");
const Color kAuburn = fromHex("#7E3420");
const Color kSilver = fromHex("#B9B6B0");
const Color kWhiteHair = fromHex("#EEEDE8");
const Color kEyes[6] = {
    fromHex("#5B8DB8"), fromHex("#8A9AA5"), fromHex("#6A8B4E"),
    fromHex("#8B6E3A"), fromHex("#7A4F2A"), fromHex("#3D2617"),
};

double pubertyRamp(Sex sex, double age) { return sex == Sex::Female ? ramp(age, 10.0, 15.0) : ramp(age, 11.5, 17.0); }

EyeColour eyeClass(const Genome& g) {
  const double m = g.additive(Trait::EyeMelanin);
  const double green = g.additive(Trait::EyeGreen);
  if (m >= 0.625) return EyeColour::DarkBrown;
  if (m >= 0.45) return EyeColour::LightBrown;
  if (m >= 0.3) return EyeColour::Hazel;
  if (green >= 0.5) return EyeColour::Green;
  return m < 0.15 ? EyeColour::Blue : EyeColour::Grey;
}

// Feature groups for likeness: which continuous traits and Mendelian traits.
struct FeatureDef {
  Trait traits[6];
  int traitCount;
  Mendel mendel[2];
  int mendelCount;
};
const FeatureDef kFeatures[kFeatureCount] = {
    {{Trait::EyeMelanin, Trait::EyeGreen, Trait::EyeSize, Trait::EyeSpacing, Trait::EyeTilt, Trait::BrowWeight}, 6,
     {Mendel::Heterochromia, Mendel::Heterochromia}, 0},
    {{Trait::NoseLength, Trait::NoseWidth, Trait::NoseBridge, Trait::NoseTip, Trait::NoseTip, Trait::NoseTip}, 4,
     {Mendel::Dimples, Mendel::Dimples}, 0},
    {{Trait::LipFullness, Trait::MouthWidth, Trait::MouthWidth, Trait::MouthWidth, Trait::MouthWidth, Trait::MouthWidth}, 2,
     {Mendel::Dimples, Mendel::GapTooth}, 2},
    {{Trait::JawWidth, Trait::ChinProminence, Trait::FaceLength, Trait::FaceWidth, Trait::CheekFullness, Trait::CheekFullness}, 5,
     {Mendel::CleftChin, Mendel::CleftChin}, 1},
    {{Trait::HairEumelanin, Trait::HairPheomelanin, Trait::HairCurl, Trait::HairDensity, Trait::HairDensity, Trait::HairDensity}, 4,
     {Mendel::WidowsPeak, Mendel::WidowsPeak}, 1},
    {{Trait::SkinMelanin, Trait::SkinUndertone, Trait::SkinUndertone, Trait::SkinUndertone, Trait::SkinUndertone, Trait::SkinUndertone}, 2,
     {Mendel::Freckles, Mendel::Freckles}, 1},
    {{Trait::EarSize, Trait::EarOutward, Trait::EarOutward, Trait::EarOutward, Trait::EarOutward, Trait::EarOutward}, 2,
     {Mendel::AttachedLobes, Mendel::AttachedLobes}, 1},
    {{Trait::Height, Trait::Build, Trait::Build, Trait::Build, Trait::Build, Trait::Build}, 2,
     {Mendel::Dimples, Mendel::Dimples}, 0},
};

} // namespace

Color lerp(const Color& a, const Color& b, double t) {
  return Color{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

std::string toHex(const Color& c) {
  static const char* digits = "0123456789ABCDEF";
  std::string s = "#";
  const double ch[3] = {c.r, c.g, c.b};
  for (double v : ch) {
    const int x = int(clamp01(v) * 255.0 + 0.5);
    s += digits[(x >> 4) & 15];
    s += digits[x & 15];
  }
  return s;
}

Color fromHex(const char* hex) {
  auto nib = [](char ch) -> int {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return 0;
  };
  if (hex && hex[0] == '#') ++hex;
  int v[3] = {0, 0, 0};
  for (int i = 0; i < 3; ++i) {
    if (!hex[2 * i] || !hex[2 * i + 1]) break;
    v[i] = nib(hex[2 * i]) * 16 + nib(hex[2 * i + 1]);
  }
  return Color{v[0] / 255.0, v[1] / 255.0, v[2] / 255.0};
}

Stage stageForAge(double age) {
  for (int s = kStageCount - 1; s > 0; --s)
    if (age >= stageStartAge(Stage(s))) return Stage(s);
  return Stage::Baby;
}

double stageStartAge(Stage s) {
  static const double starts[kStageCount] = {0.0, 1.0, 4.0, 13.0, 20.0, 36.0, 60.0};
  return starts[int(s)];
}

const char* toString(Stage s) {
  static const char* names[kStageCount] = {"baby", "toddler", "child", "teen", "young_adult", "adult", "elder"};
  return names[int(s)];
}

const char* toString(LookProfile p) { return p == LookProfile::Stylised ? "stylised" : "natural"; }

const char* toString(EyeColour e) {
  static const char* names[] = {"blue", "grey", "green", "hazel", "light_brown", "dark_brown"};
  return names[int(e)];
}

const char* toString(Feature f) {
  static const char* names[kFeatureCount] = {"eyes", "nose", "mouth", "jaw", "hair", "skin", "ears", "height"};
  return names[int(f)];
}

Appearance resolve(const Genome& g, Sex sex, double age, const Lifestyle& life, LookProfile profile) {
  Appearance a;
  if (age < 0.0) age = 0.0;
  a.ageYears = age;
  a.sex = sex;
  a.stage = stageForAge(age);
  if (!g.valid()) return a;

  const bool male = sex == Sex::Male;
  const double puberty = pubertyRamp(sex, age);

  // --- Height and proportions -------------------------------------------
  static const double growAges[12] = {0, 1, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20};
  static const double growF[12] = {0.31, 0.45, 0.52, 0.62, 0.70, 0.77, 0.84, 0.92, 0.98, 0.995, 1.0, 1.0};
  static const double growM[12] = {0.29, 0.43, 0.50, 0.59, 0.66, 0.73, 0.79, 0.85, 0.92, 0.97, 0.99, 1.0};
  const double adultHeight = (male ? 177.0 : 164.0) + (trait(g, Trait::Height) - 0.5) * 56.0;
  double shrink = (age > 50.0 ? (age - 50.0) * 0.12 : 0.0);
  if (shrink > 5.0) shrink = 5.0;
  a.heightCm = adultHeight * table(growAges, male ? growM : growF, age) - shrink;

  // Two proportion profiles while the art style is open (Tony, 2026-12-16):
  // Natural = real people (4 heads at birth, 7.5 adult); Stylised = chunky and
  // readable from a high camera (3 at birth, 6 adult). Both shrink a little
  // with the elder stoop. Everything else is shared.
  static const double headAges[10] = {0, 1, 3, 6, 10, 14, 18, 25, 70, 90};
  static const double headNatural[10] = {4.0, 4.3, 4.9, 5.6, 6.2, 6.9, 7.3, 7.5, 7.4, 7.1};
  static const double headStylised[10] = {3.0, 3.4, 3.9, 4.5, 5.0, 5.5, 5.9, 6.0, 6.0, 5.8};
  a.headsTall = table(headAges, profile == LookProfile::Stylised ? headStylised : headNatural, age);

  static const double youthAges[6] = {0, 2, 6, 12, 16, 19};
  static const double youthVals[6] = {1.0, 0.85, 0.6, 0.3, 0.1, 0.0};
  a.youth = table(youthAges, youthVals, age);

  const double build = trait(g, Trait::Build);
  const double spread = 0.12 * ramp(age, 30.0, 60.0) - 0.08 * ramp(age, 75.0, 95.0);
  a.bodyMass = clamp01(0.25 + 0.5 * build - 0.18 * life.fitness + spread + 0.15 * a.youth);
  a.shoulderWidth = clamp01(0.4 + 0.25 * build + (male ? 0.15 : 0.03) * puberty - 0.05 * ramp(age, 70.0, 95.0));
  a.hipWidth = clamp01(0.42 + 0.1 * build + (male ? 0.02 : 0.15) * puberty);
  a.posture = clamp01(ramp(age, 65.0, 92.0) * (0.85 - 0.25 * life.fitness));

  // --- Face ----------------------------------------------------------------
  // Genetic features come through as a child grows: babies look alike, family
  // faces emerge by the teens. Differences are pushed 1.6x so the binomial
  // spread of the genes fills the 0..1 range; how far 1.0 moves a real face is
  // decided by the MetaHuman landmark recipes (see MetaHuman.h), not here.
  const double expression = 0.35 + 0.65 * (1.0 - a.youth);
  for (int i = 0; i < kMorphCount; ++i) {
    const Trait t = Trait(int(Trait::FaceLength) + i);
    a.morphs[i] = clamp01(0.5 + (trait(g, t) - 0.5) * expression * 1.6);
  }
  const double old = ramp(age, 40.0, 90.0);
  auto bump = [&](Trait t, double d) {
    double& m = a.morphs[int(t) - int(Trait::FaceLength)];
    m = clamp01(m + d);
  };
  bump(Trait::NoseLength, 0.07 * old); // noses and ears keep growing
  bump(Trait::EarSize, 0.08 * old);
  bump(Trait::CheekFullness, -0.1 * old);
  bump(Trait::LipFullness, -0.08 * old);
  bump(Trait::JawWidth, (male ? 0.06 : 0.0) * puberty);
  bump(Trait::BrowWeight, (male ? 0.06 : -0.02) * puberty);

  // --- Skin ----------------------------------------------------------------
  const double melanin = trait(g, Trait::SkinMelanin);
  const double undertone = trait(g, Trait::SkinUndertone);
  Color skin = ramp(kSkin, clamp01(melanin + 0.05 * life.sun - 0.1 * a.youth));
  skin.r = clamp01(skin.r + (undertone - 0.5) * 0.03);
  skin.g = clamp01(skin.g + (undertone - 0.5) * 0.015);
  skin.b = clamp01(skin.b - (undertone - 0.5) * 0.04);
  a.skin = skin;
  a.skinTone = clamp01(melanin + 0.05 * life.sun - 0.1 * a.youth);
  a.skinUndertone = undertone;

  const double skinAging = trait(g, Trait::SkinAging);
  const double wrinkleOnset = 28.0 + (1.0 - skinAging) * 12.0;
  a.wrinkles = clamp01(ramp(age, wrinkleOnset, 90.0) * (1.0 + 0.25 * life.hardship + 0.25 * life.sun) *
                       (1.0 - 0.25 * melanin));
  a.ageSpots = clamp01(ramp(age, 55.0, 85.0) * (1.0 - melanin) * (0.6 + 0.4 * clamp01(0.5 + life.sun)));

  // --- Hair ----------------------------------------------------------------
  const double eu = trait(g, Trait::HairEumelanin) * (0.65 + 0.35 * ramp(age, 0.0, 14.0)); // kids are blonder
  const double pheo = trait(g, Trait::HairPheomelanin);
  Color hair = ramp(kHair, eu);
  const double redness = clamp01(pheo * (1.0 - 0.8 * eu) * 1.6 - 0.15);
  a.hairMelanin = eu;
  a.hairRedness = redness;
  hair = lerp(hair, lerp(kCopper, kAuburn, eu), redness);
  const double greyOnset = 30.0 + trait(g, Trait::GreyingAge) * 30.0 - 5.0 * life.hardship;
  a.greyFraction = ramp(age, greyOnset, greyOnset + 25.0);
  const Color grey = lerp(kSilver, kWhiteHair, ramp(age, greyOnset + 15.0, greyOnset + 40.0));
  a.hair = lerp(hair, grey, a.greyFraction);
  a.hairCurl = trait(g, Trait::HairCurl);
  a.hairDensity = clamp01(trait(g, Trait::HairDensity) - 0.15 * ramp(age, 60.0, 95.0));

  const double balding = trait(g, Trait::Balding);
  if (male) {
    const double onset = 45.0 - balding * 25.0;
    a.baldness = clamp01(ramp(age, onset, onset + 25.0) * clamp01((balding - 0.25) * 1.6));
  } else {
    a.baldness = 0.15 * ramp(age, 60.0, 90.0) * balding;
  }
  a.beardPotential = male ? trait(g, Trait::BeardDensity) * ramp(age, 13.0, 22.0) : 0.0;

  // --- Eyes ----------------------------------------------------------------
  a.eyeColour = eyeClass(g);
  a.eyeLeft = kEyes[int(a.eyeColour)];
  a.eyeRight = a.eyeLeft;
  a.heterochromia = g.expresses(Mendel::Heterochromia) && unitDraw(g.devSeed, 999) < 0.35;
  if (a.heterochromia) {
    const int other = int(a.eyeColour) >= 3 ? int(a.eyeColour) - 3 : int(a.eyeColour) + 3;
    a.eyeRight = kEyes[other];
  }

  // --- Mendelian -----------------------------------------------------------
  a.dimples = g.expresses(Mendel::Dimples);
  a.cleftChin = g.expresses(Mendel::CleftChin) && puberty > 0.5; // shows as the jaw forms
  a.widowsPeak = g.expresses(Mendel::WidowsPeak) && age >= 6.0;
  a.attachedLobes = g.expresses(Mendel::AttachedLobes);
  a.gapTooth = g.expresses(Mendel::GapTooth) && age >= 7.0 && age < 70.0; // adult teeth; dentures later
  if (g.expresses(Mendel::Freckles) && age >= 2.0) {
    a.freckles = clamp01((0.35 + 0.65 * pheo) * (0.7 + 0.3 * clamp01(0.5 + life.sun)) * (1.0 - 0.75 * melanin) *
                         (1.0 - 0.4 * ramp(age, 40.0, 80.0)));
  }
  return a;
}

double featureLikeness(const Genome& a, const Genome& b, Feature f) {
  if (!a.valid() || !b.valid()) return 0.0;
  const FeatureDef& d = kFeatures[int(f)];
  double diff = 0.0;
  double weight = 0.0;
  for (int i = 0; i < d.traitCount; ++i) {
    diff += std::fabs(a.additive(d.traits[i]) - b.additive(d.traits[i]));
    weight += 1.0;
  }
  for (int i = 0; i < d.mendelCount; ++i) {
    diff += 0.5 * (a.expresses(d.mendel[i]) == b.expresses(d.mendel[i]) ? 0.0 : 1.0);
    weight += 0.5;
  }
  return clamp01(1.0 - 2.5 * diff / weight);
}

double resemblance(const Genome& a, const Genome& b) {
  double sum = 0.0;
  for (int f = 0; f < kFeatureCount; ++f) sum += featureLikeness(a, b, Feature(f));
  return sum / double(kFeatureCount);
}

std::vector<Feature> sharedFeatures(const Genome& a, const Genome& b, double threshold) {
  std::vector<Feature> out;
  std::vector<double> score;
  for (int f = 0; f < kFeatureCount; ++f) {
    const double s = featureLikeness(a, b, Feature(f));
    if (s < threshold) continue;
    // Insertion sort, most striking first; ties keep enum order (deterministic).
    size_t at = out.size();
    while (at > 0 && score[at - 1] < s) --at;
    out.insert(out.begin() + long(at), Feature(f));
    score.insert(score.begin() + long(at), s);
  }
  return out;
}

} // namespace ihc
