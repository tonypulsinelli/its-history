// Tests for character genetics, aging and wardrobe. No framework: each test is
// a function; CHECK records failures and the run returns non-zero on any.
#include "ItsHistoryCharacters/AgeMotion.h"
#include "ItsHistoryCharacters/BodyProportions.h"
#include "ItsHistoryCharacters/Appearance.h"
#include "ItsHistoryCharacters/Genome.h"
#include "ItsHistoryCharacters/Lineage.h"
#include "ItsHistoryCharacters/MetaHuman.h"
#include "ItsHistoryCharacters/Wardrobe.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

using namespace ihc;

static int gFailures = 0;
static int gChecks = 0;
#define CHECK(cond)                                                                 \
  do {                                                                              \
    ++gChecks;                                                                      \
    if (!(cond)) {                                                                  \
      ++gFailures;                                                                  \
      std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                 \
    }                                                                               \
  } while (0)

static std::string readFile(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

static Catalogue loadCatalogue() { return parseWardrobeCsv(readFile(std::string(IHC_DATA_DIR) + "/wardrobe.csv")); }

static void testDeterminism() {
  const Genome a = makeFounder(42);
  const Genome b = makeFounder(42);
  CHECK(fingerprint(a) == fingerprint(b));
  CHECK(fingerprint(makeFounder(43)) != fingerprint(a));
  const Genome c1 = inherit(a, makeFounder(7), 1001);
  const Genome c2 = inherit(a, makeFounder(7), 1001);
  CHECK(fingerprint(c1) == fingerprint(c2));
  CHECK(a.valid() && c1.valid());
  const Appearance x = resolve(c1, Sex::Female, 33.0);
  const Appearance y = resolve(c2, Sex::Female, 33.0);
  CHECK(x.heightCm == y.heightCm && toHex(x.hair) == toHex(y.hair));
}

static void testChildrenLandBetweenParents() {
  const Genome mom = makeFounder(11, 0); // fair pool
  const Genome dad = makeFounder(12, 2); // deep pool
  const int n = 3000;
  double worst = 0.0;
  for (int t = 0; t < kTraitCount; ++t) {
    double sum = 0.0;
    for (int i = 0; i < n; ++i) sum += inherit(mom, dad, 5000u + uint64_t(i)).additive(Trait(t));
    const double mid = 0.5 * (mom.additive(Trait(t)) + dad.additive(Trait(t)));
    const double err = std::fabs(sum / n - mid);
    if (err > worst) worst = err;
  }
  std::printf("  worst |child mean - midparent| = %.4f\n", worst);
  CHECK(worst < 0.03);
}

static void testFamiliesResemble() {
  double twins = 0, sibs = 0, parentChild = 0, grand = 0, strangers = 0;
  int sharedPC = 0, sharedStr = 0;
  const int families = 400;
  for (int f = 0; f < families; ++f) {
    const uint64_t s = 100000u + uint64_t(f) * 97u;
    const Genome gm = makeFounder(s + 1), gf = makeFounder(s + 2);
    const Genome mom = inherit(gm, gf, s + 3);
    const Genome dad = makeFounder(s + 4);
    const Genome kid1 = inherit(mom, dad, s + 5);
    const Genome kid2 = inherit(mom, dad, s + 6);
    const Genome twin = identicalTwin(kid1, s + 7);
    const Genome stranger = makeFounder(s + 8);
    twins += resemblance(kid1, twin);
    sibs += resemblance(kid1, kid2);
    parentChild += resemblance(mom, kid1);
    grand += resemblance(gm, kid1);
    strangers += resemblance(kid1, stranger);
    sharedPC += int(sharedFeatures(mom, kid1).size());
    sharedStr += int(sharedFeatures(stranger, kid1).size());
  }
  twins /= families; sibs /= families; parentChild /= families; grand /= families; strangers /= families;
  std::printf("  resemblance: twins %.3f siblings %.3f parent-child %.3f grandparent %.3f strangers %.3f\n", twins, sibs,
              parentChild, grand, strangers);
  std::printf("  remarked features per pair: parent-child %.2f strangers %.2f\n", double(sharedPC) / families,
              double(sharedStr) / families);
  CHECK(twins > 0.99);
  CHECK(sibs > strangers + 0.06);
  CHECK(parentChild > strangers + 0.06);
  CHECK(grand > strangers + 0.02);
  CHECK(parentChild > grand);
  CHECK(sharedPC > 2 * sharedStr);
}

static void testRecessiveSkipsAGeneration() {
  // Find two carriers of the gap tooth (one copy, not expressed).
  Genome carrierA, carrierB;
  bool haveA = false, haveB = false;
  for (uint64_t s = 1; s < 5000 && !(haveA && haveB); ++s) {
    const Genome g = makeFounder(s);
    if (g.copies(Mendel::GapTooth) != 1) continue;
    if (!haveA) { carrierA = g; haveA = true; }
    else { carrierB = g; haveB = true; }
  }
  CHECK(haveA && haveB);
  CHECK(!carrierA.expresses(Mendel::GapTooth) && !carrierB.expresses(Mendel::GapTooth));
  int shows = 0;
  const int n = 4000;
  for (int i = 0; i < n; ++i) shows += inherit(carrierA, carrierB, 90000u + uint64_t(i)).expresses(Mendel::GapTooth);
  const double share = double(shows) / n;
  std::printf("  carrier x carrier children with the trait: %.3f (expect ~0.25)\n", share);
  CHECK(share > 0.21 && share < 0.29);
}

static void testAging() {
  for (uint64_t s = 1; s <= 200; ++s) {
    const Genome g = makeFounder(s);
    const Sex sex = (s & 1u) ? Sex::Male : Sex::Female;
    double lastH = 0.0, lastHeads = 0.0, lastGrey = -1.0, lastWrinkles = -1.0;
    for (int m = 0; m <= 100 * 4; ++m) {
      const double age = m * 0.25;
      const Appearance a = resolve(g, sex, age);
      if (age <= 20.0) { CHECK(a.heightCm >= lastH); lastH = a.heightCm; }
      if (age <= 25.0) { CHECK(a.headsTall >= lastHeads); lastHeads = a.headsTall; }
      CHECK(a.greyFraction >= lastGrey);
      CHECK(a.wrinkles >= lastWrinkles);
      lastGrey = a.greyFraction;
      lastWrinkles = a.wrinkles;
      if (age == 30.0) CHECK(a.heightCm > 135.0 && a.heightCm < 210.0);
      if (age == 0.0) CHECK(a.heightCm > 42.0 && a.heightCm < 62.0);
      for (int i = 0; i < kMorphCount; ++i) CHECK(a.morphs[i] >= 0.0 && a.morphs[i] <= 1.0);
    }
    CHECK(resolve(g, sex, 90.0).greyFraction > 0.5);
  }
  CHECK(stageForAge(0.5) == Stage::Baby);
  CHECK(stageForAge(1.0) == Stage::Toddler);
  CHECK(stageForAge(12.99) == Stage::Child);
  CHECK(stageForAge(13.0) == Stage::Teen);
  CHECK(stageForAge(36.0) == Stage::Adult);
  CHECK(stageForAge(60.0) == Stage::Elder);
  CHECK(std::strcmp(toString(Stage::YoungAdult), "young_adult") == 0);
}

static void testBabiesLookAlikeThenDiverge() {
  // Spread of face morphs across people is narrower at birth than at 30.
  double var0 = 0.0, var30 = 0.0;
  const int n = 300;
  for (int i = 0; i < n; ++i) {
    const Genome g = makeFounder(7000u + uint64_t(i));
    const Appearance b = resolve(g, Sex::Female, 0.0);
    const Appearance a = resolve(g, Sex::Female, 30.0);
    for (int k = 0; k < kMorphCount; ++k) {
      var0 += (b.morphs[k] - 0.5) * (b.morphs[k] - 0.5);
      var30 += (a.morphs[k] - 0.5) * (a.morphs[k] - 0.5);
    }
  }
  CHECK(var0 < 0.5 * var30);
}

static void testColours() {
  CHECK(toHex(fromHex("#E8A33D")) == "#E8A33D");
  CHECK(toHex(fromHex("2F7FD1")) == "#2F7FD1");
  // Kids are blonder than they will be as adults (eumelanin darkens with age).
  int darker = 0;
  for (uint64_t s = 1; s <= 100; ++s) {
    const Genome g = makeFounder(s, 0);
    const Color c3 = resolve(g, Sex::Female, 3.0).hair, c25 = resolve(g, Sex::Female, 25.0).hair;
    if (c25.r + c25.g + c25.b <= c3.r + c3.g + c3.b + 1e-9) ++darker;
  }
  CHECK(darker >= 95);
}

static void testWardrobe() {
  const Catalogue cat = loadCatalogue();
  for (const std::string& e : cat.errors) std::printf("  csv: %s\n", e.c_str());
  CHECK(cat.errors.empty());
  CHECK(cat.garments.size() > 200);

  int requests = 0, complete = 0;
  const Formality forms[3] = {Formality::Casual, Formality::Formal, Formality::Sleep};
  const Season seasons[2] = {Season::Warm, Season::Cold};
  for (int st = 0; st < kStageCount; ++st)
    for (int era = 0; era < int(Era::Count); ++era)
      for (int cl = 0; cl < int(SocialClass::Count); ++cl)
        for (Formality fo : forms)
          for (Season se : seasons)
            for (uint64_t seed = 0; seed < 6; ++seed) {
              OutfitRequest r;
              r.wearer = seed & 1u ? Dress::Masculine : Dress::Feminine; // conventional dress for both
              r.stage = Stage(st);
              r.currentEra = Era(era);
              r.formativeEra = Era((era + int(seed)) % int(Era::Count));
              r.socialClass = SocialClass(cl);
              r.formality = fo;
              r.season = se;
              r.seed = seed * 7919u + uint64_t(st * 100 + era * 10 + cl);
              const Outfit o = pickOutfit(cat, r);
              ++requests;
              if (o.complete) ++complete;
              else
                std::printf("  incomplete: %s %s %s %s %s\n", toString(r.stage), toString(r.currentEra),
                            toString(r.socialClass), toString(r.formality), se == Season::Cold ? "cold" : "warm");
            }
  std::printf("  complete outfits: %d / %d\n", complete, requests);
  CHECK(complete >= requests * 98 / 100);

  const char* jobs[] = {"farm", "sawmill", "store", "tavern", "clinic", "newspaper", "workshop", "school", "townhall"};
  for (const char* job : jobs) {
    int uniformed = 0;
    for (uint64_t seed = 0; seed < 20; ++seed) {
      OutfitRequest r;
      r.stage = Stage::Adult;
      r.job = job;
      r.formality = Formality::Work;
      r.seed = seed;
      r.socialClass = SocialClass::Working;
      if (std::strcmp(job, "clinic") == 0 || std::strcmp(job, "townhall") == 0) r.socialClass = SocialClass::Middle;
      const Outfit o = pickOutfit(cat, r);
      for (const OutfitPiece& p : o.pieces)
        for (const std::string& j : p.garment->jobs)
          if (j == job) { ++uniformed; goto next; }
    next:;
    }
    std::printf("  %-9s at work in uniform: %d/20\n", job, uniformed);
    CHECK(uniformed >= 18);
  }

  // Conventional dress (Tony, 2026-12-16): nobody wears the other sex's garments, every
  // job still has a uniform for both, and both can dress for a funeral at every age.
  for (int st = 0; st < kStageCount; ++st)
    for (int sx = 0; sx < 2; ++sx)
      for (uint64_t seed = 0; seed < 40; ++seed) {
        OutfitRequest r;
        r.stage = Stage(st);
        r.wearer = sx ? Dress::Masculine : Dress::Feminine;
        r.formality = Formality(seed % 4);
        r.season = seed & 4u ? Season::Cold : Season::Warm;
        r.socialClass = SocialClass(seed % 3);
        r.currentEra = Era(seed % 3);
        r.formativeEra = Era((seed / 3) % 3);
        r.seed = seed * 131u + uint64_t(st);
        const Outfit o = pickOutfit(cat, r);
        for (const OutfitPiece& p : o.pieces)
          CHECK(p.garment->dress == Dress::Any || p.garment->dress == r.wearer);
        if (r.formality == Formality::Formal) CHECK(o.complete); // funerals, weddings: both, every age
      }
  // School uniform for both sexes.
  for (int sx = 0; sx < 2; ++sx)
    for (Stage st : {Stage::Child, Stage::Teen}) {
      OutfitRequest r;
      r.stage = st;
      r.job = "student";
      r.formality = Formality::Work;
      r.wearer = sx ? Dress::Masculine : Dress::Feminine;
      bool uniform = false;
      for (uint64_t seed = 0; seed < 10 && !uniform; ++seed) {
        r.seed = seed;
        for (const OutfitPiece& p : pickOutfit(cat, r).pieces)
          for (const std::string& j : p.garment->jobs) uniform = uniform || j == "student";
      }
      CHECK(uniform);
    }
  for (int sx = 0; sx < 2; ++sx)
    for (const char* job : jobs) {
      OutfitRequest r;
      r.stage = Stage::Adult;
      r.job = job;
      r.formality = Formality::Work;
      r.socialClass = SocialClass::Middle;
      r.wearer = sx ? Dress::Masculine : Dress::Feminine;
      bool uniform = false;
      for (uint64_t seed = 0; seed < 10 && !uniform; ++seed) {
        r.seed = seed;
        for (const OutfitPiece& p : pickOutfit(cat, r).pieces)
          for (const std::string& j : p.garment->jobs) uniform = uniform || j == job;
      }
      CHECK(uniform);
    }
  CHECK(conventionalDress(Sex::Male) == Dress::Masculine && conventionalDress(Sex::Female) == Dress::Feminine);

  // A job's formal piece (the mayor's chain) is never worn on an ordinary work day.
  bool chainAtWork = false;
  for (uint64_t seed = 0; seed < 60; ++seed) {
    OutfitRequest r;
    r.stage = Stage::Adult;
    r.job = "townhall";
    r.formality = Formality::Work;
    r.socialClass = SocialClass::Middle;
    r.seed = seed;
    for (const OutfitPiece& p : pickOutfit(cat, r).pieces)
      if (p.garment->formality == Formality::Formal) chainAtWork = true;
  }
  CHECK(!chainAtWork);

  // Same request, same outfit.
  OutfitRequest r;
  r.seed = 77;
  const Outfit a = pickOutfit(cat, r), b = pickOutfit(cat, r);
  CHECK(a.pieces.size() == b.pieces.size());
  for (size_t i = 0; i < a.pieces.size() && i < b.pieces.size(); ++i)
    CHECK(a.pieces[i].garment == b.pieces[i].garment && a.pieces[i].colour == b.pieces[i].colour);
}

static void testCsvRejectsBadRows() {
  const std::string bad =
      "id,slot,name,eras,classes,jobs,stages,cut,seasons,formality,weight,palette,dress\n"
      "ok_tee,top,Tee,modern,middle,any,adult,any,any,casual,1,sky,any\n"
      "bad_slot,hat,Hat,modern,middle,any,adult,any,any,casual,1,sky,any\n"
      "short_row,top,Tee\n";
  const Catalogue c = parseWardrobeCsv(bad);
  CHECK(c.garments.size() == 1);
  CHECK(c.errors.size() == 2);
  CHECK(!parseWardrobeCsv("nope\n").errors.empty());
  const std::string hdr = "id,slot,name,eras,classes,jobs,stages,cut,seasons,formality,weight,palette,dress\n";
  const std::string row = "ok_tee,top,Tee,modern,middle,any,adult,any,any,casual,1.5,sky,any\n";
  CHECK(parseWardrobeCsv("\xEF\xBB\xBF" + hdr + row).errors.empty());               // BOM
  CHECK(parseWardrobeCsv(hdr + row + row).errors.size() == 1);                         // duplicate id
  CHECK(parseWardrobeCsv(hdr + "x,top,T,modern,middle,any,adult,any,any,casual,nan,sky,any\n").errors.size() == 1);
  CHECK(parseWardrobeCsv(hdr + "x,top,T,modern,middle,any,adult,any,any,casual,2abc,sky,any\n").errors.size() == 1);
  CHECK(parseWardrobeCsv(hdr + row).garments[0].weight == 1.5);
  CHECK(parseWardrobeCsv(hdr + "x,top,T,modern,middle,any,adult,any,any,casual,1,sky,maybe\n").errors.size() == 1);
  CHECK(parseWardrobeCsv(hdr + "x,top,T,modern,middle,any,adult,any,any,casual,1,sky,f\n").garments[0].dress ==
        Dress::Feminine);
}

static void testLookProfilesAndMetaHuman() {
  const Genome g = makeFounder(321);
  const Appearance nat = resolve(g, Sex::Female, 30.0);
  const Appearance sty = resolve(g, Sex::Female, 30.0, Lifestyle(), LookProfile::Stylised);
  CHECK(nat.headsTall > 7.4 && nat.headsTall < 7.6);
  CHECK(sty.headsTall > 5.9 && sty.headsTall < 6.1);
  CHECK(nat.heightCm == sty.heightCm && toHex(nat.hair) == toHex(sty.hair)); // only proportion differs
  CHECK(resolve(g, Sex::Female, 0.0).headsTall > resolve(g, Sex::Female, 0.0, Lifestyle(), LookProfile::Stylised).headsTall);

  const MetaHumanLook mn = toMetaHuman(nat);
  const MetaHumanLook ms = toMetaHuman(sty);
  CHECK(mn.headScale == 1.0);
  CHECK(ms.headScale > 1.2 && ms.headScale < 1.3);
  CHECK(mn.bodyBand == BodyBand::Adult);
  CHECK(toMetaHuman(resolve(g, Sex::Female, 0.5)).bodyBand == BodyBand::Baby);
  CHECK(toMetaHuman(resolve(g, Sex::Female, 2.0)).bodyBand == BodyBand::Toddler);
  CHECK(toMetaHuman(resolve(g, Sex::Female, 9.0)).bodyBand == BodyBand::Child);
  CHECK(toMetaHuman(resolve(g, Sex::Female, 15.0)).bodyBand == BodyBand::Teen);
  CHECK(mn.faceKey == toMetaHuman(resolve(g, Sex::Female, 30.0)).faceKey);
  CHECK(mn.faceKey != toMetaHuman(resolve(makeFounder(322), Sex::Female, 30.0)).faceKey);
  for (int i = 0; i < kMorphCount; ++i) CHECK(mn.face[i] >= -1.0 && mn.face[i] <= 1.0);
  CHECK(toMetaHuman(resolve(g, Sex::Male, 90.0)).hairWhiteness > 0.5);
  CHECK(mn.chestCm > 60.0 && mn.waistCm < mn.chestCm + 30.0);
  Lifestyle soft;
  soft.fitness = -1.0;
  CHECK(toMetaHuman(resolve(g, Sex::Female, 30.0, soft)).waistCm > mn.waistCm);
  CHECK(mn.irisLeft.rfind("iris_", 0) == 0);
  CHECK(sty.profile == LookProfile::Stylised && nat.profile == LookProfile::Natural);
  CHECK(headsTallFor(LookProfile::Natural, 30.0) == nat.headsTall);
}

static void testBadInputs() {
  const Genome g = makeFounder(9);
  const double nan = std::nan("");
  const Appearance a = resolve(g, Sex::Female, nan);
  CHECK(a.ageYears == 0.0 && a.heightCm > 40.0);
  Lifestyle bad;
  bad.fitness = nan;
  bad.sun = 5.0;
  const Appearance b = resolve(g, Sex::Male, 40.0, bad);
  CHECK(b.bodyMass >= 0.0 && b.bodyMass <= 1.0 && b.wrinkles >= 0.0 && b.wrinkles <= 1.0);
  const Genome empty;
  CHECK(empty.additive(Trait::Height) == 0.0 && empty.copies(Mendel::Dimples) == 0);
  CHECK(resemblance(empty, g) == 0.0);
  CHECK(toHex(fromHex(nullptr)) == "#000000");
}

static void testLineageFollowsTheSimsFamilyTree() {
  Lineage book;
  const Genome& gran = book.add(10, 1001);                 // founders: no parents known
  const Genome& gramps = book.add(11, 1002);
  CHECK(fingerprint(gran) == fingerprint(makeFounder(1001)));
  const Genome mom = book.add(20, 2001, 10, 11);           // copy: map nodes are stable, but be explicit
  CHECK(fingerprint(mom) == fingerprint(inherit(gran, gramps, 2001)));
  book.add(21, 2002);
  const Genome kid = book.add(30, 3001, 20, 21);
  CHECK(fingerprint(kid) == fingerprint(inherit(mom, *book.find(21), 3001)));
  // Idempotent: re-adding (e.g. after a load) returns the same genome, even with other args.
  CHECK(fingerprint(book.add(30, 9999, kNoPerson, kNoPerson)) == fingerprint(kid));
  // Unknown parent -> founder.
  CHECK(fingerprint(book.add(40, 4001, 20, 777)) == fingerprint(makeFounder(4001)));
  const Genome& twin = book.addIdenticalTwin(31, 3002, 30);
  CHECK(resemblance(twin, kid) > 0.999 && twin.devSeed != kid.devSeed);
  CHECK(book.size() == 7 && book.contains(31) && !book.contains(kNoPerson));
  // Same inputs in the same order on a fresh book: same faces.
  Lineage again;
  again.add(10, 1001); again.add(11, 1002); again.add(20, 2001, 10, 11); again.add(21, 2002);
  CHECK(fingerprint(again.add(30, 3001, 20, 21)) == fingerprint(kid));
}

static bool sameMotion(const Motion& a, const Motion& b) {
  for (int i = 0; i < kMotionFieldCount; ++i)
    if (motionField(a, i) != motionField(b, i)) return false;
  return true;
}

static bool motionInRange(const AgeMotionTable& t, const Motion& m) {
  for (int i = 0; i < kMotionFieldCount; ++i) {
    const float v = motionField(m, i);
    if (!(v == v) || v < 0.0f) return false;
  }
  return m.stoop <= 1.0f && m.armSwing <= 1.0f && m.bounce <= 1.0f && m.toddleWobble <= 1.0f && m.canRun <= 1.0f &&
         m.walkSpeedScale <= t.modifiers.walkSpeedScaleMax && m.strideScale <= t.modifiers.strideScaleMax;
}

static void testAgeMotion() {
  const AgeMotionTable& t = defaultAgeMotion();
  CHECK(valid(t));
  CHECK(t.knots.size() == 14);
  CHECK(t.knots.front().ageYears == 0.0f && t.knots.back().ageYears == 95.0f);
  CHECK(std::strcmp(motionFieldName(0), "walkSpeedScale") == 0 && std::strcmp(motionFieldName(7), "canRun") == 0);

  // Knots reproduce exactly at neutral fitness and mass.
  for (const AgeMotionKnot& k : t.knots) CHECK(sameMotion(motionFor(t, k.ageYears), k.motion));

  // Midpoints interpolate linearly.
  for (size_t i = 1; i < t.knots.size(); ++i) {
    const AgeMotionKnot& a = t.knots[i - 1];
    const AgeMotionKnot& b = t.knots[i];
    const Motion mid = motionFor(t, 0.5f * (a.ageYears + b.ageYears));
    for (int f = 0; f < kMotionFieldCount; ++f) {
      const float want = 0.5f * (motionField(a.motion, f) + motionField(b.motion, f));
      CHECK(std::fabs(motionField(mid, f) - want) < 1e-5f);
    }
  }

  // Clamped outside the table.
  CHECK(sameMotion(motionFor(t, -3.0f), t.knots.front().motion));
  CHECK(sameMotion(motionFor(t, 120.0f), t.knots.back().motion));
  CHECK(sameMotion(motionFor(t, 1e30f), t.knots.back().motion));
  CHECK(sameMotion(motionFor(t, std::nanf("")), t.knots.front().motion));

  // Infants: no walking, no running, whatever their fitness.
  for (float age = 0.0f; age <= 0.75f; age += 0.05f) {
    const Motion m = motionFor(t, age, 1.0f, 0.1f);
    CHECK(m.walkSpeedScale == 0.0f && m.canRun == 0.0f);
  }
  CHECK(motionFor(t, 1.5f).canRun == 0.0f);
  // Shape: toddlers wobble most, teens bounce most, elders stoop from ~65, kids fidget most.
  CHECK(motionFor(t, 1.0f).toddleWobble > motionFor(t, 8.0f).toddleWobble);
  CHECK(motionFor(t, 13.0f).bounce > motionFor(t, 30.0f).bounce);
  CHECK(motionFor(t, 50.0f).stoop == 0.0f && motionFor(t, 85.0f).stoop > motionFor(t, 70.0f).stoop);
  CHECK(motionFor(t, 3.0f).idleFidgetPerMin > motionFor(t, 40.0f).idleFidgetPerMin);
  CHECK(motionFor(t, 90.0f).walkSpeedScale < motionFor(t, 65.0f).walkSpeedScale);

  // Ranges valid everywhere, including extreme modifiers and garbage inputs.
  const float fits[] = {-1.0f, 0.0f, 0.5f, 1.0f, 2.0f, std::nanf("")};
  const float masses[] = {-1.0f, 0.0f, 0.5f, 1.0f, 5.0f, std::nanf("")};
  for (float age = -2.0f; age <= 100.0f; age += 0.25f)
    for (float f : fits)
      for (float ms : masses) CHECK(motionInRange(t, motionFor(t, age, f, ms)));

  // Modifiers are monotone: fitter walks faster and runs more; heavier bounces less, shorter stride.
  for (float age = 0.0f; age <= 95.0f; age += 0.5f) {
    Motion prev = motionFor(t, age, 0.0f);
    for (float f = 0.1f; f <= 1.0001f; f += 0.1f) {
      const Motion m = motionFor(t, age, f);
      CHECK(m.walkSpeedScale >= prev.walkSpeedScale && m.canRun >= prev.canRun);
      CHECK(m.stoop == prev.stoop && m.bounce == prev.bounce);
      prev = m;
    }
    prev = motionFor(t, age, 0.5f, 0.0f);
    for (float ms = 0.1f; ms <= 1.0001f; ms += 0.1f) {
      const Motion m = motionFor(t, age, 0.5f, ms);
      CHECK(m.bounce <= prev.bounce && m.strideScale <= prev.strideScale);
      CHECK(m.walkSpeedScale == prev.walkSpeedScale);
      prev = m;
    }
  }
  const Motion fit = motionFor(t, 30.0f, 1.0f), unfit = motionFor(t, 30.0f, 0.0f);
  CHECK(fit.walkSpeedScale > unfit.walkSpeedScale && fit.canRun >= unfit.canRun);
  CHECK(motionFor(t, 60.0f, 1.0f).canRun > motionFor(t, 60.0f, 0.0f).canRun);
  CHECK(motionFor(t, 13.0f, 0.5f, 0.9f).bounce < motionFor(t, 13.0f, 0.5f, 0.2f).bounce);
  // bodyMass uses the game's own scale (FIHCharacterLook.BodyMass): 0.5 = average = the curve as is.
  CHECK(sameMotion(motionFor(t, 30.0f, 0.5f, 0.5f), motionFor(t, 30.0f)));
  CHECK(motionFor(t, 30.0f, 0.5f, 1.0f).bounce < motionFor(t, 30.0f).bounce);
  CHECK(motionFor(t, 30.0f, 0.5f, 0.0f).bounce > motionFor(t, 30.0f).bounce);
  // Lifestyle fitness -1..1 maps onto 0..1.
  CHECK(fitnessFromLifestyle(0.0f) == 0.5f && fitnessFromLifestyle(-1.0f) == 0.0f && fitnessFromLifestyle(1.0f) == 1.0f);
  CHECK(fitnessFromLifestyle(3.0f) == 1.0f && fitnessFromLifestyle(std::nanf("")) == 0.5f);

  // Deterministic, and an empty or unsorted table is handled.
  CHECK(sameMotion(motionFor(t, 42.3f, 0.7f, 0.8f), motionFor(t, 42.3f, 0.7f, 0.8f)));
  AgeMotionTable empty;
  CHECK(!valid(empty));
  CHECK(motionFor(empty, 30.0f).walkSpeedScale == 0.0f);
  AgeMotionTable bad = t;
  bad.knots[3].ageYears = bad.knots[2].ageYears;
  CHECK(!valid(bad));
  bad = t;
  bad.knots[5].motion.stoop = 1.5f;
  CHECK(!valid(bad));
  std::printf("  age 1: walk %.2f wobble %.2f | 15: bounce %.2f | 85: stoop %.2f walk %.2f\n",
              motionFor(t, 1.0f).walkSpeedScale, motionFor(t, 1.0f).toddleWobble, motionFor(t, 15.0f).bounce,
              motionFor(t, 85.0f).stoop, motionFor(t, 85.0f).walkSpeedScale);
}

static void testBodyProportions() {
  const auto& keys = defaultBodyProportionKeys();
  CHECK(keys.size() >= 2);
  for (size_t i = 1; i < keys.size(); ++i) CHECK(keys[i].ageYears > keys[i - 1].ageYears);
  // Keys reproduce exactly; adults and NaN are neutral; clamped at both ends.
  for (const auto& k : keys) CHECK(bodyProportionsFor(k.ageYears).head == k.p.head && bodyProportionsFor(k.ageYears).leg == k.p.leg);
  const BodyProportions adult = bodyProportionsFor(30.0f), nan = bodyProportionsFor(std::nanf(""));
  CHECK(adult.trunk == 1.0f && adult.leg == 1.0f && adult.arm == 1.0f && adult.shoulder == 1.0f && adult.head == 1.0f && adult.hand == 1.0f);
  CHECK(nan.head == 1.0f && nan.leg == 1.0f);
  CHECK(bodyProportionsFor(-3.0f).head == keys.front().p.head && bodyProportionsFor(500.0f).head == keys.back().p.head);
  // Children: bigger heads, shorter legs, shrinking towards adult as they grow.
  float prevHead = 10.0f;
  for (float a = 0.0f; a <= 18.0f; a += 0.25f) {
    const BodyProportions p = bodyProportionsFor(a);
    CHECK(p.head >= 1.0f && p.head <= prevHead + 1e-6f);
    CHECK(p.leg > 0.5f && p.leg < 1.1f && p.trunk > 0.8f && p.trunk < 1.2f);
    prevHead = p.head;
  }
  const BodyProportions mid = bodyProportionsFor(2.0f);
  CHECK(mid.head < keys[1].p.head && mid.head > keys[2].p.head);
  // Joint lists.
  CHECK(jointsFor("head", false).size() == 1 && std::string(jointsFor("head", false)[0]) == "head");
  CHECK(jointsFor("leg", true).size() == 4 && jointsFor("trunk", true).size() == 8);
  CHECK(jointsFor("nope", true).empty() && jointsFor(nullptr, false).empty() && jointsFor("head", true).empty());
}

static void testStateHash() {
  // One number for "same seeds, same town of faces and clothes" across compilers.
  const Catalogue cat = loadCatalogue();
  uint64_t h = 0;
  for (uint64_t s = 1; s <= 64; ++s) {
    const Genome a = makeFounder(s), b = makeFounder(s + 1000);
    const Genome c = inherit(a, b, s + 2000);
    h = mix64(h ^ fingerprint(c));
    const Appearance ap = resolve(c, (s & 1u) ? Sex::Male : Sex::Female, double(s));
    h = mix64(h ^ uint64_t(ap.heightCm * 1000.0));
    for (char ch : toHex(ap.hair) + toHex(ap.skin)) h = mix64(h ^ uint64_t(ch));
    for (int i = 0; i < kMorphCount; ++i) h = mix64(h ^ uint64_t(ap.morphs[i] * 1e6));
    const MetaHumanLook mh = toMetaHuman(ap);
    h = mix64(h ^ mh.faceKey ^ uint64_t(mh.waistCm * 1000.0) ^ uint64_t(int(mh.groom)));
    OutfitRequest r;
    r.stage = ap.stage;
    r.seed = s;
    for (const OutfitPiece& p : pickOutfit(cat, r).pieces)
      for (char ch : p.garment->id + p.colour) h = mix64(h ^ uint64_t(ch));
  }
  std::printf("  Appearance hash: %016llx\n", (unsigned long long)h);
  CHECK(h != 0);
}

int main(int argc, char** argv) {
  struct T { const char* name; void (*fn)(); };
  const T tests[] = {
      {"determinism", testDeterminism},
      {"children_between_parents", testChildrenLandBetweenParents},
      {"families_resemble", testFamiliesResemble},
      {"recessive_skips_generation", testRecessiveSkipsAGeneration},
      {"aging", testAging},
      {"babies_alike_then_diverge", testBabiesLookAlikeThenDiverge},
      {"colours", testColours},
      {"wardrobe", testWardrobe},
      {"csv_rejects_bad_rows", testCsvRejectsBadRows},
      {"look_profiles_and_metahuman", testLookProfilesAndMetaHuman},
      {"bad_inputs", testBadInputs},
      {"lineage", testLineageFollowsTheSimsFamilyTree},
      {"age_motion", testAgeMotion},
      {"body_proportions", testBodyProportions},
      {"state_hash", testStateHash},
  };
  int ran = 0;
  for (const T& t : tests) {
    if (argc > 1 && !std::strstr(t.name, argv[1])) continue;
    const int before = gFailures;
    std::printf("%s\n", t.name);
    t.fn();
    std::printf("  %s\n", gFailures == before ? "ok" : "FAILED");
    ++ran;
  }
  std::printf("%d tests, %d checks, %d failures\n", ran, gChecks, gFailures);
  return gFailures == 0 ? 0 : 1;
}
