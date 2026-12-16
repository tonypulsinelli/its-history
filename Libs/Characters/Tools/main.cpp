// ihc_tool: inspect the character system from the command line.
//   ihc_tool families [seed] [count]  JSON: three-generation families at several ages
//                                     (feeds the style guide boards)
//   ihc_tool person <seed> <f|m> <age>  one person's resolved look as JSON
//   ihc_tool wardrobe [seed]          JSON: outfits per era x class, and each job's uniform
//   ihc_tool motion <age> [fitness] [mass]  JSON: how a person of this age moves (age_motion.json)
#include "ItsHistoryCharacters/AgeMotion.h"
#include "ItsHistoryCharacters/Appearance.h"
#include "ItsHistoryCharacters/Genome.h"
#include "ItsHistoryCharacters/MetaHuman.h"
#include "ItsHistoryCharacters/Wardrobe.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

using namespace ihc;

static Catalogue gCat;

static void printLook(const Genome& g, Sex sex, double age, uint64_t seed, Era formative, const char* job) {
  const Appearance a = resolve(g, sex, age);
  const Appearance st = resolve(g, sex, age, Lifestyle(), LookProfile::Stylised);
  const MetaHumanLook mh = toMetaHuman(a);
  std::printf("{\"age\":%.1f,\"stage\":\"%s\",\"heightCm\":%.1f,\"headsStylised\":%.2f,\"headsTall\":%.2f,\"bodyMass\":%.3f,"
              "\"shoulder\":%.3f,\"hip\":%.3f,\"posture\":%.3f,\"youth\":%.3f,",
              a.ageYears, toString(a.stage), a.heightCm, st.headsTall, a.headsTall, a.bodyMass, a.shoulderWidth, a.hipWidth,
              a.posture, a.youth);
  std::printf("\"skin\":\"%s\",\"hair\":\"%s\",\"eyeL\":\"%s\",\"eyeR\":\"%s\",\"eyeColour\":\"%s\",", toHex(a.skin).c_str(),
              toHex(a.hair).c_str(), toHex(a.eyeLeft).c_str(), toHex(a.eyeRight).c_str(), toString(a.eyeColour));
  std::printf("\"curl\":%.3f,\"density\":%.3f,\"grey\":%.3f,\"bald\":%.3f,\"beard\":%.3f,\"wrinkles\":%.3f,"
              "\"freckles\":%.3f,\"ageSpots\":%.3f,",
              a.hairCurl, a.hairDensity, a.greyFraction, a.baldness, a.beardPotential, a.wrinkles, a.freckles,
              a.ageSpots);
  std::printf("\"dimples\":%s,\"cleft\":%s,\"widowsPeak\":%s,\"gapTooth\":%s,\"morphs\":{", a.dimples ? "true" : "false",
              a.cleftChin ? "true" : "false", a.widowsPeak ? "true" : "false", a.gapTooth ? "true" : "false");
  for (int i = 0; i < kMorphCount; ++i)
    std::printf("%s\"%s\":%.3f", i ? "," : "", traitInfo(Trait(int(Trait::FaceLength) + i)).id, a.morphs[i]);
  std::printf("},\"metahuman\":{\"bodyBand\":\"%s\",\"chestCm\":%.1f,\"waistCm\":%.1f,\"hipsCm\":%.1f,"
              "\"skinTone\":%.3f,\"skinUndertone\":%.3f,\"groom\":\"%s\",\"melanin\":%.3f,\"redness\":%.3f,"
              "\"whiteness\":%.3f,\"iris\":\"%s\",\"faceKey\":\"%016llx\"}",
              toString(mh.bodyBand), mh.chestCm, mh.waistCm, mh.hipsCm, mh.skinTone, mh.skinUndertone,
              toString(mh.groom), mh.hairMelanin, mh.hairRedness, mh.hairWhiteness, mh.irisLeft.c_str(),
              (unsigned long long)mh.faceKey);
  std::printf(",\"outfit\":[");
  if (!gCat.garments.empty()) {
    OutfitRequest r;
    r.stage = a.stage;
    r.wearer = conventionalDress(sex);
    r.formativeEra = formative;
    r.currentEra = Era::Modern;
    r.seed = seed;
    r.job = (a.stage == Stage::YoungAdult || a.stage == Stage::Adult) ? job : "";
    r.formality = r.job.empty() ? Formality::Casual : Formality::Work;
    const Outfit o = pickOutfit(gCat, r);
    for (size_t i = 0; i < o.pieces.size(); ++i)
      std::printf("%s{\"slot\":\"%s\",\"name\":\"%s\",\"colour\":\"%s\"}", i ? "," : "",
                  toString(o.pieces[i].garment->slot), o.pieces[i].garment->name.c_str(), o.pieces[i].colour.c_str());
  }
  std::printf("]}");
}

