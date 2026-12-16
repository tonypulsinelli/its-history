// Tests for townsfolk speech bubbles (Libs/UI SpeechBubbles.cpp, card UI-15).
#include "ItsHistoryUI/ContentSafety.h"
#include "ItsHistoryUI/SpeechBubbles.h"
#include "TestFramework.h"

using namespace ih::ui;

namespace {
SpeechInput say(int id, const char* line, double cm, bool toPlayer = false, bool onScreen = true) {
  SpeechInput s;
  s.personId = id;
  s.line = line;
  s.distanceCm = cm;
  s.toPlayer = toPlayer;
  s.onScreen = onScreen;
  return s;
}
} // namespace

TEST_CASE(ui_speech_picks_player_first_then_nearest) {
  SpeechBubbleRules r;
  r.maxBubbles = 3;
  const std::vector<SpeechBubbleVM> v = pickSpeechBubbles(
      {say(5, "Far one.", 2000), say(2, "Near one.", 300), say(9, "Hello there.", 900, true), say(7, "Middle.", 800),
       say(3, "Off screen.", 100, false, false), say(4, "Too far.", 5000), say(6, "   ", 50)},
      r);
  CHECK(v.size() == 3);
  CHECK(v[0].personId == 9 && v[0].toPlayer);
  CHECK(v[1].personId == 2);
  CHECK(v[2].personId == 7);
  for (const SpeechBubbleVM& b : v) CHECK(b.alpha == 1.0f);
}

TEST_CASE(ui_speech_fades_with_distance_and_ties_are_stable) {
  SpeechBubbleRules r;
  const std::vector<SpeechBubbleVM> v = pickSpeechBubbles({say(8, "B", 2250), say(1, "A", 2250), say(3, "C", 3000)}, r);
  CHECK(v.size() == 3);
  CHECK(v[0].personId == 1 && v[1].personId == 8);
  CHECK(v[0].alpha < 1.0f && v[0].alpha > 0.6f);
  CHECK(v[2].alpha > 0.34f && v[2].alpha < 0.36f);
}

TEST_CASE(ui_speech_text_is_trimmed_safe_and_whole_words) {
  CHECK(bubbleText("  Nice   day\nfor it.  ", 110) == "Nice day for it.");
  const std::string longLine =
      "Did you hear about the bakery on Mill Road? They say the old oven finally gave out last week and nobody can fix it.";
  const std::string t = bubbleText(longLine, 60);
  CHECK(t.size() <= 60);
  CHECK(t.substr(t.size() - 3) == "...");
  CHECK(longLine.find(t.substr(0, t.size() - 3)) == 0);
  CHECK(t[t.size() - 4] != ' ');
  // Multi-byte characters are never cut in half.
  const std::string accents = "Caf\xC3\xA9 caf\xC3\xA9 caf\xC3\xA9 caf\xC3\xA9 caf\xC3\xA9 caf\xC3\xA9";
  const std::string a = bubbleText(accents, 13); // cut lands mid-character
  CHECK(a.size() <= 13);
  CHECK(a.substr(a.size() - 3) == "...");
  for (size_t i = 0; i + 3 < a.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(a[i]);
    if (c == 0xC3) {
      CHECK(i + 1 < a.size() - 3);
      CHECK((static_cast<unsigned char>(a[i + 1]) & 0xC0) == 0x80);
    }
  }
  CHECK((static_cast<unsigned char>(a[a.size() - 4]) & 0xC0) != 0xC0); // no dangling lead byte
  // Whitespace tricks never get a hidden phrase past the safety pass.
  CHECK(bubbleText("They made\nlove all night.", 110) == safeText("They made love all night."));
  CHECK(bubbleText("They made  love.", 110) == safeText("They made love."));
  CHECK(bubbleText("They made  love.", 110) != "They made love.");
  CHECK(bubbleText("They made\xC2\xA0love.", 110) == safeText("They made love."));   // no-break space
  CHECK(bubbleText("They made\vlove.", 110) == safeText("They made love."));
  CHECK(bubbleText("They made\xE2\x80\x89love.", 110) == safeText("They made love.")); // thin space
  CHECK(bubbleText("They made l\xE2\x80\x8Bove.", 110) == safeText("They made love.")); // zero-width space
  CHECK(bubbleText("They made l\xC2\xADove.", 110) == safeText("They made love."));     // soft hyphen
  // A cut that makes a blocked phrase out of a longer word is caught too.
  CHECK(safeText("made love...") != "made love...");
  CHECK(bubbleText("made lovelyyyyyy", 12) == safeText("made love..."));
  for (const SpeechBubbleVM& b : pickSpeechBubbles({say(1, longLine.c_str(), 10)}, SpeechBubbleRules{}))
    CHECK(b.text == safeText(b.text));
}
