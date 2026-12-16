#include "ItsHistoryUI/SpeechBubbles.h"

#include "ItsHistoryUI/ContentSafety.h"

#include <algorithm>
#include <utility>

namespace ih {
namespace ui {

std::string bubbleText(const std::string& line, size_t maxChars) {
  // Collapse whitespace first so "made\nlove" cannot slip past safeText,
  // then check the whole line, then check again after trimming (a cut can
  // make a new word out of a longer one).
  std::string collapsed;
  collapsed.reserve(line.size());
  bool space = false;
  for (char c : line) {
    const bool ws = c == ' ' || c == '\t' || c == '\n' || c == '\r';
    if (ws) {
      space = !collapsed.empty();
      continue;
    }
    if (space) collapsed += ' ';
    space = false;
    collapsed += c;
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
