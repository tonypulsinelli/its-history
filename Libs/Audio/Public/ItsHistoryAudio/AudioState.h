#pragma once
// Maps a snapshot of the town and the player's life to the parameters the
// UE5 audio layer pushes into MetaSounds and Audio Modulation control buses.
// Pure function plus a small hysteresis state; no engine, no RNG.
#include "ItsHistoryAudio/Motif.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace iha {

enum class Mood : uint8_t {
  Calm,        // default daily life
  Social,      // in conversation or a group
  Tender,      // romance, family moments (never anything explicit)
  Mischief,    // sabotage, rumours, pranks: the darkly funny layer
  Tension,     // feud, danger, argument
  Grief,       // a death you witnessed, a funeral, grave visits
  Uncanny,     // a slip, or a trace of a past life in view
  Celebration, // wedding, festival, achievement moments
  Count
};
const char* moodName(Mood m);

enum class TimeOfDay : uint8_t { Morning, Afternoon, Evening, Night };
TimeOfDay timeOfDayForHour(int hour);

// What the game knows this frame. Everything comes from the sim or camera.
struct Snapshot {
  // Player's life
  LifeStage stage = LifeStage::Adult;
  double ageYears = 30;
  int hour = 12;                // 0..23
  // Local situation, each 0..1, computed by the game layer from the sim
  double social = 0;            // in a conversation / crowd
  double romance = 0;           // flirting, dating, family warmth
  double mischief = 0;          // player used sabotage/rumour verbs recently
  double conflict = 0;          // argument, feud target nearby, danger
  double grief = 0;             // recent death of someone known, at a grave
  double uncanny = 0;           // a slip, or an echo (past-life trace) in view
  double celebration = 0;       // festival, wedding
  // Town (TownCulture is 0..1 already)
  int population = 150;
  double trust = 0.5, cultureRomance = 0.5, prosperity = 0.5, fear = 0.2, memory = 0.5;
  // Buildings within earshot: condition 0..100 and distance in metres
  struct NearBuilding { double condition; double distance; bool occupied; };
  std::vector<NearBuilding> nearby;
  double churchCondition = 100; // 0..100; the bell stops when it is derelict (< 40)
  // Camera: 0 = over the shoulder, 1 = highest street view
  double cameraHeight = 0.3;
};

// Ambience layers, in the order of the bible's ambience table.
enum class AmbLayer : uint8_t { Air, Birds, Insects, Walla, Kids, Traffic, Upkeep, Decay, Crows, Landmarks, Count };

struct AudioParams {
  Mood mood = Mood::Calm;
  double intensity = 0.3;              // 0..1, drives vertical layers
  std::array<double, 4> musicLayers{}; // bed, rhythm, melody, colour: gains 0..1
  std::array<double, size_t(AmbLayer::Count)> amb{}; // gains 0..1
  double miniature = 0;                // 0..1 "diorama" mix amount
  TapeWear tape{};
  int bpm = 84;
  bool churchBellActive = true;        // stops when the church/town hall is derelict or pop < 20
};

// Raw mood scores, highest wins. Exposed for tests and debugging overlays.
std::array<double, size_t(Mood::Count)> moodScores(const Snapshot& s);

// Holds the current mood so the music doesn't flicker: a challenger must beat
// the current mood by `margin` for `holdSeconds` before it takes over.
class MoodSelector {
public:
  explicit MoodSelector(double margin = 0.15, double holdSeconds = 4.0)
    : margin_(margin), hold_(holdSeconds) {}
  Mood update(const Snapshot& s, double dtSeconds);
  Mood current() const { return current_; }
private:
  double margin_, hold_;
  Mood current_ = Mood::Calm;
  Mood challenger_ = Mood::Calm;
  double challengerTime_ = 0;
};

// Compute everything except the mood (pass the selector's result).
AudioParams computeParams(const Snapshot& s, Mood mood);

// A linear 0..1 ramp over condition 100..5 (the sim's empty-lot threshold).
// Building emitters use the sim's discrete Building::stage instead.
double decayAmountForCondition(double condition); // 0 pristine .. 1 empty lot

} // namespace iha
