#include "ItsHistoryUI/SettingsMenu.h"

#include "ItsHistoryUI/ContentSafety.h"

namespace ih {
namespace ui {

namespace {

const char* const kLaterBuild = " Coming in a later build.";

SettingHintVM settingsMenuHint(const char* text, bool live) {
  SettingHintVM h;
  h.live = live;
  h.hint = safeText(live ? std::string(text) : std::string(text) + kLaterBuild);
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
    case SettingToggle::HighContrast: return settingsMenuHint("Darker panels and brighter text.", true);
    case SettingToggle::ReduceMotion: return settingsMenuHint("Notices appear without fading. The years between lives will cut instead of sweeping in a later build.", true);
    case SettingToggle::PlainNotebookFont: return settingsMenuHint("Your notebook is printed instead of handwritten.", true);
    case SettingToggle::Subtitles: return settingsMenuHint("Words for what people say and for important sounds.", false);
    case SettingToggle::HoldToToggle: return settingsMenuHint("Anything you hold down becomes a press to start and a press to stop.", false);
    case SettingToggle::Narration: return settingsMenuHint("Reads out the button or card you are on.", false);
    case SettingToggle::AutoPause: return settingsMenuHint("Time stops for omens, deaths, echoes and achievements.", true);
    case SettingToggle::FlashingOff: return settingsMenuHint("No flashes or strobes: lightning, fireworks and camera flashes stay steady.", false);
    case SettingToggle::Count: break;
  }
  return SettingHintVM{};
}

SettingHintVM textScaleHint() { return settingsMenuHint("Every word in the game, from 80% to 200%.", true); }
SettingHintVM uiScaleHint() { return settingsMenuHint("Panels, buttons and cards, from 75% to 150%.", true); }
SettingHintVM paletteHint() { return settingsMenuHint("Colours picked to stay apart with colour blindness.", true); }

SettingsStatusVM settingsStatus(const AccessibilitySettings& applied, const AccessibilitySettings& edited,
                                bool discardArmed) {
  SettingsStatusVM v;
  v.changed = settingsMenuDiff(applied, edited);
  v.pending = v.changed > 0;
  v.applyEnabled = v.pending;
  v.resetEnabled = settingsMenuDiff(AccessibilitySettings{}, edited) > 0;
  v.discardArmed = v.pending && discardArmed;
  if (v.discardArmed) {
    v.status = "Not applied. Press Back again to leave without applying.";
  } else if (v.pending) {
    v.status = v.changed == 1 ? "1 change not applied yet." : std::to_string(v.changed) + " changes not applied yet.";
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
  v.beginLabel = v.armed ? "End this run and begin" : "Begin life";
  if (v.armed) {
    std::string who;
    if (lifeNumber > 0) who = "life " + std::to_string(lifeNumber);
    if (!name.empty()) who += who.empty() ? name : ", " + name;
    v.warning = who.empty() ? "A new run starts a new town. The run you are in ends and can't be continued."
                            : "A new run starts a new town. The run you are in (" + who +
                                  ") ends and can't be continued.";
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
