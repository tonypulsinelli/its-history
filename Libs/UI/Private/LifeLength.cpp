#include "ItsHistoryUI/LifeLength.h"

#include "ItsHistory/Types.h"

namespace ih {
namespace ui {

const char* toString(LifeLengthPreset p) {
  switch (p) {
    case LifeLengthPreset::Short: return "Short";
    case LifeLengthPreset::Standard: return "Standard";
    case LifeLengthPreset::Long: return "Long";
  }
  return "Standard";
}

const char* toString(TimeSpeed s) {
  switch (s) {
    case TimeSpeed::Paused: return "Paused";
    case TimeSpeed::Normal: return "Normal";
    case TimeSpeed::Fast: return "Fast";
    case TimeSpeed::Ultra: return "Ultra";
  }
  return "Normal";
}

double presetHours(LifeLengthPreset p) {
  switch (p) {
    case LifeLengthPreset::Short: return 12.0;
    case LifeLengthPreset::Standard: return 18.0;
    case LifeLengthPreset::Long: return 24.0;
  }
  return 18.0;
}

double hoursPerLife(const LifeLengthSettings& s) {
  return s.customHoursPerLife > 0.0 ? s.customHoursPerLife : presetHours(s.preset);
}

double realSecondsPerSimDay(const LifeLengthSettings& s) {
  const double years = s.expectedLifespanYears > 1.0 ? s.expectedLifespanYears : 1.0;
  return hoursPerLife(s) * 3600.0 / (years * double(kDaysPerYear));
}

double realSecondsPerSimWeek(const LifeLengthSettings& s) { return realSecondsPerSimDay(s) * double(kDaysPerWeek); }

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

double simDaysPerRealSecond(const LifeLengthSettings& s, TimeSpeed requested, Activity activity) {
  return speedMultiplier(requested, activity) / realSecondsPerSimDay(s);
}

} // namespace ui
} // namespace ih
