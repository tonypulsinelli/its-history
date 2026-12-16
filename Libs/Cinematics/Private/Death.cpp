// IT'S HISTORY - a game by Apoth/TP. Cinematics studio (CIN-02): the death scene plan.
#include "ItsHistoryCinematics/Death.h"
#include "TuningJson.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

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
Vec3 dirXY(const Vec3& from, const Vec3& to, const Vec3& fallback) {
  const double dx = to.x - from.x, dy = to.y - from.y;
  const double l = std::sqrt(dx * dx + dy * dy);
  if (l < 1.0) return fallback;
  return {dx / l, dy / l, 0};
}
Vec3 normXY(const Vec3& v) {
  const double l = std::sqrt(v.x * v.x + v.y * v.y);
  if (l <= 0) return {0, -1, 0};
  return {v.x / l, v.y / l, 0};
}
// Counter-clockwise rotation of a ground-plane unit vector by `deg` (>= 0)
// without trig: whole degrees by a fixed one-degree step, the rest by nlerp.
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
// Signed: negative turns clockwise.
Vec3 turnXY(const Vec3& v, double deg) { return deg >= 0 ? rotateXY(v, deg) : rotateXY(v, 360 + deg); }

CameraPose pose(const Vec3& position, const Vec3& target, double fov, double fstop) {
  CameraPose p;
  p.position = position;
  p.target = target;
  p.fovDeg = fov;
  p.fstop = fstop;
  p.focusCm = dist(position, target);
  return p;
}
CameraPose lerpPose(const CameraPose& a, const CameraPose& b, double t) {
  CameraPose p;
  p.position = lerpV(a.position, b.position, t);
  p.target = lerpV(a.target, b.target, t);
  p.fovDeg = lerp(a.fovDeg, b.fovDeg, t);
  p.fstop = lerp(a.fstop, b.fstop, t);
  p.focusCm = dist(p.position, p.target);
  return p;
}

uint64_t splitmix(uint64_t x) {
  x += 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}
double unit(uint64_t h) { return double(h >> 11) * (1.0 / 9007199254740992.0); }

// True when `body` is outside the frame of a camera at `pos` looking at `target`.
bool bodyOutOfFrame(const Vec3& pos, const Vec3& target, const Vec3& body, double maxCos) {
  const Vec3 v = sub(target, pos), b = sub(body, pos);
  const double lv = len(v), lb = len(b);
  if (lv <= 0 || lb <= 0) return false;
  return (v.x * b.x + v.y * b.y + v.z * b.z) / (lv * lb) < maxCos;
}

enum class Group { Gentle, Birth, Violent, Suicide };

Group groupOf(DeathKind k) {
  switch (k) {
    case DeathKind::Childbirth: return Group::Birth;
    case DeathKind::Accident:
    case DeathKind::Killed: return Group::Violent;
    case DeathKind::Suicide: return Group::Suicide;
    case DeathKind::None:
    case DeathKind::Illness:
    case DeathKind::OldAge: return Group::Gentle;
  }
  return Group::Gentle;
}

}  // namespace

const char* deathBeatName(DeathBeat b) {
  switch (b) {
    case DeathBeat::Settle: return "settle";
    case DeathBeat::Linger: return "linger";
    case DeathBeat::Release: return "release";
    case DeathBeat::Done: return "done";
  }
  return "done";
}

DeathTuning defaultDeathTuning() { return DeathTuning(); }

