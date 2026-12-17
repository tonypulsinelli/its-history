#include "ItsHistoryVFX/Config.h"

#include <cstdio>

namespace ihv {

const char* kindName(Kind k) {
  switch (k) {
    case Kind::Leaves: return "leaves";
    case Kind::Petals: return "petals";
    case Kind::Fluff: return "fluff";
    case Kind::Fireflies: return "fireflies";
    case Kind::Rain: return "rain";
    case Kind::Snow: return "snow";
    case Kind::Dust: return "dust";
    case Kind::FogWisps: return "fog_wisps";
    case Kind::Embers: return "embers";
    case Kind::Drift: return "drift";
    default: return "?";
  }
}

static Config makeDefaults() {
  Config c;
  c.fields.resize(kKindCount);
  c.rules.resize(kKindCount);

  // Season wheel: 0 = start of spring, 1 summer, 2 autumn, 3 winter, 4 wraps.
  {
    FieldDef& f = c.fields[int(Kind::Leaves)];
    f.id = "leaves"; f.maxCount = 900; f.boxXY = 3600; f.boxZ = 1100; f.boxZOffset = -250;
    f.fallSpeed = 55; f.fallJitter = 0.5; f.windCarry = 320; f.swayAmp = 60; f.swayHz = 0.35;
    f.spinHz = 0.6; f.size = 0.06; f.sizeJitter = 0.35; f.stretch = 1.0; f.alpha = 1.0;
    f.colours = {"#E0893A", "#C4452F", "#E7C04A"}; // foliage.autumn_a/b/c
    FieldRule& r = c.rules[int(Kind::Leaves)];
    r.seasonPeak = 2.55; r.seasonWidth = 0.75; r.rainKill = 0.6; r.snowKill = 0.9; r.windBoost = 0.6;
  }
  {
    FieldDef& f = c.fields[int(Kind::Petals)];
    f.id = "petals"; f.maxCount = 500; f.boxXY = 3000; f.boxZ = 900; f.boxZOffset = -200;
    f.fallSpeed = 30; f.fallJitter = 0.5; f.windCarry = 260; f.swayAmp = 45; f.swayHz = 0.5;
    f.spinHz = 0.8; f.size = 0.025; f.sizeJitter = 0.3; f.alpha = 0.95;
    f.colours = {"#F6E3E8", "#F2C9D4", "#FBF4EE"}; // blossom whites and pinks (World art to add as tokens)
    FieldRule& r = c.rules[int(Kind::Petals)];
    r.seasonPeak = 0.35; r.seasonWidth = 0.45; r.rainKill = 0.8; r.windBoost = 0.5;
  }
  {
    FieldDef& f = c.fields[int(Kind::Fluff)];
    f.id = "fluff"; f.maxCount = 700; f.boxXY = 2600; f.boxZ = 700; f.boxZOffset = -150;
    f.fallSpeed = 4; f.fallJitter = 1.0; f.windCarry = 140; f.swayAmp = 35; f.swayHz = 0.2;
    f.spinHz = 0.0; f.size = 0.012; f.sizeJitter = 0.5; f.alpha = 0.7; f.emissive = 0.15;
    f.colours = {"#FBF4E2", "#F1E6B8"};
    FieldRule& r = c.rules[int(Kind::Fluff)];
    r.seasonPeak = 1.35; r.seasonWidth = 0.6; r.daylight = 1; r.rainKill = 1.0; r.windKill = 0.3; r.baseline = 0.8;
  }
  {
    FieldDef& f = c.fields[int(Kind::Fireflies)];
    f.id = "fireflies"; f.maxCount = 160; f.boxXY = 3000; f.boxZ = 350; f.boxZOffset = -150;
    f.fallSpeed = 0; f.fallJitter = 1.0; f.windCarry = 20; f.swayAmp = 80; f.swayHz = 0.12;
    f.size = 0.01; f.sizeJitter = 0.2; f.alpha = 1.0; f.emissive = 6.0; f.blinkHz = 0.45;
    f.colours = {"#E6F27A", "#F6F05A"}; // accent_80s.neon_lemon, softened
    FieldRule& r = c.rules[int(Kind::Fireflies)];
    r.seasonPeak = 1.55; r.seasonWidth = 0.5; r.daylight = -1; r.rainKill = 1.0; r.windKill = 0.8;
  }
  {
    FieldDef& f = c.fields[int(Kind::Rain)];
    f.id = "rain"; f.maxCount = 4200; f.boxXY = 2400; f.boxZ = 1400; f.boxZOffset = -300;
    f.fallSpeed = 900; f.fallJitter = 0.15; f.windCarry = 420; f.size = 0.008; f.sizeJitter = 0.3;
    f.stretch = 14.0; f.alpha = 0.35;
    f.colours = {"#BFCAD3", "#D8E3EC"}; // fog_color noon, a touch darker
    FieldRule& r = c.rules[int(Kind::Rain)];
    r.byRain = true;
  }
  {
    FieldDef& f = c.fields[int(Kind::Snow)];
    f.id = "snow"; f.maxCount = 3200; f.boxXY = 2800; f.boxZ = 1300; f.boxZOffset = -300;
    f.fallSpeed = 85; f.fallJitter = 0.4; f.windCarry = 300; f.swayAmp = 30; f.swayHz = 0.4;
    f.size = 0.012; f.sizeJitter = 0.5; f.alpha = 0.9;
    f.colours = {"#F3F1EC"}; // ground.snow
    FieldRule& r = c.rules[int(Kind::Snow)];
    r.bySnow = true;
  }
  {
    FieldDef& f = c.fields[int(Kind::Dust)];
    f.id = "dust"; f.maxCount = 600; f.boxXY = 1600; f.boxZ = 500; f.boxZOffset = -120;
    f.fallSpeed = 1.5; f.fallJitter = 1.0; f.windCarry = 40; f.swayAmp = 12; f.swayHz = 0.08;
    f.size = 0.004; f.sizeJitter = 0.6; f.alpha = 0.55; f.emissive = 0.3;
    f.colours = {"#EAE3D2", "#F1E6B8"}; // sky.haze, street.line_paint
    FieldRule& r = c.rules[int(Kind::Dust)];
    r.daylight = 1; r.baseline = 0.3; r.rainKill = 1.0; r.snowKill = 1.0; r.windKill = 0.6; r.upkeepBoost = 1.5;
  }
  {
    FieldDef& f = c.fields[int(Kind::FogWisps)];
    f.id = "fog_wisps"; f.maxCount = 70; f.boxXY = 5000; f.boxZ = 300; f.boxZOffset = -180;
    f.fallSpeed = 0; f.fallJitter = 0.0; f.windCarry = 90; f.swayAmp = 120; f.swayHz = 0.03;
    f.size = 6.0; f.sizeJitter = 0.5; f.alpha = 0.12;
    f.colours = {"#DCE4EA", "#E9C9B8"}; // fog colours morning / dawn
    FieldRule& r = c.rules[int(Kind::FogWisps)];
    r.byFog = true; r.windKill = 0.5;
  }
  {
    FieldDef& f = c.fields[int(Kind::Embers)];
    f.id = "embers"; f.maxCount = 240; f.boxXY = 1800; f.boxZ = 900; f.boxZOffset = -150;
    f.fallSpeed = -60; f.fallJitter = 0.6; f.windCarry = 30; f.swayAmp = 25; f.swayHz = 0.25;
    f.size = 0.006; f.sizeJitter = 0.5; f.alpha = 1.0; f.emissive = 4.0; f.blinkHz = 0.2;
    f.colours = {"#E8A33D"}; // ui.echo_amber: the one UI colour allowed in the world
    FieldRule& r = c.rules[int(Kind::Embers)];
    r.baseline = 0.0; // only the time-skip layer and strong echoes ask for embers
  }
  {
    FieldDef& f = c.fields[int(Kind::Drift)];
    f.id = "drift"; f.maxCount = 350; f.boxXY = 3000; f.boxZ = 700; f.boxZOffset = 150;
    f.fallSpeed = 40; f.fallJitter = 0.6; f.windCarry = 700; f.swayAmp = 40; f.swayHz = 0.6;
    f.size = 0.008; f.sizeJitter = 0.5; f.alpha = 0.7;
    f.colours = {"#F3F1EC"}; // ground.snow
    FieldRule& r = c.rules[int(Kind::Drift)];
    r.byDrift = true;
  }
  return c;
}

const Config& defaultConfig() {
  static const Config c = makeDefaults();
  return c;
}

// ---- dump ----

static std::string num(double d) {
  char buf[64];
  std::snprintf(buf, sizeof buf, "%.10g", d);
  return buf;
}
static std::string str(const std::string& s) { return "\"" + s + "\""; }

namespace {
struct Out {
  std::string s;
  int depth = 0;
  bool first = true;
  void indent() { s.append(size_t(depth) * 2, ' '); }
  void key(const char* k) {
    if (!first) s += ",\n";
    first = false;
    indent();
    s += "\"";
    s += k;
    s += "\": ";
  }
  void open(const char* k) { key(k); s += "{\n"; ++depth; first = true; }
  void close() { s += "\n"; --depth; indent(); s += "}"; first = false; }
  void kv(const char* k, const std::string& raw) { key(k); s += raw; }
};
std::string list(const double* v, int n) {
  std::string s = "[";
  for (int i = 0; i < n; ++i) s += (i ? ", " : "") + num(v[i]);
  return s + "]";
}
std::string list(const std::vector<std::string>& v) {
  std::string s = "[";
  for (size_t i = 0; i < v.size(); ++i) s += (i ? ", " : "") + str(v[i]);
  return s + "]";
}
} // namespace

std::string dumpConfig(const Config& c) {
  Out o;
  o.s = "{\n";
  o.depth = 1;
  o.kv("_doc", str("VFX studio tunables (Libs/VFX/Public/ItsHistoryVFX/Config.h). GENERATED: its_history_vfx_tool --dump-config > Data/VFX/vfx.json. Edit the C++ defaults, not this file. Units cm, seconds. Colours are art_tokens hex."));
  o.open("quality");
  o.kv("scale_low_medium_high_epic", list(c.quality.scale, 4));
  o.kv("budget", num(c.quality.budget));
  o.close();
  o.open("fields");
  for (int i = 0; i < kKindCount && i < int(c.fields.size()); ++i) {
    const FieldDef& f = c.fields[size_t(i)];
    const FieldRule& r = c.rules[size_t(i)];
    o.open(f.id.c_str());
    o.kv("max_count", num(f.maxCount));
    o.kv("box_xy", num(f.boxXY));
    o.kv("box_z", num(f.boxZ));
    o.kv("box_z_offset", num(f.boxZOffset));
    o.kv("fall_speed", num(f.fallSpeed));
    o.kv("fall_jitter", num(f.fallJitter));
    o.kv("wind_carry", num(f.windCarry));
    o.kv("sway_amp", num(f.swayAmp));
    o.kv("sway_hz", num(f.swayHz));
    o.kv("spin_hz", num(f.spinHz));
    o.kv("size", num(f.size));
    o.kv("size_jitter", num(f.sizeJitter));
    o.kv("stretch", num(f.stretch));
    o.kv("alpha", num(f.alpha));
    o.kv("emissive", num(f.emissive));
    o.kv("blink_hz", num(f.blinkHz));
    o.kv("colours", list(f.colours));
    o.open("rule");
    o.kv("season_peak", num(r.seasonPeak));
    o.kv("season_width", num(r.seasonWidth));
    o.kv("daylight", num(r.daylight));
    o.kv("baseline", num(r.baseline));
    o.kv("rain_kill", num(r.rainKill));
    o.kv("snow_kill", num(r.snowKill));
    o.kv("wind_boost", num(r.windBoost));
    o.kv("wind_kill", num(r.windKill));
    o.kv("upkeep_boost", num(r.upkeepBoost));
    o.kv("by_rain", r.byRain ? "true" : "false");
    o.kv("by_snow", r.bySnow ? "true" : "false");
    o.kv("by_fog", r.byFog ? "true" : "false");
    o.kv("by_drift", r.byDrift ? "true" : "false");
    o.close();
    o.close();
  }
  o.close();
  const EchoDef& e = c.echo;
  o.open("echo");
  o.kv("colour", str(e.colour));
  o.kv("min_strength", num(e.minStrength));
  o.kv("min_intensity", num(e.minIntensity));
  o.kv("max_intensity", num(e.maxIntensity));
  o.kv("near_cm", num(e.nearCm));
  o.kv("far_cm", num(e.farCm));
  o.kv("period_sec", num(e.periodSec));
  o.kv("pulse_depth", num(e.pulseDepth));
  o.kv("rim_width", num(e.rimWidth));
  o.kv("reveal_sec", num(e.revealSec));
  o.kv("reveal_overshoot", num(e.revealOvershoot));
  o.kv("strong_at", num(e.strongAt));
  o.kv("motes_per_sec", num(e.motesPerSec));
  o.kv("mote_rise_cm_per_sec", num(e.moteRiseCmPerSec));
  o.kv("mote_life_sec", num(e.moteLifeSec));
  o.kv("mote_sway_cm", num(e.moteSwayCm));
  o.kv("mote_scale", num(e.moteScale));
  o.kv("mote_alpha", num(e.moteAlpha));
  o.kv("mote_emissive", num(e.moteEmissive));
  o.kv("kind_scale_person_building_record_headstone_built", list(e.kindScale, 5));
  o.close();
  const SmokeDef& m = c.smoke;
  o.open("chimney_smoke");
  o.kv("colour_clean", str(m.colourClean));
  o.kv("colour_soot", str(m.colourSoot));
  o.kv("fireplace_share", num(m.fireplaceShare));
  o.kv("season_use_spring_summer_autumn_winter", list(m.seasonUse, 4));
  o.kv("morning_peak", num(m.morningPeak));
  o.kv("evening_peak", num(m.eveningPeak));
  o.kv("peak_width_hours", num(m.peakWidthHours));
  o.kv("off_peak", num(m.offPeak));
  o.kv("night_use", num(m.nightUse));
  o.kv("night_start_hour", num(m.nightStartHour));
  o.kv("night_end_hour", num(m.nightEndHour));
  o.kv("puffs_per_sec", num(m.puffsPerSec));
  o.kv("rise_cm_per_sec", num(m.riseCmPerSec));
  o.kv("rain_damp", num(m.rainDamp));
  o.kv("wind_lean_cm_per_sec", num(m.windLeanCmPerSec));
  o.kv("soot_below_condition", num(m.sootBelowCondition));
  o.kv("puff_life_sec", num(m.puffLifeSec));
  o.kv("max_puffs", num(m.maxPuffs));
  o.kv("puff_start_scale", num(m.puffStartScale));
  o.kv("puff_end_scale", num(m.puffEndScale));
  o.kv("puff_alpha", num(m.puffAlpha));
  o.kv("away_use", num(m.awayUse));
  o.close();
  const TimeSkipDef& t = c.timeSkip;
  o.open("time_skip");
  o.kv("ambient_boost", num(t.ambientBoost));
  o.kv("season_blur", num(t.seasonBlur));
  o.kv("dust_peak", num(t.dustPeak));
  o.kv("ember_colour", str(t.emberColour));
  o.kv("ember_count", num(t.emberCount));
  o.kv("ember_rise_cm_per_sec", num(t.emberRiseCmPerSec));
  o.kv("loop_ember_scale", num(t.loopEmberScale));
  o.kv("dying_dim", num(t.dyingDim));
  o.kv("dying_ember_share", num(t.dyingEmberShare));
  o.kv("max_lean_deg", num(t.maxLeanDeg));
  o.close();
  const BreathDef& b = c.breath;
  o.open("breath");
  o.kv("full_at_c", num(b.fullAtC));
  o.kv("none_at_c", num(b.noneAtC));
  o.kv("period_sec", num(b.periodSec));
  o.kv("puff_life_sec", num(b.puffLifeSec));
  o.kv("rise_cm_per_sec", num(b.riseCmPerSec));
  o.kv("out_cm_per_sec", num(b.outCmPerSec));
  o.kv("wind_carry_cm_per_sec", num(b.windCarryCmPerSec));
  o.kv("start_scale", num(b.startScale));
  o.kv("end_scale", num(b.endScale));
  o.kv("alpha", num(b.alpha));
  o.kv("puffs_per_breath", num(b.puffsPerBreath));
  o.kv("max_distance_cm", num(b.maxDistanceCm));
  o.kv("fallback_shoulder", num(b.fallbackShoulder));
  o.kv("morning_hour", num(b.morningHour));
  o.kv("evening_hour", num(b.eveningHour));
  o.kv("colour", str(b.colour));
  o.close();
  const FallsDef& f = c.falls;
  o.open("falls");
  static const char* kParts[3] = {"spray", "mist", "foam"};
  for (int i = 0; i < 3; ++i) {
    o.open(kParts[i]);
    o.kv("max_puffs", num(f.maxPuffs[i]));
    o.kv("life_sec", num(f.lifeSec[i]));
    o.kv("start_scale", num(f.startScale[i]));
    o.kv("end_scale", num(f.endScale[i]));
    o.kv("alpha", num(f.alpha[i]));
    o.close();
  }
  o.kv("spray_out_cm_per_sec", num(f.sprayOutCmPerSec));
  o.kv("spray_up_cm_per_sec", num(f.sprayUpCmPerSec));
  o.kv("gravity_cm_per_sec2", num(f.gravityCmPerSec2));
  o.kv("mist_rise_cm_per_sec", num(f.mistRiseCmPerSec));
  o.kv("mist_out_cm_per_sec", num(f.mistOutCmPerSec));
  o.kv("foam_out_cm_per_sec", num(f.foamOutCmPerSec));
  o.kv("wind_carry_cm_per_sec", num(f.windCarryCmPerSec));
  o.kv("plunge_depth_cm", num(f.plungeDepthCm));
  o.kv("rainbow_alpha", num(f.rainbowAlpha));
  o.kv("rainbow_out_cm", num(f.rainbowOutCm));
  o.kv("rainbow_up_cm", num(f.rainbowUpCm));
  o.kv("rainbow_scale", num(f.rainbowScale));
  o.kv("rainbow_view_min", num(f.rainbowViewMin));
  o.kv("rainbow_view_full", num(f.rainbowViewFull));
  o.kv("level_fade", num(f.levelFade));
  o.kv("colour", str(f.colour));
  o.close();
  const FootDustDef& d = c.footDust;
  o.open("foot_dust");
  o.kv("summer_peak", num(d.summerPeak));
  o.kv("season_width", num(d.seasonWidth));
  o.kv("off_season", num(d.offSeason));
  o.kv("min_speed_cm_per_sec", num(d.minSpeedCmPerSec));
  o.kv("full_speed_cm_per_sec", num(d.fullSpeedCmPerSec));
  o.kv("step_period_sec", num(d.stepPeriodSec));
  o.kv("puff_life_sec", num(d.puffLifeSec));
  o.kv("rise_cm_per_sec", num(d.riseCmPerSec));
  o.kv("side_cm", num(d.sideCm));
  o.kv("start_scale", num(d.startScale));
  o.kv("end_scale", num(d.endScale));
  o.kv("alpha", num(d.alpha));
  o.kv("wind_carry_cm_per_sec", num(d.windCarryCmPerSec));
  o.kv("max_distance_cm", num(d.maxDistanceCm));
  o.kv("colour", str(d.colour));
  o.close();
  const WetDef& wd = c.wet;
  o.open("wet");
  static const char* kImpacts[3] = {"splash", "ripple", "snow_settle"};
  for (int i = 0; i < 3; ++i) {
    o.open(kImpacts[i]);
    o.kv("max_impacts", num(wd.maxImpacts[i]));
    o.kv("life_sec", num(wd.lifeSec[i]));
    o.kv("start_scale", num(wd.startScale[i]));
    o.kv("end_scale", num(wd.endScale[i]));
    o.kv("alpha", num(wd.alpha[i]));
    o.kv("rise", num(wd.rise[i]));
    o.close();
  }
  o.kv("box_cm", num(wd.boxCm));
  o.kv("edge_fade_cm", num(wd.edgeFadeCm));
  o.kv("snow_cover_share", num(wd.snowCoverShare));
  o.kv("drip_per_metre_per_sec", num(wd.dripPerMetrePerSec));
  o.kv("drip_life_sec", num(wd.dripLifeSec));
  o.kv("drip_gravity_cm_per_sec2", num(wd.dripGravityCmPerSec2));
  o.kv("drip_scale", num(wd.dripScale));
  o.kv("drip_stretch", num(wd.dripStretch));
  o.kv("drip_alpha", num(wd.dripAlpha));
  o.kv("drip_after_rain", num(wd.dripAfterRain));
  o.kv("eave_height_share", num(wd.eaveHeightShare));
  o.kv("drip_max_distance_cm", num(wd.dripMaxDistanceCm));
  o.kv("colour_water", str(wd.colourWater));
  o.kv("colour_snow", str(wd.colourSnow));
  o.close();
  o.s += "\n}\n";
  return o.s;
}

} // namespace ihv
