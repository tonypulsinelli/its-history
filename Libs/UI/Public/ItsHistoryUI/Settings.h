#pragma once
// Accessibility settings. Serialises to stable key=value lines (sorted keys,
// locale-independent numbers) so it round-trips through GameUserSettings.ini.
#include "ItsHistoryUI/LifeLength.h"
#include "ItsHistoryUI/Theme.h"

#include <string>

namespace ih {
namespace ui {

struct AccessibilitySettings {
  float textScale = 1.0f; // 0.8 .. 2.0
  float uiScale = 1.0f;   // 0.75 .. 1.5
  ColorSafePalette palette = ColorSafePalette::Off;
  bool highContrast = false;
  bool reduceMotion = false;
  bool plainNotebookFont = false; // Inter instead of handwriting
  bool subtitles = true;
  bool holdToToggle = false;      // hold inputs become toggles
  bool narration = false;         // screen-reader style narration of focused UI
  bool autoPauseOnImportant = true; // omens, deaths, echoes, achievements
  bool flashingOff = false;       // no flashing or strobing effects

  bool operator==(const AccessibilitySettings& o) const;
  bool operator!=(const AccessibilitySettings& o) const { return !(*this == o); }
};

constexpr float kMinTextScale = 0.8f, kMaxTextScale = 2.0f;
constexpr float kMinUiScale = 0.75f, kMaxUiScale = 1.5f;

// Clamps ranges and snaps scales to hundredths. Returns true if anything changed.
bool clampSettings(AccessibilitySettings& s);
bool isValid(const AccessibilitySettings& s);

std::string serialise(const AccessibilitySettings& s);
// Parses what serialise() writes. Unknown keys are skipped (forward
// compatibility); malformed values leave the field at its current value and
// make the function return false with a message. Result is always clamped.
bool parse(const std::string& text, AccessibilitySettings& out, std::string* error = nullptr);

} // namespace ui
} // namespace ih