DeathPlan planDeath(const DeathInput& in, const DeathTuning& t) {
  DeathPlan p;
  p.tuning = t;
  p.kind = in.kind;
  p.reduceMotion = in.reduceMotion;
  const Group g = groupOf(in.kind);

  // Beats: the kind's natural lengths, scaled down to fit, or Linger stretched.
  double S = t.gentleSettleSeconds, L = t.gentleLingerSeconds, R = t.gentleReleaseSeconds;
  if (g == Group::Birth) S = t.birthSettleSeconds, L = t.birthLingerSeconds, R = t.birthReleaseSeconds;
  if (g == Group::Violent) S = t.violentSettleSeconds, L = t.violentLingerSeconds, R = t.violentReleaseSeconds;
  if (g == Group::Suicide) S = t.suicideSettleSeconds, L = t.suicideLingerSeconds, R = t.suicideReleaseSeconds;
  const double natural = S + L + R;
  // Never shorter than a tenth of a second, whatever the tuning or the time left.
  const double D0 = in.secondsAvailable > 0 ? in.secondsAvailable : natural;
  const double D = D0 > 0.1 ? D0 : 0.1;
  if (natural <= 0) {
    S = 0, L = D, R = 0;
  } else if (D >= natural) {
    L += D - natural;
  } else {
    const double k = D / natural;
    S *= k, L *= k, R *= k;
  }
  const double tS = S, tL = S + L;
  p.duration = D;
  p.settleEnd = tS;
  p.beats.push_back(DeathSegment{DeathBeat::Settle, 0, tS});
  p.beats.push_back(DeathSegment{DeathBeat::Linger, tS, tL});
  p.beats.push_back(DeathSegment{DeathBeat::Release, tL, D});
  const double moveEnd = D - R * clamp01(t.releaseStillShare);

  // Variety: the away direction turns a little, by a hash of the person.
  const uint64_t h1 = splitmix(uint64_t(int64_t(in.personId)));
  const uint64_t h2 = splitmix(h1);
  const double turn = (2 * unit(h1) - 1) * t.varietyDegrees;
  const Vec3 away = turnXY(dirXY(in.bodyPlace, in.startPose.position, Vec3{0, -1, 0}), turn);
  const Vec3 bodyT = add(in.bodyPlace, up(t.targetHeightCm));

  CameraPose start = in.startPose;
  start.focusCm = dist(start.position, start.target);
  CameraPose settle, final;
  bool cutAtStart = true;

  if (g == Group::Gentle || g == Group::Birth) {
    // Frame the body, drawn toward kin nearby; the newborn for childbirth.
    Vec3 target = bodyT;
    Vec3 kinSum;
    int kin = 0;
    for (const DeathPerson& q : in.people) {
      if (!q.kin || distXY(q.place, in.bodyPlace) > t.kinRadiusCm) continue;
      kinSum = add(kinSum, q.place);
      ++kin;
    }
    if (kin > 0) {
      Vec3 c = scale(kinSum, 1.0 / double(kin));
      c.z = bodyT.z;
      target = lerpV(bodyT, c, clamp01(t.kinFrameWeight));
    }
    Vec3 targetA = target, targetC = target;
    p.shot = DeathShot::Gentle;
    if (g == Group::Birth && in.hasNewborn) {
      const Vec3 baby = add(in.newbornPlace, up(t.targetHeightCm));
      targetA = lerpV(target, baby, clamp01(t.newbornSettleWeight));
      targetC = lerpV(target, baby, clamp01(t.newbornEndWeight));
      p.shot = DeathShot::Newborn;
    }
    const double cs = in.ageYears < t.childAgeYears ? t.childBoomScale : 1.0;
    const double lo = t.settleBoomCm * cs, hi = std::max(lo, t.endBoomCm * cs);
    const double boomA = std::min(std::max(distXY(start.position, targetA), lo), hi);
    const double hLo = t.settleHeightCm * cs, hHi = std::max(hLo, t.endHeightCm * cs);
    const double hA = std::min(std::max(start.position.z - targetA.z, hLo), hHi);
    settle = pose(add(add(targetA, scale(away, boomA)), up(hA)), targetA, t.fovClose, t.fstopClose);
    const double boomC = std::max(t.endBoomCm * cs, boomA * t.awayGrowth);
    const double hC = std::max(t.endHeightCm * cs, hA * t.awayGrowth);
    final = pose(add(add(targetC, scale(away, boomC)), up(hC)), targetC, t.fovClose, t.fstopClose);
    cutAtStart = false;
  } else if (g == Group::Violent) {
    // A still wide of the place, from the first frame: never the act, never close.
    Vec3 off = add(scale(away, t.wideDistanceCm), up(t.wideHeightCm));
    const double l = len(off);
    if (l < t.wideMinDistanceCm) off = l > 0 ? scale(off, t.wideMinDistanceCm / l) : up(t.wideMinDistanceCm);
    settle = pose(add(in.bodyPlace, off), bodyT, t.fovWide, t.fstopWide);
    final = pose(add(settle.position, up(t.wideRiseCm)), bodyT, t.fovWide, t.fstopWide);
    p.shot = DeathShot::Wide;
  } else {
    // Suicide: never the body, never the place. The home from outside if the
    // body stays out of frame from some side, else a high wide of the sky.
    bool found = false;
    if (in.hasHomeDoor && dist(add(in.homeDoor, up(t.targetHeightCm)), in.bodyPlace) >= t.suicideMinDistanceCm) {
      const Vec3 doorT = add(in.homeDoor, up(t.targetHeightCm));
      const Vec3 base = dirXY(in.bodyPlace, in.homeDoor, away);
      const int first = int(unit(h2) * 8.0) % 8;
      for (int k = 0; k < 8 && !found; ++k) {
        const Vec3 d = rotateXY(base, 45.0 * double((first + k) % 8));
        const Vec3 pos = add(add(in.homeDoor, scale(d, t.homeBoomCm)), up(t.homeHeightCm));
        if (dist(pos, in.bodyPlace) < t.suicideMinDistanceCm) continue;
        if (!bodyOutOfFrame(pos, doorT, in.bodyPlace, t.suicideBodyMaxCos)) continue;
        settle = pose(pos, doorT, t.fovWide, t.fstopWide);
        found = true;
      }
      if (found) p.shot = DeathShot::Home;
    }
    if (!found) {
      const Vec3 pos = add(add(in.bodyPlace, scale(away, t.skyBoomCm)), up(t.skyHeightCm));
      const Vec3 target = add(add(pos, scale(away, t.skyLookCm)), up(t.skyLookUpCm));
      settle = pose(pos, target, t.fovWide, t.fstopWide);
      p.shot = DeathShot::Sky;
    }
    final = settle;  // held perfectly still
  }

  // Camera keys.
  if (in.reduceMotion) {
    if (cutAtStart) {
      p.keys.push_back(DeathCameraKey{0, final, true});
      p.cuts.push_back(0);
    } else {
      p.keys.push_back(DeathCameraKey{0, start, false});
      p.keys.push_back(DeathCameraKey{tS, final, true});
      p.cuts.push_back(tS);
    }
  } else if (cutAtStart) {
    p.keys.push_back(DeathCameraKey{0, settle, true});
    p.keys.push_back(DeathCameraKey{std::max(moveEnd, 0.0), final, false});
    p.cuts.push_back(0);
  } else {
    p.keys.push_back(DeathCameraKey{0, start, false});
    p.keys.push_back(DeathCameraKey{tS, settle, false});
    p.keys.push_back(DeathCameraKey{std::max(moveEnd, tS), final, false});
  }

  // Grade.
  double sat = t.gentleSaturation;
  if (g == Group::Birth) sat = t.birthSaturation;
  if (g == Group::Violent) sat = t.violentSaturation;
  if (g == Group::Suicide) sat = t.suicideSaturation;
  p.saturationEnd = clamp01(sat);
  p.saturationAt = (g == Group::Violent || g == Group::Suicide) ? tS : tL;
  p.vignetteEnd = clamp01(t.endVignette + t.nightVignette * clamp01(in.night));

  // Cues (Audio: the music stops on the next beat, then the silence).
  p.cues.push_back(Cue{0, "death.settle", int(in.kind)});
  p.cues.push_back(Cue{0, "death.music_stop", 0});
  p.cues.push_back(Cue{std::min(std::max(t.musicToSilenceSeconds, 0.0), D), "death.silence", int(t.silenceSeconds * 1000 + 0.5)});
  p.cues.push_back(Cue{tL, "death.release", int(R * 1000 + 0.5)});
  std::stable_sort(p.cues.begin(), p.cues.end(), [](const Cue& a, const Cue& b) { return a.time < b.time; });
  return p;
}

