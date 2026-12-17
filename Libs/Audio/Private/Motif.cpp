#include "ItsHistoryAudio/Motif.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace iha {

namespace {
// Scale degrees as semitones above the tonic (major key).
constexpr int kLow5 = -5, kRoot = 0, kFlat2 = 1, k2 = 2, k3 = 4, k4 = 5, k5 = 7, kFlat6 = 8, k6 = 9, kFlat7 = 10;

std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
bool has(const std::string& s, const char* word) { return s.find(word) != std::string::npos; }
} // namespace

int Motif::totalEighths() const {
  int n = 0;
  for (const Note& x : head) n += x.eighths;
  for (const Note& x : tail) n += x.eighths;
  return n;
}

std::vector<int> Motif::midiNotes() const {
  std::vector<int> out;
  out.reserve(head.size() + tail.size());
  for (const Note& x : head) out.push_back(tonicMidi + x.degree);
  for (const Note& x : tail) out.push_back(tonicMidi + x.degree);
  return out;
}

DeathKind deathKindFromSimKind(const std::string& simKindName) {
  const std::string k = lower(simKindName);
  if (k == "old age") return DeathKind::OldAge;
  if (k == "illness") return DeathKind::Illness;
  if (k == "accident") return DeathKind::Accident;
  if (k == "killed") return DeathKind::Violence;
  if (k == "childbirth") return DeathKind::Childbirth;
  return DeathKind::Other; // "suicide", "none", unknown
}

DeathKind deathKindFromCause(const std::string& cause, bool killedByAnother) {
  if (killedByAnother) return DeathKind::Violence;
  const std::string c = lower(cause);
  if (c.empty()) return DeathKind::Other;
  if (has(c, "murder") || has(c, "killed by") || has(c, "shot") || has(c, "stabbed")) return DeathKind::Violence;
  if (has(c, "old age")) return DeathKind::OldAge;
  if (has(c, "childbirth")) return DeathKind::Childbirth;
  if (has(c, "illness") || has(c, "disease") || has(c, "sick") || has(c, "fever") || has(c, "influenza") ||
      has(c, "flu") || has(c, "heart") || has(c, "cancer") || has(c, "pneumonia")) return DeathKind::Illness;
  if (has(c, "accident") || has(c, "fell") || has(c, "fall") || has(c, "crash") || has(c, "drown") ||
      has(c, "fire")) return DeathKind::Accident;
  return DeathKind::Other;
}

const std::vector<Note>& motifHead() {
  // pickup eighth, then one 4/4 bar: 1 + (3 + 1 + 4) eighths
  static const std::vector<Note> head{{kLow5, 1}, {k3, 3}, {k2, 1}, {k6, 4}};
  return head;
}

std::vector<Note> motifTail(DeathKind previousDeath, RebirthKind rebirth) {
  if (rebirth == RebirthKind::CausalLoop) {
    // The head played backwards: the palindrome that marks a closed loop.
    return {{k6, 1}, {k2, 1}, {k3, 2}, {kLow5, 4}};
  }
  switch (previousDeath) {
    case DeathKind::None:       return {{k5, 8}};                       // open question
    case DeathKind::OldAge:     return {{k5, 4}, {k3, 4}};              // settles, gently
    case DeathKind::Illness:    return {{k5, 4}, {k4, 4}};              // suspended
    case DeathKind::Accident:   return {{kFlat6, 2}, {k5, 6}};          // a sudden bend
    case DeathKind::Violence:   return {{kFlat7, 2}, {kFlat6, 2}, {k5, 4}}; // falling, dark
    case DeathKind::Childbirth: return {{k5, 2}, {k6, 2}, {k5, 4}};     // a turn around 5: given, not taken
    case DeathKind::Other:      return {{k5, 8}};
  }
  return {{k5, 8}};
}

int tonicForLife(int lifeIndex) {
  const int i = lifeIndex < 0 ? 0 : lifeIndex;
  int tonic = 62 + (5 * (i % 12)) % 12; // reduce first: 5*i overflows for huge i
  if (tonic > 68) tonic -= 12;
  return tonic;
}

Motif motifForLife(const LifeContext& life) {
  Motif m;
  m.tonicMidi = tonicForLife(life.lifeIndex);
  m.head = motifHead();
  m.tail = motifTail(life.previousDeath, life.rebirth);
  return m;
}

Motif wrongStoryVariant(const Motif& m) {
  Motif w = m;
  for (Note& n : w.head)
    if (n.degree == k2) n.degree = kFlat2;
  return w;
}

Motif extinctionVariant(const Motif& m) {
  Motif e = m;
  if (!e.head.empty()) e.head.pop_back();
  e.tail.clear();
  return e;
}

Motif creditsResolution(int tonicMidi) {
  Motif r;
  r.tonicMidi = tonicMidi;
  r.head = motifHead();
  r.tail = {{k5, 2}, {k3, 2}, {k2, 2}, {kRoot, 10}};
  return r;
}

std::vector<LedgerEntry> ledger(const std::vector<LifeContext>& pastLives, int maxEntries) {
  std::vector<LedgerEntry> out;
  const int n = int(pastLives.size());
  const int start = std::max(0, n - std::max(0, maxEntries));
  for (int i = start; i < n; ++i) {
    const LifeContext& l = pastLives[size_t(i)];
    out.push_back({tonicForLife(l.lifeIndex), motifTail(l.previousDeath, l.rebirth)});
  }
  return out;
}

StageVoice voiceForStage(LifeStage stage) {
  switch (stage) {
    case LifeStage::Infant:     return {"MusicBox", 72};
    case LifeStage::Child:      return {"ToyGlock", 92};
    case LifeStage::Adolescent: return {"FMKeys", 100};
    case LifeStage::Adult:      return {"ParlourPiano", 84};
    case LifeStage::Elder:      return {"FeltPiano", 72};
  }
  return {"ParlourPiano", 84};
}

TapeWear tapeWearForAge(double ageYears) {
  const double age = std::isfinite(ageYears) ? ageYears : 0.0;
  const double a = std::min(std::max(age, 0.0), 100.0) / 90.0;
  const double a2 = a * a;
  TapeWear t;
  t.wowDepthCents = 2.0 + 22.0 * a2;
  t.flutterCents = 0.5 + 4.0 * a2;
  t.lowpassHz = 18000.0 - 12000.0 * a;
  if (t.lowpassHz < 5000.0) t.lowpassHz = 5000.0;
  t.hissDb = -72.0 + 22.0 * a;
  return t;
}

TimeSkipCue timeSkipCue(int gapYears) {
  const int g = std::max(0, gapYears);
  TimeSkipCue c;
  c.bellStrikes = std::min(8, std::max(1, int(std::lround(g / 10.0))));
  c.rewindSeconds = 3.0 + 2.0 * std::log2(1.0 + g / 2.0);
  return c;
}

} // namespace iha
