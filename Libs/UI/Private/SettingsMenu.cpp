#include "ItsHistoryUI/SettingsMenu.h"

#include "ItsHistoryUI/ContentSafety.h"
#include "ItsHistoryUI/UIText.h"

namespace ih {
namespace ui {

namespace {

// key = the setting's hint row; a setting that does nothing yet says so.
SettingHintVM settingsMenuHint(const char* key, bool live) {
  SettingHintVM h;
  h.live = live;
  h.hint = safeText(live ? tr(key) : tr("ui.settings.later_build", {{"hint", tr(key)}}));
  return h;
}

long settingsMenuRound(float v) { return long(double(v) * 100.0 + (v < 0 ? -0.5 : 0.5)); }

bool& settingsMenuDummy() {
  static bool d = false;
  d = false;
  return d;
}

int settingsMenuDiff(const AccessibilitySettings& a, const AccessibilitySettings& b) {
  int n = 0;
  if (settingsMenuRound(a.textScale) != settingsMenuRound(b.textScale)) ++n;
  if (settingsMenuRound(a.uiScale) != settingsMenuRound(b.uiScale)) ++n;
  if (a.palette != b.palette) ++n;
  for (int i = 0; i < int(SettingToggle::Count); ++i) {
    if (toggleValue(a, SettingToggle(i)) != toggleValue(b, SettingToggle(i))) ++n;
  }
  return n;
}

} // namespace

bool& toggleField(AccessibilitySettings& s, SettingToggle t) {
  switch (t) {
    case SettingToggle::HighContrast: return s.highContrast;
    case SettingToggle::ReduceMotion: return s.reduceMotion;
    case SettingToggle::PlainNotebookFont: return s.plainNotebookFont;
    case SettingToggle::Subtitles: return s.subtitles;
    case SettingToggle::HoldToToggle: return s.holdToToggle;
    case SettingToggle::Narration: return s.narration;
    case SettingToggle::AutoPause: return s.autoPauseOnImportant;
    case SettingToggle::FlashingOff: return s.flashingOff;
    case SettingToggle::Count: break;
  }
  return settingsMenuDummy();
}

bool toggleValue(const AccessibilitySettings& s, SettingToggle t) {
  AccessibilitySettings copy = s;
  return toggleField(copy, t);
}

SettingHintVM toggleHint(SettingToggle t) {
  switch (t) {
    case SettingToggle::HighContrast: return settingsMenuHint("ui.settings.hint_high_contrast", true);
    case SettingToggle::ReduceMotion: return settingsMenuHint("ui.settings.hint_reduce_motion", true);
    case SettingToggle::PlainNotebookFont: return settingsMenuHint("ui.settings.hint_plain_notebook_font", true);
    case SettingToggle::Subtitles: return settingsMenuHint("ui.settings.hint_subtitles", false);
    case SettingToggle::HoldToToggle: return settingsMenuHint("ui.settings.hint_hold_to_toggle", false);
    case SettingToggle::Narration: return settingsMenuHint("ui.settings.hint_narration", false);
    case SettingToggle::AutoPause: return settingsMenuHint("ui.settings.hint_auto_pause", true);
    case SettingToggle::FlashingOff: return settingsMenuHint("ui.settings.hint_flashing_off", false);
    case SettingToggle::Count: break;
  }
  return SettingHintVM{};
}

SettingHintVM textScaleHint() { return settingsMenuHint("ui.settings.hint_text_scale", true); }
SettingHintVM uiScaleHint() { return settingsMenuHint("ui.settings.hint_ui_scale", true); }
SettingHintVM paletteHint() { return settingsMenuHint("ui.settings.hint_palette", true); }

SettingsStatusVM settingsStatus(const AccessibilitySettings& applied, const AccessibilitySettings& edited,
                                bool discardArmed) {
  SettingsStatusVM v;
  v.changed = settingsMenuDiff(applied, edited);
  v.pending = v.changed > 0;
  v.applyEnabled = v.pending;
  v.resetEnabled = settingsMenuDiff(AccessibilitySettings{}, edited) > 0;
  v.discardArmed = v.pending && discardArmed;
  if (v.discardArmed) {
    v.status = tr("ui.settings.status_discard");
  } else if (v.pending) {
    v.status = tr("ui.settings.status_changes", {{"changes", v.changed}});
  }
  v.status = safeText(v.status);
  return v;
}

bool settingsBackLeaves(const AccessibilitySettings& applied, const AccessibilitySettings& edited,
                        bool discardArmed) {
  return settingsMenuDiff(applied, edited) == 0 || discardArmed;
}

NewRunConfirmVM newRunConfirm(bool runUnderway, int lifeNumber, const std::string& name, bool armed) {
  NewRunConfirmVM v;
  v.needsConfirm = runUnderway;
  v.armed = runUnderway && armed;
  v.beginLabel = tr(v.armed ? "ui.settings.begin_end_run" : "ui.settings.begin_life");
  if (v.armed) {
    std::string who;
    if (lifeNumber > 0 && !name.empty())
      who = tr("ui.settings.who_life_name", {{"life", lifeNumber}, {"name", name}});
    else if (lifeNumber > 0)
      who = tr("ui.settings.who_life", {{"life", lifeNumber}});
    else
      who = name;
    v.warning = who.empty() ? tr("ui.settings.new_run_warning")
                            : tr("ui.settings.new_run_warning_who", {{"who", who}});
  }
  v.warning = safeText(v.warning);
  v.beginLabel = safeText(v.beginLabel);
  return v;
}

bool newRunBeginStarts(bool runUnderway, bool armed) { return !runUnderway || armed; }

std::vector<std::string> settingsMenuStrings() {
  std::vector<std::string> out;
  for (int i = 0; i < int(SettingToggle::Count); ++i) out.push_back(toggleHint(SettingToggle(i)).hint);
  out.push_back(textScaleHint().hint);
  out.push_back(uiScaleHint().hint);
  out.push_back(paletteHint().hint);
  AccessibilitySettings a, b;
  b.highContrast = true;
  out.push_back(settingsStatus(a, b, false).status);
  out.push_back(settingsStatus(a, b, true).status);
  const NewRunConfirmVM n = newRunConfirm(true, 3, "Mara", true);
  out.push_back(n.warning);
  out.push_back(n.beginLabel);
  out.push_back(newRunConfirm(true, 0, "", true).warning);
  out.push_back(newRunConfirm(false, 0, "", false).beginLabel);
  return out;
}

} // namespace ui
} // namespace ih
