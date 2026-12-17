// Narrative's beat cards, milestone scenes, chapter cards and dare place names
// (Data/Narrative/beats.json, schema its-history/narrative/beats@1), and the
// rules that deal them: one beat card per school or work day, picked with the
// gameplay rng, never the same card twice within beatNoRepeatPlayedDays.
// Also the filters that decide which sim facts become a milestone scene.
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "ItsHistoryGameplay/Config.h"
#include "ItsHistoryGameplay/Types.h"

namespace ihg {

struct BeatChoice {
  std::string label;
  double performance = 0.0; // added to the season's school or work performance
  std::string moodlet;      // gameplay.json moodlet id, or empty
  std::string result;       // shown after the choice
};

struct BeatCard {
  std::string id;
  std::string text;
  std::string stage;  // School decks: "child" or "adolescent"; empty = any
  int minLevel = 0;   // 0 = no bound (career levels are 1-5)
  int maxLevel = 0;
  bool pastLife = false; // only from a soul's second life on
  std::vector<BeatChoice> choices;
};

struct BeatDeck {
  std::string deck; // "School" or a ladders[].workplace name
  std::string kicker; // the card header ("In retirement"); empty = the UI's "At <deck>"
  bool quiet = false;  // a quiet-season deck (Home, Retired: QA-05)
  std::vector<BeatCard> cards;
};

struct MilestoneScene {
  std::string id;                 // gameplay.json milestones[].id
  std::vector<std::string> texts; // variants; may hold {first}, {other_first}, {child}
};

struct ChapterCard {
  std::string stage;
  std::string title;
  std::string subtitle;
  std::string name; // optional: the chapter's own name, without "Chapter N: "
};

struct DarePlace {
  std::string place; // gameplay.json dares[].place
  std::string name;
  std::string landmark;      // Town landmark id, or empty
  std::string labelOverride; // replaces the dare label when set
};

struct BeatBook {
  std::vector<BeatDeck> decks;
  std::vector<MilestoneScene> milestones;
  std::vector<ChapterCard> chapters;
  std::vector<DarePlace> darePlaces;
  const BeatDeck* deck(const std::string& name) const;
  const BeatCard* card(const std::string& id) const;
  const MilestoneScene* milestone(const std::string& id) const;
  const ChapterCard* chapter(Stage s) const;
  const DarePlace* darePlace(const std::string& place) const;
};

// Reads beats.json. False (and a message) on bad JSON, a wrong schema, or a
// card without choices.
bool parseBeatBook(const std::string& text, BeatBook& out, std::string& error);

// Cards already dealt this life: id and the played day it was dealt on.
struct BeatHistory {
  std::vector<std::pair<std::string, int64_t>> dealt;
  void add(const std::string& id, int64_t playedDay) { dealt.emplace_back(id, playedDay); }
  int64_t lastDealt(const std::string& id) const; // -1 if never
};

struct BeatAsk {
  std::string deck;     // "School" while enrolled, else the workplace name
  Stage stage = Stage::Child;
  int careerLevel = 1;  // 1-5; ignored for School
  int lifeNumber = 1;   // 1 = first life
  uint64_t personSeed = 0;
  int64_t playedDay = 0;
};

// The card for this played day, or nullptr if the deck has none that fit.
// Cards dealt within noRepeatDays played days are skipped; if every fitting
// card was, the least recently dealt one is used. Deterministic per seed and day.
const BeatCard* dealBeat(const BeatBook& book, const BeatAsk& ask, const BeatHistory& history, int noRepeatDays);

// --- quiet seasons (QA-05, GPL-13) ---------------------------------------------------------

struct QuietAsk {
  double ageYears = 0.0;
  bool obligation = false;       // school or work today: that day has its own beat
  int64_t playedDay = 0;
  int64_t lastBeatPlayedDay = -1; // the played day of the last beat this life, -1 = none
};

// Is a quiet-season card due today (QuietConfig)? Off at afterPlayedDays 0.
bool quietBeatDue(const QuietConfig& q, const QuietAsk& ask);

struct QuietDeal {
  const BeatCard* card = nullptr; // nullptr: not due, or no deck has a card that fits
  std::string deck;               // the deck it came from (BeatHistory and the card's title)
  bool oddJob = false;            // from oddJobDecks
};

// The quiet-season card for today (QuietConfig: own deck, then lastDeck, then
// odd jobs for an adult or elder). From `ask`: stage, careerLevel (this life's
// last), lifeNumber, personSeed; deck and playedDay are set here. Callers skip
// it with brief cards (pacing.brief.skipBeats at a Demo pace), as the beat card.
QuietDeal dealQuietBeat(const BeatBook& book, const QuietConfig& q, const QuietAsk& when, BeatAsk ask,
                        const std::string& lastDeck, const BeatHistory& history, int noRepeatDays);

// --- milestone scenes from sim facts -------------------------------------------------------

// What the game knows about the player when a fact arrives.
struct PlayerTies {
  int64_t self = -1;
  std::vector<int64_t> family; // parents, siblings, partner, children (not self)
};

struct FactMilestone {
  bool fires = false;
  int64_t other = -1; // Friendship/Bond/Wedding: the other person ({other_first})
  int64_t child = -1; // Birth: the newborn ({child})
  // The other person the moment is about (Unreal's OnMomentWith), -1 = none:
  // other for Friendship/Bond/Wedding, the newborn for Birth, the deceased for Death.
  int64_t with = -1;
};

// kind = the sim FactKind name ("Birth", "Death", "Omen", "Friendship", ...),
// actors as on ih::Fact. Rules (Narrative, PR #55):
//  Birth: only when the player is a parent (actors[1] or [2]); child = actors[0].
//  Death: only for a family member's death (never the player's own).
//  Omen: only a sign met (the fact names the player); planting has no actors.
//  Friendship/Bond/Wedding: the player is an actor; other = the other actor.
//  Anything else: the player is an actor.
// `with` is set whenever the moment has another person (see FactMilestone).
FactMilestone factMilestone(const std::string& kind, const std::vector<int64_t>& actors, const PlayerTies& ties);

// The milestone event name for a sim fact: "Fact.<Kind>", except the sim's
// "every sign of this life has come to pass" Omen fact, which is
// "Fact.Omen.All" (milestone all_omens_met) so it never doubles omen_met.
std::string factEventName(const std::string& kind, const std::string& text);

// A milestone scene's text: a variant picked with the gameplay rng, skipping
// variants whose placeholders can't be filled. Empty names = not known.
std::string milestoneText(const BeatBook& book, const std::string& milestoneId, uint64_t personSeed, int64_t simDay,
                          const std::string& first, const std::string& otherFirst, const std::string& child);

// Chapter cards as format patterns (LOC): the chapter's number (1 = infant ..
// 5 = elder) and its own name. `name` when set, else `title` without a leading
// "Chapter <digits>: " (the shipped data's English form), else "" (the caller
// then shows the title as it is).
int chapterNumber(Stage s);
std::string chapterName(const std::string& name, const std::string& title);

// The dare's label after the place's labelOverride (Marrow Falls has no railway).
std::string dareLabel(const BeatBook& book, const std::string& place, const std::string& configLabel);

} // namespace ihg
