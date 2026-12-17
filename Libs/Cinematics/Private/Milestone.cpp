// IT'S HISTORY - a game by Apoth/TP. Cinematics studio (CIN-04): milestone scenes.
#include "ItsHistoryCinematics/Milestone.h"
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
double lerp(double a, double b, double t) { return a + (b - a) * t; }
Vec3 lerpV(const Vec3& a, const Vec3& b, double t) { return {lerp(a.x, b.x, t), lerp(a.y, b.y, t), lerp(a.z, b.z, t)}; }
Vec3 add(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 sub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 scale(const Vec3& a, double s) { return {a.x * s, a.y * s, a.z * s}; }
Vec3 up(double z) { return {0, 0, z}; }
double len(const Vec3& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
double dist(const Vec3& a, const Vec3& b) { return len(sub(a, b)); }
double distXY(const Vec3& a, const Vec3& b) {
  const double dx = a.x - b.x, dy = a.y - b.y;
  return std::sqrt(dx * dx + dy * dy);
}
// Unit vector in the ground plane from `from` to `to`; `fallback` when they (nearly) coincide.
Vec3 dirXY(const Vec3& from, const Vec3& to, const Vec3& fallback) {
  const double d = distXY(from, to);
  if (d < 1.0) return fallback;
  return {(to.x - from.x) / d, (to.y - from.y) / d, 0};
}
Vec3 normXY(const Vec3& v) {
  const double l = std::sqrt(v.x * v.x + v.y * v.y);
  if (l <= 0) return {0, -1, 0};
  return {v.x / l, v.y / l, 0};
}
// Rotates a ground-plane unit vector by `deg` (counter-clockwise when > 0)
// without trig: whole degrees by a fixed one-degree rotation, the rest by nlerp.
Vec3 rotateXY(Vec3 v, double deg) {
  static const double c1 = 0.99984769515639123916;  // cos 1 degree
  const double s1 = deg < 0 ? -0.01745240643728351282 : 0.01745240643728351282;  // +-sin 1 degree
  deg = std::fabs(deg);
  if (!(deg > 0)) return v;
  if (deg > 360) deg = 360;
  const int whole = int(deg);
  for (int i = 0; i < whole; ++i) v = {v.x * c1 - v.y * s1, v.x * s1 + v.y * c1, 0};
  const double frac = deg - whole;
  if (frac > 0) {
    const Vec3 next = {v.x * c1 - v.y * s1, v.x * s1 + v.y * c1, 0};
    v = normXY(lerpV(v, next, frac));
  }
  return v;
}

CameraPose pose(const Vec3& position, const Vec3& target, double fov, double fstop) {
  CameraPose p;
  p.position = position;
  p.target = target;
  p.fovDeg = fov;
  p.fstop = fstop;
  p.focusCm = dist(position, target);
  return p;
}
CameraPose withFocus(CameraPose p) {
  p.focusCm = dist(p.position, p.target);
  return p;
}
// a -> b; exact a at (0, 0).
CameraPose lerpPose(const CameraPose& a, const CameraPose& b, double tPos, double tTarget) {
  CameraPose p;
  p.position = lerpV(a.position, b.position, tPos);
  p.target = lerpV(a.target, b.target, tTarget);
  p.fovDeg = lerp(a.fovDeg, b.fovDeg, tPos);
  p.fstop = lerp(a.fstop, b.fstop, tPos);
  return withFocus(p);
}

uint64_t splitmix(uint64_t x) {
  x += 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}

// Pushes `p` out to `radius` from a vertical body (feet up `height`).
Vec3 keepOut(const Vec3& p, const Vec3& feet, double height, double radius) {
  const double z = std::min(std::max(p.z, feet.z), feet.z + height);
  const Vec3 c = {feet.x, feet.y, z};
  const Vec3 d = sub(p, c);
  const double l = len(d);
  if (l >= radius) return p;
  const Vec3 dir = l > 1e-9 ? scale(d, 1.0 / l) : Vec3{0, -1, 0};
  return add(c, scale(dir, radius));
}

// The camera rules: off the ground, out of both bodies.
Vec3 guard(const MilestonePlan& p, Vec3 v) {
  const MilestoneTuning& t = p.tuning;
  const double floorZ = p.subjectFeet.z + t.groundMarginCm;
  v.z = std::max(v.z, floorZ);
  if (p.hasOther) v = keepOut(v, p.otherFeet, p.subjectHeightCm, t.otherMinDistanceCm);
  v = keepOut(v, p.subjectFeet, p.subjectHeightCm, t.minDistanceCm);
  v.z = std::max(v.z, floorZ);
  return v;
}

// The guard comes in over the first (and goes out over the last) 15% of an
// ease, so the gameplay camera is handed over and back untouched.
CameraPose guarded(const MilestonePlan& p, CameraPose c, double strength) {
  const Vec3 safe = guard(p, c.position);
  c.position = lerpV(c.position, safe, clamp01(strength));
  return withFocus(c);
}

MilestoneRecipe fallbackRecipe(const MilestoneTuning& t, const std::string& id) {
  MilestoneRecipe r;
  r.id = id;
  r.shot = ShotKind::PushIn;
  r.seconds = t.fallbackSeconds;
  r.letterbox = 1;
  r.slowMo = 1;
  r.echo = 0;
  r.distance = 1;
  r.cue = "moment";
  return r;
}

MilestoneRecipe rec(const char* id, ShotKind shot, double seconds, double letterbox, double slowMo, double echo, double distance,
                    const char* cue) {
  MilestoneRecipe r;
  r.id = id;
  r.shot = shot;
  r.seconds = seconds;
  r.letterbox = letterbox;
  r.slowMo = slowMo;
  r.echo = echo;
  r.distance = distance;
  r.cue = cue;
  return r;
}

}  // namespace

const char* shotName(ShotKind s) {
  switch (s) {
    case ShotKind::PushIn: return "push_in";
    case ShotKind::TwoShot: return "two_shot";
    case ShotKind::Wide: return "wide";
    case ShotKind::LowHero: return "low_hero";
    case ShotKind::OverShoulder: return "over_shoulder";
    case ShotKind::HighLonely: return "high_lonely";
  }
  return "push_in";
}

bool shotFromName(const std::string& name, ShotKind& out) {
  const ShotKind all[] = {ShotKind::PushIn,  ShotKind::TwoShot,      ShotKind::Wide,
                          ShotKind::LowHero, ShotKind::OverShoulder, ShotKind::HighLonely};
  for (ShotKind s : all)
    if (name == shotName(s)) {
      out = s;
      return true;
    }
  return false;
}

const char* milestoneBeatName(MilestoneBeat b) {
  switch (b) {
    case MilestoneBeat::EaseIn: return "ease_in";
    case MilestoneBeat::Hold: return "hold";
    case MilestoneBeat::EaseOut: return "ease_out";
    case MilestoneBeat::Done: return "done";
  }
  return "done";
}

MilestoneTuning defaultMilestoneTuning() {
  MilestoneTuning t;
  using S = ShotKind;
  t.recipes = {
      //  id                   shot             s    lbox  slow  echo  dist  cue
      rec("first_word",       S::PushIn,       4.0, 0.8, 1.0,  0.0,  0.9,  "first_word"),
      rec("first_steps",      S::LowHero,      4.5, 0.8, 0.8,  0.0,  0.75, "first_steps"),
      rec("first_school_day", S::Wide,         5.5, 1.0, 1.0,  0.0,  1.0,  "school_bell"),
      rec("coming_of_age",    S::LowHero,      5.0, 1.0, 0.85, 0.0,  1.1,  "coming_of_age"),
      rec("retirement",       S::Wide,         5.5, 1.0, 0.9,  0.0,  0.8,  "retirement"),
      rec("first_friend",     S::OverShoulder, 4.5, 0.8, 1.0,  0.0,  1.0,  "first_friend"),
      rec("first_love",       S::TwoShot,      5.0, 1.0, 0.9,  0.0,  1.8,  "first_love"),
      rec("wedding",          S::TwoShot,      7.0, 1.0, 0.85, 0.0,  1.3,  "wedding"),
      rec("child_born",       S::PushIn,       6.0, 1.0, 0.85, 0.0,  0.85, "child_born"),
      rec("loss",             S::HighLonely,   6.0, 1.0, 0.8,  0.0,  1.0,  "loss"),
      rec("graduated",        S::LowHero,      5.0, 1.0, 0.9,  0.0,  1.0,  "graduated"),
      rec("first_job",        S::Wide,         4.5, 0.8, 1.0,  0.0,  0.9,  "first_job"),
      rec("promoted",         S::LowHero,      4.0, 0.8, 1.0,  0.0,  1.1,  "promoted"),
      rec("omen_met",         S::PushIn,       5.0, 1.0, 0.7,  0.6,  1.0,  "omen"),
      rec("deathbed",         S::PushIn,       7.0, 1.0, 0.8,  0.25, 1.2,  "deathbed"),
      rec("all_omens_met",    S::HighLonely,   6.5, 1.0, 0.6,  1.0,  0.8,  "all_omens"),
      // CIN-09 recognition: a trace of a past self found (Cinematics' own ids, not beats.json).
      rec("recognize_grave",  S::HighLonely,   6.0, 1.0, 0.6,  0.8,  0.9,  "recognize_grave"),
      rec("recognize_home",   S::Wide,         5.5, 0.8, 0.85, 0.6,  1.0,  "recognize_home"),
      rec("recognize_face",   S::TwoShot,      4.5, 0.6, 0.9,  0.5,  1.2,  "recognize_face"),
      rec("recognize_words",  S::PushIn,       4.5, 0.6, 0.9,  0.7,  0.8,  "recognize_words"),
  };
  return t;
}

const MilestoneRecipe* findRecipe(const MilestoneTuning& t, const std::string& id) {
  for (const MilestoneRecipe& r : t.recipes)
    if (r.id == id) return &r;
  return nullptr;
}

int milestoneSide(int64_t personId, const std::string& id) {
  uint64_t h = 1469598103934665603ull;
  for (char c : id) {
    h ^= uint64_t(uint8_t(c));
    h *= 1099511628211ull;
  }
  return (splitmix(h ^ uint64_t(personId)) >> 17) & 1 ? 1 : -1;
}

MilestonePlan planMilestone(const MilestoneInput& in, const MilestoneTuning& tIn) {
  MilestonePlan p;
  p.tuning = tIn;
  p.tuning.recipes.clear();
  const MilestoneTuning& t = p.tuning;
  p.id = in.id;
  const MilestoneRecipe* found = findRecipe(tIn, in.id);
  p.known = found != nullptr;
  p.recipe = found ? *found : fallbackRecipe(t, in.id);
  const MilestoneRecipe& r = p.recipe;
  p.reduceMotion = in.reduceMotion;
  p.side = milestoneSide(in.personId, in.id);
  p.subjectFeet = in.subjectPlace;
  p.subjectHeightCm = in.subjectHeightCm > 0 ? in.subjectHeightCm : t.subjectHeightCm;
  p.startPose = withFocus(in.startPose);
  p.returnPose = withFocus(in.hasReturnPose ? in.returnPose : in.startPose);
  const double sep = in.hasOther ? distXY(in.subjectPlace, in.otherPlace) : 0;
  p.hasOther = in.hasOther && sep >= t.minSeparationCm;
  p.otherFeet = in.otherPlace;

  // Timing.
  double D = std::max(t.minSeconds, std::min(t.maxSeconds, r.seconds));
  if (t.maxSeconds < t.minSeconds) D = t.minSeconds;
  if (in.secondsAvailable > 0 && in.secondsAvailable < D) D = in.secondsAvailable;
  D = std::max(0.0, D);
  double ein = t.easeInSeconds, eout = t.easeOutSeconds;
  if (ein + eout + t.minHoldSeconds > D && ein + eout > 0) {
    const double k = std::max(0.0, D - t.minHoldSeconds) / (ein + eout);
    if (k < 1) {
      ein *= k;
      eout *= k;
    }
  }
  p.duration = D;
  p.easeInEnd = ein;
  p.holdEnd = D - eout;

  // The shot.
  const double H = p.subjectHeightCm;
  const double k = H / (t.subjectHeightCm > 0 ? t.subjectHeightCm : 170);  // body scale: a toddler gets a lower camera
  const Vec3 S = in.subjectPlace;
  const Vec3 look = add(S, up(H * t.lookHeightShare));
  const Vec3 camDir = dirXY(S, p.startPose.position, Vec3{0, -1, 0});  // stay on the gameplay camera's side
  const double dm = r.distance;
  const double side = double(p.side);
  ShotKind shot = r.shot;
  if ((shot == ShotKind::TwoShot || shot == ShotKind::OverShoulder) && !p.hasOther) shot = ShotKind::PushIn;
  p.shot = shot;

  Vec3 from, to, aim, aimTo;
  double fov = t.pushInFov, fstop = t.fstopClose;
  switch (shot) {
    case ShotKind::PushIn: {
      const Vec3 d = rotateXY(camDir, side * t.pushInYawDeg);
      from = add(add(S, scale(d, t.pushInBoomCm * dm)), up(t.pushInHeightCm * k));
      aim = aimTo = look;
      to = lerpV(from, look, clamp01(t.pushInCreep));
      fov = t.pushInFov;
      break;
    }
    case ShotKind::TwoShot: {
      const Vec3 O = in.otherPlace;
      const Vec3 axis = dirXY(S, O, Vec3{1, 0, 0});
      Vec3 n = {-axis.y, axis.x, 0};
      const double facing = n.x * camDir.x + n.y * camDir.y;
      if (facing < -0.05 || (facing <= 0.05 && side < 0)) n = scale(n, -1);
      const Vec3 mid = lerpV(S, O, 0.5);
      const double boom = (t.twoShotBoomCm + sep * t.twoShotSpread) * dm;
      from = add(add(mid, scale(n, boom)), up(t.twoShotHeightCm * k));
      aim = add(mid, up(H * t.lookHeightShare));
      const Vec3 drift = scale(axis, side * t.twoShotDriftCm);
      to = add(from, drift);
      aimTo = add(aim, scale(drift, 0.5));
      fov = t.twoShotFov;
      break;
    }
    case ShotKind::Wide: {
      // Out in front of the place, the subject between the camera and the door.
      const Vec3 base = in.hasPlaceDoor ? dirXY(in.placeDoor, S, camDir) : camDir;
      const Vec3 d = rotateXY(base, side * t.wideYawDeg);
      from = add(add(S, scale(d, t.wideBoomCm * dm)), up(t.wideHeightCm * dm));
      aim = in.hasPlaceDoor ? add(lerpV(S, in.placeDoor, 0.35), up(t.wideTargetHeightCm)) : look;
      aimTo = aim;
      to = lerpV(from, aim, clamp01(t.wideCreep));
      fov = t.wideFov;
      fstop = t.fstopWide;
      break;
    }
    case ShotKind::LowHero: {
      const Vec3 d = rotateXY(camDir, side * t.lowHeroYawDeg);
      from = add(add(S, scale(d, t.lowHeroBoomCm * dm)), up(t.lowHeroHeightCm * k));
      aim = aimTo = look;
      to = add(from, up(t.lowHeroRiseCm));
      fov = t.lowHeroFov;
      break;
    }
    case ShotKind::OverShoulder: {
      const Vec3 O = in.otherPlace;
      const Vec3 u = dirXY(S, O, camDir);  // subject -> other: the camera is past the other, looking back
      const Vec3 perp = {-u.y * side, u.x * side, 0};
      from = add(add(add(O, scale(u, t.overShoulderBackCm * dm)), scale(perp, t.overShoulderSideCm)),
                 up(H * t.overShoulderHeightShare));
      aim = aimTo = look;
      to = add(from, scale(perp, t.overShoulderDriftCm));
      fov = t.overShoulderFov;
      break;
    }
    case ShotKind::HighLonely: {
      const Vec3 d = rotateXY(camDir, side * t.highLonelyYawDeg);
      from = add(add(S, scale(d, t.highLonelyBoomCm * dm)), up(t.highLonelyHeightCm * dm));
      aim = aimTo = add(S, up(H * 0.5));
      to = add(from, scale(sub(from, aim), t.highLonelyRecede));
      fov = t.highLonelyFov;
      fstop = t.fstopWide;
      break;
    }
  }
  p.holdFrom = pose(guard(p, from), aim, fov, fstop);
  p.holdTo = pose(guard(p, to), aimTo, fov, fstop);

  p.cues.push_back(Cue{0, "milestone.in", int(D * 1000 + 0.5)});
  p.cues.push_back(Cue{p.easeInEnd, "milestone." + r.cue, 0});
  p.cues.push_back(Cue{p.holdEnd, "milestone.out", 0});
  std::stable_sort(p.cues.begin(), p.cues.end(), [](const Cue& a, const Cue& b) { return a.time < b.time; });
  return p;
}

std::vector<Cue> cuesBetween(const MilestonePlan& plan, double t0, double t1) {
  std::vector<Cue> out;
  for (const Cue& c : plan.cues)
    if ((c.time > t0 || (t0 < 0 && c.time >= 0)) && c.time <= t1) out.push_back(c);
  return out;
}

MilestoneFrame sampleMilestone(const MilestonePlan& p, double t, const CameraPose* gameplayNow) {
  MilestoneFrame f;
  t = t == t ? std::min(std::max(t, 0.0), p.duration) : 0.0;
  f.time = t;
  const CameraPose from = gameplayNow ? withFocus(*gameplayNow) : p.startPose;
  const CameraPose back = gameplayNow ? withFocus(*gameplayNow) : p.returnPose;
  if (p.duration <= 0 || t >= p.duration) {
    f.beat = MilestoneBeat::Done;
    f.beatAlpha = 1;
    f.camera = back;
    return f;
  }
  const MilestoneTuning& tu = p.tuning;
  const double lead = std::max(1.0, tu.targetLead);
  double w = 0;
  if (t < p.easeInEnd) {
    const double a = clamp01(t / p.easeInEnd);
    f.beat = MilestoneBeat::EaseIn;
    f.beatAlpha = a;
    w = smooth(a);
    f.camera = guarded(p, lerpPose(from, p.holdFrom, smooth(a), smooth(a * lead)), a / 0.15);
  } else if (t < p.holdEnd) {
    const double span = p.holdEnd - p.easeInEnd;
    const double a = span > 0 ? clamp01((t - p.easeInEnd) / span) : 1;
    f.beat = MilestoneBeat::Hold;
    f.beatAlpha = a;
    w = 1;
    f.camera = lerpPose(p.holdFrom, p.holdTo, smooth(a), smooth(a));
    f.showText = true;
  } else {
    const double span = p.duration - p.holdEnd;
    const double a = span > 0 ? clamp01((t - p.holdEnd) / span) : 1;
    f.beat = MilestoneBeat::EaseOut;
    f.beatAlpha = a;
    w = 1 - smooth(a);
    // Written from the gameplay camera's end so a = 1 lands on it exactly; the target leads.
    f.camera = guarded(p, lerpPose(back, p.holdTo, 1 - smooth(a), 1 - smooth(a * lead)), (1 - a) / 0.15);
  }
  f.cameraActive = true;
  if (p.reduceMotion) {
    // Letterbox and text only: the gameplay camera stays.
    f.cameraActive = false;
    // Written from the nearer end so both ends are exact.
    const double u = t / p.duration;
    f.camera = gameplayNow ? withFocus(*gameplayNow)
                           : (u < 0.5 ? lerpPose(p.startPose, p.returnPose, u, u) : lerpPose(p.returnPose, p.startPose, 1 - u, 1 - u));
  }
  f.weight = w;
  f.letterbox = clamp01(p.recipe.letterbox) * w;
  f.worldTimeScale = lerp(1.0, p.recipe.slowMo, w);
  f.echo = clamp01(p.recipe.echo) * w;
  return f;
}

// --- tuning JSON ------------------------------------------------------------

namespace {

std::vector<tj::Field> fields(MilestoneTuning& t) {
  return {
      tj::real("easeInSeconds", t.easeInSeconds),
      tj::real("easeOutSeconds", t.easeOutSeconds),
      tj::real("minSeconds", t.minSeconds),
      tj::real("maxSeconds", t.maxSeconds),
      tj::real("minHoldSeconds", t.minHoldSeconds),
      tj::real("fallbackSeconds", t.fallbackSeconds),
      tj::real("subjectHeightCm", t.subjectHeightCm),
      tj::real("lookHeightShare", t.lookHeightShare),
      tj::real("minDistanceCm", t.minDistanceCm),
      tj::real("otherMinDistanceCm", t.otherMinDistanceCm),
      tj::real("groundMarginCm", t.groundMarginCm),
      tj::real("minSeparationCm", t.minSeparationCm),
      tj::real("pushInBoomCm", t.pushInBoomCm),
      tj::real("pushInHeightCm", t.pushInHeightCm),
      tj::real("pushInYawDeg", t.pushInYawDeg),
      tj::real("pushInFov", t.pushInFov),
      tj::real("pushInCreep", t.pushInCreep),
      tj::real("twoShotBoomCm", t.twoShotBoomCm),
      tj::real("twoShotSpread", t.twoShotSpread),
      tj::real("twoShotHeightCm", t.twoShotHeightCm),
      tj::real("twoShotFov", t.twoShotFov),
      tj::real("twoShotDriftCm", t.twoShotDriftCm),
      tj::real("wideBoomCm", t.wideBoomCm),
      tj::real("wideHeightCm", t.wideHeightCm),
      tj::real("wideYawDeg", t.wideYawDeg),
      tj::real("wideFov", t.wideFov),
      tj::real("wideTargetHeightCm", t.wideTargetHeightCm),
      tj::real("wideCreep", t.wideCreep),
      tj::real("lowHeroBoomCm", t.lowHeroBoomCm),
      tj::real("lowHeroHeightCm", t.lowHeroHeightCm),
      tj::real("lowHeroYawDeg", t.lowHeroYawDeg),
      tj::real("lowHeroFov", t.lowHeroFov),
      tj::real("lowHeroRiseCm", t.lowHeroRiseCm),
      tj::real("overShoulderBackCm", t.overShoulderBackCm),
      tj::real("overShoulderSideCm", t.overShoulderSideCm),
      tj::real("overShoulderHeightShare", t.overShoulderHeightShare),
      tj::real("overShoulderFov", t.overShoulderFov),
      tj::real("overShoulderDriftCm", t.overShoulderDriftCm),
      tj::real("highLonelyBoomCm", t.highLonelyBoomCm),
      tj::real("highLonelyHeightCm", t.highLonelyHeightCm),
      tj::real("highLonelyYawDeg", t.highLonelyYawDeg),
      tj::real("highLonelyFov", t.highLonelyFov),
      tj::real("highLonelyRecede", t.highLonelyRecede),
      tj::real("fstopClose", t.fstopClose),
      tj::real("fstopWide", t.fstopWide),
      tj::real("targetLead", t.targetLead),
  };
}

bool cueIdOk(const std::string& s) {
  if (s.empty()) return false;
  for (char c : s)
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
  return true;
}

// One {"id": ..., ...} recipe; missing keys keep the defaults of MilestoneRecipe.
bool readRecipe(tj::Reader& r, MilestoneRecipe& out) {
  MilestoneRecipe m;
  m.cue.clear();
  if (!r.expect('{')) return false;
  if (!r.eat('}')) {
    for (;;) {
      std::string key;
      if (!r.str(key) || !r.expect(':')) return false;
      if (key == "id" || key == "cue" || key == "shot") {
        std::string v;
        if (!r.str(v)) return false;
        if (key == "id") m.id = v;
        else if (key == "cue") m.cue = v;
        else if (!shotFromName(v, m.shot)) {
          r.err = "recipe \"" + m.id + "\": unknown shot \"" + v + "\"";
          return false;
        }
      } else {
        double v = 0;
        double lo = 0, hi = 0;
        double* dst = nullptr;
        if (key == "seconds") dst = &m.seconds, lo = 0.5, hi = 30;
        else if (key == "letterbox") dst = &m.letterbox, lo = 0, hi = 1;
        else if (key == "slowMo") dst = &m.slowMo, lo = 0.1, hi = 1;
        else if (key == "echo") dst = &m.echo, lo = 0, hi = 1;
        else if (key == "distance") dst = &m.distance, lo = 0.25, hi = 4;
        if (!dst) {
          r.err = "recipe: unknown key \"" + key + "\"";
          return false;
        }
        if (!r.number(v)) return false;
        if (v < lo || v > hi) {
          r.err = "recipe \"" + m.id + "\": " + key + " must be " + tj::num(lo) + ".." + tj::num(hi);
          return false;
        }
        *dst = v;
      }
      if (r.eat('}')) break;
      if (!r.expect(',')) return false;
    }
  }
  if (m.id.empty()) {
    r.err = "recipe: needs an id";
    return false;
  }
  if (m.cue.empty()) m.cue = m.id;
  if (!cueIdOk(m.cue) || !cueIdOk(m.id)) {
    r.err = "recipe \"" + m.id + "\": ids and cues are [a-z0-9_]";
    return false;
  }
  out = m;
  return true;
}

}  // namespace

std::string milestoneTuningToJson(const MilestoneTuning& in) {
  MilestoneTuning t = in;
  std::string rs = "\"recipes\": [";
  for (size_t k = 0; k < t.recipes.size(); ++k) {
    const MilestoneRecipe& r = t.recipes[k];
    rs += k ? ",\n    " : "\n    ";
    rs += "{\"id\": \"" + r.id + "\", \"shot\": \"" + shotName(r.shot) + "\", \"seconds\": " + tj::num(r.seconds) +
          ", \"letterbox\": " + tj::num(r.letterbox) + ", \"slowMo\": " + tj::num(r.slowMo) + ", \"echo\": " + tj::num(r.echo) +
          ", \"distance\": " + tj::num(r.distance) + ", \"cue\": \"" + r.cue + "\"}";
  }
  rs += t.recipes.empty() ? "]" : "\n  ]";
  return tj::write(
      "Milestone scene tuning (Cinematics, CIN-04). Seconds unless named otherwise; distances and heights in cm; "
      "*Share and *Creep/*Recede are fractions. recipes: one per Data/Narrative/beats.json milestone id; shot is "
      "push_in, two_shot, wide, low_hero, over_shoulder or high_lonely; seconds is the whole scene (clamped to "
      "minSeconds..maxSeconds); letterbox and echo 0..1; slowMo is the world time scale while held (0.1..1); distance "
      "scales the shot's boom (0.25..4); cue plays as milestone.<cue> when the hold starts. Regenerate with "
      "its_history_cinematics_milestone_tests --dump-tuning.",
      {rs}, fields(t));
}

bool applyMilestoneTuningJson(const std::string& text, MilestoneTuning& out, std::string& error) {
  MilestoneTuning t = out;
  std::vector<tj::Field> fs = fields(t);
  auto special = [&t](const std::string& key, tj::Reader& r) -> int {
    if (key != "recipes") return 0;
    std::vector<MilestoneRecipe> rs;
    if (!r.expect('[')) return -1;
    if (!r.eat(']')) {
      for (;;) {
        MilestoneRecipe m;
        if (!readRecipe(r, m)) return -1;
        for (const MilestoneRecipe& o : rs)
          if (o.id == m.id) {
            r.err = "recipes: \"" + m.id + "\" appears twice";
            return -1;
          }
        rs.push_back(m);
        if (r.eat(']')) break;
        if (!r.expect(',')) return -1;
      }
    }
    t.recipes = rs;
    return 1;
  };
  if (!tj::read(text, fs, error, special)) return false;
  if (t.maxSeconds < t.minSeconds) {
    error = "maxSeconds must be >= minSeconds";
    return false;
  }
  if (t.lookHeightShare > 1.5 || t.targetLead < 1 || t.targetLead > 4) {
    error = "lookHeightShare must be 0..1.5 and targetLead 1..4";
    return false;
  }
  out = t;
  return true;
}

}  // namespace ihcine
