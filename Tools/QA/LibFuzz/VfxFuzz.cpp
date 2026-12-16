// Edge inputs for Libs/VFX (ambient fields, particles, Echo glow, chimney smoke, time-skip layer, maths).
#include "Common.h"

#include "ItsHistoryVFX/Effects.h"

using namespace ihv;

namespace {

const std::vector<qa::Known> kKnown = {
    {"VFX-1", "a NaN or infinite time/season/hour/ambientScale reaches int64_t(NaN) in frac() or roundd() (UB): "
              "evaluateAmbient, evaluateField, evaluateSmoke, smokePuffs and evaluateTimeSkip all route through them"},
    {"VFX-2", "smokePuffs re-lays every puff when the puff count changes: age = wrap(t + offset + j*life/n), so when "
              "use (hour, season, rain) moves n by one, all puffs of the chimney jump to new heights in one frame"},
    {"VFX-3", "evaluateEcho: a NaN distanceCm gives a NaN intensity (smoothstep/clamp01 let NaN through), and NaN > 0.002 "
              "is false so it is silently invisible"},
    {"VFX-6", "evaluateEcho: strength > 100 (EchoInput says 0..100, but nothing clamps it) sheds more motes than the "
              "strength-100 maximum: motesPerSec * strength / 100"},
    {"VFX-4", "Math.h promises sin/cos 'to ~1e-9'; the degree-11 polynomial is off by up to ~6e-8 (Math.cpp's own comment)"},
    {"VFX-5", "chimney smoke steps at the banked-fire edges: use jumps from offPeak to nightUse at nightStartHour (22:30) and "
              "back at nightEndHour (5:00) instead of blending"},
};

bool rgb01(const Rgb& c) { return qa::in01(c.r) && qa::in01(c.g) && qa::in01(c.b); }

void ambient(qa::Harness& h, const Config& c) {
  qa::SplitMix rng(0xF1E1D);
  for (int iter = 0; iter < 20000; ++iter) {
    Scene s;
    s.season = iter % 5 == 0 ? rng.edgy(0, 4) : rng.range(-8, 12);
    s.night = rng.edgy(0, 1);
    s.upkeep = rng.edgy(0, 1);
    s.weather.rain = rng.edgy(0, 1);
    s.weather.snow = rng.edgy(0, 1);
    s.weather.fog = rng.edgy(0, 1);
    s.weather.wind = rng.edgy(0, 1);
    s.weather.windDirDeg = rng.edgy(0, 360);
    s.quality = rng.irange(-3, 7);
    s.seasonBlur = rng.range(0, 1);
    s.ambientScale = iter % 7 == 0 ? rng.edgy(0, 2) : rng.range(0, 2);
    // Doubles that are finite but huge pass wrap/frac; NaN and inf are VFX-1.
    if (!qa::finite(s.season) || std::fabs(s.weather.windDirDeg) > 1e15 || std::fabs(s.season) > 1e15 ||
        !qa::finite(s.ambientScale) || s.ambientScale > 1e6)
      continue;
    const Ambient a = evaluateAmbient(c, s);
    char id[220];
    std::snprintf(id, sizeof id, "evaluateAmbient(season=%g night=%g upkeep=%g rain=%g snow=%g fog=%g wind=%g dir=%g q=%d blur=%g scale=%g)",
                  s.season, s.night, s.upkeep, s.weather.rain, s.weather.snow, s.weather.fog, s.weather.wind, s.weather.windDirDeg,
                  s.quality, s.seasonBlur, s.ambientScale);
    const int q = s.quality < 0 ? 0 : (s.quality > 3 ? 3 : s.quality);
    const double budget = double(c.quality.budget) * c.quality.scale[q];
    int sum = 0;
    for (int k = 0; k < kKindCount; ++k) {
      h.check(qa::in01(a.fields[k].intensity) && a.fields[k].count >= 0, "ambient.range", nullptr, "%s: %s intensity %g count %d", id,
              kindName(Kind(k)), a.fields[k].intensity, a.fields[k].count);
      sum += a.fields[k].count;
    }
    h.check(sum == a.total, "ambient.total", nullptr, "%s: total %d, sum %d", id, a.total, sum);
    h.check(a.total <= int(budget + 0.5) + kKindCount / 2, "ambient.budget", nullptr, "%s: total %d over budget %g", id, a.total, budget);
    h.check(a.fields[int(Kind::Embers)].count == 0, "ambient.noEmbers", nullptr, "%s: embers are never ambient", id);
    const double wl = std::sqrt(a.windX * a.windX + a.windY * a.windY);
    h.check(wl <= 1.0 + 1e-6, "ambient.wind", nullptr, "%s: wind vector length %g", id, wl);
    if (s.night == 1.0)
      for (int k = 0; k < kKindCount; ++k)
        if (c.rules[size_t(k)].daylight > 0)
          h.check(a.fields[k].intensity == 0, "ambient.dayOnly", nullptr, "%s: %s at deep night", id, kindName(Kind(k)));
    if (s.night == 0.0)
      for (int k = 0; k < kKindCount; ++k)
        if (c.rules[size_t(k)].daylight < 0)
          h.check(a.fields[k].intensity == 0, "ambient.nightOnly", nullptr, "%s: %s at noon", id, kindName(Kind(k)));
    if (!(s.weather.rain > 0))
      h.check(a.fields[int(Kind::Rain)].count == 0, "ambient.rainNeedsRain", nullptr, "%s: rain without rain", id);
    const Ambient b = evaluateAmbient(c, s);
    h.check(b.total == a.total && qa::same(b.windX, a.windX), "ambient.deterministic", nullptr, "%s", id);
  }
  if (h.probe("VFX-1", "evaluateAmbient(defaultConfig(), Scene{season = NaN}) / Scene{ambientScale = inf}")) {
    Scene s;
    s.season = qa::kNaN;
    evaluateAmbient(c, s);
    s.season = 0;
    s.ambientScale = qa::kInf;
    const Ambient a = evaluateAmbient(c, s);
    h.probed("VFX-1", a.total < 0, "counts went negative");
  }
}

void fields(qa::Harness& h, const Config& c) {
  std::vector<Particle> out;
  for (int k = -1; k <= kKindCount; ++k) {
    const Kind kind = Kind(k);
    const int maxC = k >= 0 && k < kKindCount ? c.fields[size_t(k)].maxCount : 0;
    for (int count : {-5, 0, 1, 64, maxC, 2 * maxC, 2 * maxC + 7, 1 << 20}) {
      for (double t : {0.0, 0.016, 37.5, -12.0, 3600.0 * 24 * 365, 1e9}) {
        for (double cam : {0.0, 1234.5, -1e7, 1e12}) {
          evaluateField(c, kind, count, 7, t, cam, -cam, cam * 0.01, 0.6, -0.8, out);
          const size_t want = (k < 0 || k >= kKindCount || count <= 0) ? 0 : size_t(std::min(count, 2 * maxC));
          h.check(out.size() == want, "field.count", nullptr, "evaluateField(kind=%d count=%d) gave %zu, want %zu", k, count, out.size(),
                  want);
          if (k < 0 || k >= kKindCount || out.empty()) continue;
          const FieldDef& f = c.fields[size_t(k)];
          const double camZ = cam * 0.01;
          for (size_t i = 0; i < out.size(); i += 1 + out.size() / 200) {
            const Particle& p = out[i];
            const bool inBox = std::fabs(p.x - cam) <= f.boxXY * 0.5 + 1e-3 * std::max(1.0, std::fabs(cam)) * 1e-6 + 1e-6 &&
                               std::fabs(p.y + cam) <= f.boxXY * 0.5 + 1e-6 + 1e-9 * std::fabs(cam) &&
                               p.z >= camZ + f.boxZOffset - 1e-6 && p.z <= camZ + f.boxZOffset + f.boxZ + 1e-6;
            h.check(inBox, "field.inBox", nullptr, "kind %s t=%g cam=%g particle %zu at (%g, %g, %g)", kindName(kind), t, cam, i, p.x,
                    p.y, p.z);
            h.check(qa::in01(p.alpha) && rgb01(p.colour) && qa::finite(p.yaw) && qa::finite(p.pitch) && qa::finite(p.roll) &&
                        p.scaleX > 0 && p.scaleY > 0 && p.emissive >= 0,
                    "field.values", nullptr, "kind %s t=%g particle %zu: alpha %g scale %g/%g", kindName(kind), t, i, p.alpha, p.scaleX,
                    p.scaleY);
          }
        }
      }
    }
  }
  // Moving the camera a little must not move particles (the box wraps in world space).
  for (int k = 0; k < kKindCount; ++k) {
    std::vector<Particle> a, b;
    evaluateField(c, Kind(k), 500, 3, 12.25, 1000, 2000, 300, 0.3, 0.1, a);
    evaluateField(c, Kind(k), 500, 3, 12.25, 1001, 2000.5, 300.25, 0.3, 0.1, b);
    size_t still = 0;
    for (size_t i = 0; i < a.size() && i < b.size(); ++i)
      still += std::fabs(a[i].x - b[i].x) < 1e-6 && std::fabs(a[i].y - b[i].y) < 1e-6 && std::fabs(a[i].z - b[i].z) < 1e-6;
    h.check(a.size() == b.size() && still >= a.size() * 95 / 100, "field.worldStable", nullptr,
            "kind %s: only %zu of %zu particles stayed put when the camera moved 1 cm", kindName(Kind(k)), still, a.size());
    std::vector<Particle> again;
    evaluateField(c, Kind(k), 500, 3, 12.25, 1000, 2000, 300, 0.3, 0.1, again);
    bool same = again.size() == a.size();
    for (size_t i = 0; same && i < a.size(); ++i) same = qa::same(a[i].x, again[i].x) && qa::same(a[i].emissive, again[i].emissive);
    h.check(same, "field.deterministic", nullptr, "kind %s", kindName(Kind(k)));
  }
  if (h.probe("VFX-1", "evaluateField(defaultConfig(), Kind::Rain, 10, 1, t = NaN, ...)")) {
    evaluateField(c, Kind::Rain, 10, 1, qa::kNaN, 0, 0, 0, 0, 0, out);
    evaluateField(c, Kind::Rain, 10, 1, qa::kInf, 0, 0, 0, 0, 0, out);
    h.probed("VFX-1", false, "evaluateField with NaN/inf time");
  }
}

void echo(qa::Harness& h, const Config& c) {
  const int strengths[] = {std::numeric_limits<int>::min(), -1, 0, 9, 10, 11, 59, 60, 99, 100, 101, 1000, std::numeric_limits<int>::max()};
  const double dists[] = {-1, 0, 400, 1000, 3500, 3501, 1e9, -1e9, qa::kInf};
  const double seen[] = {-1, 0, 0.3, 1.2, 2.399, 2.4, 1e9};
  const double times[] = {0, 0.9, 1.8, 3.6, 1e6, -5, 1e12};
  for (int s : strengths) {
    for (int k = -1; k <= 5; ++k) {
      for (double d : dists) {
        for (double sn : seen) {
          for (bool rm : {false, true}) {
            EchoInput in;
            in.strength = s;
            in.kind = EchoKind(k);
            in.objectId = uint64_t(s) * 31 + uint64_t(k);
            in.distanceCm = d;
            in.secondsSinceSeen = sn;
            in.reduceMotion = rm;
            double first = -1;
            for (double t : times) {
              in.timeSec = t;
              const EchoGlow g = evaluateEcho(c, in);
              char id[200];
              std::snprintf(id, sizeof id, "evaluateEcho(strength=%d kind=%d dist=%g seen=%g rm=%d t=%g)", s, k, d, sn, int(rm), t);
              h.check(qa::in01(g.intensity) && g.visible == (g.intensity > 0.002) && rgb01(g.colour) && g.rimWidth >= 0, "echo.range",
                      nullptr, "%s: intensity %g visible %d", id, g.intensity, int(g.visible));
              h.check(g.motesPerSec >= 0 && g.motesPerSec <= c.echo.motesPerSec + 1e-12, "echo.motes", s > 100 ? "VFX-6" : nullptr,
                      "%s: %g motes/s (max %g at strength 100)", id, g.motesPerSec, c.echo.motesPerSec);
              if (rm) {
                h.check(g.motesPerSec == 0, "echo.reduceMotionMotes", nullptr, "%s: motes with reduce motion", id);
                if (first < 0) first = g.intensity;
                h.check(g.intensity == first, "echo.reduceMotionSteady", nullptr, "%s: pulses with reduce motion", id);
              }
              if (s < c.echo.minStrength) h.check(!g.visible, "echo.belowMin", nullptr, "%s: visible below minStrength", id);
              if (d >= c.echo.farCm) h.check(!g.visible, "echo.far", nullptr, "%s: visible beyond farCm", id);
            }
          }
        }
      }
    }
  }
  EchoInput nan;
  nan.strength = 80;
  nan.distanceCm = qa::kNaN;
  const EchoGlow g = evaluateEcho(c, nan);
  h.check(qa::in01(g.intensity), "echo.nanDistance", "VFX-3", "evaluateEcho(strength=80, distanceCm=NaN).intensity = %g", g.intensity);
}

void smoke(qa::Harness& h, const Config& c) {
  qa::SplitMix rng(0x5E0);
  std::vector<Puff> puffs;
  int active = 0;
  for (int iter = 0; iter < 20000; ++iter) {
    SmokeInput in;
    in.buildingId = iter % 10 == 0 ? (rng.next() & 1 ? ~0ull : 0ull) : rng.next();
    in.occupied = rng.next() % 5 != 0;
    in.hasChimney = rng.next() % 7 != 0;
    in.condition = rng.edgy(0, 100);
    in.season = rng.range(-8, 12);
    in.hour = iter % 3 == 0 ? rng.range(-48, 72) : rng.range(0, 24);
    in.weather.rain = rng.edgy(0, 1);
    in.weather.wind = rng.edgy(0, 1);
    in.weather.windDirDeg = rng.range(-720, 720);
    const Smoke s = evaluateSmoke(c, in);
    char id[200];
    std::snprintf(id, sizeof id, "evaluateSmoke(id=%" PRIu64 " occ=%d chimney=%d cond=%g season=%g hour=%g rain=%g wind=%g)", in.buildingId,
                  int(in.occupied), int(in.hasChimney), in.condition, in.season, in.hour, in.weather.rain, in.weather.wind);
    h.check(qa::in01(s.use) && s.puffsPerSec >= 0 && qa::finite(s.riseCmPerSec) && rgb01(s.colour), "smoke.range", nullptr,
            "%s: use %g puffs %g rise %g", id, s.use, s.puffsPerSec, s.riseCmPerSec);
    if (!in.occupied || !in.hasChimney || !hasFireplace(c, in.buildingId))
      h.check(!s.active, "smoke.noFire", nullptr, "%s: smoke without a fire", id);
    const double drift = std::sqrt(s.driftX * s.driftX + s.driftY * s.driftY);
    h.check(drift <= c.smoke.windLeanCmPerSec + 1e-6, "smoke.drift", nullptr, "%s: drift %g", id, drift);
    active += s.active;
    for (double t : {0.0, 3.5, 1e6, -10.0}) {
      smokePuffs(c, s, in.buildingId, t, puffs);
      h.check(s.active || puffs.empty(), "puffs.inactive", nullptr, "%s: puffs from a cold chimney", id);
      h.check(int(puffs.size()) <= c.smoke.maxPuffs, "puffs.max", nullptr, "%s: %zu puffs", id, puffs.size());
      for (const Puff& p : puffs)
        h.check(qa::in01(p.alpha) && p.scale > 0 && qa::finite(p.x) && qa::finite(p.z) && p.z >= 0, "puffs.values", nullptr,
                "%s t=%g: puff alpha %g scale %g z %g", id, t, p.alpha, p.scale, p.z);
    }
    const Smoke again = evaluateSmoke(c, in);
    h.check(again.active == s.active && qa::same(again.use, s.use), "smoke.deterministic", nullptr, "%s", id);
  }
  h.check(active > 1000, "smoke.someActive", nullptr, "only %d of 20000 chimneys smoked", active);

  // Summer is fireless; winter nights are banked; the clock and the season wheel wrap.
  uint64_t fireId = 0;
  while (!hasFireplace(c, fireId)) ++fireId;
  SmokeInput in;
  in.buildingId = fireId;
  in.occupied = true;
  in.season = 1.2;
  in.hour = 12;
  h.check(!evaluateSmoke(c, in).active, "smoke.summer", nullptr, "smoke in summer at noon");
  in.season = 3.2;
  for (double hr : {0.0, 6.0, 7.5, 13.0, 18.5, 23.0}) {
    in.hour = hr;
    const Smoke a = evaluateSmoke(c, in);
    in.hour = hr + 24;
    const Smoke b = evaluateSmoke(c, in);
    in.hour = hr - 48;
    const Smoke d = evaluateSmoke(c, in);
    h.check(std::fabs(a.use - b.use) < 1e-9 && std::fabs(a.use - d.use) < 1e-9, "smoke.hourWraps", nullptr, "hour %g vs +24/-48", hr);
  }
  // Use must not step at the banked-fire window edges.
  for (double edge : {c.smoke.nightStartHour, c.smoke.nightEndHour}) {
    in.hour = edge - 1e-6;
    const Smoke a = evaluateSmoke(c, in);
    in.hour = edge + 1e-6;
    const Smoke b = evaluateSmoke(c, in);
    h.check(std::fabs(a.use - b.use) < 0.01, "smoke.nightEdge", "VFX-5", "winter use at %.6f h: %.3f, just after: %.3f", edge, a.use,
            b.use);
  }
  // Puff positions must be continuous when the puff count changes by one.
  {
    Smoke s;
    s.active = true;
    s.use = 0.6;
    s.riseCmPerSec = 120;
    s.puffsPerSec = 14.5 / c.smoke.puffLifeSec + 1e-9;  // n = round(14.5) = 15
    std::vector<Puff> a, b;
    smokePuffs(c, s, fireId, 10.0, a);
    s.puffsPerSec = 14.5 / c.smoke.puffLifeSec - 1e-9;  // n = 14
    smokePuffs(c, s, fireId, 10.0, b);
    int moved = 0;
    for (const Puff& p : b) {
      double best = 1e300;
      for (const Puff& q : a) best = std::min(best, std::fabs(p.z - q.z) + std::fabs(p.x - q.x));
      moved += best > 20;
    }
    h.check(moved <= 1, "puffs.countChange", "VFX-2", "smokePuffs(t=10) with puffsPerSec %.9f -> %.9f (n %zu -> %zu): %d of %zu puffs jump more than 20 cm",
            14.5 / c.smoke.puffLifeSec + 1e-9, 14.5 / c.smoke.puffLifeSec - 1e-9, a.size(), b.size(), moved, b.size());
  }
  if (h.probe("VFX-1", "evaluateSmoke(hour = NaN) / smokePuffs(t = NaN)")) {
    in.hour = qa::kNaN;
    const Smoke s = evaluateSmoke(c, in);
    smokePuffs(c, s, fireId, qa::kNaN, puffs);
    h.probed("VFX-1", false, "smoke with NaN hour/time");
  }
}

void timeSkip(qa::Harness& h, const Config& c) {
  qa::SplitMix rng(0x71E);
  for (int iter = 0; iter < 20000; ++iter) {
    SkipFrame f;
    f.sequenceAlpha = rng.edgy(0, 1);
    f.yearsProgress = rng.edgy(0, 1);
    f.gapYears = iter % 4 == 0 ? qa::edgeInts()[size_t(iter / 4) % qa::edgeInts().size()] : rng.irange(-5, 500);
    f.seasonPhase = rng.range(-20, 20);
    f.echoWeight = rng.edgy(0, 1);
    f.fade = rng.edgy(0, 1);
    f.loop = rng.next() % 5 == 0;
    f.runEnd = rng.next() % 5 == 0;
    f.reduceMotion = rng.next() % 4 == 0;
    const TimeSkipLayer L = evaluateTimeSkip(c, f);
    char id[220];
    std::snprintf(id, sizeof id, "evaluateTimeSkip(years=%g gap=%d season=%g echo=%g fade=%g loop=%d runEnd=%d rm=%d)", f.yearsProgress,
                  f.gapYears, f.seasonPhase, f.echoWeight, f.fade, int(f.loop), int(f.runEnd), int(f.reduceMotion));
    h.check(L.season >= 0 && L.season < 4 && L.seasonBlur >= 0 && L.ambientScale >= 0 && qa::in01(L.dust) && qa::in01(L.emberAlpha) &&
                L.emberCount >= 0 && L.emberCount <= c.timeSkip.emberCount && rgb01(L.emberColour),
            "skip.range", nullptr, "%s: season %g blur %g scale %g dust %g embers %d alpha %g", id, L.season, L.seasonBlur,
            L.ambientScale, L.dust, L.emberCount, L.emberAlpha);
    if (f.runEnd) h.check(L.emberCount == 0, "skip.runEndNoEmbers", nullptr, "%s: embers at run end", id);
    if (f.fade >= 1) h.check(L.ambientScale == 0 && L.emberCount == 0, "skip.black", nullptr, "%s: particles under full black", id);
    const TimeSkipLayer M = evaluateTimeSkip(c, f);
    h.check(M.emberCount == L.emberCount && qa::same(M.ambientScale, L.ambientScale), "skip.deterministic", nullptr, "%s", id);
  }
  if (h.probe("VFX-1", "evaluateTimeSkip(SkipFrame{seasonPhase = NaN})")) {
    SkipFrame f;
    f.seasonPhase = qa::kNaN;
    const TimeSkipLayer L = evaluateTimeSkip(c, f);
    h.probed("VFX-1", !(L.season >= 0 && L.season < 4), "season NaN");
  }
}

void maths(qa::Harness& h, const Config& c) {
  for (double x : {0.0, -0.0, 0.5, -0.5, 1.0, -1.0, 1e15, -1e15, 4503599627370495.5, 1e300, -1e300, qa::kInf, -qa::kInf}) {
    const double f = frac(x);
    h.check(f >= 0 && f < 1, "frac.range", nullptr, "frac(%.17g) = %g", x, f);
    for (double p : {1.0, 4.0, 24.0, 360.0, 0.0, -1.0}) {
      const double w = wrap(x, p), s = wrapSigned(x, p);
      if (p > 0)
        h.check(w >= 0 && w < p && s >= -p / 2 && s < p / 2, "wrap.range", nullptr, "wrap(%.17g, %g) = %g, wrapSigned = %g", x, p, w, s);
      else
        h.check(w == 0 && s == 0, "wrap.badPeriod", nullptr, "wrap(%g, %g) = %g", x, p, w);
    }
  }
  qa::SplitMix rng(0x3A7);
  double worst = 0;
  for (int i = 0; i < 50000; ++i) {
    const double x = rng.range(-1000, 1000);
    worst = std::max(worst, std::fabs(ihv::sin(x) - std::sin(x)));
    worst = std::max(worst, std::fabs(ihv::cos(x) - std::cos(x)));
  }
  h.check(worst < 1e-7, "sin.accuracy", nullptr, "worst sin/cos error %g", worst);
  h.check(worst < 2e-9, "sin.headerPromise", "VFX-4", "Math.h says ~1e-9; worst sin/cos error is %g", worst);
  double worstSqrt = 0;
  for (double x : {1e-300, 1e-10, 0.25, 1.0, 2.0, 1e10, 1e300, 1.7e308, 4.9e-324}) {
    const double r = ihv::sqrt(x), want = std::sqrt(x);
    worstSqrt = std::max(worstSqrt, std::fabs(r - want) / want);
  }
  h.check(worstSqrt < 1e-12, "sqrt.accuracy", nullptr, "worst relative sqrt error %g", worstSqrt);
  h.check(ihv::sqrt(0) == 0 && ihv::sqrt(-4) == 0 && ihv::sqrt(qa::kNaN) == 0, "sqrt.edges", nullptr, "sqrt(0/-4/NaN)");
  const char* hexes[] = {nullptr, "", "#", "#12345", "#1234567", "#GGGGGG", "123456", "#ffffff", "#FFFFFF", "#000000", "#E8A33D"};
  for (const char* x : hexes) {
    const Rgb r = hexToRgb(x);
    h.check(rgb01(r), "hexToRgb.range", nullptr, "hexToRgb(%s)", x ? x : "null");
  }
  h.check(hexToRgb("#ffffff").r == 1.0 && hexToRgb("#GGGGGG").r == 0 && hexToRgb("#1234567").r > 0, "hexToRgb.values", nullptr,
          "hexToRgb values");
  for (uint64_t x : {0ull, 1ull, ~0ull}) {
    const double u = unit(hash64(x));
    h.check(u >= 0 && u < 1 && hash64(x) == hash64(x), "hash.unit", nullptr, "unit(hash64(%" PRIu64 ")) = %g", x, u);
  }
  for (int k = -1; k <= kKindCount + 1; ++k) h.check(kindName(Kind(k)) != nullptr, "kindName", nullptr, "kindName(%d)", k);
  {
    std::FILE* f = std::fopen(IH_ROOT "/Data/VFX/vfx.json", "rb");
    std::string file;
    if (f) {
      char buf[4096];
      size_t n;
      while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) file.append(buf, n);
      std::fclose(f);
    }
    h.check(file == dumpConfig(c), "config.fileCurrent", nullptr, "Data/VFX/vfx.json differs from dumpConfig(defaultConfig())");
  }
  // A config with fewer fields than kinds (an old vfx.json) must not read past the vectors.
  Config small = c;
  small.fields.resize(3);
  small.rules.resize(2);
  Scene s;
  const Ambient a = evaluateAmbient(small, s);
  std::vector<Particle> out;
  evaluateField(small, Kind::Snow, 10, 1, 1, 0, 0, 0, 0, 0, out);
  h.check(a.fields[5].count == 0 && out.empty(), "config.short", nullptr, "a short config produced particles for missing kinds");
}

}  // namespace

int main(int argc, char** argv) {
  qa::Harness h("vfx", kKnown, argc, argv);
  const Config& c = defaultConfig();
  ambient(h, c);
  fields(h, c);
  echo(h, c);
  smoke(h, c);
  timeSkip(h, c);
  maths(h, c);
  return h.finish();
}
