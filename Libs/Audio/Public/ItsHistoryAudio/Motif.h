#pragma once
// "The Thread": the recurring motif of It's History, and the rules that make
// it evolve from life to life. Engine-independent C++17, no deps, no RNG.
// The web demo (SourceArt/Audio/Demo/index.html) implements the same rules in JS; the
// tests in Libs/Audio/Tests pin the C++ to the tables in SourceArt/Audio/AUDIO_BIBLE.md.
#include <cstdint>
#include <string>
#include <vector>

namespace iha {

// How the previous life ended, as the music hears it. The game maps the sim's
// Person::deathKind through deathKindFromSimKind(); deathKindFromCause() is
// only a fallback for free text.
enum class DeathKind : uint8_t {
  None,       // first life of a run: nothing to remember yet
  OldAge,
  Illness,
  Accident,
  Violence,   // killed by another character
  Childbirth,
  Other,
};

// Rebirth path that produced the current life.
enum class RebirthKind : uint8_t {
  Normal,     // rolled gap, random or chosen birth
  CausalLoop, // Your Own Father / Mother / Grandchild etc: gap skipped
};

enum class LifeStage : uint8_t { Infant, Child, Adolescent, Adult, Elder };

// One note of a motif. `degree` is semitones from the life's tonic
// (negative = below), `eighths` its length in eighth notes.
struct Note {
  int degree = 0;
  int eighths = 1;
  bool operator==(const Note& o) const { return degree == o.degree && eighths == o.eighths; }
};

struct Motif {
  int tonicMidi = 62;          // MIDI note of the tonic for this life
  std::vector<Note> head;      // invariant across the whole run: the soul
  std::vector<Note> tail;      // how the last life ended
  int pickupEighths = 1;       // the head starts with a one-eighth pickup
  int totalEighths() const;
  // Absolute MIDI notes, head then tail.
  std::vector<int> midiNotes() const;
};

// Everything the motif needs to know about a life. All of it is already in
// the sim (Soul history, Person::causeOfDeath, the reincarnation result).
struct LifeContext {
  int lifeIndex = 0;                     // 0 = first life of the run
  DeathKind previousDeath = DeathKind::None;
  RebirthKind rebirth = RebirthKind::Normal;
};

// Preferred: map the sim's Person::deathKind, by its toString() name
// ("illness", "old age", "childbirth", "accident", "killed", "suicide").
// Suicide gets the neutral Other tail: the music never marks it.
DeathKind deathKindFromSimKind(const std::string& simKindName);

// Fallback for free text (the player's own death, older saves): the sim's
// causeOfDeath strings ("Infant illness", "Pneumonia", "Car accident", "Fall",
// "Fire", "Killed by <name>", ...). killedByAnother = Person::killedBy != kNone
// for a death whose deathKind is Killed (an Accident someone caused is still
// an Accident: pass false).
DeathKind deathKindFromCause(const std::string& cause, bool killedByAnother);

// The head (four notes): low 5, up a major sixth to 3, step to 2, leap to 6. Never changes.
const std::vector<Note>& motifHead();
// The tail for a given ending (see the bible's tail table).
std::vector<Note> motifTail(DeathKind previousDeath, RebirthKind rebirth);
// Tonic for life N: starts on D4 (62) and climbs a perfect fourth each life,
// folded into MIDI 57..68 so every life sits in the same register.
int tonicForLife(int lifeIndex);
// The motif for a life.
Motif motifForLife(const LifeContext& life);

// Variants used by specific moments.
Motif wrongStoryVariant(const Motif& m); // "Wrong About Me": the 2 becomes a flat 2
Motif extinctionVariant(const Motif& m); // the head without its last note, no tail
Motif creditsResolution(int tonicMidi);  // the only time the thread ties off on the tonic

// The Ledger: the tails of past lives, each in its own key, oldest first,
// capped at `maxEntries` (most recent kept). Played under memory beats.
struct LedgerEntry { int tonicMidi; std::vector<Note> tail; };
std::vector<LedgerEntry> ledger(const std::vector<LifeContext>& pastLives, int maxEntries = 4);

// Per-stage voicing of the motif and the score around it.
struct StageVoice {
  const char* instrument;  // asset family name, see bible "Life-stage palettes"
  int bpm;
};
StageVoice voiceForStage(LifeStage stage);

// "The music ages with you": tape wear applied to the music bus by the
// character's age in years. Fresh again at every rebirth.
struct TapeWear {
  double wowDepthCents;  // slow pitch wobble depth
  double flutterCents;   // fast wobble depth
  double lowpassHz;      // high-frequency loss
  double hissDb;         // tape hiss level, dBFS
};
TapeWear tapeWearForAge(double ageYears);

// Time-skip stinger timing: one church-bell strike per decade of gap
// (rounded, 1..8) and a rewind length that grows with the log of the gap.
struct TimeSkipCue {
  int bellStrikes;
  double rewindSeconds;
};
TimeSkipCue timeSkipCue(int gapYears);

} // namespace iha
