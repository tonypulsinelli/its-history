// Tests for townsfolk speech bubbles (Libs/UI SpeechBubbles.cpp, card UI-15).
#include <limits>
#include <string>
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
size_t utf8Chars(const std::string& s) {
  size_t n = 0;
  for (unsigned char c : s) n += (c & 0xC0) != 0x80;
  return n;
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
  const std::string a = bubbleText(accents, 13); // the limit counts characters, not bytes
  CHECK(utf8Chars(a) <= 13 && a.size() > 13);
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
  // Every gap a renderer draws as a space collapses to one, and every
  // invisible character is dropped, before the safety pass.
  const char* const gaps[] = {"\t", "\n", "\r", "\v", "\f", "\xC2\x85", "\xC2\xA0", "\xE1\x9A\x80",
                              "\xE2\x80\x80", "\xE2\x80\x89", "\xE2\x80\x8A", "\xE2\x80\xA8", "\xE2\x80\xA9",
                              "\xE2\x80\xAF", "\xE2\x81\x9F", "\xE2\xA0\x80", "\xE3\x80\x80", "\xE3\x85\xA4"};
  for (const char* g : gaps) CHECK(bubbleText(std::string("They made") + g + "love.", 110) == safeText("They made love."));
  const char* const invisible[] = {"\xC2\xAD", "\xCD\x8F", "\xE1\xA0\x8E", "\xE2\x80\x8B", "\xE2\x80\x8C",
                                   "\xE2\x80\x8D", "\xE2\x80\x8E", "\xE2\x80\xAE", "\xE2\x81\xA0", "\xE2\x81\xA2",
                                   "\xEF\xB8\x8F", "\xEF\xBB\xBF", "\xF3\xA0\x80\xA0", "\x01"};
  for (const char* z : invisible) CHECK(bubbleText(std::string("They made l") + z + "ove.", 110) == safeText("They made love."));
  CHECK(bubbleText(std::string("They made l") + '\0' + "ove.", 110) == safeText("They made love."));
  // Ordinary accents and emoji survive; a cut-off sequence at the end is kept, never read past.
  CHECK(bubbleText("Caf\xC3\xA9 \xF0\x9F\x99\x82", 110) == "Caf\xC3\xA9 \xF0\x9F\x99\x82");
  CHECK(bubbleText("hello\xE2\x80", 110) == "hello\xE2\x80");
  CHECK(bubbleText("hello\xE2", 110) == "hello\xE2");
  // A cut that makes a blocked phrase out of a longer word is caught too.
  CHECK(safeText("made love...") != "made love...");
  // The safe wording is longer than 12 bytes, so that bubble isn't shown at all.
  CHECK(bubbleText("made lovelyyyyyy", 12).empty());
  CHECK(bubbleText("made lovelyyyyyy", 40) == "made lovelyyyyyy");
  SpeechBubbleRules shortRules;
  shortRules.maxChars = 60; // so the picked line is cut and re-checked
  const std::vector<SpeechBubbleVM> picked = pickSpeechBubbles({say(1, longLine.c_str(), 10)}, shortRules);
  CHECK(picked.size() == 1);
  for (const SpeechBubbleVM& b : picked) {
    CHECK(b.text.size() <= 60);
    CHECK(b.text == safeText(b.text));
  }
}

TEST_CASE(ui_speech_quiet_topics_are_softer_but_keep_their_place) {
  CHECK(isQuietTopic("Condole"));
  CHECK(isQuietTopic("Remember"));
  CHECK(isQuietTopic("Farewell"));
  CHECK(!isQuietTopic("SmallTalk") && !isQuietTopic("Gossip") && !isQuietTopic("Greet"));
  CHECK(!isQuietTopic("Congratulate") && !isQuietTopic("condole") && !isQuietTopic(""));
  SpeechBubbleRules r;
  SpeechInput sorry = say(4, "I'm so sorry.", 300, true);
  sorry.quiet = true;
  SpeechInput grave = say(2, "She always kept the garden.", 2250);
  grave.quiet = true;
  const std::vector<SpeechBubbleVM> v = pickSpeechBubbles({say(7, "Nice day.", 200), grave, sorry}, r);
  CHECK(v.size() == 3);
  // Order is the same as without the style: to the player first, then nearest.
  CHECK(v[0].personId == 4 && v[0].quiet && v[0].toPlayer);
  CHECK(v[1].personId == 7 && !v[1].quiet && v[1].alpha == 1.0f);
  CHECK(v[2].personId == 2 && v[2].quiet);
  CHECK(v[0].alpha > 0.79f && v[0].alpha < 0.81f);
  const std::vector<SpeechBubbleVM> loud = pickSpeechBubbles({say(2, "She always kept the garden.", 2250)}, r);
  CHECK(v[2].alpha < loud[0].alpha && v[2].alpha > loud[0].alpha * 0.79f);
}

TEST_CASE(ui_speech_nan_distance_hides_the_bubble) {
  SpeechBubbleRules r;
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const std::vector<SpeechBubbleVM> v = pickSpeechBubbles({say(1, "Odd.", nan), say(2, "Fine.", 400)}, r);
  CHECK(v.size() == 1 && v[0].personId == 2);
}

TEST_CASE(ui_speech_limit_counts_letters_not_bytes) {
  // 100 Cyrillic letters (200 bytes) fit a 140-character bubble whole.
  std::string cyr;
  for (int i = 0; i < 20; ++i) cyr += "\xD0\x94\xD0\xBE\xD0\xBC\xD0\xB0 "; // "Дома " x20 = 100 characters
  while (!cyr.empty() && cyr.back() == ' ') cyr.pop_back();
  CHECK(bubbleText(cyr, 140) == cyr);
  const std::string cut = bubbleText(cyr + " " + cyr, 140);
  CHECK(utf8Chars(cut) <= 140 && utf8Chars(cut) > 70);
  CHECK(cut.substr(cut.size() - 3) == "...");
  // Stray continuation bytes can't hide a long line behind a small count.
  const std::string junk(600, '\x80');
  CHECK(bubbleText(junk, 140).size() <= 140 * 4);
}
