// IT'S HISTORY - a game by Apoth/TP. Cinematics studio (CIN-03): the birth and first-look plan.
#include "ItsHistoryCinematics/Birth.h"
#include "TuningJson.h"

#include <algorithm>
#include <cmath>

namespace ihcine {

namespace {

double clamp01(double x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
double smooth(double x) {
  x = clamp01(x);
  return x * x * (3 - 2 * x);
}
// Exact at both ends: lerp(a, b, 0) == a and lerp(a, b, 1) == b bit for bit.
double lerp(double a, double b, double t) { return a * (1 - t) + b * t; }
Vec3 lerpV(const Vec3& a, const Vec3& b, double t) { return {lerp(a.x, b.x, t), lerp(a.y, b.y, t), lerp(a.z, b.z, t)}; }
Vec3 add(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 sub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 scale(const Vec3& a, double s) { return {a.x * s, a.y * s, a.z * s}; }
Vec3 up(double z) { return {0, 0, z}; }
double dist(const Vec3& a, const Vec3& b) {
  const double dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
  return std::sqrt(dx * dx + dy * dy + dz * dz);
}
// Unit vector from `from` to `to`; zero when they coincide.
Vec3 unit(const Vec3& from, const Vec3& to) {
  const double len = dist(from, to);
  if (len < 1e-6) return {0, 0, 0};
  return scale(sub(to, from), 1.0 / len);
}
Vec3 dirXY(const Vec3& from, const Vec3& to, const Vec3& fallback) {
  const double dx = to.x - from.x, dy = to.y - from.y;
  const double len = std::sqrt(dx * dx + dy * dy);
  if (len < 1.0) return fallback;
  return {dx / len, dy / len, 0};
}
Vec3 normXY(const Vec3& v) {
  const double len = std::sqrt(v.x * v.x + v.y * v.y);
  if (len <= 0) return {0, -1, 0};
  return {v.x / len, v.y / len, 0};
}
// Counter-clockwise rotation of a ground-plane unit vector by `deg` (>= 0),
// trig-free: whole degrees by a fixed one-degree rotation, the rest by nlerp
// (the same trick as the time-skip).
Vec3 rotateXY(Vec3 v, double deg) {
  static const double c1 = 0.99984769515639123916;  // cos 1 degree
  static const double s1 = 0.01745240643728351282;  // sin 1 degree
  if (!(deg > 0)) return v;
  if (deg > 720) deg = 720;
  const int whole = int(deg);
  for (int i = 0; i < whole; ++i) v = {v.x * c1 - v.y * s1, v.x * s1 + v.y * c1, 0};
  const double frac = deg - whole;
  if (frac > 0) {
    const Vec3 next = {v.x * c1 - v.y * s1, v.x * s1 + v.y * c1, 0};
    v = normXY(lerpV(v, next, frac));
  }
  return v;
}
Vec3 rotateSigned(const Vec3& v, double deg) { return deg >= 0 ? rotateXY(v, deg) : rotateXY(v, 360 + deg); }

CameraPose pose(const Vec3& position, const Vec3& target, double fov, double fstop) {
  CameraPose p;
  p.position = position;
  p.target = target;
  p.fovDeg = fov;
  p.fstop = fstop;
  p.focusCm = dist(position, target);
  return p;
}
CameraPose normalized(CameraPose p) {
  p.focusCm = dist(p.position, p.target);
  return p;
}
CameraPose lerpPose(const CameraPose& a, const CameraPose& b, double tPos, double tTarget) {
  CameraPose p;
  p.position = lerpV(a.position, b.position, tPos);
  p.target = lerpV(a.target, b.target, tTarget);
  p.fovDeg = lerp(a.fovDeg, b.fovDeg, tPos);
  p.fstop = lerp(a.fstop, b.fstop, tPos);
  p.focusCm = dist(p.position, p.target);
  return p;
}

uint64_t splitmix(uint64_t x) {
  x += 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}

// The newborn's view drifting a little towards the family (u 0..1).
CameraPose firstLookPose(const BirthPlan& p, double u) {
  const BirthTuning& t = p.tuning;
  const double k = p.reduceMotion ? 0 : smooth(u);
  const Vec3 fwd = unit(p.eye, p.lookAt);
  const Vec3 flat = dirXY(p.eye, p.lookAt, Vec3{0, 1, 0});
  const Vec3 side = {-flat.y * double(p.swaySide), flat.x * double(p.swaySide), 0};
  const Vec3 pos = add(p.eye, add(scale(fwd, t.firstLookPushCm * k), scale(side, t.swayCm * k)));
  return pose(pos, p.lookAt, t.fovFirstLook, t.fstopNewborn);
}

// Face k held, pushing in a little (u 0..1).
CameraPose facePose(const BirthPlan& p, size_t k, double u) {
  const BirthTuning& t = p.tuning;
  const double s = p.reduceMotion ? 0 : smooth(u);
  const Vec3 base = firstLookPose(p, 1).position;
  const Vec3 target = p.faceTargets[k];
  return pose(add(base, scale(unit(base, target), t.facePushCm * s)), target, t.fovFace, t.fstopNewborn);
}

CameraPose handoffFrom(const BirthPlan& p) {
  return p.faces.empty() ? firstLookPose(p, 1) : facePose(p, p.faces.size() - 1, 1);
}

const BirthSegment* segmentAt(const BirthPlan& p, double t) {
  for (const BirthSegment& s : p.beats)
    if (t < s.end) return &s;
  return p.beats.empty() ? nullptr : &p.beats.back();
}

}  // namespace

const char* birthBeatName(BirthBeat b) {
  switch (b) {
    case BirthBeat::Approach: return "approach";
    case BirthBeat::FirstLook: return "first_look";
    case BirthBeat::Faces: return "faces";
    case BirthBeat::Handoff: return "handoff";
    case BirthBeat::Done: return "done";
  }
  return "done";
}

BirthTuning defaultBirthTuning() { return BirthTuning(); }

double birthPersonHash(int64_t personId) {
  return double(splitmix(uint64_t(personId)) >> 11) * (1.0 / 9007199254740992.0);
}

double birthNominalSeconds(const BirthTuning& t, bool loop, int faces) {
  const double s = loop ? t.loopTimeScale : 1.0;
  return s * (t.approachSeconds + t.firstLookSeconds + double(std::max(0, faces)) * t.faceSeconds + t.handoffSeconds);
}

std::vector<int> birthFaceOrder(const std::vector<BirthFamilyMember>& family) {
  std::vector<int> order;
  for (size_t i = 0; i < family.size(); ++i) order.push_back(int(i));
  auto rank = [&family](int i) {
    const BirthFamilyMember& m = family[size_t(i)];
    if (m.role == FamilyRole::Mother) return 0;
    return m.pastLife ? 1 : 2;
  };
  std::stable_sort(order.begin(), order.end(), [&rank](int a, int b) {
    const int ra = rank(a), rb = rank(b);
    if (ra != rb) return ra < rb;
    return a < b;
  });
  return order;
}

CameraPose deriveGameplayPose(const BirthInput& in, const BirthTuning& t) {
  const Vec3 fallback = dirXY(in.newbornPlace, in.homeDoor, Vec3{0, -1, 0});
  Vec3 back = dirXY(in.newbornPlace, in.startPose.position, fallback);
  back = rotateSigned(back, (birthPersonHash(in.personId) * 2 - 1) * t.gameplayYawVarietyDeg);
  const Vec3 cs = rotateXY(Vec3{1, 0, 0}, std::min(std::max(t.gameplayPitchDeg, 0.0), 89.0));  // (cos, sin) of the pitch
  const Vec3 target = add(in.newbornPlace, up(t.gameplayTargetHeightCm));
  const Vec3 position = add(add(target, scale(back, t.gameplayBoomCm * cs.x)), up(t.gameplayBoomCm * cs.y));
  return pose(position, target, t.gameplayFovDeg, t.gameplayFstop);
}

BirthPlan planBirth(const BirthInput& in, const BirthTuning& t) {
  BirthPlan p;
  p.tuning = t;
  p.loop = in.loop;
  p.reduceMotion = in.reduceMotion;
  p.familySize = in.family.size();
  for (const BirthFamilyMember& m : in.family) p.pastLife.push_back(m.pastLife ? 1 : 0);
  p.swaySide = (splitmix(uint64_t(in.personId) ^ 0x5157A7E5ull) & 1) ? 1 : -1;
  if (in.pastLifeHome) p.echoAccent = std::max(p.echoAccent, t.echoHome);
  if (in.yourBlood) p.echoAccent = std::max(p.echoAccent, t.echoBlood);
  if (in.loop) p.echoAccent = std::max(p.echoAccent, t.echoLoop);
  p.echoAccent = clamp01(p.echoAccent);

  // Anchors.
  p.startPose = normalized(in.startPose);
  p.approachEnd = p.startPose;
  if (!in.reduceMotion) {
    p.approachEnd.position = lerpV(p.startPose.position, p.startPose.target, clamp01(t.approachPush));
    p.approachEnd.fovDeg = t.fovApproachEnd;
    p.approachEnd = normalized(p.approachEnd);
  }
  p.gameplayPose = normalized(in.hasGameplayPose ? in.gameplayPose : deriveGameplayPose(in, t));
  p.eye = add(in.newbornPlace, up(t.eyeHeightCm));

  // Who gets framed, and how long everything lasts.
  const std::vector<int> order = birthFaceOrder(in.family);
  int nFaces = std::min(int(order.size()), std::max(0, in.loop ? t.loopMaxFaces : t.maxFaces));
  const double s = in.loop ? t.loopTimeScale : 1.0;
  double k = 1;
  if (in.secondsAvailable > 0) {
    while (nFaces > 0) {
      const double nominal = birthNominalSeconds(t, in.loop, nFaces);
      if (nominal <= in.secondsAvailable) break;
      if (in.secondsAvailable / nominal * s * t.faceSeconds >= t.minFaceSeconds) break;
      --nFaces;
    }
    const double nominal = birthNominalSeconds(t, in.loop, nFaces);
    if (nominal > 0) k = std::min(in.secondsAvailable / nominal, std::max(1.0, t.maxStretch));
  }
  const double m = s * k;

  for (int i = 0; i < nFaces; ++i) {
    BirthFace f;
    f.member = order[size_t(i)];
    f.pastLife = in.family[size_t(f.member)].pastLife;
    p.faces.push_back(f);
    p.faceTargets.push_back(add(in.family[size_t(f.member)].place, up(t.faceHeightCm)));
  }
  // FirstLook looks at the middle of whoever gets framed (everyone if nobody
  // does); with no family, on into the house.
  {
    std::vector<Vec3> pts = p.faceTargets;
    if (pts.empty())
      for (const BirthFamilyMember& f : in.family) pts.push_back(add(f.place, up(t.faceHeightCm)));
    if (!pts.empty()) {
      Vec3 c;
      for (const Vec3& v : pts) c = add(c, v);
      p.lookAt = scale(c, 1.0 / double(pts.size()));
    } else {
      const Vec3 fallback = dirXY(p.startPose.position, p.startPose.target, Vec3{0, 1, 0});
      p.lookAt = add(p.eye, scale(dirXY(p.startPose.position, p.eye, fallback), t.emptyLookCm));
    }
  }

  double now = 0;
  auto addBeat = [&p, &now](BirthBeat b, double seconds) {
    const double len = std::max(0.0, seconds);
    p.beats.push_back(BirthSegment{b, now, now + len});
    now += len;
  };
  auto addCue = [&p](double time, const char* id, int arg) { p.cues.push_back(Cue{time, id, arg}); };

  addCue(0, "birth.motif", in.loop ? 1 : 0);
  addBeat(BirthBeat::Approach, m * t.approachSeconds);
  const double firstLookStart = now;
  p.cuts.push_back(firstLookStart);
  addCue(now, "birth.breath", 0);
  if (p.echoAccent > 0) addCue(now, "birth.echo", -1);
  addBeat(BirthBeat::FirstLook, m * t.firstLookSeconds);
  if (!p.faces.empty()) {
    const double faceLen = std::max(0.0, m * t.faceSeconds);
    for (BirthFace& f : p.faces) {
      f.start = now;
      f.end = now + faceLen;
      now = f.end;
      if (in.reduceMotion) p.cuts.push_back(f.start);
      addCue(f.start, "birth.face", f.member);
      if (f.pastLife) addCue(f.start, "birth.echo", f.member);
    }
    p.beats.push_back(BirthSegment{BirthBeat::Faces, p.faces.front().start, now});
  }
  addCue(now, "birth.handoff", 0);
  const double handoffStart = now;
  addBeat(BirthBeat::Handoff, m * t.handoffSeconds);
  if (in.reduceMotion) p.cuts.push_back(0.5 * (handoffStart + now));
  p.duration = now;

  if (in.reduceMotion) {
    double shortest = 1e30;
    for (const BirthSegment& b : p.beats) shortest = std::min(shortest, b.end - b.start);
    for (const BirthFace& f : p.faces) shortest = std::min(shortest, f.end - f.start);
    p.dipHalfSeconds = std::max(0.0, std::min(0.5 * t.dipSeconds, 0.25 * shortest));
  }
  std::stable_sort(p.cues.begin(), p.cues.end(), [](const Cue& a, const Cue& b) { return a.time < b.time; });
  return p;
}

std::vector<Cue> cuesBetween(const BirthPlan& plan, double t0, double t1) {
  std::vector<Cue> out;
  for (const Cue& c : plan.cues)
    if ((c.time > t0 || (t0 < 0 && c.time >= 0)) && c.time <= t1) out.push_back(c);
  return out;
}

BirthFrame sampleBirth(const BirthPlan& p, double t) {
  const BirthTuning& tu = p.tuning;
  BirthFrame f;
  f.echoHighlight.assign(p.familySize, 0.0);
  t = t == t ? std::min(std::max(t, 0.0), p.duration) : 0.0;
  f.time = t;
  f.sequenceAlpha = p.duration > 0 ? t / p.duration : 1;
  const BirthSegment* seg = segmentAt(p, t);
  if (!seg || t >= p.duration) {
    f.beat = BirthBeat::Done;
    f.beatAlpha = 1;
    f.camera = p.gameplayPose;
    return f;
  }
  f.beat = seg->beat;
  const double len = seg->end - seg->start;
  const double a = len > 0 ? clamp01((t - seg->start) / len) : 1;
  f.beatAlpha = a;
  const bool rm = p.reduceMotion;

  switch (seg->beat) {
    case BirthBeat::Approach: {
      const double share = std::max(1e-9, clamp01(tu.approachBlurShare));
      const double soft = smooth((a - (1 - share)) / share);
      f.camera = rm ? p.startPose : lerpPose(p.startPose, p.approachEnd, smooth(a), smooth(a));
      f.blur = rm ? 0 : soft;
      f.exposureLift = rm ? 0 : tu.exposurePeakEv * soft;
      f.vignette = tu.vignettePeak * soft;
      f.letterbox = tu.letterboxInShare > 0 ? smooth(a / tu.letterboxInShare) : 1;
      break;
    }
    case BirthBeat::FirstLook: {
      const double open = tu.firstLookFocusShare > 0 ? smooth(a / tu.firstLookFocusShare) : 1;
      f.camera = firstLookPose(p, a);
      f.blur = rm ? 0 : 1 - open;
      f.exposureLift = rm ? 0 : tu.exposurePeakEv * (1 - open);
      f.vignette = lerp(tu.vignettePeak, tu.vignetteFaces, smooth(a));
      f.letterbox = 1;
      f.echo = p.echoAccent * smooth(a);
      break;
    }
    case BirthBeat::Faces: {
      size_t k = 0;
      while (k + 1 < p.faces.size() && t >= p.faces[k].end) ++k;
      const BirthFace& face = p.faces[k];
      const double fl = face.end - face.start;
      const double fa = fl > 0 ? clamp01((t - face.start) / fl) : 1;
      const double pan = clamp01(tu.panShare);
      if (rm) {
        f.camera = facePose(p, k, 0);
      } else if (fa < pan) {
        const CameraPose from = k == 0 ? firstLookPose(p, 1) : facePose(p, k - 1, 1);
        f.camera = lerpPose(from, facePose(p, k, 0), smooth(fa / pan), smooth(fa / pan));
      } else {
        f.camera = facePose(p, k, pan < 1 ? (fa - pan) / (1 - pan) : 1);
      }
      f.face = face.member;
      f.vignette = tu.vignetteFaces;
      f.letterbox = 1;
      f.echo = p.echoAccent;
      if (face.pastLife && size_t(face.member) < f.echoHighlight.size()) {
        const double hf = std::min(tu.highlightFadeSeconds, 0.5 * fl);
        const double env = hf > 0 ? std::min(smooth((t - face.start) / hf), smooth((face.end - t) / hf)) : 1;
        double pulse = 1;
        if (!rm && tu.pulseSeconds > 0) {
          const double x = (t - face.start) / tu.pulseSeconds;
          const double phase = x - std::floor(x);
          const double tri = phase < 0.5 ? 2 * phase : 2 - 2 * phase;
          pulse = 1 - clamp01(tu.pulseDepth) * smooth(tri);
        }
        f.echoHighlight[size_t(face.member)] = clamp01((p.loop ? tu.loopHighlightPeak : tu.highlightPeak) * env * pulse);
      }
      break;
    }
    case BirthBeat::Handoff: {
      const CameraPose from = handoffFrom(p);
      if (rm) f.camera = a < 0.5 ? from : p.gameplayPose;
      else f.camera = lerpPose(from, p.gameplayPose, smooth(a), smooth(std::min(1.0, a * 1.3)));
      f.vignette = tu.vignetteFaces * (1 - smooth(a));
      f.letterbox = 1 - smooth(a);
      f.echo = p.echoAccent * (1 - smooth(a));
      break;
    }
    case BirthBeat::Done:
      break;
  }
  if (rm && p.dipHalfSeconds > 0) {
    double fade = 0;
    for (double c : p.cuts) fade = std::max(fade, clamp01(1 - std::fabs(t - c) / p.dipHalfSeconds));
    f.fade = fade;
  }
  return f;
}

// --- tuning JSON ------------------------------------------------------------

namespace {

std::vector<tj::Field> fields(BirthTuning& t) {
  return {
      tj::real("approachSeconds", t.approachSeconds),
      tj::real("firstLookSeconds", t.firstLookSeconds),
      tj::real("faceSeconds", t.faceSeconds),
      tj::real("handoffSeconds", t.handoffSeconds),
      tj::whole("maxFaces", t.maxFaces, 8),
      tj::whole("loopMaxFaces", t.loopMaxFaces, 8),
      tj::real("loopTimeScale", t.loopTimeScale),
      tj::real("maxStretch", t.maxStretch),
      tj::real("minFaceSeconds", t.minFaceSeconds),
      tj::real("approachPush", t.approachPush),
      tj::real("approachBlurShare", t.approachBlurShare),
      tj::real("letterboxInShare", t.letterboxInShare),
      tj::real("eyeHeightCm", t.eyeHeightCm),
      tj::real("faceHeightCm", t.faceHeightCm),
      tj::real("emptyLookCm", t.emptyLookCm),
      tj::real("firstLookFocusShare", t.firstLookFocusShare),
      tj::real("firstLookPushCm", t.firstLookPushCm),
      tj::real("swayCm", t.swayCm),
      tj::real("facePushCm", t.facePushCm),
      tj::real("panShare", t.panShare),
      tj::real("fovApproachEnd", t.fovApproachEnd),
      tj::real("fovFirstLook", t.fovFirstLook),
      tj::real("fovFace", t.fovFace),
      tj::real("fstopNewborn", t.fstopNewborn),
      tj::real("exposurePeakEv", t.exposurePeakEv),
      tj::real("vignettePeak", t.vignettePeak),
      tj::real("vignetteFaces", t.vignetteFaces),
      tj::real("echoHome", t.echoHome),
      tj::real("echoBlood", t.echoBlood),
      tj::real("echoLoop", t.echoLoop),
      tj::real("highlightPeak", t.highlightPeak),
      tj::real("loopHighlightPeak", t.loopHighlightPeak),
      tj::real("highlightFadeSeconds", t.highlightFadeSeconds),
      tj::real("pulseSeconds", t.pulseSeconds),
      tj::real("pulseDepth", t.pulseDepth),
      tj::real("dipSeconds", t.dipSeconds),
      tj::real("gameplayBoomCm", t.gameplayBoomCm),
      tj::real("gameplayPitchDeg", t.gameplayPitchDeg),
      tj::real("gameplayTargetHeightCm", t.gameplayTargetHeightCm),
      tj::real("gameplayFovDeg", t.gameplayFovDeg),
      tj::real("gameplayFstop", t.gameplayFstop),
      tj::real("gameplayYawVarietyDeg", t.gameplayYawVarietyDeg),
  };
}

}  // namespace

std::string birthTuningToJson(const BirthTuning& in) {
  BirthTuning t = in;
  return tj::write(
      "Birth and first-look tuning (Cinematics, CIN-03). Seconds unless named otherwise; distances in cm; *Share "
      "values are shares of a beat; exposure in EV; echo*, highlight*, vignette* are 0..1 weights. The plan fits "
      "the Reborn phase: beats stretch up to maxStretch, and when squeezed faces drop while one would get less than "
      "minFaceSeconds. Regenerate with its_history_cinematics_birth_tests --dump-tuning.",
      {}, fields(t));
}

bool applyBirthTuningJson(const std::string& text, BirthTuning& out, std::string& error) {
  BirthTuning t = out;
  std::vector<tj::Field> fs = fields(t);
  if (!tj::read(text, fs, error, tj::noSpecial)) return false;
  out = t;
  return true;
}

}  // namespace ihcine
