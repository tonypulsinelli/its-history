// its_history_vfx_tool: --dump-config | --year | --golden
#include "ItsHistoryVFX/Effects.h"

#include <cstdio>
#include <cstring>
#include <string>

using namespace ihv;

static uint64_t golden() {
  const Config& c = defaultConfig();
  uint64_t h = 0;
  std::vector<Particle> ps;
  auto mixd = [&](double d) {
    // Hash the exact bits.
    uint64_t b = 0;
    std::memcpy(&b, &d, sizeof b);
    h = hashCombine(h, b);
  };
  for (int k = 0; k < kKindCount; ++k) {
    evaluateField(c, Kind(k), 64, 1234, 37.25, 1500.0, -820.0, 180.0, 0.6, -0.3, ps);
    for (const Particle& p : ps) {
      mixd(p.x); mixd(p.y); mixd(p.z); mixd(p.yaw); mixd(p.pitch); mixd(p.roll); h = hashCombine(h, p.billboard ? 1u : 0u);
      mixd(p.scaleX); mixd(p.alpha); mixd(p.emissive);
    }
  }
  for (int s = 0; s < 16; ++s) {
    Scene sc;
    sc.season = s * 0.25;
    sc.night = (s % 3) * 0.5;
    sc.weather.rain = (s % 4) * 0.3;
    sc.weather.wind = (s % 5) * 0.2;
    sc.weather.windDirDeg = s * 23.0;
    const Ambient a = evaluateAmbient(c, sc);
    for (int k = 0; k < kKindCount; ++k) { mixd(a.fields[k].intensity); h = hashCombine(h, uint64_t(a.fields[k].count)); }
    EchoInput e; e.strength = 20 + s * 5; e.objectId = uint64_t(s); e.distanceCm = s * 200.0; e.timeSec = s * 1.7;
    mixd(evaluateEcho(c, e).intensity);
    SmokeInput m; m.buildingId = uint64_t(s * 7); m.occupied = true; m.season = sc.season; m.hour = s * 1.5; m.condition = s * 6.0;
    const Smoke sm = evaluateSmoke(c, m);
    mixd(sm.puffsPerSec); mixd(sm.colour.r);
    std::vector<Puff> puffs;
    smokePuffs(c, sm, m.buildingId, s * 3.3, puffs);
    for (const Puff& p : puffs) { mixd(p.x); mixd(p.z); mixd(p.scale); mixd(p.alpha); }
    // Newer paths: drift, breath, dying.
    Scene w = sc;
    w.season = 3.4; w.weather.snow = 0.0; w.weather.snowCover = 0.2 + s * 0.05; w.weather.wind = 0.4 + s * 0.04;
    w.hour = s * 1.5; w.weather.hasAirTemp = (s % 2) == 0; w.weather.airTempC = 8.0 - s;
    const Ambient aw = evaluateAmbient(c, w);
    mixd(aw.breath); h = hashCombine(h, uint64_t(aw.fields[int(Kind::Drift)].count));
    breathPuffs(c, aw.breath, uint64_t(s), s * 0.77, puffs);
    for (const Puff& p : puffs) { mixd(p.x); mixd(p.z); mixd(p.scale); mixd(p.alpha); mixd(p.age); }
    const TimeSkipLayer dl = evaluateDying(c, s / 15.0, (s % 3) == 0);
    mixd(dl.ambientScale); h = hashCombine(h, uint64_t(dl.emberCount));
    // Who's home and foot dust.
    SmokeInput hs = m;
    hs.homeShare = (s % 4) / 3.0;
    const Smoke hsm = evaluateSmoke(c, hs);
    mixd(hsm.use);
    Weather gw; gw.rain = (s % 3) * 0.2; gw.snowCover = (s % 5 == 0) ? 0.5 : 0.0;
    const double dryv = groundDryness(c, s * 0.27, gw);
    mixd(dryv);
    footDust(c, dryv, 40.0 * s, uint64_t(s), s * 0.61, puffs);
    for (const Puff& p : puffs) { mixd(p.x); mixd(p.y); mixd(p.z); mixd(p.alpha); }
    // Wet ground.
    Weather ww; ww.rain = (s % 4) * 0.33; ww.snow = (s % 3) * 0.5; ww.snowCover = (s % 2) * 0.8;
    const WetLevels wl = evaluateWet(c, ww, s / 15.0, (s % 5) / 4.0);
    mixd(wl.drip);
    for (int k = 0; k < 3; ++k) {
      mixd(wl.impact[k]);
      wetImpacts(c, Impact(k), wl.impact[k], 0.75, s * 311.0, -s * 97.0, s * 0.41, puffs);
      for (const Puff& p : puffs) { mixd(p.x); mixd(p.y); mixd(p.z); mixd(p.alpha); }
    }
    eaveDrips(c, wl.drip, 600.0 + s * 20.0, uint64_t(s) * 5, s * 0.83, puffs);
    for (const Puff& p : puffs) { mixd(p.x); mixd(p.z); mixd(p.alpha); }
    // Echo motes.
    EchoInput ei; ei.strength = 60 + s * 3; ei.distanceCm = 200.0 * s; ei.timeSec = s * 0.9; ei.objectId = uint64_t(s) * 31;
    const EchoGlow eg = evaluateEcho(c, ei);
    echoMotes(c, eg, ei.objectId, 40.0 + s, 40.0, 90.0, s * 1.3, puffs);
    for (const Puff& p : puffs) { mixd(p.x); mixd(p.y); mixd(p.z); mixd(p.alpha); }
    // The Falls.
    FallsInput fi;
    fi.spray = s / 15.0; fi.mist = 1.0 - s / 20.0; fi.foam = 0.5; fi.rainbow = (s % 2) ? 0.8 : 0.0;
    fi.ice = (s % 5 == 0) ? 0.6 : 0.0; fi.windX = 0.3; fi.windY = -0.2; fi.quality = 0.75;
    const FallsLevels fl = evaluateFalls(c, fi);
    mixd(fl.rainbowAlpha); mixd(rainbowOpacity(c, fl, s / 15.0));
    for (int part = 0; part < 3; ++part) {
      fallsPuffs(c, fi, fl, FallsPart(part), s * 1.9, puffs);
      for (const Puff& p : puffs) { mixd(p.x); mixd(p.y); mixd(p.z); mixd(p.scale); mixd(p.alpha); }
    }
  }
  return h;
}

