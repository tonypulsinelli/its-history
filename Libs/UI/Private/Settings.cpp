#include "ItsHistoryUI/Settings.h"

#include <cmath>
#include <vector>

namespace ih {
namespace ui {

namespace {

float settingsSnap(float v) { return float(std::lround(double(v) * 100.0)) / 100.0f; }

float settingsClampF(float v, float lo, float hi) {
  if (!(v == v)) return 1.0f; // NaN
  return v < lo ? lo : (v > hi ? hi : v);
}

// Locale-independent "1.25".
std::string settingsFormatHundredths(float v) {
  long h = std::lround(double(v) * 100.0);
  std::string sign;
  if (h < 0) {
    sign = "-";
    h = -h;
  }
  const long whole = h / 100, frac = h % 100;
  return sign + std::to_string(whole) + "." + (frac < 10 ? "0" : "") + std::to_string(frac);
}

bool settingsParseFloat(const std::string& s, float& out) {
  if (s.empty() || s.size() > 16) return false;
  size_t i = 0;
  bool neg = false;
  if (s[0] == '-' || s[0] == '+') {
    neg = s[0] == '-';
    ++i;
  }
  double value = 0.0, scale = 1.0;
  bool digits = false, dot = false;
  for (; i < s.size(); ++i) {
    const char c = s[i];
    if (c == '.' && !dot) {
      dot = true;
    } else if (c >= '0' && c <= '9') {
      digits = true;
      if (dot) {
        scale /= 10.0;
        value += double(c - '0') * scale;
      } else {
        value = value * 10.0 + double(c - '0');
      }
    } else {
      return false;
    }
  }
  if (!digits) return false;
  out = float(neg ? -value : value);
  return true;
}

bool settingsParseBool(const std::string& s, bool& out) {
  if (s == "1" || s == "true" || s == "True") return out = true, true;
  if (s == "0" || s == "false" || s == "False") return out = false, true;
  return false;
}

bool settingsParsePalette(const std::string& s, ColorSafePalette& out) {
  for (ColorSafePalette p : {ColorSafePalette::Off, ColorSafePalette::Deuteranopia, ColorSafePalette::Protanopia,
                             ColorSafePalette::Tritanopia})
    if (s == toString(p)) return out = p, true;
  return false;
}

std::string settingsTrim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
  return s.substr(a, b - a);
}

} // namespace

bool AccessibilitySettings::operator==(const AccessibilitySettings& o) const {
  return std::lround(textScale * 100.0f) == std::lround(o.textScale * 100.0f) &&
         std::lround(uiScale * 100.0f) == std::lround(o.uiScale * 100.0f) && palette == o.palette &&
         highContrast == o.highContrast && reduceMotion == o.reduceMotion && plainNotebookFont == o.plainNotebookFont &&
         subtitles == o.subtitles && holdToToggle == o.holdToToggle && narration == o.narration &&
         autoPauseOnImportant == o.autoPauseOnImportant && flashingOff == o.flashingOff;
}

bool clampSettings(AccessibilitySettings& s) {
  const AccessibilitySettings before = s;
  s.textScale = settingsSnap(settingsClampF(s.textScale, kMinTextScale, kMaxTextScale));
  s.uiScale = settingsSnap(settingsClampF(s.uiScale, kMinUiScale, kMaxUiScale));
  if (uint8_t(s.palette) > uint8_t(ColorSafePalette::Tritanopia)) s.palette = ColorSafePalette::Off;
  return !(before.textScale == s.textScale && before.uiScale == s.uiScale && before.palette == s.palette);
}

bool isValid(const AccessibilitySettings& s) {
  AccessibilitySettings c = s;
  return !clampSettings(c);
}

// Keys in sorted order; one "key=value" per entry, separated by ';' so the
// whole thing fits on one ini line.
std::string serialise(const AccessibilitySettings& in) {
  AccessibilitySettings s = in;
  clampSettings(s);
  auto b = [](bool v) { return v ? "1" : "0"; };
  std::string out;
  out += std::string("autoPauseOnImportant=") + b(s.autoPauseOnImportant) + ";";
  out += std::string("colorSafePalette=") + toString(s.palette) + ";";
  out += std::string("flashingOff=") + b(s.flashingOff) + ";";
  out += std::string("highContrast=") + b(s.highContrast) + ";";
  out += std::string("holdToToggle=") + b(s.holdToToggle) + ";";
  out += std::string("narration=") + b(s.narration) + ";";
  out += std::string("plainNotebookFont=") + b(s.plainNotebookFont) + ";";
  out += std::string("reduceMotion=") + b(s.reduceMotion) + ";";
  out += std::string("subtitles=") + b(s.subtitles) + ";";
  out += "textScale=" + settingsFormatHundredths(s.textScale) + ";";
  out += "uiScale=" + settingsFormatHundredths(s.uiScale) + ";";
  out += "version=1";
  return out;
}

bool parse(const std::string& text, AccessibilitySettings& out, std::string* error) {
  bool ok = true;
  auto fail = [&](const std::string& msg) {
    if (ok && error) *error = msg;
    ok = false;
  };
  std::vector<std::string> parts;
  std::string cur;
  for (char c : text) {
    if (c == ';' || c == '\n') {
      parts.push_back(cur);
      cur.clear();
    } else {
      cur += c;
    }
  }
  parts.push_back(cur);
  for (const std::string& raw : parts) {
    const std::string part = settingsTrim(raw);
    if (part.empty()) continue;
    const size_t eq = part.find('=');
    if (eq == std::string::npos) {
      fail("missing '=' in '" + part + "'");
      continue;
    }
    const std::string key = settingsTrim(part.substr(0, eq));
    const std::string val = settingsTrim(part.substr(eq + 1));
    bool good = true;
    if (key == "textScale") good = settingsParseFloat(val, out.textScale);
    else if (key == "uiScale") good = settingsParseFloat(val, out.uiScale);
    else if (key == "colorSafePalette") good = settingsParsePalette(val, out.palette);
    else if (key == "highContrast") good = settingsParseBool(val, out.highContrast);
    else if (key == "reduceMotion") good = settingsParseBool(val, out.reduceMotion);
    else if (key == "plainNotebookFont") good = settingsParseBool(val, out.plainNotebookFont);
    else if (key == "subtitles") good = settingsParseBool(val, out.subtitles);
    else if (key == "holdToToggle") good = settingsParseBool(val, out.holdToToggle);
    else if (key == "narration") good = settingsParseBool(val, out.narration);
    else if (key == "autoPauseOnImportant") good = settingsParseBool(val, out.autoPauseOnImportant);
    else if (key == "flashingOff") good = settingsParseBool(val, out.flashingOff);
    // "version" and unknown keys are skipped.
    if (!good) fail("bad value for " + key + ": '" + val + "'");
  }
  clampSettings(out);
  return ok;
}

} // namespace ui
} // namespace ih
