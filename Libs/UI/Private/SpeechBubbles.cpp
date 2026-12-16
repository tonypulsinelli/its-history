#include "ItsHistoryUI/SpeechBubbles.h"

#include "ItsHistoryUI/ContentSafety.h"

#include <algorithm>
#include <utility>

namespace ih {
namespace ui {

namespace {

unsigned char at(const std::string& s, size_t i) {
  return i < s.size() ? static_cast<unsigned char>(s[i]) : 0;
}

// Bytes of the whitespace character starting at i (ASCII and the Unicode
// spaces a text renderer draws as a gap), or 0.
size_t whitespaceLength(const std::string& s, size_t i) {
  const unsigned char c = at(s, i);
  if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f') return 1;
  if (c == 0xC2 && (at(s, i + 1) == 0xA0 || at(s, i + 1) == 0x85)) return 2; // no-break space, NEL
  if (c == 0xE1 && at(s, i + 1) == 0x9A && at(s, i + 2) == 0x80) return 3;   // ogham space
  if (c == 0xE2 && at(s, i + 1) == 0x80) {
    const unsigned char d = at(s, i + 2);
    if ((d >= 0x80 && d <= 0x8A) || d == 0xA8 || d == 0xA9 || d == 0xAF) return 3; // U+2000-200A, 2028, 2029, 202F
  }
  if (c == 0xE2 && at(s, i + 1) == 0x81 && at(s, i + 2) == 0x9F) return 3; // U+205F
  if (c == 0xE3 && at(s, i + 1) == 0x80 && at(s, i + 2) == 0x80) return 3; // U+3000
  return 0;
}

// Bytes of an invisible character at i (zero-width space/joiners, word
// joiner, BOM, soft hyphen), or 0. These could split a word without a gap.
size_t invisibleLength(const std::string& s, size_t i) {
  const unsigned char c = at(s, i);
  if (c == 0xC2 && at(s, i + 1) == 0xAD) return 2; // soft hyphen
  if (c == 0xE2 && at(s, i + 1) == 0x80 && at(s, i + 2) >= 0x8B && at(s, i + 2) <= 0x8D) return 3; // U+200B-200D
  if (c == 0xE2 && at(s, i + 1) == 0x81 && at(s, i + 2) == 0xA0) return 3; // U+2060
  if (c == 0xEF && at(s, i + 1) == 0xBB && at(s, i + 2) == 0xBF) return 3; // U+FEFF
  return 0;
}

} // namespace

std::string bubbleText(const std::string& line, size_t maxChars) {
  // Collapse whitespace first so "made\nlove" cannot slip past safeText,
  // then check the whole line, then check again after trimming (a cut can
  // make a new word out of a longer one).
  std::string collapsed;
  collapsed.reserve(line.size());
  bool space = false;
  for (size_t i = 0; i < line.size();) {
    size_t n = invisibleLength(line, i);
    if (n > 0) { // zero-width joiners and soft hyphens: dropped
      i += n;
      continue;
    }
    n = whitespaceLength(line, i);
    if (n > 0) {
      space = !collapsed.empty();
      i += n;
      continue;
    }
    if (space) collapsed += ' ';
    space = false;
    collapsed += line[i];
    ++i;
  }
  std::string out = safeText(collapsed);
  if (maxChars < 8) maxChars = 8;
  if (out.size() <= maxChars) return out;
  size_t cut = maxChars - 3;
  // Never split a UTF-8 sequence.
  while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) --cut;
  const size_t space_at = out.rfind(' ', cut);
  if (space_at != std::string::npos && space_at > maxChars / 2) cut = space_at;
  out.resize(cut);
  while (!out.empty() && (out.back() == ' ' || out.back() == ',' || out.back() == '.')) out.pop_back();
  return safeText(out + "...");
}

std::vector<SpeechBubbleVM> pickSpeechBubbles(const std::vector<SpeechInput>& in, const SpeechBubbleRules& rules) {
  struct Kept {
    const SpeechInput* s;
    std::string text;
  };
  std::vector<Kept> keep;
  for (const SpeechInput& s : in) {
    if (!s.onScreen || s.personId < 0 || s.distanceCm > rules.hideFromCm) continue;
    std::string text = bubbleText(s.line, rules.maxChars);
    if (text.empty()) continue;
    keep.push_back(Kept{&s, std::move(text)});
  }
  std::stable_sort(keep.begin(), keep.end(), [](const Kept& ka, const Kept& kb) {
    const SpeechInput* a = ka.s;
    const SpeechInput* b = kb.s;
    if (a->toPlayer != b->toPlayer) return a->toPlayer;
    if (a->distanceCm != b->distanceCm) return a->distanceCm < b->distanceCm;
    return a->personId < b->personId;
  });
  std::vector<SpeechBubbleVM> out;
  for (Kept& k : keep) {
    if (int(out.size()) >= rules.maxBubbles) break;
    const SpeechInput* s = k.s;
    SpeechBubbleVM v;
    v.personId = s->personId;
    v.text = std::move(k.text);
    v.toPlayer = s->toPlayer;
    if (s->distanceCm <= rules.fadeFromCm || rules.hideFromCm <= rules.fadeFromCm) {
      v.alpha = 1.0f;
    } else {
      const double t = (s->distanceCm - rules.fadeFromCm) / (rules.hideFromCm - rules.fadeFromCm);
      v.alpha = float(1.0 - 0.65 * t); // never fainter than 35% while shown
    }
    out.push_back(v);
  }
  return out;
}

} // namespace ui
} // namespace ih