std::vector<Cue> cuesBetween(const DeathPlan& plan, double t0, double t1) {
  std::vector<Cue> out;
  for (const Cue& c : plan.cues)
    if ((c.time > t0 || (t0 < 0 && c.time >= 0)) && c.time <= t1) out.push_back(c);
  return out;
}

DeathFrame sampleDeath(const DeathPlan& p, double t) {
  const DeathTuning& tu = p.tuning;
  DeathFrame f;
  t = t == t ? std::min(std::max(t, 0.0), p.duration) : 0.0;
  f.time = t;

  f.beat = DeathBeat::Done;
  f.beatAlpha = 1;
  if (t < p.duration) {
    for (const DeathSegment& s : p.beats) {
      if (t < s.end) {
        f.beat = s.beat;
        f.beatAlpha = s.end > s.start ? clamp01((t - s.start) / (s.end - s.start)) : 1;
        break;
      }
    }
  }

  // Camera: eased between keys, jumping at cut keys.
  if (!p.keys.empty()) {
    f.camera = p.keys.back().pose;
    for (size_t i = 0; i + 1 < p.keys.size(); ++i) {
      const DeathCameraKey &a = p.keys[i], &b = p.keys[i + 1];
      if (t >= b.time) continue;
      if (t < a.time || b.cut) f.camera = a.pose;
      else f.camera = lerpPose(a.pose, b.pose, smooth(b.time > a.time ? (t - a.time) / (b.time - a.time) : 1));
      break;
    }
  }

  // Dips under cuts: short, never fully black, over before the scene ends.
  const double half = std::min(tu.dipSeconds, 0.25 * p.duration);
  double fade = 0;
  if (half > 0)
    for (double c : p.cuts) fade = std::max(fade, clamp01(tu.dipDepth) * clamp01(1 - std::fabs(t - c) / half));
  f.fade = std::min(fade, 0.95);

  const double se = p.settleEnd > 0 ? t / p.settleEnd : 1;
  f.worldTimeScale = lerp(1, tu.slowTimeScale, smooth(se));
  f.letterbox = clamp01(tu.letterbox) * smooth(se);
  f.saturation = lerp(1, p.saturationEnd, smooth(p.saturationAt > 0 ? t / p.saturationAt : 1));
  const double lingerEnd = p.beats.size() > 1 ? p.beats[1].end : p.duration;
  f.vignette = p.vignetteEnd * smooth(lingerEnd > 0 ? t / lingerEnd : 1);
  return f;
}

