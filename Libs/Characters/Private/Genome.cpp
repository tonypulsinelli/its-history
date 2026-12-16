#include "ItsHistoryCharacters/Genome.h"

namespace ihc {

namespace {

// Loci per trait. More loci = smoother, more "blended" inheritance; fewer =
// more surprising children. Skin and height are strongly polygenic.
const TraitInfo kTraits[kTraitCount] = {
    {"skin_melanin", 8},    {"skin_undertone", 3}, {"hair_eumelanin", 6}, {"hair_pheomelanin", 3},
    {"eye_melanin", 4},     {"eye_green", 2},      {"hair_curl", 4},      {"hair_density", 3},
    {"height", 8},          {"build", 4},          {"face_length", 4},    {"face_width", 4},
    {"jaw_width", 4},       {"cheek_fullness", 4}, {"chin_prominence", 4}, {"forehead_height", 4},
    {"brow_weight", 4},     {"eye_size", 4},       {"eye_spacing", 4},    {"eye_tilt", 4},
    {"nose_length", 4},     {"nose_width", 4},     {"nose_bridge", 4},    {"nose_tip", 4},
    {"lip_fullness", 4},    {"mouth_width", 4},    {"ear_size", 3},       {"ear_outward", 2},
    {"greying_age", 4},     {"balding", 3},        {"beard_density", 3},  {"skin_aging", 3},
};

const MendelInfo kMendel[kMendelCount] = {
    {"dimples", true},       {"cleft_chin", true}, {"widows_peak", true}, {"freckles", true},
    {"attached_lobes", false}, {"gap_tooth", false}, {"heterochromia", false},
};

struct Layout {
  int traitStart[kTraitCount];
  int mendelStart;
  int total;
  Layout() {
    int at = 0;
    for (int i = 0; i < kTraitCount; ++i) {
      traitStart[i] = at;
      at += kTraits[i].loci;
    }
    mendelStart = at;
    total = at + kMendelCount;
  }
};

const Layout& layout() {
  static const Layout l;
  return l;
}

FounderPool makePool(const char* id, double weight) {
  FounderPool p;
  p.id = id;
  p.weight = weight;
  for (double& v : p.trait) v = 0.5;
  p.mendel[int(Mendel::Dimples)] = 0.25;
  p.mendel[int(Mendel::CleftChin)] = 0.12;
  p.mendel[int(Mendel::WidowsPeak)] = 0.2;
  p.mendel[int(Mendel::Freckles)] = 0.2;
  p.mendel[int(Mendel::AttachedLobes)] = 0.5;
  p.mendel[int(Mendel::GapTooth)] = 0.25;
  p.mendel[int(Mendel::Heterochromia)] = 0.08;
  return p;
}

void set(FounderPool& p, Trait t, double v) { p.trait[int(t)] = v; }

std::vector<FounderPool> buildPools() {
  // Art-directed palettes of looks. Each tunes the odds of a few traits so
  // founder families read as distinct silhouettes and colourings from the
  // high camera. Names are neutral on purpose.
  std::vector<FounderPool> pools;

  FounderPool fair = makePool("pool_fair", 1.0);
  set(fair, Trait::SkinMelanin, 0.15); set(fair, Trait::HairEumelanin, 0.3);
  set(fair, Trait::HairPheomelanin, 0.35); set(fair, Trait::EyeMelanin, 0.2);
  set(fair, Trait::EyeGreen, 0.4); set(fair, Trait::HairCurl, 0.25);
  set(fair, Trait::Height, 0.58); set(fair, Trait::NoseBridge, 0.62);
  fair.mendel[int(Mendel::Freckles)] = 0.4;
  pools.push_back(fair);

  FounderPool olive = makePool("pool_olive", 1.0);
  set(olive, Trait::SkinMelanin, 0.38); set(olive, Trait::SkinUndertone, 0.7);
  set(olive, Trait::HairEumelanin, 0.75); set(olive, Trait::HairPheomelanin, 0.12);
  set(olive, Trait::EyeMelanin, 0.65); set(olive, Trait::HairCurl, 0.5);
  set(olive, Trait::BrowWeight, 0.66); set(olive, Trait::NoseLength, 0.6);
  set(olive, Trait::BeardDensity, 0.72);
  pools.push_back(olive);

  FounderPool deep = makePool("pool_deep", 0.9);
  set(deep, Trait::SkinMelanin, 0.82); set(deep, Trait::SkinUndertone, 0.6);
  set(deep, Trait::HairEumelanin, 0.92); set(deep, Trait::HairPheomelanin, 0.05);
  set(deep, Trait::EyeMelanin, 0.9); set(deep, Trait::HairCurl, 0.85);
  set(deep, Trait::HairDensity, 0.65); set(deep, Trait::LipFullness, 0.7);
  set(deep, Trait::NoseWidth, 0.64); set(deep, Trait::SkinAging, 0.3);
  set(deep, Trait::GreyingAge, 0.62);
  pools.push_back(deep);

  FounderPool east = makePool("pool_east", 0.8);
  set(east, Trait::SkinMelanin, 0.3); set(east, Trait::SkinUndertone, 0.62);
  set(east, Trait::HairEumelanin, 0.9); set(east, Trait::HairPheomelanin, 0.05);
  set(east, Trait::EyeMelanin, 0.88); set(east, Trait::HairCurl, 0.1);
  set(east, Trait::HairDensity, 0.6); set(east, Trait::EyeTilt, 0.66);
  set(east, Trait::NoseBridge, 0.35); set(east, Trait::BeardDensity, 0.3);
  set(east, Trait::Balding, 0.35); set(east, Trait::Height, 0.45);
  pools.push_back(east);

  FounderPool warm = makePool("pool_warm", 0.9);
  set(warm, Trait::SkinMelanin, 0.55); set(warm, Trait::SkinUndertone, 0.78);
  set(warm, Trait::HairEumelanin, 0.85); set(warm, Trait::HairPheomelanin, 0.12);
  set(warm, Trait::EyeMelanin, 0.82); set(warm, Trait::HairCurl, 0.4);
  set(warm, Trait::CheekFullness, 0.62); set(warm, Trait::Height, 0.44);
  set(warm, Trait::FaceWidth, 0.6);
  pools.push_back(warm);

  return pools;
}

} // namespace

const TraitInfo& traitInfo(Trait t) { return kTraits[int(t)]; }
const MendelInfo& mendelInfo(Mendel m) { return kMendel[int(m)]; }
int lociCount() { return layout().total; }

uint64_t mix64(uint64_t x) {
  // SplitMix64 finaliser.
  x += 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}

const std::vector<FounderPool>& defaultFounderPools() {
  static const std::vector<FounderPool> pools = buildPools();
  return pools;
}

double Genome::additive(Trait t) const {
  if (!valid()) return 0.0;
  const int start = layout().traitStart[int(t)];
  const int n = kTraits[int(t)].loci;
  int sum = 0;
  for (int i = 0; i < n; ++i) sum += alleles[size_t(2 * (start + i))] + alleles[size_t(2 * (start + i) + 1)];
  return double(sum) / double(2 * n);
}

int Genome::copies(Mendel m) const {
  if (!valid()) return 0;
  const int at = layout().mendelStart + int(m);
  return alleles[size_t(2 * at)] + alleles[size_t(2 * at + 1)];
}

bool Genome::expresses(Mendel m) const {
  const int c = copies(m);
  return kMendel[int(m)].dominant ? c >= 1 : c == 2;
}

Genome makeFounder(uint64_t seed, int poolIndex, const std::vector<FounderPool>& pools) {
  Genome g;
  g.alleles.assign(size_t(2 * lociCount()), 0);
  g.devSeed = mix64(seed ^ 0xD3E5ull);
  if (pools.empty()) return g;

  int pool = poolIndex;
  if (pool < 0 || pool >= int(pools.size())) {
    double total = 0.0;
    for (const FounderPool& p : pools) total += p.weight;
    double roll = unitDraw(seed, 0) * total;
    pool = int(pools.size()) - 1;
    for (int i = 0; i < int(pools.size()); ++i) {
      roll -= pools[size_t(i)].weight;
      if (roll < 0.0) { pool = i; break; }
    }
  }
  const FounderPool& p = pools[size_t(pool)];
  const Layout& l = layout();
  uint64_t n = 1;
  for (int t = 0; t < kTraitCount; ++t) {
    for (int i = 0; i < kTraits[t].loci; ++i) {
      const int at = l.traitStart[t] + i;
      for (int a = 0; a < 2; ++a) g.alleles[size_t(2 * at + a)] = unitDraw(seed, n++) < p.trait[t] ? 1 : 0;
    }
  }
  for (int m = 0; m < kMendelCount; ++m) {
    const int at = l.mendelStart + m;
    for (int a = 0; a < 2; ++a) g.alleles[size_t(2 * at + a)] = unitDraw(seed, n++) < p.mendel[m] ? 1 : 0;
  }
  return g;
}

Genome inherit(const Genome& mother, const Genome& father, uint64_t childSeed, const InheritOptions& opt) {
  Genome g;
  const int loci = lociCount();
  g.alleles.assign(size_t(2 * loci), 0);
  g.devSeed = mix64(childSeed ^ 0xD3E5ull);
  if (!mother.valid() || !father.valid()) return g;
  for (int i = 0; i < loci; ++i) {
    const uint64_t base = uint64_t(i) * 4;
    const int fromMother = int(hashDraw(childSeed, base) & 1u);
    const int fromFather = int(hashDraw(childSeed, base + 1) & 1u);
    uint8_t m = mother.alleles[size_t(2 * i + fromMother)];
    uint8_t f = father.alleles[size_t(2 * i + fromFather)];
    if (unitDraw(childSeed, base + 2) < opt.mutationRate) m = uint8_t(1 - m);
    if (unitDraw(childSeed, base + 3) < opt.mutationRate) f = uint8_t(1 - f);
    g.alleles[size_t(2 * i)] = m;
    g.alleles[size_t(2 * i + 1)] = f;
  }
  return g;
}

Genome identicalTwin(const Genome& sibling, uint64_t twinSeed) {
  Genome g = sibling;
  g.devSeed = mix64(twinSeed ^ 0xD3E5ull);
  return g;
}

uint64_t fingerprint(const Genome& g) {
  uint64_t h = 0xC0FFEEull ^ uint64_t(g.alleles.size());
  uint64_t word = 0;
  int bits = 0;
  for (uint8_t a : g.alleles) {
    word = (word << 1) | (a & 1u);
    if (++bits == 64) { h = mix64(h ^ word); word = 0; bits = 0; }
  }
  h = mix64(h ^ word ^ uint64_t(bits));
  return mix64(h ^ g.devSeed);
}

} // namespace ihc
