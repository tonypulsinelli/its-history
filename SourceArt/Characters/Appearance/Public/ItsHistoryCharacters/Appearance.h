#pragma once
// Turns a Genome plus age, sex and lifestyle into concrete look parameters:
// face shape values, colours, height and proportion, hair greying, wrinkles,
// posture. MetaHuman.h maps them onto MetaHuman controls (the photoreal
// direction Tony chose on 2026-12-16).
//
// The same person at any age is one call: resolve(genome, sex, ageYears, ...).
// Age is continuous (lives last 12-24 real hours, so the look must change
// smoothly, not in jumps); stage() names the band for animation sets and
// wardrobe.
#include "ItsHistoryCharacters/Genome.h"

#include <string>
#include <vector>

namespace ihc {

enum class Sex : uint8_t { Female, Male };

// Age bands. Ages in years, half-open: [from, to).
enum class Stage : uint8_t { Baby, Toddler, Child, Teen, YoungAdult, Adult, Elder, Count };
constexpr int kStageCount = int(Stage::Count);
Stage stageForAge(double ageYears);
const char* toString(Stage s);    // "baby", "toddler", ... (matches the CSV data)
double stageStartAge(Stage s);    // 0, 1, 4, 13, 20, 36, 60

// sRGB-encoded colour in 0..1, as artists pick swatches. Unreal converts with
// FLinearColor::FromSRGBColor. Kept in sRGB so the core needs no pow() (which
// may round differently between C libraries).
struct Color {
  double r = 0, g = 0, b = 0;
};
Color lerp(const Color& a, const Color& b, double t);
std::string toHex(const Color& c); // "#RRGGBB"
Color fromHex(const char* hex);     // "#RRGGBB"

// How a life is being lived, from the sim. All -1..1, 0 = average.
struct Lifestyle {
  double fitness = 0.0;  // sedentary .. active (body mass, posture)
  double hardship = 0.0; // comfortable .. hard life (skin aging, early grey)
  double sun = 0.0;      // indoors .. outdoor work (skin aging, freckles)
};

enum class EyeColour : uint8_t { Blue, Grey, Green, Hazel, LightBrown, DarkBrown };
const char* toString(EyeColour e);

// Groups of features people recognise and comment on ("you have her eyes").
enum class Feature : uint8_t { Eyes, Nose, Mouth, Jaw, Hair, Skin, Ears, Height, Count };
constexpr int kFeatureCount = int(Feature::Count);
const char* toString(Feature f);

// The art style is still open, so proportions come in two profiles. Genes,
// colours and aging are identical in both.
enum class LookProfile : uint8_t { Natural, Stylised };
const char* toString(LookProfile p);

// Total height / head height at an age, for a profile. Natural: 4 at birth,
// 7.5 adult. Stylised: 3 at birth, 6 adult. Both dip slightly in old age.
double headsTallFor(LookProfile profile, double ageYears);

struct Appearance {
  // Identity
  Stage stage = Stage::Adult;
  double ageYears = 0.0;
  Sex sex = Sex::Female;
  LookProfile profile = LookProfile::Natural;

  // Body
  double heightCm = 0.0;
  double headsTall = 7.5;      // total height / head height (see LookProfile)
  double bodyMass = 0.5;       // 0 slight .. 1 heavy (blend shape)
  double shoulderWidth = 0.5;  // 0..1
  double hipWidth = 0.5;       // 0..1
  double posture = 0.0;        // 0 upright .. 1 stooped elder

  // Face shape values in 0..1 (0.5 neutral), in Trait order
  // FaceLength .. EarOutward. Index with faceMorph(Trait).
  double morphs[int(Trait::EarOutward) - int(Trait::FaceLength) + 1];
  double youth = 0.0;          // 0 adult .. 1 newborn: big eyes, round cheeks, button nose

  // Colour. The swatches are preview colours for boards and debug views; the
  // game drives MetaHuman with the scalar values (see MetaHuman.h).
  double skinTone = 0.5;       // 0 lightest .. 1 deepest
  double skinUndertone = 0.5;  // 0 cool .. 1 warm
  double hairMelanin = 0.5;    // 0 blond .. 1 black (already lighter in childhood)
  double hairRedness = 0.0;    // 0 none .. 1 copper
  Color skin;
  Color hair;
  Color eyeLeft;
  Color eyeRight;              // differs only with heterochromia
  EyeColour eyeColour = EyeColour::DarkBrown;
  double hairCurl = 0.0;       // 0 straight .. 1 coily (groom/strand set choice)
  double hairDensity = 0.5;
  double greyFraction = 0.0;   // 0 none .. 1 white
  double baldness = 0.0;       // 0 full .. 1 bald crown and temples
  double beardPotential = 0.0; // 0 none .. 1 full (grooming decides if shown)
  double wrinkles = 0.0;       // 0 smooth .. 1 deep lines
  double ageSpots = 0.0;
  double freckles = 0.0;

  // Mendelian features
  bool dimples = false;
  bool cleftChin = false;
  bool widowsPeak = false;
  bool attachedLobes = false;
  bool gapTooth = false;
  bool heterochromia = false;

  double faceMorph(Trait t) const { return morphs[int(t) - int(Trait::FaceLength)]; }
};

constexpr int kMorphCount = int(Trait::EarOutward) - int(Trait::FaceLength) + 1;

Appearance resolve(const Genome& g, Sex sex, double ageYears, const Lifestyle& life = Lifestyle(),
                   LookProfile profile = LookProfile::Natural);

// 0..1 overall likeness of two people compared as adults (genes, not age):
// 1 = identical twins. Used for "family resemblance" checks and tests.
double resemblance(const Genome& a, const Genome& b);
// 0..1 likeness of one feature group.
double featureLikeness(const Genome& a, const Genome& b, Feature f);
// Features two people share strongly enough that a townsperson would remark
// on it, most striking first. The sim turns these into gossip ("She has old
// Walter's nose") and a reincarnated player into an uncanny moment.
std::vector<Feature> sharedFeatures(const Genome& a, const Genome& b, double threshold = 0.86);

} // namespace ihc