// --- tuning JSON ------------------------------------------------------------

namespace {

std::vector<tj::Field> fields(DeathTuning& t) {
  return {
      tj::real("gentleSettleSeconds", t.gentleSettleSeconds),
      tj::real("gentleLingerSeconds", t.gentleLingerSeconds),
      tj::real("gentleReleaseSeconds", t.gentleReleaseSeconds),
      tj::real("birthSettleSeconds", t.birthSettleSeconds),
      tj::real("birthLingerSeconds", t.birthLingerSeconds),
      tj::real("birthReleaseSeconds", t.birthReleaseSeconds),
      tj::real("violentSettleSeconds", t.violentSettleSeconds),
      tj::real("violentLingerSeconds", t.violentLingerSeconds),
      tj::real("violentReleaseSeconds", t.violentReleaseSeconds),
      tj::real("suicideSettleSeconds", t.suicideSettleSeconds),
      tj::real("suicideLingerSeconds", t.suicideLingerSeconds),
      tj::real("suicideReleaseSeconds", t.suicideReleaseSeconds),
      tj::real("releaseStillShare", t.releaseStillShare),
      tj::real("slowTimeScale", t.slowTimeScale),
      tj::real("gentleSaturation", t.gentleSaturation),
      tj::real("birthSaturation", t.birthSaturation),
      tj::real("violentSaturation", t.violentSaturation),
      tj::real("suicideSaturation", t.suicideSaturation),
      tj::real("endVignette", t.endVignette),
      tj::real("nightVignette", t.nightVignette),
      tj::real("letterbox", t.letterbox),
      tj::real("dipDepth", t.dipDepth),
      tj::real("dipSeconds", t.dipSeconds),
      tj::real("targetHeightCm", t.targetHeightCm),
      tj::real("settleBoomCm", t.settleBoomCm),
      tj::real("settleHeightCm", t.settleHeightCm),
      tj::real("endBoomCm", t.endBoomCm),
      tj::real("endHeightCm", t.endHeightCm),
      tj::real("awayGrowth", t.awayGrowth),
      tj::real("childAgeYears", t.childAgeYears),
      tj::real("childBoomScale", t.childBoomScale),
      tj::real("varietyDegrees", t.varietyDegrees),
      tj::real("kinRadiusCm", t.kinRadiusCm),
      tj::real("kinFrameWeight", t.kinFrameWeight),
      tj::real("newbornSettleWeight", t.newbornSettleWeight),
      tj::real("newbornEndWeight", t.newbornEndWeight),
      tj::real("wideDistanceCm", t.wideDistanceCm),
      tj::real("wideHeightCm", t.wideHeightCm),
      tj::real("wideRiseCm", t.wideRiseCm),
      tj::real("wideMinDistanceCm", t.wideMinDistanceCm),
      tj::real("homeBoomCm", t.homeBoomCm),
      tj::real("homeHeightCm", t.homeHeightCm),
      tj::real("suicideMinDistanceCm", t.suicideMinDistanceCm),
      tj::real("suicideBodyMaxCos", t.suicideBodyMaxCos),
      tj::real("skyBoomCm", t.skyBoomCm),
      tj::real("skyHeightCm", t.skyHeightCm),
      tj::real("skyLookCm", t.skyLookCm),
      tj::real("skyLookUpCm", t.skyLookUpCm),
      tj::real("fovClose", t.fovClose),
      tj::real("fovWide", t.fovWide),
      tj::real("fstopClose", t.fstopClose),
      tj::real("fstopWide", t.fstopWide),
      tj::real("musicToSilenceSeconds", t.musicToSilenceSeconds),
      tj::real("silenceSeconds", t.silenceSeconds),
  };
}

}  // namespace

std::string deathTuningToJson(const DeathTuning& in) {
  DeathTuning t = in;
  return tj::write(
      "Death scene tuning (Cinematics, CIN-02). Seconds unless named otherwise; distances in cm. Beat lengths are "
      "the natural Settle/Linger/Release per kind group (gentle = None/Illness/OldAge, birth = Childbirth, violent = "
      "Accident/Killed, suicide), scaled to fit UE's DyingSeconds. Saturation 1 = full colour. Regenerate with "
      "its_history_cinematics_death_tests --dump-tuning.",
      {}, fields(t));
}

bool applyDeathTuningJson(const std::string& text, DeathTuning& out, std::string& error) {
  DeathTuning t = out;
  std::vector<tj::Field> fs = fields(t);
  if (!tj::read(text, fs, error, tj::noSpecial)) return false;
  out = t;
  return true;
}

}  // namespace ihcine
