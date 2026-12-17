// Tests for the death scene (CIN-02). IT'S HISTORY - a game by Apoth/TP.
// Run: ./build/cine/its_history_cinematics_death_tests [name-filter]
//      ./build/cine/its_history_cinematics_death_tests --dump-tuning > Data/Cinematics/death.json
#include "ItsHistoryCinematics/Death.h"

#include <cmath>
#include <cstdint>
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

static double dist(const Vec3& a, const Vec3& b) {
  return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}
static double cosToBody(const CameraPose& c, const Vec3& body) {
  const Vec3 v = {c.target.x - c.position.x, c.target.y - c.position.y, c.target.z - c.position.z};
  const Vec3 b = {body.x - c.position.x, body.y - c.position.y, body.z - c.position.z};
  return (v.x * b.x + v.y * b.y + v.z * b.z) / (dist(c.position, c.target) * dist(c.position, body));
}

static const DeathKind kKinds[] = {DeathKind::None,     DeathKind::Illness, DeathKind::OldAge, DeathKind::Childbirth,
                                   DeathKind::Accident, DeathKind::Killed,  DeathKind::Suicide};
static const double kSeconds[] = {1.5, 2.5, 5, 8, 12};

// Varied inputs: body, gameplay camera, people, newborn, home door.
static DeathInput input(DeathKind kind, int variant, double seconds, bool reduce) {
  DeathInput in;
  in.kind = kind;
  in.personId = 7 + variant * 13;
  in.ageYears = variant % 3 == 0 ? 8 : 30 + 11 * variant;
  in.bodyPlace = {1200.0 - 700 * variant, -400.0 + 350 * (variant % 4), 20.0 * (variant % 2)};
  const double camBack[] = {300, 900, 2500, 60, 5000};
  in.startPose.position = {in.bodyPlace.x + camBack[variant % 5], in.bodyPlace.y - 0.5 * camBack[(variant + 2) % 5],
                           in.bodyPlace.z + 150 + 200 * (variant % 3)};
  in.startPose.target = {in.bodyPlace.x, in.bodyPlace.y, in.bodyPlace.z + 90};
  in.startPose.fovDeg = 60;
  in.startPose.fstop = 4;
  in.startPose.focusCm = dist(in.startPose.position, in.startPose.target);
  if (variant % 2 == 0) {
    in.people.push_back(DeathPerson{{in.bodyPlace.x + 180, in.bodyPlace.y + 60, in.bodyPlace.z}, true});
    in.people.push_back(DeathPerson{{in.bodyPlace.x - 900, in.bodyPlace.y + 300, in.bodyPlace.z}, false});
  }
  in.hasNewborn = variant % 3 != 2;
  in.newbornPlace = {in.bodyPlace.x + 150, in.bodyPlace.y - 220, in.bodyPlace.z + 40};
  in.hasHomeDoor = variant % 4 != 3;
  // The door at 3 m (died at home), 12 m, 40 m or (variant 3) none.
  const double doorAt[] = {300, 1200, 4000, 0};
  in.homeDoor = {in.bodyPlace.x - doorAt[variant % 4], in.bodyPlace.y + 0.3 * doorAt[variant % 4], in.bodyPlace.z};
  in.night = 0.25 * (variant % 5);
  in.secondsAvailable = seconds;
  in.reduceMotion = reduce;
  return in;
}

template <class Fn>
static void forEveryInput(Fn fn) {
  for (DeathKind k : kKinds)
    for (int v = 0; v < 8; ++v)
      for (double s : kSeconds)
        for (int r = 0; r < 2; ++r) fn(input(k, v, s, r == 1));
}

// --- tuning ---------------------------------------------------------------------

