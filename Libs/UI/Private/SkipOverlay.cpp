#include "ItsHistoryUI/SkipOverlay.h"

#include "ItsHistoryUI/ContentSafety.h"

namespace ih {
namespace ui {

std::string yearsLaterTitle(int gapYears) {
  if (gapYears <= 0) return "The same day";
  if (gapYears == 1) return "1 year later";
  return std::to_string(gapYears) + " years later";
}

std::string groupedNumber(int n) {
  const bool negative = n < 0;
  std::string digits = std::to_string(negative ? -static_cast<long long>(n) : static_cast<long long>(n));
  std::string out;
  const size_t lead = digits.size() % 3;
  for (size_t i = 0; i < digits.size(); ++i) {
    if (i > 0 && (i % 3) == lead) out += ',';
    out += digits[i];
  }
  return negative ? "-" + out : out;
}

SkipOverlayVM buildSkipOverlay(const SkipFrameIn& frame, const std::vector<SkipHeadline>& headlines,
                               const std::string& loopTitle, const std::string& yearPrefix) {
  SkipOverlayVM vm;
  const bool loop = frame.kind == SkipKind::Loop;
  const bool counting = frame.beat == SkipBeat::Years || frame.beat == SkipBeat::Title;

  // The counter only while the years roll and under the title; a loop has no years.
  if (!loop && counting && frame.yearShown > 0) {
    vm.showCounter = true;
    vm.counter = safeText(yearPrefix + std::to_string(frame.yearShown));
    if (frame.populationShown > 0) {
      vm.population = groupedNumber(frame.populationShown) + (frame.populationShown == 1 ? " person" : " people");
    }
  }

  // One card at a time, only one the UI allowed (Cinematics indexes the raw
  // facts; the UI's filters decide what reaches the screen).
  if (!loop && frame.beat == SkipBeat::Years && frame.headlineFact >= 0 && frame.headlineAlpha > 0.01f) {
    for (const SkipHeadline& h : headlines) {
      if (h.factId != frame.headlineFact) continue;
      std::string text = safeText(h.text);
      const size_t first = text.find_first_not_of(" \t\r\n");
      if (first == std::string::npos) break; // blank: nothing to show
      text = text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
      vm.showHeadline = true;
      vm.headline = text;
      vm.headlineYear = h.year > 0 ? safeText(yearPrefix + std::to_string(h.year)) : std::string();
      vm.headlineAlpha = frame.headlineAlpha > 1.0f ? 1.0f : frame.headlineAlpha;
      break;
    }
  }

  if (frame.titleVisible) {
    vm.showTitle = true;
    if (frame.kind == SkipKind::RunEnd) {
      vm.title = "Nobody left to be born as";
    } else if (loop) {
      const std::string name = safeText(loopTitle);
      vm.title = name.empty() ? yearsLaterTitle(0) : name;
    } else {
      vm.title = yearsLaterTitle(frame.gapYears);
    }
  }

  // Skip jumps to the descent (or the epilogue): offered until then. A loop is short.
  vm.canSkip = frame.planned && !loop && (frame.beat == SkipBeat::Lift || frame.beat == SkipBeat::Years || frame.beat == SkipBeat::Title);
  return vm;
}

} // namespace ui
} // namespace ih
