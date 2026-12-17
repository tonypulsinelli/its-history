// Every tunable number the VFX studio uses. Data/VFX/vfx.json is a dump of
// these defaults (its_history_vfx_tool --dump-config); a test byte-compares
// the two, so change a value here and regenerate the JSON in the same PR.
//
// Units: centimetres, seconds, counts. Colours are sRGB hex strings taken from
// Data/World/art_tokens.json (a test checks they still match the tokens).
#pragma once

#include <string>
#include <vector>

namespace ihv {

// The ambient particle kinds. Order is the order of Ambient::fields and of
// the UE module's instanced fields; append only.
enum class Kind : int {
  Leaves = 0,   // autumn leaves tumbling down (art tokens foliage.autumn_a/b/c)
  Petals,       // spring blossom petals
  Fluff,        // summer seed fluff and pollen, drifting in sun
  Fireflies,    // summer nights, calm and dry
  Rain,         // streaks, tilted by wind
  Snow,         // flakes, slow and swaying
  Dust,         // sunbeam motes; thicker in a run-down town
  FogWisps,     // low, slow, large soft sheets in fog
  Embers,       // Echo amber embers rising: time-skip and strong echoes. Never ambient (baseline 0).
  Drift,        // snow blown off roofs on a windy, clear day after snowfall
  Count
};
constexpr int kKindCount = int(Kind::Count);
const char* kindName(Kind k);

// One particle field: a box of particles that wraps around the camera, each
// particle's position a pure function of (seed, index, time). No state, so
// any frame can be evaluated on its own and replays look the same.
struct FieldDef {
  std::string id;
  int maxCount = 0;          // particles at intensity 1, quality Epic
  double boxXY = 4000.0;     // box side around the camera, cm
  double boxZ = 1500.0;      // box height, cm
  double boxZOffset = -200.0;// box bottom relative to camera z, cm
  double fallSpeed = 0.0;    // cm/s downward (negative rises)
  double fallJitter = 0.0;   // 0..1 per-particle speed spread
  double windCarry = 0.0;    // cm/s of drift at wind 1
  double swayAmp = 0.0;      // cm, side-to-side sway
  double swayHz = 0.0;       // sways per second
  double spinHz = 0.0;       // tumbles per second (leaves, petals)
  double size = 1.0;         // UE scale of the unit quad (1 = 100 cm)
  double sizeJitter = 0.0;   // 0..1
  double stretch = 1.0;      // length / width along velocity (rain streaks)
  double alpha = 1.0;        // opacity at intensity 1
  double emissive = 0.0;     // 0 lit by the scene, >0 glows (fireflies)
  double blinkHz = 0.0;      // brightness blink (fireflies), 0 = steady
  std::vector<std::string> colours; // picked per particle (first 4 used)
};

// When a field is on, from season, hour and weather. Every factor is 0..1 and
// they multiply.
struct FieldRule {
  // Season bump: peak position on the 0..4 season wheel and half-width.
  // width <= 0 means "every season".
  double seasonPeak = 0.0;
  double seasonWidth = 0.0;
  // Time of day: 0 = any, 1 = day only (fades with night), -1 = night only.
  int daylight = 0;
  double rainKill = 0.0;     // intensity *= 1 - rainKill * rain
  double snowKill = 0.0;
  double windBoost = 0.0;    // intensity *= 1 - windBoost + windBoost * wind (gusts shake leaves loose)
  double windKill = 0.0;     // intensity *= 1 - windKill * wind (fireflies hide in wind)
  double baseline = 1.0;     // intensity before weather when in season
  double upkeepBoost = 0.0;  // intensity *= 1 + upkeepBoost * (1 - upkeep) (dust in a neglected town)
  // Weather drivers: if set, intensity also multiplies by that weather amount.
  bool byRain = false;
  bool bySnow = false;
  bool byFog = false;
  // Roof drift: lying snow, no fresh snowfall, real wind.
  bool byDrift = false;
};

// Breath fog in cold air.
struct BreathDef {
  double fullAtC = 0.0;       // fully visible at or below this
  double noneAtC = 7.0;       // invisible at or above this
  double periodSec = 3.4;     // one breath
  double puffLifeSec = 1.6;
  double riseCmPerSec = 6.0;
  double outCmPerSec = 35.0;  // pushed forward from the mouth
  double windCarryCmPerSec = 60.0; // world-space drift at wind 1 (the caller applies it with Puff::age)
  double startScale = 0.04, endScale = 0.22;
  double alpha = 0.32;
  int puffsPerBreath = 3;
  double maxDistanceCm = 2500.0; // only people near the camera breathe visibly
  // Without Lighting's temperature: winter at any hour, spring/autumn early and late.
  double fallbackShoulder = 0.6;  // spring/autumn strength before morningHour / after eveningHour
  double morningHour = 8.0, eveningHour = 20.0;
  std::string colour = "#F3F1EC"; // ground.snow: pale, not white
};

struct Quality {
  // Count multiplier per quality level Low, Medium, High, Epic.
  double scale[4] = {0.2, 0.45, 0.75, 1.0};
  // Hard ceiling on all ambient particles together at Epic; lower levels scale it.
  int budget = 9000;
};

// Echo glow: the amber rim on things from the player's past lives. Player-only
// by design (UI token rule: the only UI colour allowed in the world).
struct EchoDef {
  std::string colour = "#E8A33D"; // art_tokens ui.echo_amber
  double minStrength = 10.0;      // Echo::strength below this shows nothing
  double minIntensity = 0.18;     // at minStrength
  double maxIntensity = 0.85;     // at strength 100
  double nearCm = 400.0;          // full strength within this distance
  double farCm = 3500.0;          // gone beyond this distance
  double periodSec = 3.6;         // one slow breath
  double pulseDepth = 0.35;       // 0 steady .. 1 fully off at the low point
  double rimWidth = 0.22;         // fresnel width at full intensity (material param)
  double revealSec = 2.4;         // first sighting: bloom in over this long
  double revealOvershoot = 0.4;   // brief extra brightness on first sighting
  double strongAt = 60.0;         // matches UI's kStrongBuildEcho: strong echoes shed motes
  double motesPerSec = 3.0;       // amber motes rising off a strong echo at strength 100
  double moteRiseCmPerSec = 18.0;
  double moteLifeSec = 4.0;       // each mote rises this long, then fades
  double moteSwayCm = 6.0;        // slow side-to-side drift
  double moteScale = 0.035;       // quad scale (3.5 cm)
  double moteAlpha = 0.85;
  double moteEmissive = 4.0;      // glow strength (material emissive multiplier)
  // Per kind intensity scale: person, building, record, headstone, built piece.
  double kindScale[5] = {1.0, 0.55, 0.9, 1.0, 0.7};
};

// Chimney smoke on occupied homes.
struct SmokeDef {
  std::string colourClean = "#D9D3C3"; // art_tokens decay.bleach_target: pale wood smoke
  std::string colourSoot = "#2F2C29";  // art_tokens decay.soot: a neglected stove
  double fireplaceShare = 0.7;         // share of homes that burn wood at all (stable per building)
  double seasonUse[4] = {0.25, 0.0, 0.55, 1.0}; // spring, summer, autumn, winter
  double morningPeak = 7.5, eveningPeak = 18.5, peakWidthHours = 2.5;
  double offPeak = 0.35;               // share of peak burning outside the peaks
  double nightUse = 0.5;               // banked fire overnight (scaled by season use)
  double nightStartHour = 22.5, nightEndHour = 5.0; // the banked-fire window
  double puffsPerSec = 6.0;            // at use 1
  double riseCmPerSec = 120.0;
  double rainDamp = 0.5;               // rise and spread reduced in rain
  double windLeanCmPerSec = 260.0;     // horizontal drift at wind 1
  double sootBelowCondition = 45.0;    // condition below this darkens smoke toward soot
  double puffLifeSec = 7.0;            // each puff lives this long
  int maxPuffs = 24;                   // per chimney, at Epic
  double puffStartScale = 0.35;        // quad scale at birth (1 = 1 m)
  double puffEndScale = 2.8;           // and at death
  double puffAlpha = 0.45;             // peak opacity
  double awayUse = 0.2;                // share of burning left when nobody is home (banked fire)
};

// Dust kicked up by feet on dry ground: summer roads, no rain, no snow.
struct FootDustDef {
  double summerPeak = 1.5;            // season of the driest ground (mid-summer)
  double seasonWidth = 1.3;
  double offSeason = 0.25;            // dryness outside summer, before weather
  double minSpeedCmPerSec = 40.0;     // standing still kicks up nothing
  double fullSpeedCmPerSec = 320.0;   // a run kicks up the most
  double stepPeriodSec = 0.55;        // steady cadence (walk and run alike)
  double puffLifeSec = 1.3;
  double riseCmPerSec = 14.0;
  double sideCm = 11.0;               // left/right foot offset
  double startScale = 0.08, endScale = 0.45;
  double alpha = 0.22;
  double windCarryCmPerSec = 70.0;    // world-space drift at wind 1 (caller applies it with Puff::age)
  double maxDistanceCm = 3000.0;
  std::string colour = "#B8A88A";     // dry road dust
};

// Particle layer during the time-skip. Cinematics owns the sequence and hands
// us one frame of numbers (FIHSkipFrame); this turns them into particle levels.
struct TimeSkipDef {
  double ambientBoost = 1.6;     // field counts at the height of the years roll
  double seasonBlur = 0.25;      // how far each field's season bump widens while racing
  double dustPeak = 0.8;         // dust motes at mid-roll ("the air of years")
  std::string emberColour = "#E8A33D";
  int emberCount = 240;          // amber embers rising off the old life, at EchoWeight 1
  double emberRiseCmPerSec = 60.0;
  double loopEmberScale = 1.4;   // a causal loop (GapYears 0) glows brighter: no years roll
  double dyingDim = 0.5;         // ambient particles thin by this much at the end of the Dying beat
  double dyingEmberShare = 0.3;  // share of emberCount rising by the end of the Dying beat
  double maxLeanDeg = 35.0;      // rain streaks lean at most this far with the cross-wind
};

// The Falls: spray, mist and foam at the plunge pool, and the rainbow in the
// mist. Lighting decides how much of each there is (FIHWaterState); this turns
// those levels into particles. Frame: x along the lip, y out from the cliff
// face, z up from the pool surface (cm).
struct FallsDef {
  // Per part: spray, mist, foam.
  int maxPuffs[3] = {160, 48, 64};       // at Epic and level 1
  double lifeSec[3] = {0.75, 9.0, 6.0};    // spray lands in ~0.4-0.8 s
  double startScale[3] = {0.25, 1.6, 0.6};
  double endScale[3] = {0.9, 6.5, 2.2};
  double alpha[3] = {0.55, 0.22, 0.7};
  double sprayOutCmPerSec = 420.0;       // thrown out of the plunge
  double sprayUpCmPerSec = 380.0;
  double gravityCmPerSec2 = 980.0;
  double mistRiseCmPerSec = 45.0;
  double mistOutCmPerSec = 60.0;
  double foamOutCmPerSec = 90.0;         // white water spreading over the pool
  double windCarryCmPerSec = 220.0;      // mist and spray drift at wind 1
  double plungeDepthCm = 300.0;          // how far out from the face the water lands
  double rainbowAlpha = 0.35;            // at Rainbow 1 with full mist
  double rainbowOutCm = 1100.0;          // the bow hangs in the mist this far downstream
  double rainbowUpCm = 250.0;            // and this high above the pool
  double rainbowScale = 28.0;            // quad scale (1 = 1 m)
  double rainbowViewMin = 0.45, rainbowViewFull = 0.85; // cos(view to antisolar): faint .. full
  double levelFade = 0.08;               // slots fade in over this much level, never pop
  std::string colour = "#F3F1EC";        // ground.snow: pale, not white
};

// Wet weather at ground level: splashes and puddle ripples where rain lands,
// soft puffs where snow settles, drips off eaves during and after rain.
// Driven by Lighting's state (Rain, Snow, SnowCover, Wet, Puddles).
struct WetDef {
  // Per impact kind: rain splash, puddle ripple, snow settle.
  int maxImpacts[3] = {260, 90, 90};     // at Epic and level 1, in the box around the camera
  double lifeSec[3] = {0.22, 0.9, 0.9};
  double startScale[3] = {0.05, 0.04, 0.05};
  double endScale[3] = {0.18, 0.42, 0.16};
  double alpha[3] = {0.5, 0.5, 0.3};
  double rise[3] = {6.0, 0.0, 4.0};      // cm/s the puff lifts off the ground
  double boxCm = 2400.0;                 // side of the square around the camera
  double edgeFadeCm = 300.0;             // fade at the box edge (slots wrap there)
  double snowCoverShare = 0.6;           // settle puffs need some lying snow to show
  double dripPerMetrePerSec = 0.7;       // eave drips at level 1
  double dripLifeSec = 0.6;
  double dripGravityCmPerSec2 = 980.0;
  double dripScale = 0.03;
  double dripStretch = 4.0;              // drawn this many times taller than wide
  double dripAlpha = 0.65;
  double dripAfterRain = 0.5;            // drip level from Wet alone once the rain stops
  double eaveHeightShare = 1.0;          // eave height as a share of the wall body's height (1 = wall top)
  double dripMaxDistanceCm = 2500.0;
  std::string colourWater = "#C9D2D6";   // grey-blue water catching the sky
  std::string colourSnow = "#F3F1EC";    // ground.snow
};

struct Config {
  Quality quality;
  std::vector<FieldDef> fields;  // kKindCount entries, in Kind order
  std::vector<FieldRule> rules;  // kKindCount entries, in Kind order
  EchoDef echo;
  SmokeDef smoke;
  TimeSkipDef timeSkip;
  BreathDef breath;
  FallsDef falls;
  FootDustDef footDust;
  WetDef wet;
};

const Config& defaultConfig();

// The config as JSON (stable formatting, ends with a newline).
std::string dumpConfig(const Config& c);

} // namespace ihv