static void tuningFileMatchesDefaults() {
  std::ifstream f(IHCINE_DATA_DIR "/death.json", std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  CHECK(bool(f));
  CHECK(ss.str() == deathTuningToJson(defaultDeathTuning()));  // regenerate: its_history_cinematics_death_tests --dump-tuning
}

static void tuningRoundTrips() {
  DeathTuning t = defaultDeathTuning();
  t.gentleLingerSeconds = 3.25;
  t.slowTimeScale = 0.45;
  DeathTuning back = defaultDeathTuning();
  std::string err;
  CHECK(applyDeathTuningJson(deathTuningToJson(t), back, err));
  CHECK(back.gentleLingerSeconds == 3.25 && back.slowTimeScale == 0.45);
  CHECK(deathTuningToJson(back) == deathTuningToJson(t));
}

static void tuningRejectsBadFiles() {
  DeathTuning t = defaultDeathTuning();
  const std::string before = deathTuningToJson(t);
  std::string err;
  CHECK(!applyDeathTuningJson("{\"settleSecs\": 2}", t, err) && err.find("unknown") != std::string::npos);
  CHECK(!applyDeathTuningJson("{\"dipDepth\": -1}", t, err));
  CHECK(!applyDeathTuningJson("{\"dipDepth\": 0.5", t, err));
  CHECK(!applyDeathTuningJson("{\"dipDepth\": nan}", t, err));
  CHECK(!applyDeathTuningJson("[]", t, err));
  CHECK(deathTuningToJson(t) == before);
  CHECK(applyDeathTuningJson("{}", t, err) && applyDeathTuningJson("{\"dipDepth\": 0.5}", t, err) && t.dipDepth == 0.5);
}

// --- shape ------------------------------------------------------------------------

static void fitsTheTimeAvailable() {
  forEveryInput([](const DeathInput& in) {
    const DeathPlan p = planDeath(in, defaultDeathTuning());
    CHECK(std::fabs(p.duration - in.secondsAvailable) < 1e-9);
    CHECK(p.beats.size() == 3);
    CHECK(p.beats[0].beat == DeathBeat::Settle && p.beats[1].beat == DeathBeat::Linger && p.beats[2].beat == DeathBeat::Release);
    CHECK(p.beats[0].start == 0 && std::fabs(p.beats.back().end - p.duration) < 1e-9);
    for (size_t i = 0; i + 1 < p.beats.size(); ++i) CHECK(p.beats[i].end == p.beats[i + 1].start);
    for (const DeathSegment& s : p.beats) CHECK(s.end > s.start);
    for (const Cue& c : p.cues) CHECK(c.time >= 0 && c.time <= p.duration);
    CHECK(sampleDeath(p, p.duration).beat == DeathBeat::Done);
  });
  DeathInput in = input(DeathKind::Illness, 1, 0, false);
  CHECK(std::fabs(planDeath(in, defaultDeathTuning()).duration - 5.0) < 1e-9);  // <= 0: the natural length
}

static void cuesInOrder() {
  const DeathPlan p = planDeath(input(DeathKind::OldAge, 1, 5, false), defaultDeathTuning());
  const std::vector<Cue> all = cuesBetween(p, -1, p.duration);
  CHECK(all.size() == 4);
  CHECK(all[0].id == "death.settle" && all[0].arg == int(DeathKind::OldAge));
  CHECK(all[1].id == "death.music_stop" && all[1].time == 0);
  CHECK(all[2].id == "death.silence" && all[2].arg == 2000);
  CHECK(all[3].id == "death.release" && all[3].time == p.beats[2].start);
  CHECK(cuesBetween(p, 0, p.duration).size() == 2);  // t0 = 0 excludes the cues at 0
}

static void valuesInRange() {
  forEveryInput([](const DeathInput& in) {
    const DeathPlan p = planDeath(in, defaultDeathTuning());
    for (double t = 0; t <= p.duration + 1e-9; t += 1.0 / 30) {
      const DeathFrame f = sampleDeath(p, t);
      CHECK(f.beatAlpha >= 0 && f.beatAlpha <= 1);
      CHECK(f.saturation >= 0 && f.saturation <= 1);
      CHECK(f.vignette >= 0 && f.vignette <= 1);
      CHECK(f.fade >= 0 && f.fade < 1);
      CHECK(f.letterbox >= 0 && f.letterbox <= 1);
      CHECK(f.worldTimeScale > 0 && f.worldTimeScale <= 1);
      CHECK(f.camera.fovDeg > 0 && f.camera.fstop > 0);
      CHECK(std::fabs(f.camera.focusCm - dist(f.camera.position, f.camera.target)) < 1e-6);
    }
  });
}

static void cameraContinuousExceptCuts() {
  const double dt = 1.0 / 60;
  forEveryInput([dt](const DeathInput& in) {
    const DeathPlan p = planDeath(in, defaultDeathTuning());
    // Frame 0 continues the gameplay camera unless the plan declares a cut at 0.
    bool cutAt0 = false;
    for (double c : p.cuts) cutAt0 = cutAt0 || c == 0;
    if (!cutAt0) CHECK(dist(sampleDeath(p, 0).camera.position, in.startPose.position) < 1e-6);
    for (double c : p.cuts) CHECK(sampleDeath(p, c).fade > 0.5);  // every cut is under a dip
    CameraPose prev = sampleDeath(p, 0).camera;
    for (double t = dt; t <= p.duration + 1e-9; t += dt) {
      const CameraPose c = sampleDeath(p, t).camera;
      bool cut = false;
      for (double k : p.cuts) cut = cut || (k > t - dt && k <= t);
      if (!cut) {
        // The longest gentle move (a far gameplay camera, a short scene) stays under ~150 m/s.
        CHECK(dist(prev.position, c.position) < 15000 * dt);
        CHECK(dist(prev.target, c.target) < 15000 * dt);
      }
      prev = c;
    }
    if (in.reduceMotion) {
      // Nothing moves between cuts.
      CHECK(dist(sampleDeath(p, p.duration).camera.position, sampleDeath(p, p.cuts.back() + 1e-6).camera.position) < 1e-9);
    }
  });
}

static void endsStillAndNotBlack() {
  forEveryInput([](const DeathInput& in) {
    const DeathTuning tu = defaultDeathTuning();
    const DeathPlan p = planDeath(in, tu);
    const DeathFrame end = sampleDeath(p, p.duration);
    const DeathFrame before = sampleDeath(p, p.duration - 0.1);
    CHECK(dist(end.camera.position, before.camera.position) < 1.0);
    CHECK(dist(end.camera.target, before.camera.target) < 1.0);
    CHECK(end.fade == 0);
    CHECK(end.saturation < 0.5 && end.saturation > 0);
    CHECK(std::fabs(end.worldTimeScale - tu.slowTimeScale) < 1e-9);
    CHECK(std::fabs(before.saturation - end.saturation) < 1e-9);
  });
}

// --- taste ------------------------------------------------------------------------

static void suicideNeverFramesTheBody() {
  int home = 0, sky = 0;
  forEveryInput([&](const DeathInput& base) {
    if (base.kind != DeathKind::Suicide) return;
    const DeathPlan p = planDeath(base, defaultDeathTuning());
    home += p.shot == DeathShot::Home;
    sky += p.shot == DeathShot::Sky;
    CHECK(p.shot == DeathShot::Home || p.shot == DeathShot::Sky);
    for (double t = 0; t <= p.duration + 1e-9; t += 1.0 / 60) {
      const CameraPose c = sampleDeath(p, t).camera;  // from the very first frame
      CHECK(dist(c.target, base.bodyPlace) > 1200);    // > 12 m
      CHECK(dist(c.position, base.bodyPlace) > 1200);
      CHECK(cosToBody(c, base.bodyPlace) < 0.6);         // outside a 50 degree frame with margin
    }
  });
  CHECK(home > 0 && sky > 0);
}

static void violentDeathsStayWide() {
  forEveryInput([](const DeathInput& in) {
    if (in.kind != DeathKind::Accident && in.kind != DeathKind::Killed) return;
    const DeathPlan p = planDeath(in, defaultDeathTuning());
    CHECK(p.shot == DeathShot::Wide);
    for (double t = 0; t <= p.duration + 1e-9; t += 1.0 / 60) CHECK(dist(sampleDeath(p, t).camera.position, in.bodyPlace) > 2000);  // > 20 m
    // Colour drains by the end of Settle.
    CHECK(std::fabs(sampleDeath(p, p.beats[0].end).saturation - p.saturationEnd) < 1e-12);
  });
}

static void gentleDeathsEaseUpAndAway() {
  DeathInput in = input(DeathKind::OldAge, 1, 5, false);
  const DeathPlan p = planDeath(in, defaultDeathTuning());
  const DeathFrame s = sampleDeath(p, p.beats[0].end), e = sampleDeath(p, p.duration);
  CHECK(e.camera.position.z > s.camera.position.z);
  CHECK(dist(e.camera.position, in.bodyPlace) > dist(s.camera.position, in.bodyPlace));
  // Kin nearby pull the frame toward them.
  DeathInput withKin = input(DeathKind::Illness, 2, 5, false), alone = withKin;
  alone.people.clear();
  const Vec3 kin = withKin.people[0].place;
  CHECK(dist(sampleDeath(planDeath(withKin, defaultDeathTuning()), 5).camera.target, kin) <
        dist(sampleDeath(planDeath(alone, defaultDeathTuning()), 5).camera.target, kin));
}

static void childbirthFavoursTheNewborn() {
  DeathInput in = input(DeathKind::Childbirth, 1, 5, false);
  in.newbornPlace = {in.bodyPlace.x + 600, in.bodyPlace.y, in.bodyPlace.z};
  const DeathPlan p = planDeath(in, defaultDeathTuning());
  CHECK(p.shot == DeathShot::Newborn);
  const CameraPose c = sampleDeath(p, p.duration).camera;
  CHECK(dist(c.target, in.newbornPlace) < dist(c.target, in.bodyPlace));
  in.hasNewborn = false;
  CHECK(planDeath(in, defaultDeathTuning()).shot == DeathShot::Gentle);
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
  for (DeathKind k : kKinds)
    for (int v = 0; v < 4; ++v) {
      const DeathInput in = input(k, v, 5, v == 3);
      const DeathPlan p = planDeath(in, defaultDeathTuning());
      const DeathPlan q = planDeath(in, defaultDeathTuning());
      for (double t = 0; t <= p.duration; t += 0.25) {
        const DeathFrame a = sampleDeath(p, t), b = sampleDeath(q, t);
        CHECK(std::memcmp(&a.camera, &b.camera, sizeof a.camera) == 0);
        for (double x : {a.camera.position.x, a.camera.position.y, a.camera.position.z, a.camera.target.x,
                         a.camera.target.y, a.camera.target.z, a.camera.fovDeg, a.camera.fstop, a.saturation,
                         a.vignette, a.fade, a.worldTimeScale, a.letterbox, a.beatAlpha})
          h = fnv(h, x);
      }
    }
  std::printf("death frame hash %016llx\n", (unsigned long long)h);
  // GCC = Clang. MSVC must print the same. A deliberate change to the plan or the
  // default tuning moves it: update it in the same commit.
  CHECK(h == 0x7b6905cd4dbe68e0ull);
}

int main(int argc, char** argv) {
  if (argc > 1 && !std::strcmp(argv[1], "--dump-tuning")) {
    std::fputs(deathTuningToJson(defaultDeathTuning()).c_str(), stdout);
    return 0;
  }
  const char* filter = argc > 1 ? argv[1] : nullptr;
  struct T { const char* name; void (*fn)(); };
  const T tests[] = {
      {"tuningFileMatchesDefaults", tuningFileMatchesDefaults},
      {"tuningRoundTrips", tuningRoundTrips},
      {"tuningRejectsBadFiles", tuningRejectsBadFiles},
      {"fitsTheTimeAvailable", fitsTheTimeAvailable},
      {"cuesInOrder", cuesInOrder},
      {"valuesInRange", valuesInRange},
      {"cameraContinuousExceptCuts", cameraContinuousExceptCuts},
      {"endsStillAndNotBlack", endsStillAndNotBlack},
      {"suicideNeverFramesTheBody", suicideNeverFramesTheBody},
      {"violentDeathsStayWide", violentDeathsStayWide},
      {"gentleDeathsEaseUpAndAway", gentleDeathsEaseUpAndAway},
      {"childbirthFavoursTheNewborn", childbirthFavoursTheNewborn},
      {"sameInputSameFrames", sameInputSameFrames},
  };
  for (const T& t : tests) {
    if (filter && !std::strstr(t.name, filter)) continue;
    t.fn();
  }
  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
