#include "ItsHistoryUI/LifeLength.h"

#include "ItsHistory/Types.h"

#include <cmath>

namespace ih {
namespace ui {

namespace {

const PacePreset* lifeFindPreset(const SimConfig& cfg, const std::string& name) {
  // Last match wins, exactly like ih::realSecondsPerSimDay.
  const PacePreset* found = nullptr;
  for (const PacePreset& p : cfg.pacing.presets)
    if (p.name == name) found = &p;
  return found;
}

double lifeReferenceYears(const SimConfig& cfg) {
  return cfg.pacing.referenceLifeYears > 1.0 ? cfg.pacing.referenceLifeYears : 1.0;
}

} // namespace

const char* presetName(LifeLengthPreset p) {
  switch (p) {
    case LifeLengthPreset::Brisk: return "Brisk";
    case LifeLengthPreset::Standard: return "Standard";
    case LifeLengthPreset::Unhurried: return "Unhurried";
  }
  return "Standard";
}

const char* toString(LifeLengthPreset p) { return presetName(p); }

const char* toString(TimeSpeed s) {
  switch (s) {
    case TimeSpeed::Paused: return "Paused";
    case TimeSpeed::Normal: return "Normal";
    case TimeSpeed::Fast: return "Fast";
    case TimeSpeed::Ultra: return "Ultra";
  }
  return "Normal";
}

bool presetFromName(const std::string& name, LifeLengthPreset& out) {
  for (int i = 0; i < kLifeLengthPresetCount; ++i)
    if (name == presetName(LifeLengthPreset(i))) {
      out = LifeLengthPreset(i);
      return true;
    }
  return false;
}

LifeLengthPreset defaultPreset(const SimConfig& cfg) {
  LifeLengthPreset p = LifeLengthPreset::Standard;
  presetFromName(cfg.pacing.defaultPreset, p);
  return p;
}

double presetHours(const SimConfig& cfg, LifeLengthPreset p) {
  // Derived from the sim's own conversion so the two can never disagree.
  return ih::realSecondsPerSimDay(cfg, presetName(p)) * lifeReferenceYears(cfg) * double(kDaysPerYear) / 3600.0;
}

double hoursPerLife(const SimConfig& cfg, const LifeLengthSettings& s) {
  return s.customHoursPerLife > 0.0 ? s.customHoursPerLife : presetHours(cfg, s.preset);
}

double realSecondsPerSimDay(const SimConfig& cfg, const LifeLengthSettings& s) {
  if (s.customHoursPerLife > 0.0)
    return s.customHoursPerLife * 3600.0 / (lifeReferenceYears(cfg) * double(kDaysPerYear));
  return ih::realSecondsPerSimDay(cfg, presetName(s.preset));
}

double realSecondsPerSimWeek(const SimConfig& cfg, const LifeLengthSettings& s) {
  return realSecondsPerSimDay(cfg, s) * double(kDaysPerWeek);
}

TimeSpeed effectiveSpeed(TimeSpeed requested, Activity activity) {
  if (requested == TimeSpeed::Ultra && activity == Activity::Awake) return TimeSpeed::Fast;
  return requested;
}

double speedMultiplier(TimeSpeed requested, Activity activity) {
  switch (effectiveSpeed(requested, activity)) {
    case TimeSpeed::Paused: return 0.0;
    case TimeSpeed::Normal: return 1.0;
    case TimeSpeed::Fast: return 3.0;
    case TimeSpeed::Ultra: return 10.0;
  }
  return 1.0;
}

double simDaysPerRealSecond(const SimConfig& cfg, const LifeLengthSettings& s, TimeSpeed requested, Activity activity) {
  const double secs = realSecondsPerSimDay(cfg, s);
  return secs > 0.0 ? speedMultiplier(requested, activity) / secs : 0.0;
}

std::vector<LifePresetVM> lifePresets(const SimConfig& cfg) {
  std::vector<LifePresetVM> out;
  const LifeLengthPreset def = defaultPreset(cfg);
  for (int i = 0; i < kLifeLengthPresetCount; ++i) {
    LifePresetVM v;
    v.preset = LifeLengthPreset(i);
    v.name = presetName(v.preset);
    v.hoursPerLife = presetHours(cfg, v.preset);
    v.isDefault = v.preset == def;
    v.inConfig = lifeFindPreset(cfg, v.name) != nullptr;
    const long rounded = std::lround(v.hoursPerLife);
    v.hoursText = rounded == 1 ? std::string("About 1 hour a life")
                               : "About " + std::to_string(rounded < 1 ? 1 : rounded) + " hours a life";
    out.push_back(v);
  }
  return out;
}

} // namespace ui
} // namespace ih
