// Tests for the Settings and New run polish (Libs/UI SettingsMenu.cpp, card UI-11).
#include "ItsHistoryUI/ContentSafety.h"
#include "ItsHistoryUI/SettingsMenu.h"
#include "TestFramework.h"

#include <set>

using namespace ih::ui;

TEST_CASE(ui_settings_every_row_has_a_distinct_honest_hint) {
  std::set<std::string> hints;
  for (int i = 0; i < int(SettingToggle::Count); ++i) {
    const SettingHintVM h = toggleHint(SettingToggle(i));
    CHECK(!h.hint.empty());
    hints.insert(h.hint);
    // A setting nothing acts on yet says so.
    const bool saysLater = h.hint.find("Coming in a later build.") != std::string::npos;
    CHECK(saysLater == !h.live);
    if (!h.live) CHECK(h.hint.find("in a later build") != std::string::npos);
  }
  CHECK(hints.size() == size_t(SettingToggle::Count));
  CHECK(toggleHint(SettingToggle::HighContrast).live);
  CHECK(toggleHint(SettingToggle::PlainNotebookFont).live);
  CHECK(toggleHint(SettingToggle::AutoPause).live);   // UIhUISubsystem::AutoPauseForImportantEvent
  CHECK(toggleHint(SettingToggle::ReduceMotion).live); // HUD toasts skip the fade
  CHECK(!toggleHint(SettingToggle::FlashingOff).live);
  CHECK(!toggleHint(SettingToggle::Narration).live);
  for (const std::string& s : settingsMenuStrings()) {
    CHECK_MSG(!containsIntimateWording(s), s);
    CHECK_MSG(s == safeText(s), s);
  }
}

TEST_CASE(ui_settings_toggle_fields_round_trip) {
  for (int i = 0; i < int(SettingToggle::Count); ++i) {
    AccessibilitySettings s;
    const bool before = toggleValue(s, SettingToggle(i));
    toggleField(s, SettingToggle(i)) = !before;
    CHECK(toggleValue(s, SettingToggle(i)) == !before);
    CHECK(s != AccessibilitySettings{});
    // Exactly one field moved.
    CHECK(settingsStatus(AccessibilitySettings{}, s, false).changed == 1);
  }
}

TEST_CASE(ui_settings_status_counts_and_back_needs_two_presses) {
  AccessibilitySettings applied, edited;
  SettingsStatusVM v = settingsStatus(applied, edited, false);
  CHECK(!v.pending && !v.applyEnabled && !v.resetEnabled && v.status.empty());
  CHECK(settingsBackLeaves(applied, edited, false));

  edited.textScale = 1.25f;
  edited.palette = ColorSafePalette::Deuteranopia;
  v = settingsStatus(applied, edited, false);
  CHECK(v.changed == 2 && v.pending && v.applyEnabled && v.resetEnabled);
  CHECK(v.status == "2 changes not applied yet.");
  CHECK(!settingsBackLeaves(applied, edited, false));
  v = settingsStatus(applied, edited, true);
  CHECK(v.discardArmed);
  CHECK(v.status.find("Back again") != std::string::npos);
  CHECK(settingsBackLeaves(applied, edited, true));

  // Applied edits are no longer pending, but still differ from the defaults.
  v = settingsStatus(edited, edited, true);
  CHECK(!v.pending && !v.discardArmed && v.resetEnabled && v.status.empty());

  // Float noise below a hundredth is not a change.
  AccessibilitySettings near = applied;
  near.uiScale = 1.0f + 0.001f;
  CHECK(settingsStatus(applied, near, false).changed == 0);
}

TEST_CASE(ui_newrun_confirm_only_when_a_life_is_under_way) {
  NewRunConfirmVM v = newRunConfirm(false, 0, "", false);
  CHECK(!v.needsConfirm && !v.armed && v.warning.empty() && v.beginLabel == "Begin life");
  CHECK(newRunBeginStarts(false, false));

  v = newRunConfirm(true, 3, "Mara", false);
  CHECK(v.needsConfirm && !v.armed && v.warning.empty() && v.beginLabel == "Begin life");
  CHECK(!newRunBeginStarts(true, false));

  v = newRunConfirm(true, 3, "Mara", true);
  CHECK(v.armed && v.beginLabel == "End this run and begin");
  CHECK(v.warning.find("life 3, Mara") != std::string::npos);
  CHECK(newRunBeginStarts(true, true));
  CHECK(newRunConfirm(true, 0, "", true).warning.find("()") == std::string::npos);
}
