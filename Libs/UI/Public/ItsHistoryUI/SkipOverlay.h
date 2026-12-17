#pragma once
// The time-skip overlay (card UI-10). Cinematics plays the years between
// lives (UIHCinematicsSubsystem, CIN-01) and publishes a frame every tick;
// this decides what the UI lays over the picture: the year counter, the
// town's population, one headline card at a time, the title, and whether
// Skip is offered. Plain C++17, deterministic, every shown string through
// safeText. Cinematics owns the camera and timing; the UI owns the words.
#include <string>
#include <vector>

namespace ih {
namespace ui {

// Same order as Cinematics' EIHSkipKind / EIHSkipBeat.
enum class SkipKind { Gap, Loop, RunEnd };
enum class SkipBeat { Lift, Years, Title, Descend, Loop, Epilogue, Done };

struct SkipFrameIn {
  SkipKind kind = SkipKind::Gap;
  SkipBeat beat = SkipBeat::Lift;
  int gapYears = 0;
  int yearShown = 0;       // the counter's year now
  int populationShown = 0; // the counter's population now
  int headlineFact = -1;   // fact id of the card on screen, or -1
  float headlineAlpha = 0.0f;
  bool titleVisible = false;
  bool planned = true; // Cinematics has planned the sequence (Skip does nothing before)
};

// One headline the UI allows on screen (already past the UI's own filters).
struct SkipHeadline {
  int factId = -1;
  int year = 0;
  std::string text;
};

struct SkipOverlayVM {
  bool showCounter = false;
  std::string counter;    // "Year 68"
  std::string population; // "1,204 people"
  bool showHeadline = false;
  std::string headlineYear; // "Year 51"
  std::string headline;
  float headlineAlpha = 0.0f;
  bool showTitle = false;
  std::string title; // "34 years later", the loop's name, or the run-end line
  bool canSkip = false;
};

// "1 year later", "34 years later"; "The same day" for 0 or less.
std::string yearsLaterTitle(int gapYears);
// 1204 -> "1,204".
std::string groupedNumber(int n);

// loopTitle: the causal rule's name as the rebirth card shows it ("Own Father").
// yearPrefix: empty = the UI table's "Year {year}" (ui.skip.year); otherwise
// prefix + number, for a caller that has the sim's own label.
SkipOverlayVM buildSkipOverlay(const SkipFrameIn& frame, const std::vector<SkipHeadline>& headlines,
                               const std::string& loopTitle, const std::string& yearPrefix = std::string());

} // namespace ui
} // namespace ih
