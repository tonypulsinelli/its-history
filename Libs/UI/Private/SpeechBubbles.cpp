#include "ItsHistoryUI/SpeechBubbles.h"

#include "ItsHistoryUI/ContentSafety.h"

#include <algorithm>

namespace ih {
namespace ui {

std::string bubbleText(const std::string& line, size_t maxChars) {
  const std::string safe = safeText(line);
  std::string out;
  out.reserve(safe.size());
  bool space = false;
  for (char c : safe) {
    const bool ws = c == ' ' || c == '\t' || c == '\n' || c == '\r';
    if (ws) {
      space = !out.empty();
      continue;
    }
    if (space) out += ' ';
    space = false;
    out += c;
  }
  if (maxChars < 8) maxChars = 8;
  if (out.size() <= maxChars) return out;
  size_t cut = maxChars - 3;
  // Never split a UTF-8 sequence.
  while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) --cut;
  const size_t space_at = out.rfind(' ', cut);
  if (space_at != std::string::npos && space_at > maxChars / 2) cut = space_at;
  out.resize(cut);
  while (!out.empty() && (out.back() == ' ' || out.back() == ',' || out.back() == '.')) out.pop_back();
  return out + "...";
}

std::vector<SpeechBubbleVM> pickSpeechBubbles(const std::vector<SpeechInput>& in, const SpeechBubbleRules& rules) {
  std::vector<const SpeechInput*> keep;
  for (const SpeechInput& s : in) {
    if (!s.onScreen || s.personId < 0 || s.distanceCm > rules.hideFromCm) continue;
    if (bubbleText(s.line, rules.maxChars).empty()) continue;
    keep.push_back(&s);
  }
  std::stable_sort(keep.begin(), keep.end(), [](const SpeechInput* a, const SpeechInput* b) {
    if (a->toPlayer != b->toPlayer) return a->toPlayer;
    if (a->distanceCm != b->distanceCm) return a->distanceCm < b->distanceCm;
    return a->personId < b->personId;
  });
  std::vector<SpeechBubbleVM> out;
  for (const SpeechInput* s : keep) {
    if (int(out.size()) >= rules.maxBubbles) break;
    SpeechBubbleVM v;
    v.personId = s->personId;
    v.text = bubbleText(s->line, rules.maxChars);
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
