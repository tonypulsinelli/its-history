// Tests for the birth and first-look plan (CIN-03). IT'S HISTORY - a game by Apoth/TP.
//   ./its_history_cinematics_birth_tests [name-filter]
//   ./its_history_cinematics_birth_tests --dump-tuning   print Data/Cinematics/birth.json
#include "ItsHistoryCinematics/Birth.h"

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
static bool samePose(const CameraPose& a, const CameraPose& b) {
  return a.position.x == b.position.x && a.position.y == b.position.y && a.position.z == b.position.z &&
         a.target.x == b.target.x && a.target.y == b.target.y && a.target.z == b.target.z && a.fovDeg == b.fovDeg &&
         a.fstop == b.fstop && a.focusCm == b.focusCm;
}

// Where the time-skip's descent lands for a door at (-2600, 3100, 0).
static BirthInput sampleInput(bool loop = false, bool reduce = false, double seconds = 0) {
  BirthInput in;
  in.homeDoor = {-2600, 3100, 0};
  in.newbornPlace = {-2150, 3420, 0};
  in.startPose.position = {-2600 + 636, 3100 - 636, 420};
  in.startPose.target = {-2600, 3100, 100};
  in.startPose.fovDeg = 40;
  in.startPose.fstop = 4;
  in.startPose.focusCm = 1000;  // stale on purpose: the plan recomputes it
  in.family.push_back({{-2000, 3500, 0}, FamilyRole::Father, false});
  in.family.push_back({{-2050, 3300, 0}, FamilyRole::Sibling, true});
  in.family.push_back({{-2250, 3550, 0}, FamilyRole::Mother, false});
  in.family.push_back({{-1900, 3400, 0}, FamilyRole::Other, true});
  in.family.push_back({{-2300, 3250, 0}, FamilyRole::Sibling, false});
  in.loop = loop;
  in.reduceMotion = reduce;
  in.secondsAvailable = seconds;
  in.personId = 4711;
  return in;
}

static bool cutIn(const BirthPlan& p, double t0, double t1) {
  for (double c : p.cuts)
    if (c > t0 && c <= t1) return true;
  return false;
}

// --- tuning ---------------------------------------------------------------------

