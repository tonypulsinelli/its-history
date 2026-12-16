// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
// The words townsfolk say. Narrative writes every line (Data/Narrative); this
// only picks one. TalkBank reads interactions.json's "talk" lines by band;
// gossip and memories of the dead come from the sim (Simulation::gossipLine,
// see Adapters/FromSim.h for which fact). Picks are hashed, so the same turn
// of the same conversation always says the same thing.
#pragma once

#include "ItsHistoryNPC/Tuning.h"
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

// Narrative's townsfolk banks (Data/Narrative/npc_lines.json, npc_lines@1):
// condolences, wedding congratulations, greetings and farewells, each with a
// reply bank, by the speaker's feeling toward the listener. Unlike talk lines,
// replies fit any line of their bank, so each side is picked on its own.
enum class Feeling : uint8_t { Loved, Liked, Neutral, Disliked, Hated, Count };
const char* toString(Feeling f);
// The speaker's feeling from their band and affinity toward the listener
// (Tuning::bands.dislikedAffinity splits neutral from disliked).
Feeling feelingOf(const Tuning& t, Band band, double affinity);

enum class LineKind : uint8_t {
  Condolence, CondolenceReply, WeddingCongrats, WeddingCongratsReply, Greeting, GreetingReply, Farewell,
  Remember, // graveside memories: feeling toward the DEAD, {other_first} = the family member listening
  Count
};
const char* toString(LineKind k);

struct NpcLines {
  std::vector<std::string> byFeeling[size_t(LineKind::Count)][size_t(Feeling::Count)];
  std::vector<std::string> child[size_t(LineKind::Count)][size_t(Feeling::Count)]; // condolences for a child under 16
  std::vector<std::string> timeOfDay[4];  // greeting asides: morning, afternoon, evening, night
  std::vector<std::string> season[4];     // greeting asides: spring, summer, autumn, winter (Season order)
  bool empty() const;
};

// Reads npc_lines.json. Returns false with `error` on malformed input or no lines.
bool loadNpcLines(const std::string& json, NpcLines& out, std::string& error);

// A line of `kind` for `feeling` (the child bank when `child` and it has lines),
// picked by `salt` among lines whose tokens are all given. Empty when none fits.
std::string pickNpcLine(const NpcLines& lines, LineKind kind, Feeling feeling, bool child,
                        const std::map<std::string, std::string>& tokens, uint64_t salt);

// A passing hello: usually by feeling, sometimes (Tuning::greetingAsideShare) a
// remark on the time of day or the season. `minute` is minutes after midnight.
std::string pickGreeting(const NpcLines& lines, const Tuning& t, Feeling feeling, int minute, Season season,
                         const std::map<std::string, std::string>& tokens, uint64_t salt);

} // namespace ihnpc