static void printPerson(const char* name, const Genome& g, Sex sex, uint64_t seed, Era formative, const char* job,
                        const double* ages, int ageCount) {
  std::printf("{\"name\":\"%s\",\"sex\":\"%s\",\"job\":\"%s\",\"genome\":\"%016llx\",\"looks\":[", name,
              sex == Sex::Male ? "m" : "f", job, (unsigned long long)fingerprint(g));
  for (int i = 0; i < ageCount; ++i) {
    if (i) std::printf(",");
    printLook(g, sex, ages[i], seed + uint64_t(i), formative, job);
  }
  std::printf("]}");
}

static int families(uint64_t seed, int count) {
  static const double ages[] = {0.5, 2.5, 8, 16, 27, 45, 72, 88};
  // Names follow the person's sex (conventional, like the town's dress).
  static const char* herNames[] = {"Ada", "Cleo", "Edie", "Hana", "June", "Lena", "Nell", "Pia", "Rosa", "Tess"};
  static const char* hisNames[] = {"Bram", "Dev", "Finn", "Gus", "Ivo", "Kit", "Milo", "Otis", "Quin", "Sol"};
  static const char* jobs[] = {"farm", "sawmill", "store", "tavern", "clinic", "newspaper", "workshop", "school"};
  const int ac = int(sizeof(ages) / sizeof(ages[0]));
  std::printf("{\"families\":[\n");
  int herAt = 0, hisAt = 0;
  auto nameFor = [&](Sex sx) { return sx == Sex::Male ? hisNames[hisAt++ % 10] : herNames[herAt++ % 10]; };
  for (int f = 0; f < count; ++f) {
    const uint64_t s = mix64(seed + uint64_t(f) * 1315423911ull);
    const Genome gm = makeFounder(s + 1), gf = makeFounder(s + 2);
    const Genome mom = inherit(gm, gf, s + 3);
    const Genome dad = makeFounder(s + 4);
    const Genome kids[3] = {inherit(mom, dad, s + 5), inherit(mom, dad, s + 6), inherit(mom, dad, s + 7)};
    std::printf("%s{\"grandparents\":[", f ? ",\n" : "");
    printPerson(nameFor(Sex::Female), gm, Sex::Female, s + 10, Era::Eighties, jobs[f % 8], ages, ac);
    std::printf(",");
    printPerson(nameFor(Sex::Male), gf, Sex::Male, s + 20, Era::Eighties, jobs[(f + 3) % 8], ages, ac);
    std::printf("],\"parents\":[");
    printPerson(nameFor(Sex::Female), mom, Sex::Female, s + 30, Era::Nineties, jobs[(f + 1) % 8], ages, ac);
    std::printf(",");
    printPerson(nameFor(Sex::Male), dad, Sex::Male, s + 40, Era::Nineties, jobs[(f + 5) % 8], ages, ac);
    std::printf("],\"children\":[");
    for (int k = 0; k < 3; ++k) {
      if (k) std::printf(",");
      const Sex kidSex = (s >> k) & 1u ? Sex::Male : Sex::Female;
      printPerson(nameFor(kidSex), kids[k], kidSex, s + 50 + uint64_t(k) * 10,
                  Era::Modern, jobs[(f + k + 2) % 8], ages, ac);
    }
    std::printf("],\"resemblance\":{\"momKid\":%.3f,\"sibs\":%.3f,\"grandKid\":%.3f,\"dadMom\":%.3f},\"shared\":[",
                resemblance(mom, kids[0]), resemblance(kids[0], kids[1]), resemblance(gm, kids[0]), resemblance(dad, mom));
    // What a townsperson would remark on: each child against each relative.
    const Genome* rel[4] = {&mom, &dad, &gm, &gf};
    const char* relName[4] = {"mother", "father", "grandmother", "grandfather"};
    bool firstShared = true;
    for (int k = 0; k < 3; ++k)
      for (int r = 0; r < 4; ++r)
        for (Feature ft : sharedFeatures(*rel[r], kids[k])) {
          std::printf("%s{\"child\":%d,\"relative\":\"%s\",\"feature\":\"%s\"}", firstShared ? "" : ",", k,
                      relName[r], toString(ft));
          firstShared = false;
        }
    std::printf("]}");
  }
  std::printf("\n]}\n");
  return 0;
}

