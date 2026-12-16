#pragma once
// Genetics for It's History (a game by Apoth/TP).
//
// Every townsperson carries a Genome: a fixed list of loci, two alleles each
// (one from the mother, one from the father). Most visible traits are
// polygenic and additive, so a child lands near the midpoint of the parents
// with real spread, and siblings differ. A handful of traits are simple
// dominant/recessive ones (dimples, cleft chin, freckles...) so that a
// feature can skip a generation and come back: exactly what a reincarnated
// player can notice in a grandchild of a past life.
//
// Same rules as the sim core: plain C++17, no exceptions, no RTTI, no
// <random>, deterministic on every compiler. All randomness is a pure
// function of a 64-bit seed (counter-based hashing), so the same seed always
// gives the same person no matter the order people are created in.
#include <cstdint>
#include <vector>

namespace ihc {

// Continuous traits, each the sum of several biallelic loci (0 or 1 per allele).
enum class Trait : uint8_t {
  // Colour
  SkinMelanin,     // light .. deep
  SkinUndertone,   // cool .. warm
  HairEumelanin,   // blond .. black
  HairPheomelanin, // none .. copper red
  EyeMelanin,      // blue/grey .. dark brown
  EyeGreen,        // modifies light eyes toward green/hazel
  // Hair and body
  HairCurl,        // straight .. coily
  HairDensity,     // fine .. thick
  Height,          // short .. tall (relative to sex mean)
  Build,           // slight .. sturdy
  // Face shape (0.5 = neutral; see MetaHuman.h for how each moves a face)
  FaceLength,
  FaceWidth,
  JawWidth,
  CheekFullness,
  ChinProminence,
  ForeheadHeight,
  BrowWeight,
  EyeSize,
  EyeSpacing,
  EyeTilt,         // down-turned .. up-turned
  NoseLength,
  NoseWidth,
  NoseBridge,      // flat .. high
  NoseTip,         // drooping .. upturned
  LipFullness,
  MouthWidth,
  EarSize,
  EarOutward,
  // Aging and sex-influenced traits
  GreyingAge,      // early grey .. late grey
  Balding,         // propensity, expressed mostly in males
  BeardDensity,    // expressed in males
  SkinAging,       // smooth for years .. lines early
  Count
};

// Simple Mendelian traits. Dominant ones show with one copy, recessive with two.
enum class Mendel : uint8_t {
  Dimples,         // dominant
  CleftChin,       // dominant
  WidowsPeak,      // dominant
  Freckles,        // dominant, needs some red pigment to show strongly
  AttachedLobes,   // recessive
  GapTooth,        // recessive
  Heterochromia,   // recessive and also needs a rare roll; a once-a-century look
  Count
};

constexpr int kTraitCount = int(Trait::Count);
constexpr int kMendelCount = int(Mendel::Count);

struct TraitInfo {
  const char* id;     // snake_case, stable: used in data, saves and the UE bridge
  int loci;           // how many biallelic loci add up to this trait
};
struct MendelInfo {
  const char* id;
  bool dominant;
};

const TraitInfo& traitInfo(Trait t);
const MendelInfo& mendelInfo(Mendel m);
// Total loci across all continuous traits, plus one locus per Mendelian trait.
int lociCount();

// Counter-based deterministic random numbers: value depends only on (seed, n).
uint64_t mix64(uint64_t x);
inline uint64_t hashDraw(uint64_t seed, uint64_t n) { return mix64(seed ^ mix64(n + 0x9E3779B97F4A7C15ull)); }
inline double unitDraw(uint64_t seed, uint64_t n) { return double(hashDraw(seed, n) >> 11) * (1.0 / 9007199254740992.0); }

// Allele frequencies for founders (people not born in town: the first
// settlers and immigrants). Each value is the chance an allele is 1 for that
// trait. Pools are art-directed palettes of looks, not real-world groups.
struct FounderPool {
  const char* id = "";
  double weight = 1.0; // share of founders drawn from this pool
  double trait[kTraitCount];
  double mendel[kMendelCount];
  FounderPool() {
    for (double& v : trait) v = 0.5;
    for (double& v : mendel) v = 0.5;
  }
};

// The built-in pools. Several pools so the town starts visibly diverse and
// families stay distinct for generations.
const std::vector<FounderPool>& defaultFounderPools();

struct Genome {
  // alleles[2*i] from the mother, alleles[2*i+1] from the father.
  std::vector<uint8_t> alleles;
  // Small per-person developmental noise seed: identical twins share genes but
  // still differ slightly. Sourced from the person's own seed.
  uint64_t devSeed = 0;

  bool valid() const { return int(alleles.size()) == 2 * lociCount(); }
  // 0..1: share of "1" alleles across the trait's loci.
  double additive(Trait t) const;
  // Number of "1" alleles (0, 1 or 2) at a Mendelian locus.
  int copies(Mendel m) const;
  bool expresses(Mendel m) const;
};

// A founder: alleles drawn from one pool (picked by weights) or a fixed pool.
Genome makeFounder(uint64_t seed, int poolIndex = -1,
                   const std::vector<FounderPool>& pools = defaultFounderPools());

// A child: one allele from each parent at every locus, with a tiny mutation rate.
struct InheritOptions {
  double mutationRate = 0.002;
};
Genome inherit(const Genome& mother, const Genome& father, uint64_t childSeed,
               const InheritOptions& opt = InheritOptions());

// An identical twin: same alleles, own developmental noise.
Genome identicalTwin(const Genome& sibling, uint64_t twinSeed);

// Stable 64-bit fingerprint (saves, determinism checks).
uint64_t fingerprint(const Genome& g);

} // namespace ihc
