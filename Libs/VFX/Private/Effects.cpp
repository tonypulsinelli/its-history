#include "ItsHistoryVFX/Effects.h"

namespace ihv {

namespace {

constexpr double kDeg = 180.0 / kPi;

// atan on [-1, 1] (error < 4e-3 rad: plenty for facing a quad), then the usual quadrant fix-ups.
double atanUnit(double x) {
  // x * (pi/4) + 0.273 * x * (1 - |x|): a classic, smooth and monotonic.
  return x * (kPi * 0.25) + 0.273 * x * (1.0 - absd(x));
}

double atan2d(double y, double x) {
  if (x == 0.0 && y == 0.0) return 0.0;
  const double ax = absd(x), ay = absd(y);
  double a;
  if (ax >= ay) a = atanUnit(ay / ax);
  else a = kPi * 0.5 - atanUnit(ax / ay);
  if (x < 0.0) a = kPi - a;
  if (y < 0.0) a = -a;
  return a;
}

double roundd(double v) {
  if (!(v < 4.0e15 && v > -4.0e15)) return 0.0; // NaN, inf, huge: never cast those
  return double(int64_t(v + (v >= 0.0 ? 0.5 : -0.5)));
}

double u(uint64_t h, uint64_t k) { return unit(hash64(h + k * 0x9E3779B97F4A7C15ull)); }

} // namespace

double seasonWeight(double season, double peak, double width) {
  if (width <= 0.0) return 1.0;
  const double d = absd(wrapSigned(season - peak, 4.0));
  return 1.0 - smoothstep(0.0, width, d);
}

Ambient evaluateAmbient(const Config& c, const Scene& s) {
  Ambient a;
  const int q = s.quality < 0 ? 0 : (s.quality > 3 ? 3 : s.quality);
  const double qs = c.quality.scale[q];
  const double rain = clamp01(finiteOr(s.weather.rain, 0.0)), snow = clamp01(finiteOr(s.weather.snow, 0.0));
  const double fog = clamp01(finiteOr(s.weather.fog, 0.0)), wind = clamp01(finiteOr(s.weather.wind, 0.0));
  const double night = clamp01(finiteOr(s.night, 0.0)), day = 1.0 - night;
  const double upkeep = clamp01(finiteOr(s.upkeep, 1.0));
  const double season = finiteOr(s.season, 0.0);
  const double seasonBlur = clamp(finiteOr(s.seasonBlur, 0.0), 0.0, 4.0);
  const double ambientScale = clamp(finiteOr(s.ambientScale, 1.0), 0.0, 4.0);
  const double snowCover = clamp01(finiteOr(s.weather.snowCover, 0.0));
  const double rad = finiteOr(s.weather.windDirDeg, 0.0) / kDeg;
  a.windX = cos(rad) * wind;
  a.windY = sin(rad) * wind;

  double want[kKindCount] = {};
  double total = 0.0;
  for (int k = 0; k < kKindCount && k < int(c.rules.size()) && k < int(c.fields.size()); ++k) {
    const FieldRule& r = c.rules[size_t(k)];
    const double width = r.seasonWidth > 0.0 ? r.seasonWidth + seasonBlur : 0.0;
    double i = r.baseline * seasonWeight(season, r.seasonPeak, width);
    if (r.daylight > 0) i *= day;
    else if (r.daylight < 0) i *= night;
    i *= 1.0 - r.rainKill * rain;
    i *= 1.0 - r.snowKill * snow;
    i *= 1.0 - r.windBoost + r.windBoost * wind;
    i *= 1.0 - r.windKill * wind;
    i *= 1.0 + r.upkeepBoost * (1.0 - upkeep);
    if (r.byRain) i *= rain;
    if (r.bySnow) i *= snow;
    if (r.byFog) i *= fog;
    if (r.byDrift)
      i *= smoothstep(0.3, 0.6, snowCover) * (1.0 - smoothstep(0.0, 0.05, snow)) * smoothstep(0.5, 0.8, wind);
    i = clamp01(i);
    a.fields[k].intensity = i;
    want[k] = i * double(c.fields[size_t(k)].maxCount) * qs * ambientScale;
    total += want[k];
  }
  // Breath: Lighting's air temperature when there is one, else season and hour.
  {
    const BreathDef& b = c.breath;
    if (s.weather.hasAirTemp) {
      a.breath = 1.0 - smoothstep(b.fullAtC, b.noneAtC, finiteOr(s.weather.airTempC, 20.0));
    } else {
      const int si = int(wrap(season, 4.0)) & 3;
      const double hr = finiteOr(s.hour, 12.0);
      const bool early = hr < b.morningHour || hr >= b.eveningHour;
      a.breath = si == 3 ? 1.0 : ((si == 0 || si == 2) && early ? b.fallbackShoulder : 0.0);
    }
  }
  const double budget = double(c.quality.budget) * qs;
  const double scale = total > budget && total > 0.0 ? budget / total : 1.0;
  a.total = 0;
  for (int k = 0; k < kKindCount && k < int(c.fields.size()); ++k) {
    const double n = want[k] * scale;
    // Floor when the budget bites so the sum never exceeds it.
    a.fields[k].count = scale < 1.0 ? int(n) : int(roundd(n));
    a.total += a.fields[k].count;
  }
  return a;
}

void evaluateField(const Config& c, Kind kind, int count, uint64_t seed, double t,
                   double camX, double camY, double camZ, double windX, double windY,
                   std::vector<Particle>& out) {
  out.clear();
  const int k = int(kind);
  if (k < 0 || k >= int(c.fields.size()) || count <= 0) return;
  const FieldDef& f = c.fields[size_t(k)];
  if (count > f.maxCount * 2) count = f.maxCount * 2; // time-skip boost headroom
  t = finiteOr(t, 0.0);
  camX = finiteOr(camX, 0.0); camY = finiteOr(camY, 0.0); camZ = finiteOr(camZ, 0.0);
  windX = clamp(finiteOr(windX, 0.0), -1.0, 1.0); windY = clamp(finiteOr(windY, 0.0), -1.0, 1.0);
  out.reserve(size_t(count));

  // Up to 4 colours, parsed once per call on the stack (no allocation).
  Rgb colours[4];
  size_t nColours = 0;
  for (const std::string& hx : f.colours) {
    if (nColours == 4) break;
    colours[nColours++] = hexToRgb(hx.c_str());
  }
  if (nColours == 0) colours[nColours++] = Rgb{1.0, 1.0, 1.0};

  const bool billboard = f.spinHz <= 0.0;
  const double half = f.boxXY * 0.5;
  const double bottom = camZ + f.boxZOffset;
  const uint64_t base = hashCombine(seed, uint64_t(k) + 1);

  for (int i = 0; i < count; ++i) {
    const uint64_t h = hashCombine(base, uint64_t(i));
    const double speed = f.fallSpeed * (1.0 - f.fallJitter * 0.5 + f.fallJitter * u(h, 3));
    const double carry = f.windCarry * (0.7 + 0.6 * u(h, 4));
    const double swayRate = f.swayHz * (0.8 + 0.4 * u(h, 5));
    const double phase = u(h, 6);
    const double sw = kTwoPi * (swayRate * t + phase);

    const double x = u(h, 1) * f.boxXY + windX * carry * t + f.swayAmp * sin(sw);
    const double y = u(h, 2) * f.boxXY + windY * carry * t + f.swayAmp * cos(sw * 0.83);
    const double z = u(h, 7) * f.boxZ - speed * t + f.swayAmp * 0.25 * sin(sw * 1.31 + 1.0);

    Particle p;
    const double dx = wrapSigned(x - camX, f.boxXY);
    const double dy = wrapSigned(y - camY, f.boxXY);
    p.x = camX + dx;
    p.y = camY + dy;
    p.z = bottom + wrap(z - bottom, f.boxZ);

    // Fade at the box faces so wrapping is never seen.
    const double edge = maxd(absd(dx), absd(dy)) / maxd(half, 1.0);
    const double h01 = (p.z - bottom) / maxd(f.boxZ, 1.0);
    const double fade = (1.0 - smoothstep(0.75, 1.0, edge)) * smoothstep(0.0, 0.08, h01) *
                        (1.0 - smoothstep(0.9, 1.0, h01));

    const double size = f.size * (1.0 - f.sizeJitter * 0.5 + f.sizeJitter * u(h, 8));
    if (billboard) {
      // Unit quad (normal +Z) stood up to face the camera: pitch -90 turns its
      // normal to +X, yaw then aims it. For streaks, local X runs vertically.
      p.billboard = true;
      p.pitch = -90.0;
      const double face = atan2d(camY - p.y, camX - p.x);
      p.yaw = face * kDeg;
      p.scaleX = size * f.stretch;
      p.scaleY = size;
      if (f.stretch > 1.0 && speed > 0.0) {
        // Lean streaks with the wind across the view: the wind's component
        // along the screen's right vector (-sin, cos of the facing yaw).
        const double cross = (-windX * sin(face) + windY * cos(face)) * carry;
        p.roll = clamp(atanUnit(clamp(cross / speed, -1.0, 1.0)) * kDeg, -c.timeSkip.maxLeanDeg, c.timeSkip.maxLeanDeg);
      }
    } else {
      const double spin = f.spinHz * (0.6 + 0.8 * u(h, 9)) * 360.0 * t;
      p.yaw = 360.0 * u(h, 10) + spin * 0.5;
      p.pitch = 360.0 * u(h, 11) + spin;
      p.roll = 360.0 * u(h, 12) + spin * 0.7;
      p.scaleX = size;
      p.scaleY = size;
    }

    const size_t ci = size_t(u(h, 13) * double(nColours));
    p.colour = colours[ci < nColours ? ci : nColours - 1];
    p.alpha = f.alpha * fade;
    p.emissive = f.emissive;
    if (f.blinkHz > 0.0) {
      const double b = 0.5 + 0.5 * sin(kTwoPi * (f.blinkHz * (0.7 + 0.6 * u(h, 14)) * t + u(h, 15)));
      p.emissive *= b * b * b; // mostly dark, brief glows
    }
    out.push_back(p);
  }
}

EchoGlow evaluateEcho(const Config& c, const EchoInput& in) {
  const EchoDef& e = c.echo;
  EchoGlow g;
  g.colour = hexToRgb(e.colour.c_str());
  const double strength = double(in.strength > 100 ? 100 : in.strength);
  if (strength < e.minStrength) return g;
  const double s = clamp01((strength - e.minStrength) / maxd(100.0 - e.minStrength, 1.0));
  const double distance = finiteOr(in.distanceCm, 1e9);
  const double time = finiteOr(in.timeSec, 0.0);
  const double seen = finiteOr(in.secondsSinceSeen, -1.0);
  const int ki = int(in.kind) < 0 || int(in.kind) > 4 ? 0 : int(in.kind);
  const double base = lerp(e.minIntensity, e.maxIntensity, s) * e.kindScale[ki];
  const double fade = 1.0 - smoothstep(e.nearCm, e.farCm, distance);

  double reveal = 1.0;
  if (seen >= 0.0 && seen < e.revealSec && e.revealSec > 0.0) {
    const double k = seen / e.revealSec;
    reveal = smoothstep(0.0, 0.5, k) * (1.0 + (in.reduceMotion ? 0.0 : e.revealOvershoot) * sin(kPi * k));
  }

  double pulse = 1.0;
  if (!in.reduceMotion && e.periodSec > 0.0) {
    const double phase = unit(hashCombine(in.objectId, 0xEC40ull));
    pulse = 1.0 - e.pulseDepth * (0.5 - 0.5 * cos(kTwoPi * (time / e.periodSec + phase)));
  }

  g.intensity = clamp01(base * fade * reveal * pulse);
  g.visible = g.intensity > 0.002;
  g.rimWidth = e.rimWidth * (0.6 + 0.4 * s);
  if (!in.reduceMotion && strength >= e.strongAt) {
    g.motesPerSec = e.motesPerSec * strength / 100.0 * fade;
    g.moteRiseCmPerSec = e.moteRiseCmPerSec;
  }
  return g;
}

void echoMotes(const Config& c, const EchoGlow& g, uint64_t objectId, double extentX, double extentY, double extentZ,
               double t, std::vector<Puff>& out) {
  out.clear();
  const EchoDef& e = c.echo;
  const double rate = finiteOr(g.motesPerSec, 0.0);
  if (rate <= 0.0 || e.motesPerSec <= 0.0 || e.moteLifeSec <= 0.0) return;
  const double level = clamp01(rate / e.motesPerSec);
  int slots = int(roundd(e.motesPerSec * e.moteLifeSec));
  if (slots < 1) slots = 1;
  if (slots > 64) slots = 64;
  const double ex = clamp(absd(finiteOr(extentX, 0.0)), 0.0, 5000.0);
  const double ey = clamp(absd(finiteOr(extentY, 0.0)), 0.0, 5000.0);
  const double ez = clamp(absd(finiteOr(extentZ, 0.0)), 0.0, 5000.0);
  const double life = e.moteLifeSec;
  const double step = life / double(slots);
  const double tt = finiteOr(t, 0.0) + unit(hashCombine(objectId, 0x307Eull)) * life; // desync objects
  const uint64_t base = hashCombine(objectId, 0xA0B3ull);
  for (int i = 0; i < slots; ++i) {
    // Slot i is born at i*step + n*life; cycle n re-draws its spot.
    const double clk = wrap(tt - double(i) * step, life * 1099511627776.0);
    const double cyc = clk / life;
    const double whole = cyc - frac(cyc);
    const double age = clk - whole * life;
    const uint64_t hc = hashCombine(hashCombine(base, uint64_t(i)), uint64_t(int64_t(whole)));
    const double gate = unit(hashCombine(hc, 9));
    if (gate >= level) continue;
    const double k = age / life;
    const double u1 = unit(hashCombine(hc, 1)), u2 = unit(hashCombine(hc, 2)), u3 = unit(hashCombine(hc, 3));
    const double sway = e.moteSwayCm * sin(kTwoPi * (age / 2.6 + u3));
    Puff p;
    p.age = age;
    p.x = (u1 - 0.5) * 1.6 * ex + sway;
    p.y = (u2 - 0.5) * 1.6 * ey + 0.6 * e.moteSwayCm * cos(kTwoPi * (age / 3.1 + u3));
    p.z = -ez + ez * u3 + finiteOr(g.moteRiseCmPerSec, 0.0) * age;
    p.scale = e.moteScale * (0.7 + 0.6 * u1);
    const double show = smoothstep(0.0, 1.0, (level - gate) / 0.08);
    p.alpha = e.moteAlpha * show * smoothstep(0.0, 0.15, k) * (1.0 - smoothstep(0.6, 1.0, k));
    out.push_back(p);
  }
}

bool hasFireplace(const Config& c, uint64_t buildingId) {
  return unit(hashCombine(buildingId, 0xF12Eull)) < c.smoke.fireplaceShare;
}

Smoke evaluateSmoke(const Config& c, const SmokeInput& in) {
  const SmokeDef& m = c.smoke;
  Smoke s;
  s.colour = hexToRgb(m.colourClean.c_str());
  if (!in.occupied || !in.hasChimney || !hasFireplace(c, in.buildingId)) return s;

  const double season = wrap(in.season, 4.0);
  const int si = int(season) & 3;
  const double use0 = lerp(m.seasonUse[si], m.seasonUse[(si + 1) & 3], smoothstep(0.75, 1.0, season - double(int(season))));

  const double hour = wrap(in.hour, 24.0);
  const double w = maxd(m.peakWidthHours, 0.01);
  const double peak = maxd(1.0 - smoothstep(0.0, w, absd(hour - m.morningPeak)),
                           1.0 - smoothstep(0.0, w, absd(hour - m.eveningPeak)));
  double tod = m.offPeak + (1.0 - m.offPeak) * peak;
  // Banked overnight (season use still scales it), eased over an hour at each edge.
  const double nightness = clamp01(smoothstep(m.nightStartHour - 0.5, m.nightStartHour + 0.5, hour) +
                                   (1.0 - smoothstep(m.nightEndHour - 0.5, m.nightEndHour + 0.5, hour)));
  tod = lerp(tod, m.nightUse, nightness);

  double use = use0 * tod * (0.8 + 0.4 * unit(hashCombine(in.buildingId, 2)));
  // Nobody home: the fire is banked low (still a thread of smoke, never cold).
  const double home = finiteOr(in.homeShare, -1.0);
  if (home >= 0.0) use *= lerp(m.awayUse, 1.0, clamp01(home));
  use = clamp01(use);
  if (use < 0.02) return s;

  s.active = true;
  s.use = use;
  const double sootT = in.condition < m.sootBelowCondition && m.sootBelowCondition > 0.0
                           ? (m.sootBelowCondition - clamp(in.condition, 0.0, 100.0)) / m.sootBelowCondition
                           : 0.0;
  s.colour = mix(hexToRgb(m.colourClean.c_str()), hexToRgb(m.colourSoot.c_str()), 0.8 * sootT);
  const double rain = clamp01(finiteOr(in.weather.rain, 0.0));
  s.puffsPerSec = m.puffsPerSec * use * (1.0 + 0.5 * sootT);
  s.riseCmPerSec = m.riseCmPerSec * (1.0 - m.rainDamp * rain) * (0.6 + 0.4 * use);
  const double rad = finiteOr(in.weather.windDirDeg, 0.0) / kDeg;
  const double wind = clamp01(finiteOr(in.weather.wind, 0.0));
  s.driftX = cos(rad) * wind * m.windLeanCmPerSec;
  s.driftY = sin(rad) * wind * m.windLeanCmPerSec;
  return s;
}

void smokePuffs(const Config& c, const Smoke& s, uint64_t buildingId, double t, std::vector<Puff>& out) {
  out.clear();
  const SmokeDef& m = c.smoke;
  if (!s.active || !(m.puffLifeSec > 0.0 && m.puffLifeSec < 1e6) || m.maxPuffs <= 0) return;
  t = finiteOr(t, 0.0);
  // Puffs are born on a fixed clock (one slot every life/maxPuffs seconds) and
  // a slot is used when its own hash falls under the burn rate. A rate change
  // only adds or drops whole puffs; no puff ever jumps.
  const double life = m.puffLifeSec;
  const double interval = life / double(m.maxPuffs);
  const double keep = clamp01(s.puffsPerSec * interval);
  const double clock = wrap(t, 1099511627776.0 * interval) + unit(hashCombine(buildingId, 0x5E0Bull)) * interval;
  const int64_t newest = int64_t(clock / interval);
  const double sinceNewest = clock - double(newest) * interval;
  out.reserve(size_t(m.maxPuffs));
  for (int j = 0; j < m.maxPuffs; ++j) {
    const double age = sinceNewest + double(j) * interval;
    if (age >= life) break;
    const uint64_t birth = uint64_t(newest - j);
    const uint64_t h = hashCombine(buildingId, birth * 2654435761ull + 77);
    const double slot = unit(hashCombine(h, 1));
    if (slot >= keep) continue;
    // A slot near the threshold fades rather than pops as the burn rate drifts.
    const double margin = smoothstep(0.0, 0.05, keep - slot);
    const double k = age / life; // 0 born .. 1 gone
    Puff p;
    p.age = age;
    // Rise slows as the puff cools; wind carries it more as it rises.
    p.z = s.riseCmPerSec * age * (1.0 - 0.45 * k);
    p.x = s.driftX * age * (0.4 + 0.6 * k) + 18.0 * sin(kTwoPi * (0.15 * t + u(h, 1)));
    p.y = s.driftY * age * (0.4 + 0.6 * k) + 18.0 * cos(kTwoPi * (0.11 * t + u(h, 2)));
    p.scale = lerp(m.puffStartScale, m.puffEndScale, k) * (0.85 + 0.3 * u(h, 3));
    p.alpha = m.puffAlpha * smoothstep(0.0, 0.12, k) * (1.0 - smoothstep(0.45, 1.0, k)) * (0.5 + 0.5 * s.use) * margin;
    out.push_back(p);
  }
}

void breathPuffs(const Config& c, double intensity, uint64_t personId, double t, std::vector<Puff>& out) {
  out.clear();
  const BreathDef& b = c.breath;
  if (intensity <= 0.0 || b.periodSec <= 0.0 || b.puffsPerBreath <= 0) return;
  const uint64_t h = hashCombine(personId, 0xB4EAull);
  const double period = b.periodSec * (0.85 + 0.3 * unit(h));
  const double since = wrap(t + unit(hash64(h)) * period, period); // seconds since this breath began
  for (int j = 0; j < b.puffsPerBreath; ++j) {
    const double age = since - double(j) * 0.12; // puffs leave the mouth 0.12 s apart
    if (age < 0.0 || age > b.puffLifeSec) continue;
    const double k = age / b.puffLifeSec;
    Puff p;
    p.age = age;
    p.x = b.outCmPerSec * age * (1.0 - 0.5 * k);
    p.y = 0.0;
    p.z = b.riseCmPerSec * age;
    p.scale = lerp(b.startScale, b.endScale, k);
    p.alpha = b.alpha * clamp01(intensity) * smoothstep(0.0, 0.1, k) * (1.0 - smoothstep(0.35, 1.0, k));
    out.push_back(p);
  }
}

FallsLevels evaluateFalls(const Config& c, const FallsInput& in) {
  FallsLevels L;
  const double liquid = clamp01(finiteOr(in.flow, 0.0)) * (1.0 - clamp01(finiteOr(in.ice, 0.0)));
  L.part[0] = clamp01(finiteOr(in.spray, 0.0)) * liquid;
  L.part[1] = clamp01(finiteOr(in.mist, 0.0)) * liquid;
  L.part[2] = clamp01(finiteOr(in.foam, 0.0)) * liquid;
  L.rainbowAlpha = c.falls.rainbowAlpha * clamp01(finiteOr(in.rainbow, 0.0)) * smoothstep(0.0, 0.5, L.part[1]);
  return L;
}

double groundDryness(const Config& c, double season, const Weather& w) {
  const FootDustDef& d = c.footDust;
  const double summer = seasonWeight(finiteOr(season, 0.0), d.summerPeak, d.seasonWidth);
  const double base = lerp(d.offSeason, 1.0, summer);
  const double rain = clamp01(finiteOr(w.rain, 0.0));
  const double snow = clamp01(finiteOr(w.snow, 0.0));
  const double cover = clamp01(finiteOr(w.snowCover, 0.0));
  const double wet = 1.0 - rain;
  return clamp01(base * wet * wet * (1.0 - snow) * (1.0 - cover));
}

void footDust(const Config& c, double dryness, double speedCmPerSec, uint64_t personId, double t,
              std::vector<Puff>& out) {
  out.clear();
  const FootDustDef& d = c.footDust;
  const double dry = clamp01(finiteOr(dryness, 0.0));
  const double speed = clamp(finiteOr(speedCmPerSec, 0.0), 0.0, 2000.0);
  if (dry <= 0.0 || d.stepPeriodSec <= 0.0 || d.puffLifeSec <= 0.0) return;
  const double amount = dry * smoothstep(d.minSpeedCmPerSec, d.fullSpeedCmPerSec, speed);
  if (amount <= 0.0) return;
  const uint64_t h = hashCombine(personId, 0xD057ull);
  const double clk = wrap(finiteOr(t, 0.0) + unit(h) * d.stepPeriodSec, d.stepPeriodSec * 1099511627776.0);
  const double steps = clk / d.stepPeriodSec;
  const double whole = steps - frac(steps);
  const double since = clk - whole * d.stepPeriodSec; // seconds since the latest step
  int n = int(d.puffLifeSec / d.stepPeriodSec) + 1;
  if (n > 16) n = 16;
  for (int j = 0; j < n; ++j) {
    const double age = since + double(j) * d.stepPeriodSec;
    if (age > d.puffLifeSec) break;
    const double k = age / d.puffLifeSec;
    const uint64_t step = uint64_t(int64_t(whole)) - uint64_t(j);
    const double u = unit(hashCombine(h, step));
    Puff p;
    p.age = age;
    p.x = -speed * age - 8.0;                                // left where the foot was
    p.y = ((step & 1ull) ? d.sideCm : -d.sideCm) + (u - 0.5) * 6.0;
    p.z = 3.0 + d.riseCmPerSec * age;
    p.scale = lerp(d.startScale, d.endScale, k) * (0.8 + 0.4 * u);
    p.alpha = d.alpha * amount * smoothstep(0.0, 0.08, k) * (1.0 - smoothstep(0.4, 1.0, k));
    out.push_back(p);
  }
}

WetLevels evaluateWet(const Config& c, const Weather& w, double wet, double puddles) {
  const WetDef& d = c.wet;
  WetLevels L;
  const double rain = clamp01(finiteOr(w.rain, 0.0));
  const double snow = clamp01(finiteOr(w.snow, 0.0));
  const double cover = clamp01(finiteOr(w.snowCover, 0.0));
  const double wt = clamp01(finiteOr(wet, 0.0));
  const double pd = clamp01(finiteOr(puddles, 0.0));
  L.impact[0] = rain;
  L.impact[1] = rain * pd;
  L.impact[2] = snow * smoothstep(0.0, maxd(d.snowCoverShare, 1e-6), cover);
  L.drip = clamp01(maxd(rain, wt * d.dripAfterRain * (1.0 - rain)));
  return L;
}

void wetImpacts(const Config& c, Impact kind, double level, double quality, double camX, double camY, double t,
                std::vector<Puff>& out) {
  out.clear();
  const WetDef& d = c.wet;
  const int ki = int(kind);
  if (ki < 0 || ki > 2) return;
  const double lv = clamp01(finiteOr(level, 0.0));
  const double q = clamp01(finiteOr(quality, 1.0));
  const int slots = int(roundd(double(d.maxImpacts[ki]) * q));
  const double life = d.lifeSec[ki];
  if (lv <= 0.0 || slots <= 0 || !(life > 0.0) || !(d.boxCm > 0.0)) return;
  const double box = d.boxCm, half = box * 0.5;
  const double cx = clamp(finiteOr(camX, 0.0), -1e9, 1e9), cy = clamp(finiteOr(camY, 0.0), -1e9, 1e9);
  const double tt = finiteOr(t, 0.0);
  const uint64_t base = hashCombine(0x5E7ull, uint64_t(ki + 1));
  for (int i = 0; i < slots; ++i) {
    const uint64_t h = hashCombine(base, uint64_t(i));
    const double span = life * (0.85 + 0.3 * unit(h));
    const double clk = wrap(tt + unit(hash64(h)) * span, span * 1099511627776.0);
    const double cyc = clk / span;
    const double whole = cyc - frac(cyc);
    const double age = clk - whole * span;
    const uint64_t hc = hashCombine(h, uint64_t(int64_t(whole)));
    const double gate = unit(hashCombine(hc, 5));
    if (gate >= lv) continue;
    const double dx = wrapSigned(unit(hashCombine(hc, 1)) * box - cx, box);
    const double dy = wrapSigned(unit(hashCombine(hc, 2)) * box - cy, box);
    const double edge = mind(half - absd(dx), half - absd(dy));
    const double k = age / span;
    Puff p;
    p.age = age;
    p.x = cx + dx;
    p.y = cy + dy;
    p.z = 1.0 + d.rise[ki] * age;
    p.scale = lerp(d.startScale[ki], d.endScale[ki], k);
    const double show = smoothstep(0.0, 1.0, (lv - gate) / 0.08);
    const double fadeIn = kind == Impact::Splash ? smoothstep(0.0, 0.05, k) : smoothstep(0.0, 0.15, k);
    p.alpha = d.alpha[ki] * show * fadeIn * (1.0 - smoothstep(0.3, 0.9, k)) * smoothstep(0.0, maxd(d.edgeFadeCm, 1.0), edge);
    out.push_back(p);
  }
}

void eaveDrips(const Config& c, double level, double lengthCm, uint64_t eaveId, double t, std::vector<Puff>& out) {
  out.clear();
  const WetDef& d = c.wet;
  const double lv = clamp01(finiteOr(level, 0.0));
  const double len = clamp(finiteOr(lengthCm, 0.0), 0.0, 10000.0);
  if (lv <= 0.0 || len <= 0.0 || !(d.dripLifeSec > 0.0)) return;
  // Slots: enough for the full rate along this eave, then gated by the level.
  int slots = int(roundd(d.dripPerMetrePerSec * (len / 100.0) * d.dripLifeSec)) + 1;
  if (slots > 64) slots = 64;
  const double life = d.dripLifeSec;
  const double tt = finiteOr(t, 0.0);
  const uint64_t base = hashCombine(eaveId, 0xD819ull);
  for (int i = 0; i < slots; ++i) {
    const uint64_t h = hashCombine(base, uint64_t(i));
    const double span = life * (1.0 + 2.0 * unit(h)); // drips hang a while before they fall
    const double clk = wrap(tt + unit(hash64(h)) * span, span * 1099511627776.0);
    const double cyc = clk / span;
    const double whole = cyc - frac(cyc);
    const double age = clk - whole * span;
    const double hangs = span - life;                  // swelling at the eave, then the fall
    const uint64_t hc = hashCombine(h, uint64_t(int64_t(whole)));
    const double gate = unit(hashCombine(hc, 3));
    if (gate >= lv) continue;
    const double show = smoothstep(0.0, 1.0, (lv - gate) / 0.08);
    Puff p;
    p.x = (unit(hashCombine(hc, 1)) - 0.5) * len;
    p.y = 0.0;
    if (age < hangs) {
      const double k = age / maxd(hangs, 1e-6);
      p.age = 0.0;
      p.z = -1.0;
      p.scale = d.dripScale * (0.3 + 0.7 * k);
      p.alpha = d.dripAlpha * show * smoothstep(0.0, 0.5, k);
    } else {
      const double fall = age - hangs;
      const double k = fall / life;
      p.age = fall;
      p.z = -1.0 - 0.5 * d.dripGravityCmPerSec2 * fall * fall;
      p.scale = d.dripScale;
      p.alpha = d.dripAlpha * show * (1.0 - smoothstep(0.7, 1.0, k));
    }
    out.push_back(p);
  }
}

double rainbowOpacity(const Config& c, const FallsLevels& lv, double viewCos) {
  const FallsDef& f = c.falls;
  const double v = clamp(finiteOr(viewCos, -1.0), -1.0, 1.0);
  return clamp01(finiteOr(lv.rainbowAlpha, 0.0)) * smoothstep(f.rainbowViewMin, f.rainbowViewFull, v);
}

void fallsPuffs(const Config& c, const FallsInput& in, const FallsLevels& lv, FallsPart part, double t,
                std::vector<Puff>& out) {
  out.clear();
  const FallsDef& f = c.falls;
  const int pi = int(part);
  if (pi < 0 || pi > 2) return;
  const double level = clamp01(finiteOr(lv.part[pi], 0.0));
  const double life = f.lifeSec[pi];
  const double q = clamp01(finiteOr(in.quality, 1.0));
  const int slots = int(roundd(double(f.maxPuffs[pi]) * q));
  if (level <= 0.0 || life <= 0.0 || slots <= 0) return;
  const double fade = f.levelFade > 1e-6 ? f.levelFade : 1e-6;
  const double tt = finiteOr(t, 0.0);
  const double w = finiteOr(in.widthCm, 0.0) > 0.0 ? in.widthCm : 0.0;
  const double wx = clamp(finiteOr(in.windX, 0.0), -1.0, 1.0) * f.windCarryCmPerSec;
  const double wy = clamp(finiteOr(in.windY, 0.0), -1.0, 1.0) * f.windCarryCmPerSec;
  const uint64_t base = hashCombine(0xFA115ull, uint64_t(pi + 1));
  for (int i = 0; i < slots; ++i) {
    const uint64_t h = hashCombine(base, uint64_t(i));
    const double span = life * (0.8 + 0.4 * unit(h));
    const double clk = tt + unit(hash64(h)) * span;
    // Cycle index on a 2^40 wrap so huge t never overflows the cast.
    const double cyc = clk / span;
    const double cycWrapped = wrap(cyc, 1099511627776.0);
    const double whole = cycWrapped - frac(cycWrapped);
    const double age = (cycWrapped - whole) * span;
    const uint64_t hc = hashCombine(h, uint64_t(int64_t(whole)));
    const double gate = unit(hashCombine(hc, 7));
    if (gate >= level) continue;
    const double k = age / span;
    const double u1 = unit(hashCombine(hc, 1)), u2 = unit(hashCombine(hc, 2)), u3 = unit(hashCombine(hc, 3));
    Puff p;
    p.age = age;
    p.x = (u1 - 0.5) * w;
    const double show = smoothstep(0.0, 1.0, (level - gate) / fade);
    if (part == FallsPart::Spray) {
      const double vy = f.sprayOutCmPerSec * (0.4 + 0.6 * u2);
      const double vz = f.sprayUpCmPerSec * (0.5 + 0.5 * u3);
      p.y = f.plungeDepthCm + vy * age + wy * age;
      p.x += wx * age;
      p.z = vz * age - 0.5 * f.gravityCmPerSec2 * age * age;
      if (p.z < 0.0) continue; // back in the pool (already faded out: see below)
      // Fade in the last 40 cm above the water so a drop never pops away.
      p.alpha = f.alpha[pi] * show * smoothstep(0.0, 0.1, k) * (1.0 - smoothstep(0.6, 1.0, k)) * smoothstep(0.0, 40.0, p.z);
    } else if (part == FallsPart::Mist) {
      p.y = f.plungeDepthCm * (0.5 + u2) + f.mistOutCmPerSec * age + wy * age;
      p.x += wx * age;
      p.z = 50.0 * u3 + f.mistRiseCmPerSec * age;
      p.alpha = f.alpha[pi] * show * smoothstep(0.0, 0.25, k) * (1.0 - smoothstep(0.5, 1.0, k));
    } else {
      p.y = f.plungeDepthCm * (0.6 + 0.8 * u2) + f.foamOutCmPerSec * age * (1.0 - 0.5 * k);
      p.z = 2.0;
      p.alpha = f.alpha[pi] * show * smoothstep(0.0, 0.15, k) * (1.0 - smoothstep(0.55, 1.0, k));
    }
    p.scale = lerp(f.startScale[pi], f.endScale[pi], k);
    out.push_back(p);
  }
}

TimeSkipLayer evaluateDying(const Config& c, double alpha, bool reduceMotion) {
  const TimeSkipDef& d = c.timeSkip;
  TimeSkipLayer L;
  const double a = clamp01(alpha);
  L.season = -1.0;
  L.ambientScale = 1.0 - d.dyingDim * smoothstep(0.0, 1.0, a);
  L.emberColour = hexToRgb(d.emberColour.c_str());
  const double e = a * a * d.dyingEmberShare;
  L.emberAlpha = clamp01(a * 1.5);
  L.emberCount = int(roundd(double(d.emberCount) * e * (reduceMotion ? 0.5 : 1.0)));
  L.emberRiseCmPerSec = d.emberRiseCmPerSec;
  return L;
}

TimeSkipLayer evaluateTimeSkip(const Config& c, const SkipFrame& f) {
  const TimeSkipDef& d = c.timeSkip;
  TimeSkipLayer L;
  L.season = wrap(f.seasonPhase, 4.0);
  L.emberColour = hexToRgb(d.emberColour.c_str());
  const double yp = clamp01(f.yearsProgress);
  const bool rolling = f.gapYears > 0 && !f.loop && yp > 0.0 && yp < 1.0;
  const double racing = rolling ? sin(kPi * yp) : 0.0;
  const double live = 1.0 - clamp01(f.fade);
  L.seasonBlur = d.seasonBlur * racing;
  L.ambientScale = (1.0 + (d.ambientBoost - 1.0) * racing) * live;
  L.dust = d.dustPeak * racing * live;
  if (!f.runEnd) {
    double a = clamp01(f.echoWeight) * live * (f.loop || f.gapYears == 0 ? d.loopEmberScale : 1.0);
    a = clamp01(a);
    L.emberAlpha = a;
    L.emberCount = int(roundd(double(d.emberCount) * a * (f.reduceMotion ? 0.5 : 1.0)));
    L.emberRiseCmPerSec = d.emberRiseCmPerSec;
  }
  return L;
}

} // namespace ihv
