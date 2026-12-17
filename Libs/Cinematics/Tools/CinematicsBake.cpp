// Sequencer bake (CIN-05). IT'S HISTORY - a game by Apoth/TP.
//
// Samples every canonical scene at 30 fps and writes one JSON file per scene,
// for SourceArt/Cinematics/Editor/ith_cine_sequences.py to turn into Level
// Sequences (look-dev and proof shots; the runtime still plays the live plans).
//
//   its_history_cinematics_bake --out DIR   write DIR/<Scene>.json for every scene
//   its_history_cinematics_bake --list      print the scene names
//
// Uses the library's public headers only. The canonical inputs below are fixed
// copies of the test layouts (Libs/Cinematics/Tests), so the bake is stable.
// Output is deterministic: fixed %.3f formatting, scenes in a fixed order.
#include "ItsHistoryCinematics/Birth.h"
#include "ItsHistoryCinematics/Death.h"
#include "ItsHistoryCinematics/Milestone.h"
#include "ItsHistoryCinematics/TimeSkip.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace ihcine;

namespace {

const int kFps = 30;
const double kRadToDeg = 57.29577951308232;

// One sampled frame, already in Sequencer terms.
struct BakeFrame {
  double t = 0;
  CameraPose cam;
  double fade = 0, letterbox = 0, echo = 0;
};

struct Scene {
  std::string name;
  std::string kind;      // timeskip, death, birth, milestone
  double duration = 0;
  bool hasFade = false, hasLetterbox = false, hasEcho = false;
  std::vector<BakeFrame> frames;
  std::vector<double> cuts;
  std::vector<Cue> cues;
};

double dist(const Vec3& a, const Vec3& b) {
  return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

// Frame i at i/fps, the last frame exactly at duration.
int frameCount(double duration) {
  return int(std::ceil(duration * kFps - 1e-9)) + 1;
}
double frameTime(int i, double duration) {
  const double t = double(i) / kFps;
  return t > duration ? duration : t;
}

// --- canonical inputs (copied from the tests) -------------------------------------

SkipInput skipInput(int gap, SkipKind kind) {  // CinematicsTests.cpp sampleInput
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

DeathInput deathInput(DeathKind kind) {  // DeathTests.cpp input(kind, 1, 5, false), with people present
  DeathInput in;
  in.kind = kind;
  in.personId = 20;
  in.ageYears = kind == DeathKind::OldAge ? 82 : 41;
  in.bodyPlace = {500, -50, 0};
  in.startPose.position = {in.bodyPlace.x + 900, in.bodyPlace.y - 1250, in.bodyPlace.z + 350};
  in.startPose.target = {in.bodyPlace.x, in.bodyPlace.y, in.bodyPlace.z + 90};
  in.startPose.fovDeg = 60;
  in.startPose.fstop = 4;
  in.startPose.focusCm = dist(in.startPose.position, in.startPose.target);
  in.people.push_back(DeathPerson{{in.bodyPlace.x + 180, in.bodyPlace.y + 60, in.bodyPlace.z}, true});
  in.people.push_back(DeathPerson{{in.bodyPlace.x - 900, in.bodyPlace.y + 300, in.bodyPlace.z}, false});
  in.hasNewborn = kind == DeathKind::Childbirth;
  in.newbornPlace = {in.bodyPlace.x + 150, in.bodyPlace.y - 220, in.bodyPlace.z + 40};
  in.hasHomeDoor = kind == DeathKind::Suicide;
  in.homeDoor = {in.bodyPlace.x - 4000, in.bodyPlace.y + 1200, in.bodyPlace.z};  // 40 m: far enough for the Home shot
  in.night = 0.25;
  in.secondsAvailable = 5;  // UE's DyingSeconds
  return in;
}

BirthInput birthInput(bool loop) {  // BirthTests.cpp sampleInput
  BirthInput in;
  in.homeDoor = {-2600, 3100, 0};
  in.newbornPlace = {-2150, 3420, 0};
  in.startPose.position = {-2600 + 636, 3100 - 636, 420};
  in.startPose.target = {-2600, 3100, 100};
  in.startPose.fovDeg = 40;
  in.startPose.fstop = 4;
  in.startPose.focusCm = 1000;
  in.family.push_back({{-2000, 3500, 0}, FamilyRole::Father, false});
  in.family.push_back({{-2050, 3300, 0}, FamilyRole::Sibling, true});
  in.family.push_back({{-2250, 3550, 0}, FamilyRole::Mother, false});
  in.family.push_back({{-1900, 3400, 0}, FamilyRole::Other, true});
  in.family.push_back({{-2300, 3250, 0}, FamilyRole::Sibling, false});
  in.loop = loop;
  in.personId = 4711;
  return in;
}

MilestoneInput milestoneInput(const std::string& id) {  // MilestoneTests.cpp layouts(id)[0]
  MilestoneInput in;
  in.id = id;
  in.personId = 17;
  in.subjectPlace = {-3000, -800, 0};
  in.hasOther = true;
  in.otherPlace = {in.subjectPlace.x + 150, in.subjectPlace.y + 40, in.subjectPlace.z};
  in.hasPlaceDoor = true;
  in.placeDoor = {in.subjectPlace.x - 1500, in.subjectPlace.y + 2200, in.subjectPlace.z};
  in.startPose.position = {in.subjectPlace.x - 500, in.subjectPlace.y - 600, in.subjectPlace.z + 380};
  in.startPose.target = {in.subjectPlace.x, in.subjectPlace.y, in.subjectPlace.z + 120};
  in.startPose.fovDeg = 60;
  in.startPose.fstop = 4;
  return in;
}

// --- scenes ----------------------------------------------------------------------

Scene bakeSkip(const char* name, int gap, SkipKind kind) {
  const SkipPlan p = planTimeSkip(skipInput(gap, kind), defaultSkipTuning());
  Scene s;
  s.name = name;
  s.kind = "timeskip";
  s.duration = p.duration;
  s.hasFade = s.hasEcho = true;
  for (int i = 0, n = frameCount(p.duration); i < n; ++i) {
    const SkipFrame f = sampleTimeSkip(p, frameTime(i, p.duration));
    BakeFrame b;
    b.t = f.time;
    b.cam = f.camera;
    b.fade = f.fade;
    b.echo = f.echo;
    s.frames.push_back(b);
  }
  s.cues = p.cues;
  return s;
}

Scene bakeDeath(const char* name, DeathKind kind) {
  const DeathPlan p = planDeath(deathInput(kind), defaultDeathTuning());
  Scene s;
  s.name = name;
  s.kind = "death";
  s.duration = p.duration;
  s.hasFade = s.hasLetterbox = true;
  for (int i = 0, n = frameCount(p.duration); i < n; ++i) {
    const DeathFrame f = sampleDeath(p, frameTime(i, p.duration));
    BakeFrame b;
    b.t = f.time;
    b.cam = f.camera;
    b.fade = f.fade;
    b.letterbox = f.letterbox;
    s.frames.push_back(b);
  }
  s.cuts = p.cuts;
  s.cues = p.cues;
  return s;
}

Scene bakeBirth(const char* name, bool loop) {
  const BirthPlan p = planBirth(birthInput(loop), defaultBirthTuning());
  Scene s;
  s.name = name;
  s.kind = "birth";
  s.duration = p.duration;
  s.hasFade = s.hasLetterbox = s.hasEcho = true;
  for (int i = 0, n = frameCount(p.duration); i < n; ++i) {
    const BirthFrame f = sampleBirth(p, frameTime(i, p.duration));
    BakeFrame b;
    b.t = f.time;
    b.cam = f.camera;
    b.fade = f.fade;
    b.letterbox = f.letterbox;
    b.echo = f.echo;
    s.frames.push_back(b);
  }
  s.cuts = p.cuts;
  s.cues = p.cues;
  return s;
}

Scene bakeMilestone(const MilestoneTuning& t, const std::string& id) {
  const MilestonePlan p = planMilestone(milestoneInput(id), t);
  Scene s;
  s.name = "Milestone_" + id;
  s.kind = "milestone";
  s.duration = p.duration;
  s.hasLetterbox = s.hasEcho = true;
  for (int i = 0, n = frameCount(p.duration); i < n; ++i) {
    const MilestoneFrame f = sampleMilestone(p, frameTime(i, p.duration));
    BakeFrame b;
    b.t = f.time;
    b.cam = f.camera;
    b.letterbox = f.letterbox;
    b.echo = f.echo;
    s.frames.push_back(b);
  }
  s.cues = p.cues;
  return s;
}

std::vector<Scene> allScenes() {
  std::vector<Scene> v;
  v.push_back(bakeSkip("TimeSkip_Gap34", 34, SkipKind::Gap));
  v.push_back(bakeSkip("TimeSkip_Loop", 0, SkipKind::Loop));
  v.push_back(bakeSkip("TimeSkip_RunEnd", 34, SkipKind::RunEnd));
  v.push_back(bakeDeath("Death_Illness", DeathKind::Illness));
  v.push_back(bakeDeath("Death_OldAge", DeathKind::OldAge));
  v.push_back(bakeDeath("Death_Childbirth", DeathKind::Childbirth));
  v.push_back(bakeDeath("Death_Accident", DeathKind::Accident));
  v.push_back(bakeDeath("Death_Killed", DeathKind::Killed));
  v.push_back(bakeDeath("Death_Suicide", DeathKind::Suicide));
  v.push_back(bakeBirth("Birth_Full", false));
  v.push_back(bakeBirth("Birth_Loop", true));
  const MilestoneTuning mt = defaultMilestoneTuning();
  for (const MilestoneRecipe& r : mt.recipes) v.push_back(bakeMilestone(mt, r.id));
  return v;
}

// --- JSON ------------------------------------------------------------------------

// %.3f, with tiny negatives printed as 0.000 (never "-0.000").
void num(std::string& out, double v) {
  if (std::fabs(v) < 0.0005) v = 0;
  char buf[64];
  std::snprintf(buf, sizeof buf, "%.3f", v);
  out += buf;
}

void str(std::string& out, const std::string& s) {
  out += '"';
  for (char c : s) {
    if (c == '"' || c == '\\') out += '\\';
    out += c;
  }
  out += '"';
}

std::string toJson(const Scene& s) {
  std::string o = "{\n  \"scene\": ";
  str(o, s.name);
  o += ",\n  \"kind\": ";
  str(o, s.kind);
  o += ",\n  \"fps\": " + std::to_string(kFps) + ",\n  \"duration\": ";
  num(o, s.duration);
  o += ",\n  \"frameCount\": " + std::to_string(s.frames.size());
  o += ",\n  \"columns\": [\"t\", \"x\", \"y\", \"z\", \"pitch\", \"yaw\", \"roll\", \"fov\", \"fstop\", \"focusCm\"";
  if (s.hasFade) o += ", \"fade\"";
  if (s.hasLetterbox) o += ", \"letterbox\"";
  if (s.hasEcho) o += ", \"echo\"";
  o += "],\n  \"frames\": [";
  for (size_t i = 0; i < s.frames.size(); ++i) {
    const BakeFrame& f = s.frames[i];
    const Vec3& p = f.cam.position;
    const double dx = f.cam.target.x - p.x, dy = f.cam.target.y - p.y, dz = f.cam.target.z - p.z;
    // Unreal: X forward, Z up; yaw about Z from +X, pitch up positive, no roll.
    const double yaw = std::atan2(dy, dx) * kRadToDeg;
    const double pitch = std::atan2(dz, std::sqrt(dx * dx + dy * dy)) * kRadToDeg;
    const double row[] = {f.t, p.x, p.y, p.z, pitch, yaw, 0.0, f.cam.fovDeg, f.cam.fstop, f.cam.focusCm};
    o += i ? ",\n    [" : "\n    [";
    for (size_t k = 0; k < sizeof row / sizeof row[0]; ++k) {
      if (k) o += ", ";
      num(o, row[k]);
    }
    if (s.hasFade) { o += ", "; num(o, f.fade); }
    if (s.hasLetterbox) { o += ", "; num(o, f.letterbox); }
    if (s.hasEcho) { o += ", "; num(o, f.echo); }
    o += "]";
  }
  o += "\n  ],\n  \"cuts\": [";
  for (size_t i = 0; i < s.cuts.size(); ++i) {
    if (i) o += ", ";
    num(o, s.cuts[i]);
  }
  o += "],\n  \"cues\": [";
  for (size_t i = 0; i < s.cues.size(); ++i) {
    o += i ? ",\n    {\"time\": " : "\n    {\"time\": ";
    num(o, s.cues[i].time);
    o += ", \"id\": ";
    str(o, s.cues[i].id);
    o += ", \"arg\": " + std::to_string(s.cues[i].arg) + "}";
  }
  o += s.cues.empty() ? "]\n}\n" : "\n  ]\n}\n";
  return o;
}

}  // namespace

int main(int argc, char** argv) {
  const char* out = nullptr;
  bool list = false;
  for (int i = 1; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--out") && i + 1 < argc) {
      out = argv[++i];
    } else if (!std::strcmp(argv[i], "--list")) {
      list = true;
    } else {
      std::fprintf(stderr, "usage: its_history_cinematics_bake --out DIR | --list\n");
      return 1;
    }
  }
  if (!out && !list) {
    std::fprintf(stderr, "usage: its_history_cinematics_bake --out DIR | --list\n");
    return 1;
  }
  const std::vector<Scene> scenes = allScenes();
  if (list) {
    for (const Scene& s : scenes) std::printf("%s %.3f s %zu frames\n", s.name.c_str(), s.duration, s.frames.size());
    if (!out) return 0;
  }
  int written = 0;
  for (const Scene& s : scenes) {
    const std::string path = std::string(out) + "/" + s.name + ".json";
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) {
      std::fprintf(stderr, "can't write %s\n", path.c_str());
      return 1;
    }
    const std::string text = toJson(s);
    const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    if (std::fclose(f) != 0 || !ok) {
      std::fprintf(stderr, "can't write %s\n", path.c_str());
      return 1;
    }
    ++written;
  }
  std::printf("baked %d scenes into %s\n", written, out);
  return 0;
}
