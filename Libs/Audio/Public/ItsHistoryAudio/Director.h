#pragma once
// The audio director's decisions, kept out of Unreal so they can be tested:
// which beds play and how loud (stage music, the four Wren Street ambience
// loops), how fast gains move, and which footstep variation plays next.
// Game/Source/ItsHistoryAudio (UIHAudioDirector) only applies these numbers.
// Pure functions plus one tiny state holder (FootstepPicker); no engine, no RNG from the sim.
#include "ItsHistoryAudio/Motif.h"

#include <array>
#include <cstdint>

namespace iha {

// Mirrors EIHPhase (Game/Source/ItsHistorySim/Public/IHTypes.h).
enum class Phase : uint8_t { Boot, Living, Dying, TimeSkip, Reborn, Ended };

// Weather (AUD-06), from the Lighting studio's FIHLightState (all 0..1).
struct WeatherInput {
  double rain = 0, snow = 0, wind = 0, wet = 0, lightning = 0;
};

struct DirectorInput {
  Phase phase = Phase::Boot;
  LifeStage stage = LifeStage::Adult;
  double hour = 12;          // 0..24, the game clock (FIHDate::Hour)
  double townUpkeep = 1;     // 0 ruin .. 1 kept (UIHSimSubsystem::GetTownUpkeep)
  int population = 150;      // living townsfolk
  bool paused = false;       // clock paused by the player
  WeatherInput weather;      // all zero = fair weather
  double indoors = 0;        // 0 outside .. 1 inside a house (eased by the caller)
};

// Target gains, 0..1. Each bed is one looping sound.
struct BedMix {
  double stageMusic = 0;     // UIHAudioSet::StageMusic[stage]
  double timeSkipMusic = 0;  // UIHAudioSet::TimeSkipMusic (optional)
  double thrivingDay = 0, thrivingNight = 0;  // AmbienceDay / AmbienceNight
  double decayedDay = 0, decayedNight = 0;    // Events "Amb.Decayed.Day" / ".Night"
  // Weather beds (Events WX_Rain_Light, WX_Rain_Heavy, WX_Wind, WX_Drips, WX_Snow).
  // The street beds above already include weatherMix's streetDuck.
  double rainLight = 0, rainHeavy = 0, wind = 0, drips = 0, snow = 0;
  // Indoors (AUD-09): rain on the roof and window (WX_Rain_Roof), wind round the house (WX_Wind_House).
  double rainRoof = 0, windHouse = 0;
};

// Inside a house the street is heard through the walls: ambience, traffic
// and thunder scale by this (1 outside, kIndoorStreet fully inside).
constexpr double kIndoorStreet = 0.35;
double indoorStreetGain(double indoors);

// 0 = day, 1 = night. Dusk 19:00-21:00 and dawn 5:00-7:00 ramp smoothly.
double nightAmount(double hour);

// 0 = thriving street, 1 = decayed street. Worn buildings or an emptied
// town each pull it towards decayed; whichever is worse wins.
double decayMix(double townUpkeep, int population);

// The whole bed mix for this frame. Day/night and thriving/decayed are
// equal-power crossfades, so the street never dips in loudness mid-fade.
// Phases: Living plays everything; paused keeps the street, softens music;
// Dying drops music and half the street; TimeSkip hands the picture to the
// time-skip cinematic (only TimeSkipMusic, if any); Reborn brings the street
// back first (the Reborn stinger covers the music); Boot and Ended are silent.
BedMix bedMix(const DirectorInput& in);

// How long, in seconds, a bed takes to travel the full 0..1 range.
constexpr double kBedFadeSeconds = 3.0;
// Stage music hands over to the next stage's piece over this long.
constexpr double kStageCrossfadeSeconds = 6.0;

// Moves `current` towards `target` by at most dt/seconds (linear slew).
double approach(double current, double target, double dtSeconds, double seconds);

// Footstep surfaces with sounds in the slice set (FS_<Surface>_01..04).
enum class Surface : uint8_t { Grass, Concrete, Wood, Gravel, Count };
constexpr int kFootstepVariations = 4;
const char* surfaceName(Surface s);
// Case-insensitive; also accepts common physical-material names (Dirt, Mud ->
// Grass; Asphalt, Stone, Tile -> Concrete; Floor, Planks -> Wood; Gravel).
// A "PM_" prefix (physical-material asset names like PM_Grass) is ignored.
// Anything unknown is Concrete.
Surface surfaceFromName(const char* name);

// Picks footstep variations 1..4 per surface, never the same one twice in a
// row. Deterministic for a seed (use the run seed): its own tiny generator,
// never the sim's World::rng.
class FootstepPicker {
public:
  explicit FootstepPicker(uint32_t seed = 1) { reseed(seed); }
  void reseed(uint32_t seed);
  int next(Surface s); // 1..kFootstepVariations
private:
  uint32_t state_ = 1;
  std::array<int, size_t(Surface::Count)> last_{};
};

// --- Weather (AUD-06) ------------------------------------------------------
// Target gains, 0..1, for the weather beds, plus how much the street beds
// (walla, traffic, birds: the thriving/decayed ambience) are pulled down
// because people and birds go quiet in bad weather.
struct WeatherMix {
  double rainLight = 0, rainHeavy = 0, wind = 0, drips = 0, snow = 0;
  double streetDuck = 1; // multiply the street beds by this
};
WeatherMix weatherMix(const WeatherInput& in);

// Thunder follows a flash after the time sound takes to arrive. Each flash
// gets a deterministic distance from a strike counter (no sim RNG): near
// strikes crack, far ones roll. delaySeconds = distance / 343 m/s.
struct Thunder {
  bool isNear = false;
  int variation = 1;       // 1..2
  double delaySeconds = 0;
  double gain = 1;         // far thunder is softer
};
Thunder thunderForStrike(uint32_t seed, int strike, double lightning);

// --- Vehicles (AUD-07) -----------------------------------------------------
// Families from the Vehicles studio's engineSound (Data/Vehicles/vehicles.json).
enum class VehicleFamily : uint8_t { Car80s, Car90s, CarModern, EV, Truck, Bus, Bike, Unknown };
VehicleFamily vehicleFamilyFromName(const char* engineSound); // "VEH_Car80s" etc., case-insensitive
const char* vehicleFamilyName(VehicleFamily f);              // "Car80s"
// Events keys for a family's loops, or "" when it has none (EV: no idle;
// Bike: Freewheel as its drive loop, no idle).
const char* vehicleIdleEvent(VehicleFamily f);
const char* vehicleDriveEvent(VehicleFamily f);
const char* vehicleHornEvent(VehicleFamily f); // Bike rings its bell

// Mirrors FIHAudibleVehicle::Mode.
enum class VehicleMode : uint8_t { Parked, Pulling, Driving, Waiting, Stopped };

struct VehicleVoice {
  double idle = 0, drive = 0, rattle = 0; // gains 0..1
  double pitch = 1;                       // for both engine loops
};
// Idle while waiting with the engine on, cross-fading (equal power) to the
// drive loop between 1 and 6 m/s; pitch 0.8 + speed/25, capped at 1.6; the
// rattle layer = wear, a little louder when braking or pulling away.
// Parked: silent.
VehicleVoice vehicleVoice(VehicleFamily f, double speedMps, bool braking, VehicleMode mode, double wear01);

// What the director does on each cue of the time-skip cinematic
// (UIHCinematicsSubsystem::OnSkipCue). Events keys in brackets.
enum class SkipAction : uint8_t {
  None,       // skip.headline, skip.nobody_left, skip.end (the sim's Phase.Ended plays)
  Lift,       // skip.lift: a new sequence; forget the last landing
  StartYears, // skip.years: [Skip.Years], faded out to end with the roll (arg ms)
  Bell,       // skip.bell: [Skip.Bell], one per decade
  Title,      // skip.title: [Skip.Title], "N years later"
  Descend,    // skip.descend: The Years fades out
  Land,       // skip.land: [Skip.Land], the rebirth
  Loop,       // skip.loop: [Skip.Loop], a closed loop's rebirth (no Years)
};
SkipAction skipCueAction(const char* cue);

// Bell strikes ring at slightly different pitches so a run of them doesn't
// sound like one sample repeated: 1.0, 0.97, 1.02, 0.985, then again.
double bellPitch(int strike);

// Seconds before the years roll ends at which The Years starts fading out.
constexpr double kYearsFadeSeconds = 1.5;

// --- Scenes: death, birth and milestones (UIHCinematicsSubsystem::OnSceneCue) ---
// Events keys in brackets.
enum class SceneAction : uint8_t {
  None,
  DeathSettle,  // death.settle (arg = sim death kind): [Death.Settle], the head bending away; remember the kind
  MusicStop,    // death.music_stop: the stage music fades out (kSceneMusicStopSeconds)
  Silence,      // death.silence (arg ms): the street falls silent too
  Release,      // death.release: [Death.Release], one low breath out
  BirthMotif,   // birth.motif (arg 1 = loop): the thread for this life, [SCN_Birth_<tail>] at the life's key
  Breath,       // birth.breath: [Birth.Breath], the eyes open
  Face,         // birth.face (arg = sim id): [Birth.Face], a soft note per face, a step up each (facePitch of the count)
  Echo,         // birth.echo: [Birth.Echo], amber shimmer (past-life face or the scene's accent)
  Handoff,      // birth.handoff: ducks lift; the stage music comes back with Living
  MilestoneIn,  // milestone.in: music and street dip under the moment
  MilestoneCue, // milestone.<cue>: [milestoneEvent(cue)]
  MilestoneOut, // milestone.out: dips lift
};
SceneAction sceneCueAction(const char* cue);

// The sim's death kind as the scene's arg (EIHDeathKind order: None, Illness,
// OldAge, Childbirth, Accident, Killed, Suicide) to the motif's tail kind.
// Suicide gets the neutral Other tail, as everywhere.
DeathKind deathKindFromSceneArg(int arg);

// Events key for the birth motif: "SCN_Birth_Loop" for a closed loop, else
// "SCN_Birth_<tail>" for the last life's ending (None, OldAge, Illness,
// Accident, Violence, Childbirth; Other shares None's notes).
const char* birthMotifEvent(DeathKind previousDeath, bool loop);

// Pitch multiplier that moves the birth motif (rendered at life 0's key,
// tonicForLife(0)) to this life's key: 2^((tonicForLife(i) - tonicForLife(0)) / 12).
double motifPitchForLife(int lifeIndex);

// Pitch for the n-th birth.face of a scene (from 0): a step up each (1, 9/8, 5/4, then again).
double facePitch(int faceIndex);

// Events key for milestone.<cue> (with or without the "milestone." prefix):
// Milestone.Tender (first word/steps/friend/love, child born, wedding),
// Milestone.Proud (coming of age, graduated, first job, promoted, retirement),
// Milestone.Sorrow (loss, deathbed), Milestone.Echo (omens, recognising a past
// life), Milestone.SchoolBell (school_bell); anything else Milestone.Tender.
const char* milestoneEvent(const char* cue);

// What the scene asks of the beds: targets for the stage music and the street
// (ambience, weather, traffic), multiplied into the bed gains.
struct SceneDuck {
  double music = 1.0, street = 1.0;
};
// The duck after a cue (others leave it as it was).
SceneDuck sceneDuckAfter(SceneAction a, SceneDuck current);
constexpr double kSceneMusicStopSeconds = 1.2; // death.music_stop fade
constexpr double kSceneDuckSeconds = 0.6;      // other dips and lifts
constexpr double kMilestoneMusic = 0.35, kMilestoneStreet = 0.6;
// After birth.motif / skip.land, the other of the two waits this long before
// it may play, so the landing and the birth motif never sound together.
constexpr double kLandWaitSeconds = 1.5;

} // namespace iha
