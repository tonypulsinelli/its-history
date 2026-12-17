// What the VFX studio draws, as pure functions of the moment. Unreal calls
// these each frame and pushes the results into instanced meshes, Niagara user
// parameters and material parameters. Nothing here decides weather (Lighting
// does, in Libs/Lighting) or the time-skip timing (Cinematics does): those
// arrive as inputs.
#pragma once

#include "ItsHistoryVFX/Config.h"
#include "ItsHistoryVFX/Math.h"

#include <cstdint>
#include <vector>

namespace ihv {

// ---- Inputs -----------------------------------------------------------------

// Field names match Lighting's ihl::LightState / FIHLightState.
struct Weather {
  double rain = 0.0;       // 0..1 falling rain
  double snow = 0.0;       // 0..1 falling snow
  double fog = 0.0;        // 0..1
  double wind = 0.0;       // 0..1
  double windDirDeg = 0.0; // 0 = +X (east), counter-clockwise toward +Y (north)
  double snowCover = 0.0;  // 0..1 lying snow (roof drift blows off it)
  // Air temperature in C (Lighting's AirTempC). NaN-free flag: hasAirTemp false
  // until Lighting ships it, then breath falls back to season and hour.
  bool hasAirTemp = false;
  double airTempC = 10.0;
};

struct Scene {
  double season = 0.0;  // 0..4: 0 spring, 1 summer, 2 autumn, 3 winter (fraction blends)
  double night = 0.0;   // 0 day .. 1 deep night (AIHAtmosphere::GetNightAlpha)
  double upkeep = 1.0;  // town average condition 0..1
  double hour = 12.0;   // 0..24 (breath fallback without a temperature)
  Weather weather;
  int quality = 3;      // 0 Low, 1 Medium, 2 High, 3 Epic
  // Time-skip widening of season bumps (TimeSkipLayer::seasonBlur), 0 normally.
  double seasonBlur = 0.0;
  // Multiplies every field's count (TimeSkipLayer::ambientScale), 1 normally.
  double ambientScale = 1.0;
};

// ---- Ambient fields -----------------------------------------------------------

struct FieldLevel {
  double intensity = 0.0; // 0..1 (before quality)
  int count = 0;          // particles to draw, after quality and the shared budget
};

struct Ambient {
  FieldLevel fields[kKindCount];
  double windX = 0.0, windY = 0.0; // unit wind direction scaled by wind 0..1
  int total = 0;
  double breath = 0.0; // 0..1 how visible people's breath is (cold air)
};

// How strongly a season bump fires at a point on the season wheel (0..1).
double seasonWeight(double season, double peak, double width);

Ambient evaluateAmbient(const Config& c, const Scene& s);

// One drawn particle. Positions in world cm; rotation in degrees.
struct Particle {
  double x = 0.0, y = 0.0, z = 0.0;
  double yaw = 0.0, pitch = 0.0, roll = 0.0;
  // Billboards face the camera (pitch -90, yaw toward it); their `roll` is a
  // lean in degrees about the facing axis, applied after facing (rain leans
  // with the cross-wind). Other particles use yaw/pitch/roll as a plain rotator.
  bool billboard = false;
  double scaleX = 1.0, scaleY = 1.0; // quad scale (X stretched along fall for rain)
  Rgb colour;
  double alpha = 1.0;     // includes edge fade near the box faces
  double emissive = 0.0;  // includes blink
};

// Fills `out` with the first `count` particles of a field around the camera at
// time t (seconds of game time; any monotonic clock). Stateless: particle i's
// position depends only on (seed, kind, i, t, camera, wind), and particles do
// not jump when the camera moves because the box wraps in world space.
void evaluateField(const Config& c, Kind kind, int count, uint64_t seed, double t,
                   double camX, double camY, double camZ, double windX, double windY,
                   std::vector<Particle>& out);

// ---- Echo glow ----------------------------------------------------------------

enum class EchoKind : int { Person = 0, Building, Record, Headstone, BuiltPiece };

struct EchoInput {
  int strength = 0;            // 0..100 (sim Echoes / ihb::Echo::strength); UE maps flags to a strength
  EchoKind kind = EchoKind::Person;
  uint64_t objectId = 0;       // stable id (person, building, record): desyncs the pulse
  double distanceCm = 0.0;     // from the player's character
  double timeSec = 0.0;        // any clock
  double secondsSinceSeen = -1;// <0 never seen yet; 0.. since the player first noticed it
  bool reduceMotion = false;   // accessibility: no pulse, no motes
};

struct EchoGlow {
  bool visible = false;
  double intensity = 0.0;  // 0..1 emissive scale of the overlay
  double rimWidth = 0.0;   // material fresnel width
  Rgb colour;
  double motesPerSec = 0.0;
  double moteRiseCmPerSec = 0.0;
};

EchoGlow evaluateEcho(const Config& c, const EchoInput& in);


// ---- Chimney smoke ------------------------------------------------------------

struct SmokeInput {
  uint64_t buildingId = 0;
  bool occupied = false;
  double homeShare = -1.0; // share of residents home now (NPC whereabouts); <0 unknown = assume home
  bool hasChimney = true;  // from the kit; false for flats, shops without one
  double condition = 100;  // 0..100
  double season = 0.0;     // 0..4
  double hour = 12.0;      // 0..24
  Weather weather;
};

struct Smoke {
  bool active = false;
  double use = 0.0;          // 0..1 how hard the fire is burning
  double puffsPerSec = 0.0;
  double riseCmPerSec = 0.0;
  double driftX = 0.0, driftY = 0.0; // cm/s horizontal, from wind
  Rgb colour;
};

// True if this building burns wood at all (stable for its id).
bool hasFireplace(const Config& c, uint64_t buildingId);
Smoke evaluateSmoke(const Config& c, const SmokeInput& in);

// The puffs of one chimney at time t, relative to the chimney top (cm).
// Stateless: puffs are born on a fixed clock (one slot every
// puffLifeSec/maxPuffs seconds); a slot is used when its hash falls under the
// burn rate, so a rate change adds or drops whole puffs and none ever jumps.
// To thin smoke (quality), scale Smoke::puffsPerSec, never truncate the list.
// Puffs come newest first. `out` is cleared first.
struct Puff {
  double x = 0.0, y = 0.0, z = 0.0; // offset from the chimney top, cm
  double age = 0.0;                 // seconds since this puff was born
  double scale = 1.0;               // UE quad scale (1 = 100 cm)
  double alpha = 0.0;
};
void smokePuffs(const Config& c, const Smoke& s, uint64_t buildingId, double t, std::vector<Puff>& out);

// Breath fog on one person (Ambient::breath as intensity): a small puff each
// breath from the mouth. Puff::x is "out of the mouth" along the person's
// facing, z is up; y stays 0. Wind drift is world-space, so the caller adds
// it (windCarry * age, see BreathDef::windCarryCmPerSec and breathAge).
void breathPuffs(const Config& c, double intensity, uint64_t personId, double t, std::vector<Puff>& out);

// Amber motes rising off a strong echo (EchoGlow::motesPerSec > 0), stateless:
// slots born on a fixed clock, shown when their hash is under the rate (fading
// in near the threshold). Offsets are cm from the object's bounds centre; motes
// start inside the lower half of its box (extent = half sizes) and rise.
// Puff::scale is the quad scale; colour is EchoDef::colour. `out` is cleared first.
void echoMotes(const Config& c, const EchoGlow& g, uint64_t objectId, double extentX, double extentY, double extentZ,
               double t, std::vector<Puff>& out);

// ---- Foot dust ------------------------------------------------------------------

// How dry the ground is now, 0..1: summer peaks, rain and snow put it out.
double groundDryness(const Config& c, double season, const Weather& w);

// Dust behind one walker: a small puff at each step (steady cadence, alternating
// feet), left where it was kicked up. Frame: x along the walker's facing (puffs
// trail behind, so x < 0), y to their left, z up from the ground. Amount grows
// with speed and dryness. World-space wind drift is the caller's
// (FootDustDef::windCarryCmPerSec * age). `out` is cleared first.
void footDust(const Config& c, double dryness, double speedCmPerSec, uint64_t personId, double t,
              std::vector<Puff>& out);

// ---- Wet ground: splashes, ripples, settling snow, eave drips ------------------

enum class Impact { Splash = 0, Ripple = 1, SnowSettle = 2 };

struct WetLevels {
  double impact[3] = {0.0, 0.0, 0.0}; // splash, ripple, snow settle, 0..1
  double drip = 0.0;                  // eave drips 0..1
};
// wet and puddles are Lighting's surface state (0..1).
WetLevels evaluateWet(const Config& c, const Weather& w, double wet, double puddles);

// Impacts of one kind in the square around the camera, stateless: slots on a
// fixed world lattice (they wrap, faded, at the box edge, so nothing slides
// with the camera), born on a clock, shown when their hash is under the level.
// Puff::x/y are WORLD cm; z is the lift above the ground (the caller adds the
// ground height). Ripples lie flat. `out` is cleared first.
void wetImpacts(const Config& c, Impact kind, double level, double quality, double camX, double camY, double t,
                std::vector<Puff>& out);

// Drips off one eave of `lengthCm`: x along the eave (centred), z falling below
// it (negative). Draw stretched (WetDef::dripStretch). `out` is cleared first.
void eaveDrips(const Config& c, double level, double lengthCm, uint64_t eaveId, double t, std::vector<Puff>& out);

// ---- The Falls ------------------------------------------------------------------

// Lighting's FIHWaterState, the fields we read (0..1), plus the Falls' size
// from Town and the wind turned into the Falls' frame by the caller.
struct FallsInput {
  double spray = 0.0, mist = 0.0, foam = 0.0, rainbow = 0.0;
  double flow = 1.0;          // FallsFlow
  double ice = 0.0;           // FallsIce: frozen water throws nothing
  double windX = 0.0, windY = 0.0; // wind * direction, in the Falls' frame (-1..1)
  double widthCm = 1200.0;    // lip width
  double quality = 1.0;       // Quality::scale for the current level
};

enum class FallsPart { Spray = 0, Mist = 1, Foam = 2 };

struct FallsLevels {
  double part[3] = {0.0, 0.0, 0.0}; // spray, mist, foam after flow and ice
  double rainbowAlpha = 0.0;        // the rainbow quad, already scaled by mist
};
FallsLevels evaluateFalls(const Config& c, const FallsInput& in);

// How much of the rainbow shows from where the camera stands: a bow only
// appears with the sun behind you. viewCos = cosine between the camera's line
// of sight to the bow and Lighting's RainbowAzimuthDeg (antisolar) direction.
double rainbowOpacity(const Config& c, const FallsLevels& lv, double viewCos);

// The particles of one part at time t, in the Falls' frame. Stateless like
// smoke: fixed slots on a clock, a slot shows when its hash is under the
// level (fading in near the threshold), and its spot is re-drawn each cycle.
// Foam lies flat on the pool (the caller draws it face-up); spray and mist
// face the camera. `out` is cleared first.
void fallsPuffs(const Config& c, const FallsInput& in, const FallsLevels& lv, FallsPart part, double t,
                std::vector<Puff>& out);

// ---- Time-skip layer ------------------------------------------------------------

// Cinematics' FIHSkipFrame, the fields we read (names match).
struct SkipFrame {
  double sequenceAlpha = 0.0; // 0..1 over the whole skip
  double yearsProgress = 0.0; // 0..1 over the years roll
  int gapYears = 0;           // 0 = causal loop
  double seasonPhase = 0.0;   // 0..4 wraps; drives the seasons racing past
  double echoWeight = 0.0;    // 0..1 amber weight: rises, holds, falls
  double fade = 0.0;          // 0..1 to black
  bool loop = false;
  bool runEnd = false;
  bool reduceMotion = false;
};

struct TimeSkipLayer {
  double season = 0.0;       // feed into Scene::season
  double seasonBlur = 0.0;   // feed into Scene::seasonBlur
  double ambientScale = 1.0; // feed into Scene::ambientScale
  double dust = 0.0;         // extra dust intensity 0..1 (added to the dust field)
  int emberCount = 0;        // amber embers rising around the camera
  double emberAlpha = 0.0;
  double emberRiseCmPerSec = 0.0;
  Rgb emberColour;
};

TimeSkipLayer evaluateTimeSkip(const Config& c, const SkipFrame& f);

// The Dying beat (Cinematics' OnDyingFrame, alpha 0..1): the world's particles
// thin out and the first few amber embers rise, before the time-skip takes over.
// season is left at -1 (keep the live season).
TimeSkipLayer evaluateDying(const Config& c, double alpha, bool reduceMotion);

} // namespace ihv
