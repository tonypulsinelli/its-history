// Tests for the milestone scenes (CIN-04). IT'S HISTORY - a game by Apoth/TP.
// Run: ./build/cine/its_history_cinematics_milestone_tests [name-filter]
//      ./build/cine/its_history_cinematics_milestone_tests --dump-tuning > Data/Cinematics/milestones.json
#include "ItsHistoryCinematics/Milestone.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace ihcine;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond)                                                                  \
  do {                                                                               \
    if (cond) ++g_pass;                                                              \
    else { ++g_fail; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); }   \
  } while (0)
#define NEAR(a, b, eps) CHECK(std::fabs(double(a) - double(b)) <= (eps))

static double vlen(const Vec3& a, const Vec3& b) {
  return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}
static bool same(const Vec3& a, const Vec3& b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
static bool samePose(const CameraPose& a, const CameraPose& b) {
  return same(a.position, b.position) && same(a.target, b.target) && a.fovDeg == b.fovDeg && a.fstop == b.fstop;
}
static std::string readFile(const char* path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return f ? ss.str() : std::string();
}

static CameraPose follow(const Vec3& subject, double bx, double by, double h) {
  CameraPose c;
  c.position = {subject.x + bx, subject.y + by, subject.z + h};
  c.target = {subject.x, subject.y, subject.z + 120};
  c.fovDeg = 60;
  c.fstop = 4;
  return c;
}

// Varied layouts: flat and raised ground, others near and far, a door or not, a child.
static std::vector<MilestoneInput> layouts(const std::string& id) {
  std::vector<MilestoneInput> v;
  for (int k = 0; k < 6; ++k) {
    MilestoneInput in;
    in.id = id;
    in.personId = 17 + 31 * k;
    in.subjectPlace = {1200.0 * k - 3000, -800.0 + 400 * k, k % 2 ? 350.0 : 0.0};
    in.subjectHeightCm = k == 3 ? 80 : 0;
    in.hasOther = k != 4;
    const double ox[] = {150, -90, 600, 30, 0, 260};
    const double oy[] = {40, 120, -200, 10, 0, -260};
    in.otherPlace = {in.subjectPlace.x + ox[k], in.subjectPlace.y + oy[k], in.subjectPlace.z + (k == 5 ? 40 : 0)};
    in.hasPlaceDoor = k % 3 != 2;
    in.placeDoor = {in.subjectPlace.x - 1500 + 300 * k, in.subjectPlace.y + 2200, in.subjectPlace.z};
    const double bx[] = {-500, 300, 0, -420, 700, 250};
    const double by[] = {-600, -500, 900, 380, 10, 640};
    in.startPose = follow(in.subjectPlace, bx[k], by[k], 380 + 40 * k);
    if (k % 2) {
      in.hasReturnPose = true;
      const Vec3 moved = {in.subjectPlace.x + 180, in.subjectPlace.y - 60, in.subjectPlace.z};
      in.returnPose = follow(moved, bx[k], by[k], 380 + 40 * k);
    }
    v.push_back(in);
  }
  return v;
}

// --- tuning ---------------------------------------------------------------------

static void tuningFileMatchesDefaults() {
  const std::string text = readFile(IHCINE_DATA_DIR "/milestones.json");
  CHECK(!text.empty());
  CHECK(text == milestoneTuningToJson(defaultMilestoneTuning()));  // regenerate: this binary --dump-tuning
}

static void tuningRoundTrips() {
  MilestoneTuning t = defaultMilestoneTuning();
  t.easeInSeconds = 0.9;
  t.recipes[1].shot = ShotKind::OverShoulder;
  t.recipes[1].slowMo = 0.5;
  t.recipes.pop_back();
  MilestoneTuning back = defaultMilestoneTuning();
  std::string err;
  CHECK(applyMilestoneTuningJson(milestoneTuningToJson(t), back, err));
  CHECK(back.easeInSeconds == 0.9 && back.recipes.size() == t.recipes.size());
  CHECK(back.recipes[1].shot == ShotKind::OverShoulder && back.recipes[1].slowMo == 0.5);
  CHECK(milestoneTuningToJson(back) == milestoneTuningToJson(t));
  // Missing recipe keys keep the recipe defaults; a missing cue is the id.
  CHECK(applyMilestoneTuningJson("{\"recipes\": [{\"id\": \"wedding\", \"shot\": \"two_shot\"}]}", back, err));
  CHECK(back.recipes.size() == 1 && back.recipes[0].cue == "wedding" && back.recipes[0].seconds == MilestoneRecipe().seconds);
  for (ShotKind s : {ShotKind::PushIn, ShotKind::TwoShot, ShotKind::Wide, ShotKind::LowHero, ShotKind::OverShoulder, ShotKind::HighLonely}) {
    ShotKind o = ShotKind::PushIn;
    CHECK(shotFromName(shotName(s), o) && o == s);
  }
}

static void tuningRejectsBadFiles() {
  MilestoneTuning t = defaultMilestoneTuning();
  const std::string before = milestoneTuningToJson(t);
  std::string err;
  auto bad = [&](const char* text) {
    err.clear();
    const bool ok = applyMilestoneTuningJson(text, t, err);
    CHECK(!ok && !err.empty());
  };
  bad("{\"easeInSecs\": 1}");
  bad("{\"easeInSeconds\": -1}");
  bad("{\"easeInSeconds\": nan}");
  bad("{\"easeInSeconds\": 1");
  bad("{\"minSeconds\": 8, \"maxSeconds\": 3}");
  bad("{\"recipes\": [{\"id\": \"wedding\", \"shot\": \"dolly_zoom\"}]}");
  bad("{\"recipes\": [{\"id\": \"wedding\", \"letterbox\": 2}]}");
  bad("{\"recipes\": [{\"id\": \"wedding\", \"slowMo\": 0}]}");
  bad("{\"recipes\": [{\"id\": \"wedding\", \"seconds\": -3}]}");
  bad("{\"recipes\": [{\"id\": \"wedding\", \"echo\": 1.5}]}");
  bad("{\"recipes\": [{\"id\": \"wedding\", \"distance\": 9}]}");
  bad("{\"recipes\": [{\"id\": \"wedding\", \"angle\": 3}]}");
  bad("{\"recipes\": [{\"shot\": \"wide\"}]}");
  bad("{\"recipes\": [{\"id\": \"wedding\"}, {\"id\": \"wedding\"}]}");
  bad("{\"recipes\": [{\"id\": \"wedding\", \"cue\": \"Wed ding\"}]}");
  bad("{\"recipes\": [{\"id\": \"wedding\"} {\"id\": \"loss\"}]}");
  CHECK(milestoneTuningToJson(t) == before);
  CHECK(applyMilestoneTuningJson("{}", t, err) && milestoneTuningToJson(t) == before);
}

// Every "id" directly inside the objects of beats.json's "milestones" array, by text scanning.
static std::vector<std::string> beatsMilestoneIds() {
  std::vector<std::string> ids;
  const std::string s = readFile(IHCINE_BEATS_JSON);
  size_t i = s.find("\"milestones\"");
  if (i == std::string::npos) return ids;
  i = s.find('[', i);
  if (i == std::string::npos) return ids;
  int depth = 0;
  for (; i < s.size(); ++i) {
    const char c = s[i];
    if (c == '"') {
      size_t j = i + 1;
      while (j < s.size() && s[j] != '"') j += s[j] == '\\' ? 2 : 1;
      const std::string str = s.substr(i + 1, j - i - 1);
      i = j;
      if (depth == 2 && str == "id") {
        const size_t q0 = s.find('"', s.find(':', i + 1));
        const size_t q1 = s.find('"', q0 + 1);
        ids.push_back(s.substr(q0 + 1, q1 - q0 - 1));
        i = q1;
      }
    } else if (c == '[' || c == '{') {
      ++depth;
    } else if (c == ']' || c == '}') {
      if (--depth == 0) break;
    }
  }
  return ids;
}

static void everyBeatsMilestoneHasARecipe() {
  const std::vector<std::string> ids = beatsMilestoneIds();
  CHECK(ids.size() >= 16);
  const MilestoneTuning t = defaultMilestoneTuning();
  for (const std::string& id : ids) {
    const bool has = findRecipe(t, id) != nullptr;
    if (!has) std::printf("  no recipe for beats.json milestone \"%s\"\n", id.c_str());
    CHECK(has);
  }
  size_t own = 0;
  for (const MilestoneRecipe& r : t.recipes) {
    if (r.id.compare(0, 10, "recognize_") == 0) {  // CIN-09: Cinematics' own recognition scenes
      ++own;
      continue;
    }
    bool inBeats = false;
    for (const std::string& id : ids) inBeats = inBeats || id == r.id;
    if (!inBeats) std::printf("  recipe \"%s\" is not a beats.json milestone\n", r.id.c_str());
    CHECK(inBeats);
  }
  CHECK(own == 4);
  CHECK(t.recipes.size() == ids.size() + own);
}

static void recipesAreThoughtful() {
  const MilestoneTuning t = defaultMilestoneTuning();
  CHECK(findRecipe(t, "wedding")->shot == ShotKind::TwoShot);
  CHECK(findRecipe(t, "first_love")->shot == ShotKind::TwoShot && findRecipe(t, "first_love")->distance >= 1.5);
  CHECK(findRecipe(t, "first_steps")->shot == ShotKind::LowHero && findRecipe(t, "first_steps")->distance < 1);
  CHECK(findRecipe(t, "first_school_day")->shot == ShotKind::Wide);
  CHECK(findRecipe(t, "loss")->shot == ShotKind::HighLonely);
  CHECK(findRecipe(t, "deathbed")->shot == ShotKind::PushIn);
  CHECK(findRecipe(t, "omen_met")->echo > 0 && findRecipe(t, "all_omens_met")->echo == 1);
  for (const MilestoneRecipe& r : t.recipes) {
    CHECK(r.seconds >= 3 && r.seconds <= 7);
    const bool echoes = r.id == "omen_met" || r.id == "all_omens_met" || r.id == "deathbed" || r.id.compare(0, 10, "recognize_") == 0;
    if (echoes) CHECK(r.echo > 0);
    else CHECK(r.echo == 0);
  }
}

// --- plans ----------------------------------------------------------------------

static void unknownIdFallsBack() {
  MilestoneInput in = layouts("first_kiss_at_the_falls")[0];
  const MilestonePlan p = planMilestone(in, defaultMilestoneTuning());
  CHECK(!p.known && p.shot == ShotKind::PushIn);
  NEAR(p.duration, defaultMilestoneTuning().fallbackSeconds, 1e-12);
  CHECK(samePose(sampleMilestone(p, 0).camera, in.startPose));
  CHECK(planMilestone(layouts("wedding")[0], defaultMilestoneTuning()).known);
  // TwoShot without anyone to frame is a PushIn.
  MilestoneInput alone = layouts("wedding")[4];
  CHECK(planMilestone(alone, defaultMilestoneTuning()).shot == ShotKind::PushIn);
}

static void beatsAndCuesInOrder() {
  const MilestonePlan p = planMilestone(layouts("wedding")[0], defaultMilestoneTuning());
  NEAR(p.duration, 7.0, 1e-12);
  CHECK(p.easeInEnd > 0 && p.easeInEnd < p.holdEnd && p.holdEnd < p.duration);
  CHECK(p.cues.size() == 3 && p.cues[0].id == "milestone.in" && p.cues[1].id == "milestone.wedding" && p.cues[2].id == "milestone.out");
  CHECK(p.cues[0].arg == 7000 && p.cues[1].time == p.easeInEnd && p.cues[2].time == p.holdEnd);
  CHECK(cuesBetween(p, -1, 0).size() == 1 && cuesBetween(p, 0, p.duration).size() == 2);
  CHECK(sampleMilestone(p, 0).beat == MilestoneBeat::EaseIn && sampleMilestone(p, 3).beat == MilestoneBeat::Hold);
  CHECK(sampleMilestone(p, p.duration - 0.01).beat == MilestoneBeat::EaseOut && sampleMilestone(p, p.duration).beat == MilestoneBeat::Done);
  // Text only during the hold; letterbox, slow-mo, echo follow one envelope that is 0 at both ends.
  for (double t = 0; t <= p.duration + 1e-9; t += 0.05) {
    const MilestoneFrame f = sampleMilestone(p, t);
    CHECK(f.showText == (f.beat == MilestoneBeat::Hold));
    CHECK(f.letterbox >= 0 && f.letterbox <= 1 && f.worldTimeScale <= 1 && f.worldTimeScale >= p.recipe.slowMo - 1e-12);
  }
  const MilestoneFrame a = sampleMilestone(p, 0), z = sampleMilestone(p, p.duration);
  CHECK(a.letterbox == 0 && a.worldTimeScale == 1 && z.letterbox == 0 && z.worldTimeScale == 1);
  CHECK(sampleMilestone(p, 3).letterbox == 1 && sampleMilestone(p, 3).worldTimeScale == 0.85);
  const MilestonePlan o = planMilestone(layouts("all_omens_met")[1], defaultMilestoneTuning());
  CHECK(sampleMilestone(o, 0.5 * (o.easeInEnd + o.holdEnd)).echo == 1 && sampleMilestone(o, o.duration).echo == 0);
}

static void secondsAvailableCaps() {
  MilestoneInput in = layouts("wedding")[0];
  in.secondsAvailable = 2.0;
  const MilestonePlan p = planMilestone(in, defaultMilestoneTuning());
  NEAR(p.duration, 2.0, 1e-12);
  NEAR(p.holdEnd - p.easeInEnd, defaultMilestoneTuning().minHoldSeconds, 1e-9);
  CHECK(samePose(sampleMilestone(p, 0).camera, in.startPose) && samePose(sampleMilestone(p, p.duration).camera, in.startPose));
  in.secondsAvailable = 0.5;  // shorter than the hold: no eases left, still exact at both ends
  const MilestonePlan q = planMilestone(in, defaultMilestoneTuning());
  CHECK(q.duration == 0.5 && q.easeInEnd == 0);
  CHECK(samePose(sampleMilestone(q, 0).camera, in.startPose) || sampleMilestone(q, 0).beat == MilestoneBeat::Hold);
  CHECK(samePose(sampleMilestone(q, q.duration).camera, in.startPose));
}

static void startsAndEndsExactly() {
  const MilestoneTuning t = defaultMilestoneTuning();
  for (const MilestoneRecipe& r : t.recipes) {
    for (const MilestoneInput& in : layouts(r.id)) {
      for (bool reduce : {false, true}) {
        MilestoneInput x = in;
        x.reduceMotion = reduce;
        const MilestonePlan p = planMilestone(x, t);
        const CameraPose back = x.hasReturnPose ? x.returnPose : x.startPose;
        CHECK(samePose(sampleMilestone(p, 0).camera, x.startPose));
        CHECK(samePose(sampleMilestone(p, p.duration).camera, back));
        CHECK(samePose(sampleMilestone(p, p.duration + 5).camera, back));
        NEAR(sampleMilestone(p, 0).camera.focusCm, vlen(x.startPose.position, x.startPose.target), 1e-9);
        // The live gameplay camera wins at both ends.
        const CameraPose live = follow({x.subjectPlace.x + 50, x.subjectPlace.y, x.subjectPlace.z}, -300, -700, 420);
        CHECK(samePose(sampleMilestone(p, 0, &live).camera, live));
        CHECK(samePose(sampleMilestone(p, p.duration, &live).camera, live));
      }
    }
  }
}

static void cameraIsContinuous() {
  const MilestoneTuning t = defaultMilestoneTuning();
  double worst = 0, worstFov = 0, worstTarget = 0;
  for (const MilestoneRecipe& r : t.recipes) {
    for (const MilestoneInput& in : layouts(r.id)) {
      const MilestonePlan p = planMilestone(in, t);
      const double dt = 1.0 / 240;
      CameraPose prev = sampleMilestone(p, 0).camera;
      for (double s = dt; s <= p.duration + dt; s += dt) {
        const CameraPose c = sampleMilestone(p, s).camera;
        worst = std::fmax(worst, vlen(prev.position, c.position));
        worstTarget = std::fmax(worstTarget, vlen(prev.target, c.target));
        worstFov = std::fmax(worstFov, std::fabs(prev.fovDeg - c.fovDeg));
        prev = c;
      }
    }
  }
  std::printf("  worst step at 240 Hz: %.1f cm, target %.1f cm, fov %.3f deg\n", worst, worstTarget, worstFov);
  // The fastest ease (a wide, ~25 m in 1.1 s) peaks near 15 cm per 1/240 s; a cut would be metres.
  CHECK(worst < 40 && worstTarget < 40 && worstFov < 0.5);
}

static void neverInsideNorUnderground() {
  const MilestoneTuning t = defaultMilestoneTuning();
  double closest = 1e9, lowest = 1e9, closestOther = 1e9;
  for (const MilestoneRecipe& r : t.recipes) {
    for (const MilestoneInput& in : layouts(r.id)) {
      const MilestonePlan p = planMilestone(in, t);
      const double H = p.subjectHeightCm;
      for (double s = 0; s <= p.duration + 1e-9; s += 1.0 / 120) {
        const Vec3 c = sampleMilestone(p, s).camera.position;
        const double z = std::fmin(std::fmax(c.z, in.subjectPlace.z), in.subjectPlace.z + H);
        closest = std::fmin(closest, vlen(c, {in.subjectPlace.x, in.subjectPlace.y, z}));
        lowest = std::fmin(lowest, c.z - in.subjectPlace.z);
        if (p.hasOther && s > p.easeInEnd && s < p.holdEnd) {
          const double zo = std::fmin(std::fmax(c.z, in.otherPlace.z), in.otherPlace.z + H);
          closestOther = std::fmin(closestOther, vlen(c, {in.otherPlace.x, in.otherPlace.y, zo}));
        }
      }
    }
  }
  std::printf("  closest to the subject %.1f cm, lowest %.1f cm above the feet, closest to the other (hold) %.1f cm\n", closest,
              lowest, closestOther);
  CHECK(closest >= t.minDistanceCm - 1e-6);
  CHECK(lowest >= t.groundMarginCm - 1e-6);
  CHECK(closestOther >= t.otherMinDistanceCm - 1e-6);
}

static void shotsLookLikeTheirNames() {
  const MilestoneTuning t = defaultMilestoneTuning();
  const MilestoneInput in = layouts("x")[0];
  auto planAs = [&](const char* id) { MilestoneInput x = in; x.id = id; return planMilestone(x, t); };
  const MilestonePlan low = planAs("first_steps"), high = planAs("loss"), wide = planAs("first_school_day"), push = planAs("deathbed");
  CHECK(low.holdFrom.position.z < low.holdFrom.target.z);   // looking up
  CHECK(high.holdFrom.position.z - in.subjectPlace.z > 800); // high
  CHECK(vlen(high.holdTo.position, high.holdTo.target) > vlen(high.holdFrom.position, high.holdFrom.target));  // drifts away
  CHECK(vlen(push.holdTo.position, push.holdTo.target) < vlen(push.holdFrom.position, push.holdFrom.target));  // pushes in
  CHECK(vlen(wide.holdFrom.position, in.subjectPlace) > 1500);
  // Wide looks toward the door: the target is between the subject and the door.
  CHECK(vlen(wide.holdFrom.target, in.placeDoor) < vlen(in.subjectPlace, in.placeDoor));
  // Two-shot: the subject and the other are about equally far from the camera (side on).
  const MilestonePlan two = planAs("wedding");
  NEAR(vlen(two.holdFrom.position, in.subjectPlace), vlen(two.holdFrom.position, in.otherPlace), 1.0);
  // First love is framed from further away than the wedding.
  const MilestonePlan love = planAs("first_love");
  CHECK(vlen(love.holdFrom.position, love.holdFrom.target) > vlen(two.holdFrom.position, two.holdFrom.target));
  // Over the shoulder: the other is between the camera and the subject.
  const MilestonePlan os = planAs("first_friend");
  CHECK(vlen(os.holdFrom.position, in.otherPlace) < vlen(os.holdFrom.position, in.subjectPlace));
  // Variety: the side depends on the person, stably.
  int plus = 0;
  for (int64_t id = 0; id < 64; ++id) plus += milestoneSide(id, "wedding") > 0;
  CHECK(plus > 16 && plus < 48 && milestoneSide(5, "loss") == milestoneSide(5, "loss"));
}

static void reducedMotionKeepsTheGameplayCamera() {
  MilestoneInput in = layouts("first_school_day")[1];
  in.reduceMotion = true;
  const MilestonePlan p = planMilestone(in, defaultMilestoneTuning());
  for (double s = 0; s <= p.duration; s += 0.1) {
    const MilestoneFrame f = sampleMilestone(p, s);
    CHECK(!f.cameraActive);
    // On the straight line from start to return, never off it.
    const double u = s / p.duration;
    const Vec3 onLine = {in.startPose.position.x + (in.returnPose.position.x - in.startPose.position.x) * u,
                         in.startPose.position.y + (in.returnPose.position.y - in.startPose.position.y) * u,
                         in.startPose.position.z + (in.returnPose.position.z - in.startPose.position.z) * u};
    CHECK(vlen(f.camera.position, onLine) < 1e-6);
  }
  const MilestoneFrame mid = sampleMilestone(p, 0.5 * (p.easeInEnd + p.holdEnd));
  CHECK(mid.showText && mid.letterbox == 1);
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
  const MilestoneTuning t = defaultMilestoneTuning();
  uint64_t h = 1469598103934665603ull;
  for (const MilestoneRecipe& r : t.recipes) {
    for (const MilestoneInput& in : layouts(r.id)) {
      const MilestonePlan p = planMilestone(in, t), q = planMilestone(in, t);
      for (double s = 0; s <= p.duration; s += 0.25) {
        const MilestoneFrame a = sampleMilestone(p, s), b = sampleMilestone(q, s);
        CHECK(std::memcmp(&a.camera, &b.camera, sizeof a.camera) == 0);
        for (double v : {a.camera.position.x, a.camera.position.y, a.camera.position.z, a.camera.target.x, a.camera.target.y,
                         a.camera.target.z, a.camera.fovDeg, a.camera.focusCm, a.letterbox, a.worldTimeScale, a.echo})
          h = fnv(h, v);
      }
    }
  }
  std::printf("milestone frame hash %016llx\n", (unsigned long long)h);
  // GCC = Clang (16 Dec 2026). MSVC must print the same. A deliberate change to the plan or the
  // default tuning moves it: update it in the same commit.
  CHECK(h == 0x4e062953b587fe6eull);
}

int main(int argc, char** argv) {
  if (argc > 1 && !std::strcmp(argv[1], "--dump-tuning")) {
    std::fputs(milestoneTuningToJson(defaultMilestoneTuning()).c_str(), stdout);
    return 0;
  }
  const char* filter = argc > 1 ? argv[1] : nullptr;
  struct T { const char* name; void (*fn)(); };
  const T tests[] = {
      {"tuningFileMatchesDefaults", tuningFileMatchesDefaults},
      {"tuningRoundTrips", tuningRoundTrips},
      {"tuningRejectsBadFiles", tuningRejectsBadFiles},
      {"everyBeatsMilestoneHasARecipe", everyBeatsMilestoneHasARecipe},
      {"recipesAreThoughtful", recipesAreThoughtful},
      {"unknownIdFallsBack", unknownIdFallsBack},
      {"beatsAndCuesInOrder", beatsAndCuesInOrder},
      {"secondsAvailableCaps", secondsAvailableCaps},
      {"startsAndEndsExactly", startsAndEndsExactly},
      {"cameraIsContinuous", cameraIsContinuous},
      {"neverInsideNorUnderground", neverInsideNorUnderground},
      {"shotsLookLikeTheirNames", shotsLookLikeTheirNames},
      {"reducedMotionKeepsTheGameplayCamera", reducedMotionKeepsTheGameplayCamera},
      {"sameInputSameFrames", sameInputSameFrames},
  };
  for (const T& t : tests) {
    if (filter && !std::strstr(t.name, filter)) continue;
    t.fn();
  }
  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