// One adult per era x class (casual), plus every job's work outfit, as JSON.
static int wardrobe(uint64_t seed) {
  std::printf("{\"grid\":[");
  bool first = true;
  for (int e = 0; e < int(Era::Count); ++e)
    for (int c = 0; c < int(SocialClass::Count); ++c)
      for (int k = 0; k < 2; ++k) {
        OutfitRequest r;
        r.stage = k ? Stage::Elder : Stage::YoungAdult;
        r.currentEra = Era(e);
        r.formativeEra = Era(e);
        r.socialClass = SocialClass(c);
        r.season = (k + c) % 2 ? Season::Cold : Season::Warm;
        r.seed = seed + uint64_t(e * 31 + c * 7 + k);
        const Outfit o = pickOutfit(gCat, r);
        std::printf("%s{\"era\":\"%s\",\"class\":\"%s\",\"stage\":\"%s\",\"pieces\":[", first ? "" : ",",
                    toString(Era(e)), toString(SocialClass(c)), toString(r.stage));
        first = false;
        for (size_t i = 0; i < o.pieces.size(); ++i)
          std::printf("%s{\"slot\":\"%s\",\"name\":\"%s\",\"colour\":\"%s\"}", i ? "," : "",
                      toString(o.pieces[i].garment->slot), o.pieces[i].garment->name.c_str(), o.pieces[i].colour.c_str());
        std::printf("]}");
      }
  std::printf("],\"jobs\":[");
  static const char* jobs[] = {"farm", "sawmill", "store", "tavern", "clinic", "newspaper", "workshop", "school", "townhall"};
  for (int j = 0; j < 9; ++j) {
    OutfitRequest r;
    r.stage = Stage::Adult;
    r.job = jobs[j];
    r.formality = Formality::Work;
    r.socialClass = SocialClass::Middle;
    r.currentEra = Era::Modern;
    r.formativeEra = Era::Nineties;
    r.seed = seed + 500u + uint64_t(j);
    const Outfit o = pickOutfit(gCat, r);
    std::printf("%s{\"job\":\"%s\",\"pieces\":[", j ? "," : "", jobs[j]);
    for (size_t i = 0; i < o.pieces.size(); ++i)
      std::printf("%s{\"slot\":\"%s\",\"name\":\"%s\",\"colour\":\"%s\"}", i ? "," : "",
                  toString(o.pieces[i].garment->slot), o.pieces[i].garment->name.c_str(), o.pieces[i].colour.c_str());
    std::printf("]}");
  }
  std::printf("]}\n");
  return 0;
}

// One person's age-driven movement style (ANM-05), as JSON. %.4f keeps the
// table's two decimals exact so test_age_motion.py can compare knots.
static int motion(float age, float fitness, float mass) {
  const Motion m = motionFor(defaultAgeMotion(), age, fitness, mass);
  std::printf("{\"age\":%.4f,\"fitness\":%.4f,\"bodyMass\":%.4f", age, fitness, mass);
  for (int i = 0; i < kMotionFieldCount; ++i) std::printf(",\"%s\":%.4f", motionFieldName(i), motionField(m, i));
  std::printf("}\n");
  return 0;
}

int main(int argc, char** argv) {
  std::ifstream f(std::string(IHC_DATA_DIR) + "/wardrobe.csv", std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  gCat = parseWardrobeCsv(ss.str());

  if (argc >= 2 && std::strcmp(argv[1], "families") == 0) {
    const uint64_t seed = argc >= 3 ? std::strtoull(argv[2], nullptr, 10) : 1;
    const int count = argc >= 4 ? std::atoi(argv[3]) : 6;
    return families(seed, count);
  }
  if (argc >= 2 && std::strcmp(argv[1], "wardrobe") == 0)
    return wardrobe(argc >= 3 ? std::strtoull(argv[2], nullptr, 10) : 1);
  if (argc >= 5 && std::strcmp(argv[1], "person") == 0) {
    const uint64_t seed = std::strtoull(argv[2], nullptr, 10);
    const Sex sex = argv[3][0] == 'm' ? Sex::Male : Sex::Female;
    printLook(makeFounder(seed), sex, std::atof(argv[4]), seed, Era::Modern, "");
    std::printf("\n");
    return 0;
  }
  if (argc >= 3 && std::strcmp(argv[1], "motion") == 0)
    return motion(float(std::atof(argv[2])), argc >= 4 ? float(std::atof(argv[3])) : 0.5f,
                  argc >= 5 ? float(std::atof(argv[4])) : 0.5f);
  std::fprintf(stderr, "usage: ihc_tool families [seed] [count] | person <seed> <f|m> <age> | wardrobe [seed]"
                       " | motion <age> [fitness] [mass]\n");
  return 2;
}
