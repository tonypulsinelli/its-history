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

struct DirectorInput {
  Phase phase = Phase::Boot;
  LifeStage stage = LifeStage::Adult;
  double hour = 12;          // 0..24, the game clock (FIHDate::Hour)
  double townUpkeep = 1;     // 0 ruin .. 1 kept (UIHSimSubsystem::GetTownUpkeep)
  int population = 150;      // living townsfolk
  bool paused = false;       // clock paused by the player
};

// Target gains, 0..1. Each bed is one looping sound.
struct BedMix {
  double stageMusic = 0;     // UIHAudioSet::StageMusic[stage]
  double timeSkipMusic = 0;  // UIHAudioSet::TimeSkipMusic (optional)
  double thrivingDay = 0, thrivingNight = 0;  // AmbienceDay / AmbienceNight
  double decayedDay = 0, decayedNight = 0;    // Events "Amb.Decayed.Day" / ".Night"
};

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

} // namespace iha
