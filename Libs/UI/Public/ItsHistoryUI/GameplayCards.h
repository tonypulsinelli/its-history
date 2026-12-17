#pragma once
// Gameplay cards (card UI-07): the words on the cards the gameplay layer asks
// for (Docs/Studios/gameplay.md "Asks to other studios"): the stance picker,
// the beat card, the dawn card that closes each played day (one season), the
// chapter and milestone cards, and the dare confirm. Plus the HUD's activity
// line and pacing buttons.
//
// Engine-independent and sim-free: plain inputs mirror the Unreal gameplay
// views (IHGameplayTypes.h), so this builds and tests without Libs/Gameplay.
// Same rules as the rest of Libs/UI: plain C++17, no exceptions, RTTI, libm or
// randomness. Every string here passes ContentSafety: no intimate wording, and
// a dare is a risk the sim rolls, never a chosen death.
#include <cstdint>
#include <string>
#include <vector>

namespace ih {
namespace ui {

// Same order as EIHStance / ihg::Stance.
enum class GplStance : uint8_t { HeadDown, Shine, MakeFriends, Coast, Skip, Count };
// Same order as EIHObligation.
enum class GplObligation : uint8_t { None, School, Work };
// Same order as EIHDareTier.
enum class GplDareTier : uint8_t { Thrill, Reckless, Deadly };
// Same order as EIHMoodBand.
enum class GplMoodBand : uint8_t { Miserable, Low, Okay, Good, Glowing };

struct GameplayChoiceVM {
  std::string label;
  std::string hint;    // one line under the label
  bool enabled = true;
  std::string reason;  // why not, when !enabled
  bool recommended = false;
};

enum class GameplayCardKind : uint8_t { Stance, Beat, Dawn, Chapter, Moment, Dare };

struct GameplayCardVM {
  GameplayCardKind kind = GameplayCardKind::Moment;
  std::string kicker;                   // small caps line above the title
  std::string title;
  std::string body;
  std::vector<std::string> lines;       // the dawn card's results, one per line
  std::vector<GameplayChoiceVM> choices;
  // Shown when there are no choices (or after a beat's result): "Carry on".
  std::string continueLabel;
  // Closing without choosing: the stance and dare cards can be put off;
  // a beat card must be answered.
  bool dismissable = true;
  bool warning = false;                 // a Deadly dare: the card says so plainly
};

// --- stance picker ---------------------------------------------------------------------------

std::string stanceLabel(GplStance s, GplObligation o);
std::string stanceHint(GplStance s, GplObligation o);
// "How do you go about school this season?" with the five stances; `current`
// is marked recommended when the player chose it last time.
GameplayCardVM buildStanceCard(GplObligation o, const std::string& jobTitle, int level, bool hasCurrent,
                               GplStance current);

// --- beat card -------------------------------------------------------------------------------

// deck: "School" or a workplace name. Choices are Narrative's labels as given.
// kicker: the deck's own header from Narrative ("In retirement", "At home"); when
// not blank it replaces the "At <deck>" line.
GameplayCardVM buildBeatCard(const std::string& deck, const std::string& text,
                             const std::vector<std::string>& choiceLabels, const std::string& kicker = std::string());
// After a choice: the same card with the result line as its body and only Continue.
GameplayCardVM beatAnswered(const GameplayCardVM& card, int choice, const std::string& result);

// --- dawn card (one season closed) ---------------------------------------------------------

struct SeasonInput {
  int playedDay = 0;
  GplObligation obligation = GplObligation::None;
  double performance = 0;     // 0..1
  std::string grade;          // school: "A".."F"
  std::string careerOutcome;  // none, promoted, demoted, let_go
  std::string jobTitle;
  double healthDelta = 0;     // this season, health score points
  double miserableShare = 0;  // 0..1 of the season spent Miserable
};
GameplayCardVM buildDawnCard(const SeasonInput& s);

// --- chapter and milestone cards ------------------------------------------------------------

GameplayCardVM buildChapterCard(const std::string& title, const std::string& subtitle);
// Narrative's milestone text (already filled with names by Gameplay).
GameplayCardVM buildMomentCard(const std::string& id, const std::string& text);

// --- dare confirm ---------------------------------------------------------------------------

struct DareInput {
  std::string label;            // "Walk the bridge girders"
  GplDareTier tier = GplDareTier::Thrill;
  bool available = true;
  std::string reason;           // Gameplay's, when not available
  double deathChance = 0;       // the sim's own chance, shown before committing
  int cooldownSeasonsLeft = 0;
};
// "About 1 in 40" (never "0%"); empty when there is no chance to show.
std::string formatDeathChance(double chance);
GameplayCardVM buildDareCard(const DareInput& d);

// --- HUD ------------------------------------------------------------------------------------

std::string moodBandLabel(GplMoodBand b);
// "Eating - about an hour left" (+ " - Autopilot").
std::string activityLine(const std::string& label, double hoursLeft, bool fromAutopilot);
// "Skip to School" / "Skip ahead".
std::string skipAheadLabel(const std::string& skipTo);
std::string liveOutLabel();

// Every string on a card, for the content checks.
std::vector<std::string> cardStrings(const GameplayCardVM& c);

}  // namespace ui
}  // namespace ih
