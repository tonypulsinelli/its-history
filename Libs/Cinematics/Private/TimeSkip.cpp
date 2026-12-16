// IT'S HISTORY - a game by Apoth/TP. Cinematics studio (CIN-01): the time-skip plan.
#include "ItsHistoryCinematics/TimeSkip.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ihcine {

namespace {

double clamp01(double x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
double smooth(double x) {
  x = clamp01(x);
  return x * x * (3 - 2 * x);
}
// Ease in that leaves at slope 1 (joins a linear segment), and its mirror.
double easeIn(double u) {
  u = clamp01(u);
  return 2 * u * u - u * u * u;
}
double easeOut(double u) { return 1 - easeIn(1 - u); }
double lerp(double a, double b, double t) { return a + (b - a) * t; }
Vec3 lerpV(const Vec3& a, const Vec3& b, double t) { return {lerp(a.x, b.x, t), lerp(a.y, b.y, t), lerp(a.z, b.z, t)}; }
Vec3 add(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 scale(const Vec3& a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double dist(const Vec3& a, const Vec3& b) {
  const double dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
  return std::sqrt(dx * dx + dy * dy + dz * dz);
}
// Unit vector in the ground plane from `from` to `to`; `fallback` when they coincide.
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
// Rotates a ground-plane unit vector counter-clockwise by `deg` (>= 0) without
// trig: whole degrees by a fixed one-degree rotation, the rest by nlerp.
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

CameraPose pose(const Vec3& position, const Vec3& target, double fov, double fstop) {
  CameraPose p;
  p.position = position;
  p.target = target;
  p.fovDeg = fov;
  p.fstop = fstop;
  p.focusCm = dist(position, target);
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

Vec3 up(double z) { return {0, 0, z}; }

// The overview: on the ring around town in direction `dir`, pushed in by `push` (0..1).
CameraPose overviewAt(const SkipInput& in, const SkipTuning& t, const Vec3& dir, double push) {
  const double r = in.townRadiusCm * (1 - push);
  const Vec3 position = add(add(in.townCentre, scale(dir, r * t.overviewDistance)), up(r * t.overviewHeight));
  return pose(position, add(in.townCentre, up(t.targetHeightCm)), t.fovOverview, t.fstopOverview);
}

void liftEnds(const SkipInput& in, const SkipTuning& t, CameraPose& from, CameraPose& to, Vec3& dir0) {
  const Vec3 away = dirXY(in.townCentre, in.deathPlace, Vec3{0, -1, 0});
  if (in.hasStartPose) {
    from = in.startPose;
    from.focusCm = dist(from.position, from.target);
    dir0 = dirXY(in.townCentre, in.startPose.position, away);
  } else {
    const Vec3 target = add(in.deathPlace, up(t.targetHeightCm));
    from = pose(add(add(in.deathPlace, scale(away, t.startBoomCm)), up(t.startHeightCm)), target, t.fovClose, t.fstopClose);
    dir0 = away;
  }
  to = overviewAt(in, t, dir0, 0);
}

CameraPose landPose(const SkipInput& in, const SkipTuning& t, const Vec3& dir) {
  const Vec3 target = add(in.birthPlace, up(t.targetHeightCm));
  return pose(add(add(in.birthPlace, scale(dir, t.endBoomCm)), up(t.endHeightCm)), target, t.fovClose, t.fstopClose);
}

// A camera move: eased, the target a little ahead of the body; with reduced
// motion a cut at the middle under a dip to black.
CameraPose move(const CameraPose& a, const CameraPose& b, double alpha, bool reduceMotion, double* fade) {
  if (reduceMotion) {
    if (fade) *fade = 1 - std::fabs(2 * clamp01(alpha) - 1);
    return alpha < 0.5 ? a : b;
  }
  return lerpPose(a, b, smooth(alpha), smooth(alpha * 1.3));
}

uint64_t splitmix(uint64_t x) {
  x += 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}

double wrap4(double x) {
  const double f = std::floor(x / 4.0);
  double r = x - 4.0 * f;
  if (r >= 4.0) r = 0;
  return r;
}

const Segment* segmentAt(const SkipPlan& p, double t) {
  for (const Segment& s : p.beats)
    if (t < s.end) return &s;
  return p.beats.empty() ? nullptr : &p.beats.back();
}

double yearsProgressAt(const SkipPlan& p, double t) {
  const std::vector<YearKey>& k = p.yearKeys;
  if (k.empty()) return 1;
  if (t <= k.front().t) return 0;
  if (t >= k.back().t) return 1;
  for (size_t i = 0; i + 1 < k.size(); ++i) {
    if (t >= k[i + 1].t) continue;
    const double span = k[i + 1].t - k[i].t;
    double u = span > 0 ? (t - k[i].t) / span : 1;
    const bool first = i == 0, last = i + 2 == k.size();
    if (first && last) u = smooth(u);
    else if (first) u = easeIn(u);
    else if (last) u = easeOut(u);
    return lerp(k[i].progress, k[i + 1].progress, u);
  }
  return 1;
}

}  // namespace

const char* beatName(Beat b) {
  switch (b) {
    case Beat::Lift: return "lift";
    case Beat::Years: return "years";
    case Beat::Title: return "title";
    case Beat::Descend: return "descend";
    case Beat::Loop: return "loop";
    case Beat::Epilogue: return "epilogue";
    case Beat::Done: return "done";
  }
  return "done";
}

SkipTuning defaultSkipTuning() { return SkipTuning(); }

double yearsSeconds(const SkipTuning& t, int gapYears) {
  const auto& pts = t.yearsSecondsByGap;
  if (pts.empty()) return 0;
  const double g = double(gapYears);
  if (g <= pts.front().first) return pts.front().second;
  for (size_t i = 0; i + 1 < pts.size(); ++i) {
    if (g <= pts[i + 1].first) {
      const double span = pts[i + 1].first - pts[i].first;
      const double u = span > 0 ? (g - pts[i].first) / span : 1;
      return lerp(pts[i].second, pts[i + 1].second, u);
    }
  }
  return pts.back().second;
}

int bellStrikes(int gapYears) {
  const int n = (gapYears + 5) / 10;  // one per decade, rounded half up
  return n < 1 ? 1 : (n > 8 ? 8 : n);
}

double wearWindowHash(int buildingId) {
  return double(splitmix(uint64_t(int64_t(buildingId))) >> 11) * (1.0 / 9007199254740992.0);
}

CameraPose liftPose(const SkipInput& in, const SkipTuning& t, double s, double* fade) {
  CameraPose from, to;
  Vec3 dir0;
  liftEnds(in, t, from, to, dir0);
  const double cap = t.liftSeconds * clamp01(t.preRollMaxFraction);
  const double u = std::min(std::max(s, 0.0), cap);
  const double alpha = t.liftSeconds > 0 ? u / t.liftSeconds : 1;
  double f = 0;
  const CameraPose p = move(from, to, alpha, in.reduceMotion, &f);
  if (fade) *fade = f;
  return p;
}

SkipPlan planTimeSkip(const SkipInput& in, const SkipTuning& t) {
  SkipPlan p;
  p.tuning = t;
  p.kind = in.kind;
  p.fromYear = in.fromYear;
  p.toYear = in.kind == SkipKind::Loop ? in.fromYear : std::max(in.toYear, in.fromYear);
  p.gapYears = p.toYear - p.fromYear;
  p.populationBefore = in.populationBefore;
  p.populationAfter = in.populationAfter;
  p.startSeason = ((in.startSeason % 4) + 4) % 4;
  p.endSeason = ((in.endSeason % 4) + 4) % 4;
  p.reduceMotion = in.reduceMotion;
  p.orbitCentre = in.townCentre;

  Vec3 dir0;
  liftEnds(in, t, p.liftFrom, p.overviewFrom, dir0);
  p.orbitDegrees = in.reduceMotion ? 0 : std::min(t.orbitDegreesMax, std::max(t.orbitDegreesMin, t.orbitDegreesPerYear * p.gapYears));
  const Vec3 dirEnd = rotateXY(dir0, p.orbitDegrees);
  p.overviewTo = overviewAt(in, t, dirEnd, in.reduceMotion ? 0 : t.titlePushIn);

  auto addCue = [&p](double time, const char* id, int arg) { p.cues.push_back(Cue{time, id, arg}); };
  double now = 0;
  auto addBeat = [&p, &now](Beat b, double seconds) {
    p.beats.push_back(Segment{b, now, now + std::max(0.0, seconds)});
    now += std::max(0.0, seconds);
  };

  if (in.kind == SkipKind::Loop) {
    // No years pass: an Echo pulse where the life ended, then the birth.
    p.landAt = landPose(in, t, dirXY(in.townCentre, in.birthPlace, dir0));
    addCue(0, "skip.loop", 0);
    addBeat(Beat::Loop, t.loopHoldSeconds);
    p.titleStart = t.loopHoldSeconds * 0.25;
    p.titleEnd = t.loopHoldSeconds;
    addCue(p.titleStart, "skip.title", 0);
    p.skipToTime = now;
    addCue(now, "skip.descend", 0);
    addBeat(Beat::Descend, t.loopDescendSeconds);
    addCue(now, "skip.land", 0);
  } else {
    p.liftSkipped = std::min(std::max(in.preRollSeconds, 0.0), t.liftSeconds * clamp01(t.preRollMaxFraction));
    addCue(0, "skip.lift", 0);
    addBeat(Beat::Lift, t.liftSeconds - p.liftSkipped);

    if (p.gapYears > 0) {
      const double Y = yearsSeconds(t, p.gapYears);
      const double ys = now;
      addCue(ys, "skip.years", int(Y * 1000 + 0.5));
      addBeat(Beat::Years, Y);

      // Headlines: the biggest few inside the gap, then in year order.
      std::vector<int> pick;
      for (size_t i = 0; i < in.headlines.size(); ++i) {
        const SkipHeadline& h = in.headlines[i];
        if (h.year >= p.fromYear && h.year <= p.toYear) pick.push_back(int(i));
      }
      std::stable_sort(pick.begin(), pick.end(), [&in](int a, int b) {
        const SkipHeadline &A = in.headlines[size_t(a)], &B = in.headlines[size_t(b)];
        if (A.significance != B.significance) return A.significance > B.significance;
        return A.fact < B.fact;
      });
      // One card per year (the counter pauses once per year), at most maxCards.
      {
        std::vector<int> kept;
        for (int idx : pick) {
          bool dup = false;
          for (int k : kept) dup = dup || in.headlines[size_t(k)].year == in.headlines[size_t(idx)].year;
          if (!dup && int(kept.size()) < std::max(0, t.maxCards)) kept.push_back(idx);
        }
        pick = kept;
      }
      std::stable_sort(pick.begin(), pick.end(), [&in](int a, int b) {
        const SkipHeadline &A = in.headlines[size_t(a)], &B = in.headlines[size_t(b)];
        if (A.year != B.year) return A.year < B.year;
        return A.fact < B.fact;
      });

      // One dwell per headline year: the counter crawls through it while its card
      // shows. A card that can't start as its year comes up (the one before is
      // still showing, or the years are over) is dropped with its dwell, and the
      // roll is planned again without it.
      struct Dwell { double a, b; int year; };
      for (;;) {
        std::vector<Dwell> dwells;
        const double w = 0.4 / double(p.gapYears);
        double prev = 0;
        for (int idx : pick) {
          const int year = in.headlines[size_t(idx)].year;
          const double ph = double(year - p.fromYear) / double(p.gapYears);
          const double a = std::max(prev, ph - w);
          const double b = std::max(a, std::min(1.0, ph + w));
          dwells.push_back(Dwell{a, b, year});
          prev = b;
        }
        const double D = dwells.empty() ? 0 : std::min(t.headlineDwellSeconds, Y * t.dwellMaxShare);
        double dwellSpan = 0;
        for (const Dwell& d : dwells) dwellSpan += d.b - d.a;
        const double rollTime = Y - D * double(dwells.size());
        const double rollSpan = 1 - dwellSpan;
        const double rate = rollSpan > 1e-9 ? rollTime / rollSpan : 0;  // seconds per unit of progress

        std::vector<double> dwellStart(dwells.size(), ys);
        p.yearKeys.clear();
        p.yearKeys.push_back(YearKey{ys, 0});
        double tk = ys, pk = 0;
        for (size_t i = 0; i < dwells.size(); ++i) {
          tk += rate * (dwells[i].a - pk);
          pk = dwells[i].a;
          if (tk > p.yearKeys.back().t || pk > p.yearKeys.back().progress) p.yearKeys.push_back(YearKey{tk, pk});
          dwellStart[i] = tk;
          tk += D;
          pk = dwells[i].b;
          p.yearKeys.push_back(YearKey{tk, pk});
        }
        if (pk < 1 || p.yearKeys.size() == 1) p.yearKeys.push_back(YearKey{ys + Y, 1});
        p.yearKeys.back().t = ys + Y;  // exact end, whatever rounding did
        p.yearKeys.back().progress = 1;

        p.cards.clear();
        double lastEnd = -1e9;
        int drop = -1;
        for (size_t i = 0; i < pick.size(); ++i) {
          const double start = dwellStart[i];
          const double endAt = std::min(start + t.cardSeconds, ys + Y);  // never under the title
          if (start < lastEnd + t.cardGapSeconds || endAt - start < 1.0) {
            drop = int(i);
            break;
          }
          HeadlineCard c;
          c.start = start;
          c.end = endAt;
          c.headline = pick[i];
          c.fact = in.headlines[size_t(pick[i])].fact;
          c.year = dwells[i].year;
          p.cards.push_back(c);
          lastEnd = c.end;
        }
        if (drop < 0) break;
        pick.erase(pick.begin() + drop);
      }
      for (size_t i = 0; i < p.cards.size(); ++i) addCue(p.cards[i].start, "skip.headline", int(i));

      // Bells: one per decade, spread evenly across the years.
      int n = bellStrikes(p.gapYears);
      double spacing = Y / double(n + 1);
      if (spacing < t.bellMinSpacingSeconds && t.bellMinSpacingSeconds > 0) {
        n = std::max(1, int(Y / t.bellMinSpacingSeconds) - 1);
        spacing = Y / double(n + 1);
      }
      for (int k = 0; k < n; ++k) addCue(ys + spacing * double(k + 1), "skip.bell", k);

      // Buildings: each wears across its own window, so the town doesn't fade in unison.
      const double spread = clamp01(t.wearSpread);
      for (const SkipBuilding& b : in.buildings) {
        BuildingTrack tr;
        tr.id = b.id;
        tr.wearBefore = b.wearBefore;
        tr.wearAfter = b.wearAfter;
        tr.start = ys + Y * spread * wearWindowHash(b.id);
        tr.end = tr.start + Y * (1 - spread);
        tr.stageAt = 0.5 * (tr.start + tr.end);
        p.buildings.push_back(tr);
      }
    }

    p.titleStart = now;
    addCue(now, in.kind == SkipKind::RunEnd ? "skip.nobody_left" : "skip.title", p.gapYears);
    addBeat(Beat::Title, t.titleSeconds);
    p.titleEnd = now;
    p.skipToTime = now;
    if (in.kind == SkipKind::RunEnd) {
      addBeat(Beat::Epilogue, t.epilogueSeconds);
      addCue(now, "skip.end", 0);
    } else {
      p.landAt = landPose(in, t, dirEnd);
      addCue(now, "skip.descend", 0);
      addBeat(Beat::Descend, t.descendSeconds);
      addCue(now, "skip.land", 0);
    }
  }

  // Buildings that got no window (a loop, or no years): already as they are after.
  if (p.buildings.empty()) {
    for (const SkipBuilding& b : in.buildings) {
      BuildingTrack tr;
      tr.id = b.id;
      tr.wearBefore = b.wearBefore;
      tr.wearAfter = b.wearAfter;
      p.buildings.push_back(tr);
    }
  }

  const double ss = p.gapYears > 0 ? std::min(double(p.gapYears), std::max(0.0, t.seasonYearsCap)) * 4.0 : 0.0;
  p.seasonSpan = p.gapYears > 0 ? ss + double(((p.endSeason - p.startSeason) % 4 + 4) % 4) : 0.0;
  p.duration = now;
  std::stable_sort(p.cues.begin(), p.cues.end(), [](const Cue& a, const Cue& b) { return a.time < b.time; });
  return p;
}

double buildingWearAt(const SkipPlan& plan, size_t index, double t) {
  if (index >= plan.buildings.size()) return 0;
  const BuildingTrack& b = plan.buildings[index];
  if (t >= b.end) return b.wearAfter;
  if (t <= b.start) return b.wearBefore;
  return lerp(b.wearBefore, b.wearAfter, smooth((t - b.start) / (b.end - b.start)));
}

std::vector<Cue> cuesBetween(const SkipPlan& plan, double t0, double t1) {
  std::vector<Cue> out;
  for (const Cue& c : plan.cues)
    if ((c.time > t0 || (t0 < 0 && c.time >= 0)) && c.time <= t1) out.push_back(c);
  return out;
}

SkipFrame sampleTimeSkip(const SkipPlan& p, double t) {
  const SkipTuning& tu = p.tuning;
  SkipFrame f;
  t = std::min(std::max(t, 0.0), p.duration);
  f.time = t;
  f.sequenceAlpha = p.duration > 0 ? t / p.duration : 1;
  const Segment* seg = segmentAt(p, t);
  if (!seg) {
    f.beat = Beat::Done;
    return f;
  }
  f.beat = (t >= p.duration && p.duration > 0) ? Beat::Done : seg->beat;
  const double len = seg->end - seg->start;
  f.beatAlpha = len > 0 ? clamp01((t - seg->start) / len) : 1;

  f.yearsProgress = p.yearKeys.empty() ? (p.kind == SkipKind::Loop ? 0 : (t >= p.titleStart ? 1 : 0)) : yearsProgressAt(p, t);
  const double prog = f.yearsProgress;
  f.yearShown = p.fromYear + int(std::floor(prog * double(p.gapYears) + 0.5));
  f.yearShown = std::min(std::max(f.yearShown, p.fromYear), p.toYear);
  f.populationShown = int(std::floor(lerp(double(p.populationBefore), double(p.populationAfter), prog) + 0.5));
  f.seasonPhase = wrap4(double(p.startSeason) + prog * p.seasonSpan);
  f.titleVisible = t >= p.titleStart && t < p.titleEnd;

  for (size_t i = 0; i < p.cards.size(); ++i) {
    const HeadlineCard& c = p.cards[i];
    if (t >= c.start && t < c.end) {
      f.card = int(i);
      const double in = 0.25, out = 0.35;
      f.cardAlpha = std::min(clamp01((t - c.start) / in), clamp01((c.end - t) / out));
    }
  }

  const double E = clamp01(tu.echoDuringYears);
  const Beat b = seg->beat;
  const double a = f.beatAlpha;
  double fade = 0;
  switch (b) {
    case Beat::Lift: {
      const double full = tu.liftSeconds > 0 ? (p.liftSkipped + (t - seg->start)) / tu.liftSeconds : 1;
      f.echo = E * smooth(full);
      f.oldGrade = 1 - f.echo;
      f.newGrade = 0;
      f.camera = move(p.liftFrom, p.overviewFrom, full, p.reduceMotion, &fade);
      break;
    }
    case Beat::Years: {
      f.echo = E;
      f.oldGrade = p.kind == SkipKind::RunEnd ? 1 - E : (1 - E) * (1 - prog);
      f.newGrade = p.kind == SkipKind::RunEnd ? 0 : (1 - E) * prog;
      const CameraPose start = p.overviewFrom;
      if (p.reduceMotion) {
        f.camera = start;
      } else {
        const double ang = p.orbitDegrees * smooth(a);
        const Vec3 d0 = dirXY(p.orbitCentre, start.position, Vec3{0, -1, 0});
        const Vec3 d = rotateXY(d0, ang);
        const double r = std::sqrt((start.position.x - p.orbitCentre.x) * (start.position.x - p.orbitCentre.x) +
                                   (start.position.y - p.orbitCentre.y) * (start.position.y - p.orbitCentre.y));
        CameraPose c = start;
        c.position = {p.orbitCentre.x + d.x * r, p.orbitCentre.y + d.y * r, start.position.z};
        c.focusCm = dist(c.position, c.target);
        f.camera = c;
      }
      break;
    }
    case Beat::Title: {
      f.echo = E;
      f.oldGrade = p.kind == SkipKind::RunEnd ? 1 - E : 0;
      f.newGrade = p.kind == SkipKind::RunEnd ? 0 : 1 - E;
      // From the end of the orbit, creep in to overviewTo.
      CameraPose from = p.overviewTo;
      if (!p.reduceMotion && p.gapYears > 0) {
        const Vec3 d = dirXY(p.orbitCentre, p.overviewTo.position, Vec3{0, -1, 0});
        const double r = std::sqrt((p.overviewFrom.position.x - p.orbitCentre.x) * (p.overviewFrom.position.x - p.orbitCentre.x) +
                                   (p.overviewFrom.position.y - p.orbitCentre.y) * (p.overviewFrom.position.y - p.orbitCentre.y));
        from.position = {p.orbitCentre.x + d.x * r, p.orbitCentre.y + d.y * r, p.overviewFrom.position.z};
        from.focusCm = dist(from.position, from.target);
      } else if (p.gapYears == 0) {
        from = p.overviewFrom;
      }
      const CameraPose to = p.gapYears > 0 ? p.overviewTo : p.overviewFrom;
      f.camera = p.reduceMotion ? to : lerpPose(from, to, smooth(a), smooth(a));
      break;
    }
    case Beat::Descend: {
      const CameraPose from = p.kind == SkipKind::Loop ? p.liftFrom : (p.gapYears > 0 ? p.overviewTo : p.overviewFrom);
      if (p.kind == SkipKind::Loop) {
        f.echo = 0;
        f.oldGrade = 0;
        f.newGrade = 1;
      } else {
        f.echo = E * (1 - smooth(a));
        f.oldGrade = 0;
        f.newGrade = 1 - f.echo;
      }
      f.camera = move(from, p.landAt, a, p.reduceMotion, &fade);
      break;
    }
    case Beat::Loop: {
      // Echo swells and falls; the old grade hands over to the new at the peak.
      f.echo = 4 * a * (1 - a);
      f.oldGrade = a < 0.5 ? 1 - f.echo : 0;
      f.newGrade = a < 0.5 ? 0 : 1 - f.echo;
      CameraPose c = p.liftFrom;
      if (!p.reduceMotion) c.position = lerpV(p.liftFrom.position, p.liftFrom.target, 0.08 * smooth(a));  // a slow push-in
      c.focusCm = dist(c.position, c.target);
      f.camera = c;
      break;
    }
    case Beat::Epilogue: {
      f.echo = E * (1 - smooth(a));
      f.oldGrade = 1 - f.echo;
      f.newGrade = 0;
      const CameraPose from = p.gapYears > 0 ? p.overviewTo : p.overviewFrom;
      CameraPose c = from;
      if (!p.reduceMotion) {
        const double k = 1 + 0.25 * smooth(a);
        c.position = add(p.orbitCentre, scale({from.position.x - p.orbitCentre.x, from.position.y - p.orbitCentre.y, from.position.z - p.orbitCentre.z}, k));
        c.focusCm = dist(c.position, c.target);
      }
      f.camera = c;
      fade = smooth(a);
      break;
    }
    case Beat::Done:
      break;
  }
  if (f.beat == Beat::Done) {
    if (p.kind == SkipKind::RunEnd) fade = 1;
    else fade = 0;
  }
  f.fade = fade;
  return f;
}

// --- tuning JSON ------------------------------------------------------------

namespace {

struct Field {
  const char* name;
  double* d;
  int* i;
};

std::vector<Field> fields(SkipTuning& t) {
  return {
      {"liftSeconds", &t.liftSeconds, nullptr},
      {"titleSeconds", &t.titleSeconds, nullptr},
      {"descendSeconds", &t.descendSeconds, nullptr},
      {"loopHoldSeconds", &t.loopHoldSeconds, nullptr},
      {"loopDescendSeconds", &t.loopDescendSeconds, nullptr},
      {"epilogueSeconds", &t.epilogueSeconds, nullptr},
      {"preRollMaxFraction", &t.preRollMaxFraction, nullptr},
      {"maxCards", nullptr, &t.maxCards},
      {"cardSeconds", &t.cardSeconds, nullptr},
      {"cardGapSeconds", &t.cardGapSeconds, nullptr},
      {"headlineDwellSeconds", &t.headlineDwellSeconds, nullptr},
      {"dwellMaxShare", &t.dwellMaxShare, nullptr},
      {"seasonYearsCap", &t.seasonYearsCap, nullptr},
      {"wearSpread", &t.wearSpread, nullptr},
      {"echoDuringYears", &t.echoDuringYears, nullptr},
      {"startBoomCm", &t.startBoomCm, nullptr},
      {"startHeightCm", &t.startHeightCm, nullptr},
      {"endBoomCm", &t.endBoomCm, nullptr},
      {"endHeightCm", &t.endHeightCm, nullptr},
      {"targetHeightCm", &t.targetHeightCm, nullptr},
      {"overviewDistance", &t.overviewDistance, nullptr},
      {"overviewHeight", &t.overviewHeight, nullptr},
      {"titlePushIn", &t.titlePushIn, nullptr},
      {"orbitDegreesPerYear", &t.orbitDegreesPerYear, nullptr},
      {"orbitDegreesMin", &t.orbitDegreesMin, nullptr},
      {"orbitDegreesMax", &t.orbitDegreesMax, nullptr},
      {"fovClose", &t.fovClose, nullptr},
      {"fovOverview", &t.fovOverview, nullptr},
      {"fstopClose", &t.fstopClose, nullptr},
      {"fstopOverview", &t.fstopOverview, nullptr},
      {"bellMinSpacingSeconds", &t.bellMinSpacingSeconds, nullptr},
  };
}

std::string num(double v) {
  char buf[64];
  std::snprintf(buf, sizeof buf, "%.10g", v);
  return buf;
}

struct Reader {
  const std::string& s;
  size_t i = 0;
  std::string err;
  void ws() {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) ++i;
  }
  bool eat(char c) {
    ws();
    if (i < s.size() && s[i] == c) {
      ++i;
      return true;
    }
    return false;
  }
  bool expect(char c) {
    if (eat(c)) return true;
    if (err.empty()) err = std::string("expected '") + c + "' at byte " + std::to_string(i);
    return false;
  }
  bool str(std::string& out) {
    if (!expect('"')) return false;
    out.clear();
    while (i < s.size() && s[i] != '"') {
      if (s[i] == '\\' && i + 1 < s.size()) ++i;
      out += s[i++];
    }
    return expect('"');
  }
  bool number(double& out) {
    ws();
    const char* begin = s.c_str() + i;
    char* end = nullptr;
    out = std::strtod(begin, &end);
    if (end == begin) {
      err = "expected a number at byte " + std::to_string(i);
      return false;
    }
    i += size_t(end - begin);
    return true;
  }
};

}  // namespace

std::string tuningToJson(const SkipTuning& in) {
  SkipTuning t = in;
  std::string o = "{\n";
  o += "  \"_doc\": \"Time-skip sequence tuning (Cinematics, CIN-01). Seconds unless named otherwise; distances in cm; "
       "overviewDistance/overviewHeight are multiples of the town radius. yearsSecondsByGap = [gap years, seconds of the "
       "years roll] points, linear between, clamped; it must match Audio's 'The Years' cue. Regenerate with "
       "its_history_cinematics_proto --dump-tuning.\",\n";
  o += "  \"yearsSecondsByGap\": [";
  for (size_t k = 0; k < t.yearsSecondsByGap.size(); ++k) {
    o += (k ? ", [" : "[") + num(t.yearsSecondsByGap[k].first) + ", " + num(t.yearsSecondsByGap[k].second) + "]";
  }
  o += "],\n";
  const std::vector<Field> fs = fields(t);
  for (size_t k = 0; k < fs.size(); ++k) {
    o += "  \"" + std::string(fs[k].name) + "\": " + (fs[k].d ? num(*fs[k].d) : std::to_string(*fs[k].i));
    o += k + 1 < fs.size() ? ",\n" : "\n";
  }
  o += "}\n";
  return o;
}

bool applyTuningJson(const std::string& text, SkipTuning& out, std::string& error) {
  SkipTuning t = out;
  std::vector<Field> fs = fields(t);
  Reader r{text, 0, std::string()};
  if (!r.expect('{')) {
    error = r.err;
    return false;
  }
  if (!r.eat('}')) {
    for (;;) {
      std::string key;
      if (!r.str(key) || !r.expect(':')) break;
      if (key == "_doc") {
        std::string ignored;
        if (!r.str(ignored)) break;
      } else if (key == "yearsSecondsByGap") {
        std::vector<std::pair<double, double>> pts;
        if (!r.expect('[')) break;
        if (!r.eat(']')) {
          for (;;) {
            double g = 0, s = 0;
            if (!r.expect('[') || !r.number(g) || !r.expect(',') || !r.number(s) || !r.expect(']')) break;
            if (!std::isfinite(g) || !std::isfinite(s)) {
              r.err = "yearsSecondsByGap: numbers must be finite";
              break;
            }
            if (!pts.empty() && g <= pts.back().first) {
              r.err = "yearsSecondsByGap: gaps must rise";
              break;
            }
            if (s < 0) {
              r.err = "yearsSecondsByGap: seconds must be >= 0";
              break;
            }
            pts.push_back({g, s});
            if (r.eat(']')) break;
            if (!r.expect(',')) break;
          }
        }
        if (!r.err.empty()) break;
        if (pts.empty()) {
          r.err = "yearsSecondsByGap: needs at least one point";
          break;
        }
        t.yearsSecondsByGap = pts;
      } else {
        Field* f = nullptr;
        for (Field& c : fs)
          if (key == c.name) f = &c;
        if (!f) {
          r.err = "unknown key \"" + key + "\"";
          break;
        }
        double v = 0;
        if (!r.number(v)) break;
        if (!std::isfinite(v) || v < 0) {
          r.err = key + " must be >= 0";
          break;
        }
        if (f->i && v > 8) {
          r.err = key + " must be 0..8";
          break;
        }
        if (f->d) *f->d = v;
        else *f->i = int(v);
      }
      if (r.eat('}')) break;
      if (!r.expect(',')) break;
    }
  }
  if (!r.err.empty()) {
    error = r.err;
    return false;
  }
  if (t.maxCards > 8) {
    error = "maxCards must be 0..8";
    return false;
  }
  out = t;
  return true;
}

}  // namespace ihcine
