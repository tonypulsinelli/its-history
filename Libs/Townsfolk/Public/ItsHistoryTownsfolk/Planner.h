// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
// The day planner: from the sim's people, places and today's events, decide
// what everyone does from wake to bed. Plans are deterministic: the same Town
// and Tuning give the same TownDay on every compiler. Randomness is hashed
// from each person's sim seed and the day, so a person's day never changes
// because someone else moved to town.
#pragma once

#include "ItsHistoryTownsfolk/Tuning.h"
#include "ItsHistoryTownsfolk/Types.h"

namespace ihtf {

// Plans every person in `town` (players included, so the game can show what
// their character "would" be doing; the game never drives the player).
TownDay planDay(const Town& town, const Tuning& tuning);

// Walking minutes between two places for someone of `stage`
// (kNone = the street near home: a short walk).
int travelMinutes(const Town& town, const Tuning& tuning, Id from, Id to, Stage stage);

// A stable 64-bit hash of a whole TownDay (tests and cross-compiler checks).
uint64_t hashTownDay(const TownDay& day);

// Checks that every plan tiles the day with no gaps or overlaps. Returns an
// empty string when sound, otherwise what is wrong.
std::string validate(const TownDay& day);

} // namespace ihtf
