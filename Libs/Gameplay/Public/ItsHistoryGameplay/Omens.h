// Signs: how close the character is to each of this life's omens, and how
// strongly the world should hint at it. The omens themselves, and whether one
// is met, are the sim's (ih::Soul::omens, RebirthChoiceConfig::omenPool); the
// player learns them only by reading the Almanac at the town hall.
#pragma once

#include "ItsHistoryGameplay/Config.h"

#include <string>

namespace ihg {

// Counts the engine reads from the sim for the player's current life.
struct OmenCounts {
  int friendsNow = 0;     // current friends (affinity >= social.friendThreshold)
  bool hasEnemy = false;
  bool married = false;
  int children = 0;
  double ageYears = 0.0;
  int diaries = 0;        // diaries written this life
  bool pastHeadstone = false, pastRecord = false, pastStory = false, homeAgain = false;
};

// 0..1 for an omen kind and param as in ih::OmenDef ("friends", 8). Unknown
// kinds return 0. Yes/no omens are 0 or 1.
double omenProgress(const std::string& kind, int param, const OmenCounts& c);

// How strongly the world hints (0 none .. 1 peak): 0 below signs.signsFrom,
// rising to 1 when the omen is met. An omen the character hasn't read in the
// Almanac still gets Signs: the world doesn't know what you've read.
double signIntensity(const SignsConfig& cfg, double progress);

} // namespace ihg
