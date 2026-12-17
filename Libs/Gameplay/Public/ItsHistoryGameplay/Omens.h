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
#include <vector>

namespace ihg {

// How strongly the world hints, in steps (see signBand below).
enum class SignBand : uint8_t { None, Faint, Strong, Peak };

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

  // Partial progress toward the yes/no omens (GPL-10). None of these decides
  // "met" (the sim does); they only let the world hint before it.
  // sworn_enemy: of living contacts with a dislike both ways, the closest to the
  // sim's enemy test, as a share of social.enemyThreshold (the milder side counts,
  // since the test needs both), 0..1.
  double enemyNear = 0.0;
  bool courting = false; // vows: in a courtship (World::courtships) with a living person
  bool coupled = false;  // vows: a partner, not yet married
  // own_grave: knows a fact written on a standing headstone of a past self.
  bool knowsPastHeadstone = false;
  // own_hand: knows a fact held in a legible record written by a past self, and
  // whether such a record lies in the current home.
  bool knowsPastRecord = false, pastRecordAtHome = false;
  // own_name: a living contact (or a household member) carries a second-hand
  // memory (Memory::hops > 0) of a past self: someone who could tell the story.
  bool pastStoryNearby = false, pastStoryAtHome = false;
};

// Every OmenDef::kind the sim can roll (Sim/Public/ItsHistory/Config.h, OmenDef).
// omenProgress has a case for each; the sim run checks the sim's pool against it.
constexpr int kOmenKindCount = 10;
extern const char* const kOmenKinds[kOmenKindCount];
bool isKnownOmenKind(const std::string& kind);

// 0..1 for an omen kind and param as in ih::OmenDef ("friends", 8). Unknown
// kinds return 0. Counted kinds are a fraction; "enemy" follows enemyNear; the
// other yes/no omens are 0 or 1 here (see omenNearBand). As in the sim, "child"
// needs at least one child even with param 0.
double omenProgress(const std::string& kind, int param, const OmenCounts& c);

// The band an omen is close enough for, from steps the sim keeps that a plain
// fraction can't show (GPL-10): vows Faint while courting, Strong with a
// partner; heir (child) Faint one child short; own_grave Faint knowing of a past
// self's headstone; own_hand Faint knowing what a past self's record says,
// Strong with it at home; own_name Faint when a contact could tell the story,
// Strong when someone at home could. None otherwise, and never Peak.
// home_again (old_roof) has none: the sim keeps no step towards moving back.
SignBand omenNearBand(const std::string& kind, int param, const OmenCounts& c);

// The lowest progress that reads as `band` (Faint: signs.signsFrom; Strong: the
// progress where intensity reaches signs.strongFrom; Peak: 1).
double bandFloorProgress(const SignsConfig& cfg, SignBand band);

// omenProgress, raised to bandFloorProgress(omenNearBand) when that is higher.
double omenProgress(const SignsConfig& cfg, const std::string& kind, int param, const OmenCounts& c);

// How strongly the world hints (0 none .. 1 peak): 0 below signs.signsFrom,
// rising to 1 when the omen is met. An omen the character hasn't read in the
// Almanac still gets Signs: the world doesn't know what you've read.
double signIntensity(const SignsConfig& cfg, double progress);

// Bands of intensity, so cues change in steps, not every tick:
// None (0: progress below signsFrom), Faint (above 0, below signs.strongFrom),
// Strong (strongFrom up to 1), Peak (1: met). Crossing signsFrom in progress is
// the None -> Faint edge (intensity jumps from 0 to its 0.2 floor).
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

// --- Hint lines (Narrative's bank, GPL-10) ------------------------------------

// Narrative's in-world hint lines for one omen (Data/Narrative/rare_events.json,
// almanacOmens: per omen id, hints.faint and hints.strong, each an array of
// {channel, text}; channel is how it reaches the player: radio, stranger...).
struct SignHintLine {
  std::string channel;
  std::string text;
};
struct SignHints {
  std::string omen; // OmenDef::id ("beloved")
  std::vector<SignHintLine> faint, strong;
};
struct SignHintBank {
  std::vector<SignHints> omens;
  const SignHints* find(const std::string& omenId) const;
};

// Reads the hint bank out of rare_events.json. Takes either shape:
// almanacOmens.<omen id>.hints, or almanacOmens.omens[] entries with "id" and
// "hints". A file without almanacOmens, or omens without hints, gives an empty
// bank (true). False (and a message) only on bad JSON or a different schema.
bool parseSignHints(const std::string& text, SignHintBank& out, std::string& error);

// The hint line for a Sign, or nullptr: none at None or Peak (Peak is the
// omen_met milestone), none before signs.hintsFromAge (read in the Almanac or
// not), none when the bank lacks the omen or band. Deterministic: picked with
// roll01(personSeed, omenIndex, salt of the band), so a band keeps its line.
const SignHintLine* pickSignHint(const SignHintBank& bank, const SignsConfig& cfg, const std::string& omenId,
                                 SignBand band, double ageYears, uint64_t personSeed, int omenIndex);

} // namespace ihg
