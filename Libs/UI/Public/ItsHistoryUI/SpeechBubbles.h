#pragma once
// Speech bubbles over townsfolk (card UI-15). NPC life picks every line
// (Narrative wrote them) and says who is talking (UIHNpcLife::OnSpeech /
// GetSpeech); this decides which bubbles show, in what order and how faded,
// and trims the words to fit a bubble. Plain C++17, deterministic.
#include <string>
#include <vector>

namespace ih {
namespace ui {

struct SpeechInput {
  int personId = -1;
  std::string line;      // as NPC life gave it
  bool toPlayer = false; // said to the player's character (a greeting, a condolence)
  bool onScreen = false; // the head projects inside the view
  double distanceCm = 0; // from the camera
};

struct SpeechBubbleVM {
  int personId = -1;
  std::string text;      // safe, trimmed
  bool toPlayer = false; // drawn in ink, on top
  float alpha = 1.0f;    // fades with distance
};

struct SpeechBubbleRules {
  int maxBubbles = 4;
  double fadeFromCm = 1500; // full strength nearer than this
  double hideFromCm = 3000; // none beyond this
  size_t maxChars = 110;    // bytes of UTF-8; longer lines end in "..." (at a space when one is past halfway)
};

// Off-screen, empty or too-far lines are dropped; lines to the player first,
// then nearest; at most maxBubbles; ties by person id (stable).
std::vector<SpeechBubbleVM> pickSpeechBubbles(const std::vector<SpeechInput>& in, const SpeechBubbleRules& rules);
// Gaps collapsed and invisible characters dropped, then safeText, then trimmed
// to maxChars bytes (never inside a character) and checked by safeText again.
std::string bubbleText(const std::string& line, size_t maxChars);

} // namespace ui
} // namespace ih
