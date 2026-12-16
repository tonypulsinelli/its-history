// Tests for the cinematics library. IT'S HISTORY - a game by Apoth/TP.
// Run: cmake -S Libs/Cinematics -B build/cine && cmake --build build/cine && ctest --test-dir build/cine
//      ./build/cine/its_history_cinematics_tests [name-filter]
#include "ItsHistoryCinematics/TimeSkip.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

using namespace ihcine;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond)                                                                  \
  do {                                                                               \
    if (cond) ++g_pass;                                                              \
    else { ++g_fail; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); }   \
  } while (0)
#define NEAR(a, b, eps) CHECK(std::fabs(double(a) - double(b)) <= (eps))

static double gapLen(const Vec3& a, const Vec3& b) {
  return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

static SkipInput sampleInput(int gap, SkipKind kind = SkipKind::Gap) {
  SkipInput in;
  in.kind = kind;
  in.fromYear = 61;
  in.toYear = 61 + gap;
  in.populationBefore = 212;
  in.populationAfter = 188;
  in.startSeason = 2;
  in.endSeason = 1;
  in.deathPlace = {4200, -1800, 0};
  in.birthPlace = {-2600, 3100, 0};
  in.townRadiusCm = 30000;
  for (int k = 0; k < 8; ++k) in.headlines.push_back(SkipHeadline{100 + k, 61 + (gap * (k + 1)) / 9, 0.3 + 0.08 * ((k * 5) % 8)});
  for (int b = 0; b < 12; ++b) in.buildings.push_back(SkipBuilding{b, 0.05 * b, 0.05 * b + 0.3});
  return in;
}

// --- tuning ---------------------------------------------------------------------

static void tuningFileMatchesDefaults() {
  std::ifstream f(IHCINE_DATA_DIR "/timeskip.json", std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  CHECK(bool(f));
  CHECK(ss.str() == tuningToJson(defaultSkipTuning()));  // regenerate: its_history_cinematics_proto --dump-tuning
}

static void tuningRoundTrips() {
  SkipTuning t = defaultSkipTuning();
  t.liftSeconds = 3.25;
  t.maxCards = 2;
  t.yearsSecondsByGap = {{2, 4}, {80, 12}};
  SkipTuning back = defaultSkipTuning();
  std::string err;
  CHECK(applyTuningJson(tuningToJson(t), back, err));
  CHECK(back.liftSeconds == 3.25 && back.maxCards == 2);
  CHECK(back.yearsSecondsByGap.size() == 2 && back.yearsSecondsByGap[1].second == 12);
  CHECK(tuningToJson(back) == tuningToJson(t));
}

static void tuningRejectsBadFiles() {
  SkipTuning t = defaultSkipTuning();
  const std::string before = tuningToJson(t);
  std::string err;
  CHECK(!applyTuningJson("{\"liftSecs\": 2}", t, err) && err.find("unknown") != std::string::npos);
  CHECK(!applyTuningJson("{\"liftSeconds\": -1}", t, err));
  CHECK(!applyTuningJson("{\"yearsSecondsByGap\": [[10, 5], [2, 6]]}", t, err));
  CHECK(!applyTuningJson("{\"liftSeconds\": 2", t, err));
  CHECK(!applyTuningJson("{\"liftSeconds\": nan}", t, err));
  CHECK(!applyTuningJson("{\"maxCards\": 1e30}", t, err));
  CHECK(tuningToJson(t) == before);
  CHECK(applyTuningJson("{}", t, err) && applyTuningJson("{\"liftSeconds\": 2}", t, err) && t.liftSeconds == 2);
}

// --- timing rules shared with Audio ---------------------------------------------

static void yearsBeatFollowsAudioCurve() {
  const SkipTuning t = defaultSkipTuning();
  NEAR(yearsSeconds(t, 2), 5.0, 1e-12);   // Audio bible: about 5 s for 2 years
  NEAR(yearsSeconds(t, 80), 14.0, 1e-12); // ...about 14 s for 80
  NEAR(yearsSeconds(t, 1), 5.0, 1e-12);
  NEAR(yearsSeconds(t, 200), 14.0, 1e-12);
  for (int g = 2; g < 80; ++g) CHECK(yearsSeconds(t, g + 1) >= yearsSeconds(t, g));
}

static void bellsOnePerDecade() {
  CHECK(bellStrikes(2) == 1);
  CHECK(bellStrikes(14) == 1);
  CHECK(bellStrikes(15) == 2);
  CHECK(bellStrikes(34) == 3);  // Audio bible: a 34-year gap is three strikes
  CHECK(bellStrikes(80) == 8);
  CHECK(bellStrikes(200) == 8);
  for (int gap : {2, 9, 34, 61, 80}) {
    const SkipPlan p = planTimeSkip(sampleInput(gap), defaultSkipTuning());
    int n = 0;
    double last = -1;
    for (const Cue& c : p.cues) {
      if (c.id != "skip.bell") continue;
      ++n;
      if (last >= 0) CHECK(c.time - last >= 0.9 - 1e-9);
      last = c.time;
    }
    CHECK(n == bellStrikes(gap));
  }
}

// --- the normal gap -------------------------------------------------------------

static void gapBeatsInOrder() {
  const SkipPlan p = planTimeSkip(sampleInput(34), defaultSkipTuning());
  CHECK(p.beats.size() == 4);
  CHECK(p.beats[0].beat == Beat::Lift && p.beats[1].beat == Beat::Years);
  CHECK(p.beats[2].beat == Beat::Title && p.beats[3].beat == Beat::Descend);
  for (size_t i = 0; i + 1 < p.beats.size(); ++i) CHECK(p.beats[i].end == p.beats[i + 1].start);
  NEAR(p.beats.back().end, p.duration, 1e-12);
  NEAR(p.beats[1].end - p.beats[1].start, yearsSeconds(p.tuning, 34), 1e-12);
  for (size_t i = 0; i + 1 < p.cues.size(); ++i) CHECK(p.cues[i].time <= p.cues[i + 1].time);
  CHECK(p.cues.front().id == "skip.lift" && p.cues.back().id == "skip.land");
  NEAR(p.skipToTime, p.beats[3].start, 1e-12);
  CHECK(sampleTimeSkip(p, p.duration).beat == Beat::Done);
}

static void counterRollsMonotonic() {
  for (int gap : {2, 7, 34, 80}) {
    const SkipPlan p = planTimeSkip(sampleInput(gap), defaultSkipTuning());
    double lastP = -1;
    int lastY = p.fromYear;
    for (double t = 0; t <= p.duration; t += 0.01) {
      const SkipFrame f = sampleTimeSkip(p, t);
      CHECK(f.yearsProgress >= lastP - 1e-12);
      CHECK(f.yearShown >= lastY);
      lastP = f.yearsProgress;
      lastY = f.yearShown;
    }
    CHECK(sampleTimeSkip(p, 0).yearShown == p.fromYear);
    CHECK(sampleTimeSkip(p, p.titleStart).yearShown == p.toYear);
    CHECK(sampleTimeSkip(p, p.titleStart).populationShown == 188);
    CHECK(sampleTimeSkip(p, 0).populationShown == 212);
  }
}

static void headlinesGetCardsOnTheirYear() {
  const SkipPlan p = planTimeSkip(sampleInput(34), defaultSkipTuning());
  CHECK(p.cards.size() == 3);
  for (size_t i = 0; i + 1 < p.cards.size(); ++i) {
    CHECK(p.cards[i].year <= p.cards[i + 1].year);
    CHECK(p.cards[i].end + p.tuning.cardGapSeconds <= p.cards[i + 1].start + 1e-9);
  }
  // The three most significant, and the counter reads the card's year as it appears.
  const SkipInput in = sampleInput(34);
  for (const HeadlineCard& c : p.cards) {
    int bigger = 0;
    for (const SkipHeadline& h : in.headlines)
      if (h.significance > in.headlines[size_t(c.headline)].significance) ++bigger;
    CHECK(bigger < 3);
  }
  const SkipFrame f = sampleTimeSkip(p, p.cards[0].start + 0.05);
  CHECK(f.yearShown == p.cards[0].year);
  CHECK(f.card == 0 && f.cardAlpha > 0);
  // One card per year, and none runs under the title.
  for (int gap : {2, 5, 34, 80}) {
    const SkipPlan q = planTimeSkip(sampleInput(gap), defaultSkipTuning());
    for (size_t i = 0; i < q.cards.size(); ++i) {
      CHECK(q.cards[i].end <= q.titleStart + 1e-9);
      if (i) CHECK(q.cards[i].year != q.cards[i - 1].year);
      CHECK(sampleTimeSkip(q, q.cards[i].start + 0.01).yearShown == q.cards[i].year);
    }
  }
  // Headlines outside the gap never get a card.
  SkipInput out = sampleInput(34);
  for (SkipHeadline& h : out.headlines) h.year = 10;
  CHECK(planTimeSkip(out, defaultSkipTuning()).cards.empty());
}

static void gradeWeightsAlwaysSumToOne() {
  for (SkipKind kind : {SkipKind::Gap, SkipKind::Loop, SkipKind::RunEnd}) {
    const SkipPlan p = planTimeSkip(sampleInput(kind == SkipKind::Loop ? 0 : 40, kind), defaultSkipTuning());
    for (double t = 0; t <= p.duration; t += 0.05) {
      const SkipFrame f = sampleTimeSkip(p, t);
      NEAR(f.oldGrade + f.echo + f.newGrade, 1.0, 1e-9);
      CHECK(f.oldGrade >= -1e-12 && f.echo >= -1e-12 && f.newGrade >= -1e-12);
      CHECK(f.fade >= 0 && f.fade <= 1);
    }
  }
  const SkipPlan p = planTimeSkip(sampleInput(40), defaultSkipTuning());
  CHECK(sampleTimeSkip(p, 0).oldGrade == 1);
  NEAR(sampleTimeSkip(p, p.duration - 1e-6).newGrade, 1.0, 1e-6);
  NEAR(sampleTimeSkip(p, p.beats[1].start + 0.5).echo, p.tuning.echoDuringYears, 1e-12);
}

static void seasonsLandOnTheBirthSeason() {
  const SkipPlan p = planTimeSkip(sampleInput(34), defaultSkipTuning());
  NEAR(sampleTimeSkip(p, 0).seasonPhase, 2.0, 1e-12);
  NEAR(sampleTimeSkip(p, p.titleStart).seasonPhase, 1.0, 1e-9);
  NEAR(p.seasonSpan, 12 * 4 + 3, 1e-12);  // capped at 12 years, then autumn -> spring -> summer
  for (double t = 0; t <= p.duration; t += 0.1) {
    const double s = sampleTimeSkip(p, t).seasonPhase;
    CHECK(s >= 0 && s < 4);
  }
}

static void cameraIsContinuous() {
  for (int gap : {0, 3, 34, 80}) {
    for (bool startPose : {false, true}) {
      SkipInput in = sampleInput(gap, gap == 0 ? SkipKind::Loop : SkipKind::Gap);
      if (startPose) {
        in.hasStartPose = true;
        in.startPose.position = {5000, -2500, 400};
        in.startPose.target = {4200, -1800, 100};
      }
      const SkipPlan p = planTimeSkip(in, defaultSkipTuning());
      Vec3 prev = sampleTimeSkip(p, 0).camera.position;
      const double dt = 0.002;
      double worst = 0;
      for (double t = dt; t <= p.duration; t += dt) {
        const Vec3 now = sampleTimeSkip(p, t).camera.position;
        const double step = gapLen(prev, now);
        if (step > worst) worst = step;
        prev = now;
      }
      // At 2 ms steps nothing may jump. The fastest move (a loop's 84 m descent in
      // 2.2 s) peaks near 0.9 m per step; a cut between anchors would be metres.
      CHECK(worst < 120);
      // No snap where one beat hands over to the next (QA S2: Loop -> Descend jumped 55-180 cm).
      for (size_t b = 1; b < p.beats.size(); ++b) {
        const double at = p.beats[b].start;
        const double jump = gapLen(sampleTimeSkip(p, at - 1e-6).camera.position, sampleTimeSkip(p, at + 1e-6).camera.position);
        CHECK(jump < 1.0);
      }
      if (startPose) CHECK(gapLen(sampleTimeSkip(p, 0).camera.position, in.startPose.position) < 1e-9);
      CHECK(gapLen(sampleTimeSkip(p, p.duration).camera.position, p.landAt.position) < 1e-6);
      CHECK(gapLen(sampleTimeSkip(p, p.duration).camera.target, {in.birthPlace.x, in.birthPlace.y, 100}) < 1e-6);
    }
  }
}

static void preRollContinuesSeamlessly() {
  const SkipTuning t = defaultSkipTuning();
  SkipInput in = sampleInput(25);
  for (double s : {0.0, 0.4, 1.0, 9.0}) {
    in.preRollSeconds = s;
    const CameraPose held = liftPose(in, t, s);
    const SkipPlan p = planTimeSkip(in, t);
    CHECK(gapLen(held.position, sampleTimeSkip(p, 0).camera.position) < 1e-9);
    CHECK(p.liftSkipped <= t.liftSeconds * t.preRollMaxFraction + 1e-12);
  }
  // Waiting long (the birth choice) holds still instead of drifting away.
  CHECK(gapLen(liftPose(in, t, 9).position, liftPose(in, t, 60).position) < 1e-9);
}

static void buildingsWearOnTheirOwnWindows() {
  const SkipPlan p = planTimeSkip(sampleInput(34), defaultSkipTuning());
  CHECK(p.buildings.size() == 12);
  int distinctStarts = 0;
  for (size_t i = 0; i < p.buildings.size(); ++i) {
    const BuildingTrack& b = p.buildings[i];
    CHECK(b.start >= p.beats[1].start - 1e-9 && b.end <= p.beats[1].end + 1e-9);
    CHECK(b.stageAt > b.start && b.stageAt < b.end);
    NEAR(buildingWearAt(p, i, 0), b.wearBefore, 1e-12);
    NEAR(buildingWearAt(p, i, p.duration), b.wearAfter, 1e-12);
    if (i > 0 && std::fabs(b.start - p.buildings[0].start) > 0.05) ++distinctStarts;
  }
  CHECK(distinctStarts >= 8);
  CHECK(wearWindowHash(7) == wearWindowHash(7) && wearWindowHash(7) != wearWindowHash(8));
}

// --- loops, run end, reduced motion ---------------------------------------------

static void loopSkipsTheYears() {
  const SkipPlan p = planTimeSkip(sampleInput(0, SkipKind::Loop), defaultSkipTuning());
  CHECK(p.gapYears == 0 && p.yearKeys.empty() && p.cards.empty());
  CHECK(p.beats.size() == 2 && p.beats[0].beat == Beat::Loop && p.beats[1].beat == Beat::Descend);
  bool bell = false, loop = false;
  for (const Cue& c : p.cues) {
    bell = bell || c.id == "skip.bell" || c.id == "skip.years";
    loop = loop || c.id == "skip.loop";
  }
  CHECK(!bell && loop);
  CHECK(sampleTimeSkip(p, p.duration * 0.5).yearShown == 61);
  // Echo peaks mid-hold, the new grade has taken over by the end.
  NEAR(sampleTimeSkip(p, p.beats[0].end * 0.5).echo, 1.0, 1e-9);
  CHECK(sampleTimeSkip(p, p.duration).newGrade == 1);
  // A loop given a non-zero toYear still skips the years.
  SkipInput odd = sampleInput(30, SkipKind::Loop);
  CHECK(planTimeSkip(odd, defaultSkipTuning()).gapYears == 0);
}

static void runEndFadesOut() {
  const SkipPlan p = planTimeSkip(sampleInput(48, SkipKind::RunEnd), defaultSkipTuning());
  CHECK(p.beats.back().beat == Beat::Epilogue);
  bool nobody = false, descend = false;
  for (const Cue& c : p.cues) {
    nobody = nobody || c.id == "skip.nobody_left";
    descend = descend || c.id == "skip.descend";
  }
  CHECK(nobody && !descend);
  CHECK(sampleTimeSkip(p, p.duration).fade == 1);
  for (double t = 0; t <= p.duration; t += 0.1) CHECK(sampleTimeSkip(p, t).newGrade == 0);
  // The run can end with no years left to roll.
  const SkipPlan z = planTimeSkip(sampleInput(0, SkipKind::RunEnd), defaultSkipTuning());
  CHECK(z.yearKeys.empty() && z.beats.size() == 3);
}

static void reducedMotionCutsUnderFades() {
  SkipInput in = sampleInput(34);
  in.reduceMotion = true;
  const SkipPlan p = planTimeSkip(in, defaultSkipTuning());
  CHECK(p.orbitDegrees == 0);
  const double midLift = p.beats[0].start + 0.5 * (p.beats[0].end - p.beats[0].start);
  NEAR(sampleTimeSkip(p, midLift).fade, 1.0, 1e-9);
  // A long pre-roll already dipped and cut: the plan picks up the same fade.
  for (double s : {0.2, 1.3, 9.0}) {
    in.preRollSeconds = s;
    double held = -1;
    liftPose(in, defaultSkipTuning(), s, &held);
    NEAR(sampleTimeSkip(planTimeSkip(in, defaultSkipTuning()), 0).fade, held, 1e-9);
  }
  // During the years the camera does not move at all.
  CHECK(gapLen(sampleTimeSkip(p, p.beats[1].start + 0.01).camera.position, sampleTimeSkip(p, p.beats[1].end - 0.01).camera.position) < 1e-9);
}

// --- determinism ----------------------------------------------------------------

static uint64_t fnv(uint64_t h, double v) {
  uint64_t bits;
  std::memcpy(&bits, &v, sizeof bits);
  for (int i = 0; i < 8; ++i) {
    h ^= (bits >> (8 * i)) & 0xFF;
    h *= 1099511628211ull;
  }
  return h;
}

static void sameInputSameFrames() {
  uint64_t h = 1469598103934665603ull;
  for (int gap : {0, 2, 17, 34, 80}) {
    const SkipPlan p = planTimeSkip(sampleInput(gap, gap ? SkipKind::Gap : SkipKind::Loop), defaultSkipTuning());
    const SkipPlan q = planTimeSkip(sampleInput(gap, gap ? SkipKind::Gap : SkipKind::Loop), defaultSkipTuning());
    for (double t = 0; t <= p.duration; t += 0.25) {
      const SkipFrame a = sampleTimeSkip(p, t), b = sampleTimeSkip(q, t);
      CHECK(std::memcmp(&a.camera, &b.camera, sizeof a.camera) == 0);
      for (double v : {a.yearsProgress, a.seasonPhase, a.echo, a.oldGrade, a.camera.position.x, a.camera.position.y,
                       a.camera.position.z, a.camera.target.x, a.camera.fovDeg, buildingWearAt(p, 3, t)})
        h = fnv(h, v);
    }
  }
  std::printf("cinematics frame hash %016llx\n", (unsigned long long)h);
  // GCC = Clang (16 Dec 2026, after the Checker fixes). MSVC must print the same. A deliberate change to
  // the plan or the default tuning moves it: update it in the same commit.
  CHECK(h == 0xa0e16cadbf05e574ull);
}

int main(int argc, char** argv) {
  const char* filter = argc > 1 ? argv[1] : nullptr;
  struct T { const char* name; void (*fn)(); };
  const T tests[] = {
      {"tuningFileMatchesDefaults", tuningFileMatchesDefaults},
      {"tuningRoundTrips", tuningRoundTrips},
      {"tuningRejectsBadFiles", tuningRejectsBadFiles},
      {"yearsBeatFollowsAudioCurve", yearsBeatFollowsAudioCurve},
      {"bellsOnePerDecade", bellsOnePerDecade},
      {"gapBeatsInOrder", gapBeatsInOrder},
      {"counterRollsMonotonic", counterRollsMonotonic},
      {"headlinesGetCardsOnTheirYear", headlinesGetCardsOnTheirYear},
      {"gradeWeightsAlwaysSumToOne", gradeWeightsAlwaysSumToOne},
      {"seasonsLandOnTheBirthSeason", seasonsLandOnTheBirthSeason},
      {"cameraIsContinuous", cameraIsContinuous},
      {"preRollContinuesSeamlessly", preRollContinuesSeamlessly},
      {"buildingsWearOnTheirOwnWindows", buildingsWearOnTheirOwnWindows},
      {"loopSkipsTheYears", loopSkipsTheYears},
      {"runEndFadesOut", runEndFadesOut},
      {"reducedMotionCutsUnderFades", reducedMotionCutsUnderFades},
      {"sameInputSameFrames", sameInputSameFrames},
  };
  for (const T& t : tests) {
    if (filter && !std::strstr(t.name, filter)) continue;
    t.fn();
  }
  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
