// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
// The words townsfolk say. Narrative writes every line (Data/Narrative); this
// only picks one. TalkBank reads interactions.json's "talk" lines by band;
// gossip and memories of the dead come from the sim (Simulation::gossipLine,
// see Adapters/FromSim.h for which fact). Picks are hashed, so the same turn
// of the same conversation always says the same thing.
#pragma once

#include "ItsHistoryNPC/Types.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ihnpc {

struct TalkBank {
  // Lines by band: what the one who starts says, and what the other replies.
  std::vector<std::string> opener[size_t(Band::Count)];
  std::vector<std::string> reply[size_t(Band::Count)];
  bool empty() const;
};

// Reads Data/Narrative/interactions.json (the "talk" interaction's lines).
// Returns false with `error` on malformed input or no talk lines.
bool loadTalkBank(const std::string& interactionsJson, TalkBank& out, std::string& error);

// Replaces {token}s from `tokens` (key without braces). Returns false, leaving
// `out` alone, when the line needs a token that isn't given: such lines are skipped.
bool fillTokens(const std::string& line, const std::map<std::string, std::string>& tokens, std::string& out);

// A line for `band`, picked by `salt` among lines whose tokens are all given.
// Lines come in pairs (reply[i] answers opener[i]): `reply` with the opener's
// salt gives that opener's answer. Empty when none fits.
std::string pickLine(const TalkBank& bank, Band band, bool reply, const std::map<std::string, std::string>& tokens,
                     uint64_t salt);

} // namespace ihnpc