static void tuningFileMatchesDefaults() {
  std::ifstream f(IHCINE_DATA_DIR "/birth.json", std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  CHECK(bool(f));
  CHECK(ss.str() == birthTuningToJson(defaultBirthTuning()));  // regenerate: --dump-tuning
}

static void tuningRoundTrips() {
  BirthTuning t = defaultBirthTuning();
  t.faceSeconds = 1.75;
  t.maxFaces = 2;
  t.echoLoop = 0.95;
  BirthTuning back = defaultBirthTuning();
  std::string err;
  CHECK(applyBirthTuningJson(birthTuningToJson(t), back, err));
  CHECK(back.faceSeconds == 1.75 && back.maxFaces == 2 && back.echoLoop == 0.95);
  CHECK(birthTuningToJson(back) == birthTuningToJson(t));
}

static void tuningRejectsBadFiles() {
  BirthTuning t = defaultBirthTuning();
  const std::string before = birthTuningToJson(t);
  std::string err;
  CHECK(!applyBirthTuningJson("{\"faceSecs\": 2}", t, err) && err.find("unknown") != std::string::npos);
  CHECK(!applyBirthTuningJson("{\"faceSeconds\": -1}", t, err));
  CHECK(!applyBirthTuningJson("{\"faceSeconds\": 2", t, err));
  CHECK(!applyBirthTuningJson("{\"faceSeconds\": nan}", t, err));
  CHECK(!applyBirthTuningJson("{\"maxFaces\": 1e30}", t, err));
  CHECK(!applyBirthTuningJson("[1]", t, err));
  CHECK(birthTuningToJson(t) == before);
  CHECK(applyBirthTuningJson("{}", t, err) && applyBirthTuningJson("{\"maxFaces\": 1}", t, err) && t.maxFaces == 1);
}

// --- timing ---------------------------------------------------------------------

static void fitsTheTimeAvailable() {
  const BirthTuning tu = defaultBirthTuning();
  for (bool loop : {false, true}) {
    for (double s = 1.5; s <= 12.0001; s += 0.25) {
      const BirthPlan p = planBirth(sampleInput(loop, false, s), tu);
      CHECK(p.duration <= s + 1e-9);
      const double nominal = birthNominalSeconds(tu, loop, int(p.faces.size()));
      // Squeezed plans fill the time exactly; roomy ones stretch at most maxStretch.
      if (s <= nominal * tu.maxStretch) NEAR(p.duration, s, 1e-9);
      else NEAR(p.duration, nominal * tu.maxStretch, 1e-9);
      for (const BirthFace& f : p.faces) CHECK(f.end - f.start >= tu.minFaceSeconds - 1e-9 || p.faces.size() == 1);
    }
  }
  // Nominal when no time is given; a loop is shorter.
  const BirthPlan n = planBirth(sampleInput(), tu);
  NEAR(n.duration, birthNominalSeconds(tu, false, 3), 1e-12);
  CHECK(planBirth(sampleInput(true), tu).duration < n.duration);
  CHECK(planBirth(sampleInput(false, false, 1.5), tu).faces.size() < 3);
}

static void beatsContiguous() {
  for (bool loop : {false, true})
    for (bool reduce : {false, true})
      for (double s : {0.0, 1.5, 3.0, 7.0, 12.0}) {
        const BirthPlan p = planBirth(sampleInput(loop, reduce, s), defaultBirthTuning());
        CHECK(!p.beats.empty() && p.beats.front().start == 0 && p.beats.front().beat == BirthBeat::Approach);
        CHECK(p.beats.back().beat == BirthBeat::Handoff && p.beats.back().end == p.duration);
        for (size_t i = 0; i + 1 < p.beats.size(); ++i) {
          CHECK(p.beats[i].end == p.beats[i + 1].start);
          CHECK(int(p.beats[i].beat) < int(p.beats[i + 1].beat));
        }
        for (size_t i = 0; i + 1 < p.faces.size(); ++i) CHECK(p.faces[i].end == p.faces[i + 1].start);
        for (size_t i = 0; i + 1 < p.cues.size(); ++i) CHECK(p.cues[i].time <= p.cues[i + 1].time);
        CHECK(p.cues.front().id == "birth.motif" && p.cues.front().arg == (loop ? 1 : 0));
        CHECK(p.cues.back().id == "birth.handoff");
        CHECK(sampleBirth(p, p.duration).beat == BirthBeat::Done);
        // cuesBetween covers every cue exactly once across frames.
        size_t n = 0;
        for (double t = -1; t < p.duration; t += 1.0 / 60) n += cuesBetween(p, t, t + 1.0 / 60).size();
        CHECK(n == p.cues.size());
      }
}

// --- camera ---------------------------------------------------------------------

static void startsAndEndsExactly() {
  for (bool loop : {false, true})
    for (bool reduce : {false, true})
      for (bool given : {false, true}) {
        BirthInput in = sampleInput(loop, reduce, 6);
        if (given) {
          in.hasGameplayPose = true;
          in.gameplayPose.position = {-2900, 3900, 560};
          in.gameplayPose.target = {-2150, 3420, 90};
          in.gameplayPose.fovDeg = 42;
          in.gameplayPose.fstop = 5;
        }
        const BirthPlan p = planBirth(in, defaultBirthTuning());
        const CameraPose a = sampleBirth(p, 0).camera, b = sampleBirth(p, p.duration).camera;
        CHECK(samePose(a, p.startPose));
        CHECK(a.position.x == in.startPose.position.x && a.position.z == in.startPose.position.z && a.fovDeg == 40);
        CHECK(samePose(b, p.gameplayPose));
        if (given) CHECK(b.position.x == -2900 && b.target.z == 90 && b.fovDeg == 42 && b.fstop == 5);
        // The last frame before Done is already within a hair of the gameplay pose.
        CHECK(gapLen(sampleBirth(p, p.duration - 1e-6).camera.position, p.gameplayPose.position) < 0.01);
        CHECK(sampleBirth(p, 0).blur == 0 && sampleBirth(p, 0).letterbox == 0 && sampleBirth(p, 0).echo == 0);
        const BirthFrame d = sampleBirth(p, p.duration + 5);
        CHECK(d.blur == 0 && d.vignette == 0 && d.letterbox == 0 && d.echo == 0 && d.fade == 0 && d.face == -1);
      }
}

static void derivedGameplayPose() {
  const BirthTuning tu = defaultBirthTuning();
  const BirthInput in = sampleInput();
  const CameraPose g = deriveGameplayPose(in, tu);
  NEAR(gapLen(g.position, g.target), tu.gameplayBoomCm, 1e-6);
  NEAR(g.target.z, in.newbornPlace.z + tu.gameplayTargetHeightCm, 1e-9);
  CHECK(g.target.x == in.newbornPlace.x && g.target.y == in.newbornPlace.y);
  // 30-35 degrees down: sin(30) = 0.5, sin(35) = 0.5736.
  const double down = (g.position.z - g.target.z) / tu.gameplayBoomCm;
  CHECK(down > 0.5 && down < 0.5736);
  CHECK(g.fovDeg >= 35 && g.fovDeg <= 50);
  CHECK(planBirth(in, tu).gameplayPose.position.x == g.position.x);
}

static void cameraContinuousExceptCuts() {
  for (bool loop : {false, true})
    for (bool reduce : {false, true})
      for (double s : {1.5, 4.0, 9.3, 12.0}) {
        BirthInput in = sampleInput(loop, reduce, s);
        const BirthPlan p = planBirth(in, defaultBirthTuning());
        CHECK(reduce ? p.cuts.size() == p.faces.size() + 2 : p.cuts.size() == 1);
        const double dt = 0.002;
        double worst = 0, worstFov = 0;
        BirthFrame prev = sampleBirth(p, 0);
        for (double t = dt; t <= p.duration + dt; t += dt) {
          const BirthFrame f = sampleBirth(p, t);
          if (!cutIn(p, t - dt, t)) {
            worst = std::max(worst, std::max(gapLen(prev.camera.position, f.camera.position), gapLen(prev.camera.target, f.camera.target)));
            worstFov = std::max(worstFov, std::fabs(prev.camera.fovDeg - f.camera.fovDeg));
            if (reduce) CHECK(gapLen(prev.camera.position, f.camera.position) == 0 || f.fade == 1 || prev.fade == 1);
          }
          CHECK(f.blur >= 0 && f.blur <= 1 && f.fade >= 0 && f.fade <= 1 && f.echo >= 0 && f.echo <= 1);
          prev = f;
        }
        CHECK(worst < 25);  // 2 ms steps; a cut would be metres
        CHECK(worstFov < 0.5);
        for (double c : p.cuts) {
          const BirthFrame at = sampleBirth(p, c);
          if (reduce) NEAR(at.fade, 1.0, 1e-12);       // every reduced-motion cut is under black
          else if (c == p.beats[1].start) NEAR(at.blur, 1.0, 1e-12);  // the eyes-opening cut is under full blur
        }
        if (reduce)
          for (double t = 0; t <= p.duration; t += 0.01) CHECK(sampleBirth(p, t).blur == 0 && sampleBirth(p, t).exposureLift == 0);
      }
}

static void eyesOpen() {
  const BirthPlan p = planBirth(sampleInput(), defaultBirthTuning());
  const BirthSegment& fl = p.beats[1];
  CHECK(fl.beat == BirthBeat::FirstLook);
  double last = 2;
  for (double t = fl.start; t < fl.end; t += 0.01) {
    const double b = sampleBirth(p, t).blur;
    CHECK(b <= last + 1e-12);
    last = b;
  }
  CHECK(sampleBirth(p, fl.end - 1e-9).blur == 0);
  CHECK(sampleBirth(p, fl.start).exposureLift > 1);
}

// --- faces and Echo -------------------------------------------------------------

static void faceOrdering() {
  const BirthInput in = sampleInput();
  const std::vector<int> o = birthFaceOrder(in.family);
  CHECK(o.size() == 5 && o[0] == 2 && o[1] == 1 && o[2] == 3 && o[3] == 0 && o[4] == 4);
  const BirthPlan p = planBirth(in, defaultBirthTuning());
  CHECK(p.faces.size() == 3 && p.faces[0].member == 2 && p.faces[1].member == 1 && p.faces[2].member == 3);
  // The framed face is reported through its window, with a birth.face cue at its start.
  for (const BirthFace& f : p.faces) {
    CHECK(sampleBirth(p, 0.5 * (f.start + f.end)).face == f.member);
    bool cue = false;
    for (const Cue& c : p.cues) cue = cue || (c.id == "birth.face" && c.arg == f.member && c.time == f.start);
    CHECK(cue);
  }
  CHECK(sampleBirth(p, 0.1).face == -1);
  // Two mothers (a step-family): both first, by index; no mother: past lives lead.
  BirthInput two = in;
  two.family[4].role = FamilyRole::Mother;
  const std::vector<int> o2 = birthFaceOrder(two.family);
  CHECK(o2[0] == 2 && o2[1] == 4 && o2[2] == 1);
  BirthInput none = in;
  none.family[2].role = FamilyRole::Father;
  const std::vector<int> o3 = birthFaceOrder(none.family);
  CHECK(o3[0] == 1 && o3[1] == 3 && o3[2] == 0 && o3[3] == 2);
  // A loop frames fewer.
  CHECK(planBirth(sampleInput(true), defaultBirthTuning()).faces.size() == 2);
}

static void echoOnlyForPastLives() {
  for (bool loop : {false, true})
    for (bool reduce : {false, true}) {
      const BirthInput in = sampleInput(loop, reduce);
      const BirthPlan p = planBirth(in, defaultBirthTuning());
      double peak[5] = {0, 0, 0, 0, 0};
      for (double t = 0; t <= p.duration; t += 0.005) {
        const BirthFrame f = sampleBirth(p, t);
        CHECK(f.echoHighlight.size() == in.family.size());
        for (size_t i = 0; i < f.echoHighlight.size(); ++i) {
          const double h = f.echoHighlight[i];
          CHECK(h >= 0 && h <= 1);
          if (!in.family[i].pastLife) CHECK(h == 0);
          if (h > 0) CHECK(f.face == int(i));  // only while framed
          peak[i] = std::max(peak[i], h);
        }
      }
      CHECK(peak[1] > 0.5);  // framed past-life sibling glows
      if (!loop) CHECK(peak[3] > 0.5);
      else CHECK(peak[3] == 0);  // not framed in a loop (two faces)
      // No scene accent without a reason; a loop's is the strongest.
      double accent = 0;
      for (double t = 0; t <= p.duration; t += 0.01) accent = std::max(accent, sampleBirth(p, t).echo);
      if (loop) NEAR(accent, p.tuning.echoLoop, 1e-9);
      else CHECK(accent == 0);
    }
  BirthInput home = sampleInput();
  home.pastLifeHome = true;
  home.yourBlood = true;
  const BirthPlan h = planBirth(home, defaultBirthTuning());
  CHECK(h.echoAccent == h.tuning.echoHome && h.echoAccent < planBirth(sampleInput(true), defaultBirthTuning()).echoAccent);
  bool sceneCue = false;
  for (const Cue& c : h.cues) sceneCue = sceneCue || (c.id == "birth.echo" && c.arg == -1);
  CHECK(sceneCue);
  // The pulse moves without reduced motion, holds steady with it.
  const BirthPlan pulse = planBirth(sampleInput(false, false, 12), defaultBirthTuning());
  const BirthFace& f = pulse.faces[1];
  double lo = 1, hi = 0;
  for (double t = f.start + 0.35; t < f.end - 0.35; t += 0.01) {
    const double v = sampleBirth(pulse, t).echoHighlight[size_t(f.member)];
    lo = std::min(lo, v);
    hi = std::max(hi, v);
  }
  CHECK(hi - lo > 0.1);
  const BirthPlan steady = planBirth(sampleInput(false, true, 12), defaultBirthTuning());
  const BirthFace& g = steady.faces[1];
  NEAR(sampleBirth(steady, g.start + 0.4).echoHighlight[size_t(g.member)], sampleBirth(steady, g.end - 0.4).echoHighlight[size_t(g.member)], 1e-12);
}

static void emptyFamilyWorks() {
  for (bool reduce : {false, true})
    for (double s : {0.0, 1.5, 12.0}) {
      BirthInput in = sampleInput(false, reduce, s);
      in.family.clear();
      in.newbornPlace = in.homeDoor;  // unknown too
      const BirthPlan p = planBirth(in, defaultBirthTuning());
      CHECK(p.faces.empty() && p.beats.size() == 3);
      for (double t = 0; t <= p.duration; t += 0.01) {
        const BirthFrame f = sampleBirth(p, t);
        CHECK(f.face == -1 && f.echoHighlight.empty());
        CHECK(std::isfinite(f.camera.position.x) && std::isfinite(f.camera.target.y) && std::isfinite(f.camera.focusCm));
      }
      CHECK(samePose(sampleBirth(p, p.duration).camera, p.gameplayPose));
      for (const Cue& c : p.cues) CHECK(c.id != "birth.face");
    }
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
  for (bool loop : {false, true})
    for (bool reduce : {false, true})
      for (double s : {0.0, 1.5, 6.0, 12.0}) {
        BirthInput in = sampleInput(loop, reduce, s);
        in.pastLifeHome = !loop;
        const BirthPlan p = planBirth(in, defaultBirthTuning());
        const BirthPlan q = planBirth(in, defaultBirthTuning());
        for (double t = 0; t <= p.duration + 0.1; t += 0.1) {
          const BirthFrame a = sampleBirth(p, t), b = sampleBirth(q, t);
          CHECK(std::memcmp(&a.camera, &b.camera, sizeof a.camera) == 0);
          for (double v : {a.camera.position.x, a.camera.position.y, a.camera.position.z, a.camera.target.x,
                           a.camera.target.y, a.camera.target.z, a.camera.fovDeg, a.camera.focusCm, a.blur, a.vignette,
                           a.exposureLift, a.letterbox, a.fade, a.echo, double(a.face)})
            h = fnv(h, v);
          for (double v : a.echoHighlight) h = fnv(h, v);
        }
      }
  for (int64_t id : {-1, 0, 7, 4711}) h = fnv(h, deriveGameplayPose([id] { BirthInput in = sampleInput(); in.personId = id; return in; }(), defaultBirthTuning()).position.x);
  std::printf("birth frame hash %016llx\n", (unsigned long long)h);
  // GCC = Clang (16 Dec 2026). MSVC must print the same. A deliberate change to the plan or the
  // default tuning moves it: update it in the same commit.
  CHECK(h == 0xd735ba856667eb95ull);
}

int main(int argc, char** argv) {
  if (argc > 1 && !std::strcmp(argv[1], "--dump-tuning")) {
    std::fputs(birthTuningToJson(defaultBirthTuning()).c_str(), stdout);
    return 0;
  }
  const char* filter = argc > 1 ? argv[1] : nullptr;
  struct T { const char* name; void (*fn)(); };
  const T tests[] = {
      {"tuningFileMatchesDefaults", tuningFileMatchesDefaults},
      {"tuningRoundTrips", tuningRoundTrips},
      {"tuningRejectsBadFiles", tuningRejectsBadFiles},
      {"fitsTheTimeAvailable", fitsTheTimeAvailable},
      {"beatsContiguous", beatsContiguous},
      {"startsAndEndsExactly", startsAndEndsExactly},
      {"derivedGameplayPose", derivedGameplayPose},
      {"cameraContinuousExceptCuts", cameraContinuousExceptCuts},
      {"eyesOpen", eyesOpen},
      {"faceOrdering", faceOrdering},
      {"echoOnlyForPastLives", echoOnlyForPastLives},
      {"emptyFamilyWorks", emptyFamilyWorks},
      {"sameInputSameFrames", sameInputSameFrames},
  };
  for (const T& t : tests) {
    if (filter && !std::strstr(t.name, filter)) continue;
    t.fn();
  }
  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
