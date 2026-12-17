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

// Decodes the UTF-8 character at i. Returns its byte length (0 for a broken
// or cut-off sequence, which is then kept as a plain byte).
size_t decode(const std::string& s, size_t i, unsigned& cp) {
  const unsigned char c = at(s, i);
  size_t n = 0;
  if (c < 0x80) {
    cp = c;
    return 1;
  } else if ((c & 0xE0) == 0xC0) {
    n = 2;
    cp = c & 0x1Fu;
  } else if ((c & 0xF0) == 0xE0) {
    n = 3;
    cp = c & 0x0Fu;
  } else if ((c & 0xF8) == 0xF0) {
    n = 4;
    cp = c & 0x07u;
  } else {
    return 0;
  }
  for (size_t k = 1; k < n; ++k) {
    const unsigned char d = at(s, i + k);
    if ((d & 0xC0) != 0x80) return 0;
    cp = (cp << 6) | (d & 0x3Fu);
  }
  return n;
}

// Characters a renderer shows as a gap (or a blank glyph).
bool isGap(unsigned cp) {
  return cp == 0x09 || cp == 0x0A || cp == 0x0B || cp == 0x0C || cp == 0x0D || cp == 0x20 || cp == 0x85 ||
         cp == 0xA0 || cp == 0x1680 || (cp >= 0x2000 && cp <= 0x200A) || cp == 0x2028 || cp == 0x2029 ||
         cp == 0x202F || cp == 0x205F || cp == 0x2800 || cp == 0x3000 || cp == 0x3164 || cp == 0xFFA0;
}

// Characters that draw nothing (Unicode "default ignorable", controls, NUL),
// which could otherwise split a word without a visible gap.
bool isInvisible(unsigned cp) {
  return cp < 0x20 || cp == 0x7F || (cp >= 0x80 && cp <= 0x9F) || cp == 0xAD || cp == 0x34F || cp == 0x61C ||
         (cp >= 0x115F && cp <= 0x1160) || (cp >= 0x17B4 && cp <= 0x17B5) || (cp >= 0x180B && cp <= 0x180F) ||
         (cp >= 0x200B && cp <= 0x200F) || (cp >= 0x202A && cp <= 0x202E) || (cp >= 0x2060 && cp <= 0x206F) ||
         (cp >= 0xFE00 && cp <= 0xFE0F) || cp == 0xFEFF || (cp >= 0xFFF0 && cp <= 0xFFF8) ||
         (cp >= 0x1BCA0 && cp <= 0x1BCA3) || (cp >= 0x1D173 && cp <= 0x1D17A) || (cp >= 0xE0000 && cp <= 0xE0FFF);
}

} // namespace

namespace {
// Characters, not bytes (Localization: Cyrillic or Greek take two bytes a
// letter, CJK three). Every byte that doesn't continue a UTF-8 sequence counts
// as one; so does each stray continuation byte past 3 in a row, so no input
// can hide unbounded bytes behind a small count.
size_t charCount(const std::string& s) {
  size_t n = 0, run = 0;
  for (unsigned char b : s) {
    if ((b & 0xC0) == 0x80 && run < 3) { ++run; continue; }
    run = 0;
    ++n;
  }
  return n;
}
// Byte offset where character number `chars` starts (s.size() if fewer).
size_t byteOfChar(const std::string& s, size_t chars) {
  size_t n = 0, run = 0;
  for (size_t i = 0; i < s.size(); ++i) {
    const unsigned char b = static_cast<unsigned char>(s[i]);
    if ((b & 0xC0) == 0x80 && run < 3) { ++run; continue; }
    run = 0;
    if (n == chars) return i;
    ++n;
  }
  return s.size();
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
    unsigned cp = 0;
    const size_t n = decode(line, i, cp);
    if (n == 0) { // broken byte: kept as is (never forms a word with ASCII)
      if (space) collapsed += ' ';
      space = false;
      collapsed += line[i];
      ++i;
      continue;
    }
    if (isGap(cp)) {
      space = !collapsed.empty();
    } else if (!isInvisible(cp)) {
      if (space) collapsed += ' ';
      space = false;
      collapsed.append(line, i, n);
    } // invisible characters: dropped
    i += n;
  }
  std::string out = safeText(collapsed);
  if (maxChars < 8) maxChars = 8;
  if (charCount(out) <= maxChars) return out;
  // Cut at a character boundary, so never inside a UTF-8 sequence.
  size_t cut = byteOfChar(out, maxChars - 3);
  while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) --cut;
  const size_t space_at = out.rfind(' ', cut);
  if (space_at != std::string::npos && space_at > byteOfChar(out, maxChars / 2)) cut = space_at;
  out.resize(cut);
  while (!out.empty() && (out.back() == ' ' || out.back() == ',' || out.back() == '.')) out.pop_back();
  // safeText may swap in its own (longer) wording: a bubble that won't fit is not shown (QA fuzz).
  std::string trimmed = safeText(out + "...");
  if (charCount(trimmed) > maxChars) trimmed.clear();
  return trimmed;
}

std::vector<SpeechBubbleVM> pickSpeechBubbles(const std::vector<SpeechInput>& in, const SpeechBubbleRules& rules) {
  struct Kept {
    const SpeechInput* s;
    std::string text;
  };
  std::vector<Kept> keep;
  for (const SpeechInput& s : in) {
    // Written so a NaN distance is dropped too (QA fuzz).
    if (!s.onScreen || s.personId < 0 || !(s.distanceCm <= rules.hideFromCm)) continue;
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
      v.alpha = float(1.0 - 0.65 * t); // never fainter than 35% while shown (28% for a quiet line)
    }
    v.quiet = s->quiet;
    if (v.quiet) v.alpha *= rules.quietAlpha;
    out.push_back(v);
  }
  return out;
}

bool isQuietTopic(const std::string& topic) {
  return topic == "Condole" || topic == "Remember" || topic == "Farewell";
}

} // namespace ui
} // namespace ih
