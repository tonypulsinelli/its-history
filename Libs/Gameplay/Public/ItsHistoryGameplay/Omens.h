// Signs: how close the character is to each of this life's omens, and how
// strongly the world should hint at it. The omens themselves, and whether one
// is met, are the sim's (ih::Soul::omens, RebirthChoiceConfig::omenPool); the
// player learns them only by reading the Almanac at the town hall.
//
// Filling OmenCounts from a running sim needs the sim's headers, so it lives
// in SimSigns.h (header-only, included by the UE glue and the sim run only).
#pragma once

#include "ItsHistoryGameplay/Config.h"

#include <cstdint>
#include <string>

namespace ihg {

// Counts the engine reads from the sim for the player's current life. Each
// mirrors the sim's own test in Fate.cpp omenMet().
struct OmenCounts {
  int friendsNow = 0;     // living mutual friends now (both ways >= social.friendThreshold)
  bool hasEnemy = false;  // a living mutual enemy (both ways <= social.enemyThreshold)
  bool married = false;
  int children = 0;
  double ageYears = 0.0;
  int diaries = 0;        // diaries written this life (Soul::life.diariesWritten)
  // Soul::life.pastHeadstonesVisited / pastRecordsRead / pastStoriesHeard > 0,
  // and living now in a home a past incarnation lived in (same building generation).
  bool pastHeadstone = false, pastRecord = false, pastStory = false, homeAgain = false;
};

// Every OmenDef::kind the sim can roll (Sim/Public/ItsHistory/Config.h, OmenDef).
// omenProgress has a case for each; the sim run checks the sim's pool against it.
constexpr int kOmenKindCount = 10;
extern const char* const kOmenKinds[kOmenKindCount];
bool isKnownOmenKind(const std::string& kind);

// 0..1 for an omen kind and param as in ih::OmenDef ("friends", 8). Unknown
// kinds return 0. Yes/no omens are 0 or 1. As in the sim, "child" needs at
// least one child even with param 0.
double omenProgress(const std::string& kind, int param, const OmenCounts& c);

// How strongly the world hints (0 none .. 1 peak): 0 below signs.signsFrom,
// rising to 1 when the omen is met. An omen the character hasn't read in the
// Almanac still gets Signs: the world doesn't know what you've read.
double signIntensity(const SignsConfig& cfg, double progress);

// Bands of intensity, so cues change in steps, not every tick:
// None (0: progress below signsFrom), Faint (above 0, below signs.strongFrom),
// Strong (strongFrom up to 1), Peak (1: met). Crossing signsFrom in progress is
// the None -> Faint edge (intensity jumps from 0 to its 0.2 floor).
enum class SignBand : uint8_t { None, Faint, Strong, Peak };
const char* toString(SignBand b);
SignBand signBand(const SignsConfig& cfg, double intensity);

// One omen read for the player: progress from the counts, but the sim's own
// "met" wins (it is sticky: a friend lost after the omen came to pass doesn't
// take it back), and only a met omen is Peak (counts at 1 that the sim hasn't
// marked yet stay Strong).
struct SignReading {
  double progress = 0.0;
  double intensity = 0.0;
  SignBand band = SignBand::None;
};
SignReading readSign(const SignsConfig& cfg, const std::string& kind, int param, const OmenCounts& c, bool met);

} // namespace ihg