int main(int argc, char** argv) {
  const Config& c = defaultConfig();
  if (argc > 1 && std::strcmp(argv[1], "--dump-config") == 0) {
    std::fputs(dumpConfig(c).c_str(), stdout);
    return 0;
  }
  if (argc > 1 && std::strcmp(argv[1], "--golden") == 0) {
    std::printf("VFX golden %016llx\n", (unsigned long long)golden());
    return 0;
  }
  // --year: a played year at noon and at night, clear and then rainy.
  std::printf("%-7s %-6s %-5s", "season", "hour", "rain");
  for (int k = 0; k < kKindCount; ++k) std::printf(" %9s", kindName(Kind(k)));
  std::printf("\n");
  for (int step = 0; step < 16; ++step) {
    for (int variant = 0; variant < 3; ++variant) {
      Scene s;
      s.season = step * 0.25;
      s.night = variant == 1 ? 1.0 : 0.0;
      s.weather.rain = variant == 2 ? (step >= 12 ? 0.0 : 0.8) : 0.0;
      s.weather.snow = variant == 2 && step >= 12 ? 0.8 : 0.0;
      s.weather.fog = variant == 2 ? 0.5 : 0.0;
      s.weather.wind = 0.4;
      s.upkeep = 0.7;
      const Ambient a = evaluateAmbient(c, s);
      std::printf("%-7.2f %-6s %-5s", s.season, variant == 1 ? "night" : "noon", variant == 2 ? "wet" : "dry");
      for (int k = 0; k < kKindCount; ++k) std::printf(" %9d", a.fields[k].count);
      std::printf("\n");
    }
  }
  return 0;
}
