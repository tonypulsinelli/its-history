#pragma once
// Real play time per life, and the time-speed controls.
// The bible decides 12 to 24 hours of real play per life, with presets.
#include <cstdint>

namespace ih {
namespace ui {

enum class LifeLengthPreset : uint8_t { Short, Standard, Long };

enum class TimeSpeed : uint8_t {
  Paused,
  Normal,
  Fast,  // x3
  Ultra, // x10, only while the character is asleep or working; else behaves as Fast
};

// What the character is doing, as far as time speed cares.
enum class Activity : uint8_t { Awake, Asleep, Working };

struct LifeLengthSettings {
  LifeLengthPreset preset = LifeLengthPreset::Standard;
  double expectedLifespanYears = 78.0;
  // > 0 overrides the preset (e.g. 0.75 for the vertical slice's 45-minute lives).
  double customHoursPerLife = 0.0;
};

const char* toString(LifeLengthPreset p);
const char* toString(TimeSpeed s);

double presetHours(LifeLengthPreset p); // 12, 18, 24
double hoursPerLife(const LifeLengthSettings& s);

// Real seconds per simulated day at Normal speed. A sim year is 364 days.
double realSecondsPerSimDay(const LifeLengthSettings& s);
double realSecondsPerSimWeek(const LifeLengthSettings& s);

double speedMultiplier(TimeSpeed requested, Activity activity);
// The speed actually in effect: Ultra falls back to Fast when awake.
TimeSpeed effectiveSpeed(TimeSpeed requested, Activity activity);
// Simulated days that pass per real second (0 when paused).
double simDaysPerRealSecond(const LifeLengthSettings& s, TimeSpeed requested, Activity activity);

} // namespace ui
} // namespace ih
