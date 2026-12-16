#pragma once
// Settings and New run polish (card UI-11): what the Settings screen says
// about unapplied edits, a hint under every accessibility row, and the
// New run screen's "this ends the run you're in" confirm.
#include "ItsHistoryUI/Settings.h"

#include <string>
#include <vector>

namespace ih {
namespace ui {

// The on/off rows of the Settings screen, in the order the UE screen lists
// its toggle fields (IhScreensImpl::ToggleFields).
enum class SettingToggle : int {
  HighContrast,
  ReduceMotion,
  PlainNotebookFont,
  Subtitles,
  HoldToToggle,
  Narration,
  AutoPause,
  FlashingOff,
  Count
};

bool& toggleField(AccessibilitySettings& s, SettingToggle t);
bool toggleValue(const AccessibilitySettings& s, SettingToggle t);

struct SettingHintVM {
  std::string hint;   // one line under the row: what it does
  bool live = false;  // false: saved, but nothing in the game acts on it yet
};
// "Coming in a later build." is appended when !live, so the screen never
// promises an effect the game doesn't have.
SettingHintVM toggleHint(SettingToggle t);
SettingHintVM textScaleHint();
SettingHintVM uiScaleHint();
SettingHintVM paletteHint();

struct SettingsStatusVM {
  int changed = 0;          // fields that differ from what is applied
  bool pending = false;     // changed > 0
  bool applyEnabled = false;
  bool resetEnabled = false; // edits differ from the defaults
  bool discardArmed = false; // the first Back with pending edits arms; the second leaves
  std::string status;        // "" when nothing is pending
};
// applied: what is saved now. discardArmed: Back was pressed once with edits.
SettingsStatusVM settingsStatus(const AccessibilitySettings& applied, const AccessibilitySettings& edited,
                                bool discardArmed);
// What one Back press does: true = leave the screen, false = stay (and arm).
bool settingsBackLeaves(const AccessibilitySettings& applied, const AccessibilitySettings& edited,
                        bool discardArmed);

struct NewRunConfirmVM {
  bool needsConfirm = false; // a life is under way: Begin asks twice
  bool armed = false;
  std::string warning;       // "" until armed
  std::string beginLabel;    // "Begin life" / "End this run and begin"
};
// runUnderway: a life is being played. lifeNumber/name describe it (name may be empty).
NewRunConfirmVM newRunConfirm(bool runUnderway, int lifeNumber, const std::string& name, bool armed);
// True when a Begin press should start the run now (else it arms the confirm).
bool newRunBeginStarts(bool runUnderway, bool armed);

// Every string above, for content checks.
std::vector<std::string> settingsMenuStrings();

} // namespace ui
} // namespace ih
