#pragma once
// Real play time per life, and the time-speed controls.
//
// The sim owns the life-length presets (SimConfig::pacing: Brisk 12 h,
// Standard 18 h, Unhurried 24 h for a pacing.referenceLifeYears life) and the
// conversion to real time (ih::realSecondsPerSimDay). This file only names the
// three presets for the UI and reads everything else from the config, so a
// designer's JSON change to the hours shows up on the new-run screen as is.
// The time-speed enum (Paused / Normal / Fast / Ultra) is the UI's own.
#include "ItsHistory/Config.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ih {
namespace ui {

// The sim's shipped presets, in order. The enum names the preset; its hours
// always come from SimConfig::pacing (matched by name, as the sim does).
// Mirrors EIHLifePreset in the UE contract (ItsHistorySim/IHTypes.h).
enum class LifeLengthPreset : uint8_t { Brisk, Standard, Unhurried };
constexpr int kLifeLengthPresetCount = 3;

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
  // > 0 overrides the preset (e.g. 0.75 for the vertical slice's 45-minute
  // lives), still over the sim's pacing.referenceLifeYears.
  double customHoursPerLife = 0.0;
};

// The sim's preset name ("Brisk", "Standard", "Unhurried"): the key into
// SimConfig::pacing.presets and the argument of ih::realSecondsPerSimDay.
const char* presetName(LifeLengthPreset p);
const char* toString(LifeLengthPreset p); // same as presetName
const char* toString(TimeSpeed s);
// The UI preset for a sim preset name; false if it isn't one of the three.
bool presetFromName(const std::string& name, LifeLengthPreset& out);

// The config's default preset (pacing.defaultPreset), Standard if unknown.
LifeLengthPreset defaultPreset(const SimConfig& cfg);
// Real hours for a full reference life on this preset, from pacing.presets
// (the default preset's hours if the name is missing, as the sim does).
double presetHours(const SimConfig& cfg, LifeLengthPreset p);
double hoursPerLife(const SimConfig& cfg, const LifeLengthSettings& s);

// Real seconds per simulated day at Normal speed. For a preset this is exactly
// ih::realSecondsPerSimDay(cfg, presetName(preset)). A sim year is 364 days.
double realSecondsPerSimDay(const SimConfig& cfg, const LifeLengthSettings& s);
double realSecondsPerSimWeek(const SimConfig& cfg, const LifeLengthSettings& s);

double speedMultiplier(TimeSpeed requested, Activity activity);
// The speed actually in effect: Ultra falls back to Fast when awake.
TimeSpeed effectiveSpeed(TimeSpeed requested, Activity activity);
// Simulated days that pass per real second (0 when paused).
double simDaysPerRealSecond(const SimConfig& cfg, const LifeLengthSettings& s, TimeSpeed requested, Activity activity);

// One row of the new-run screen's life-length picker.
struct LifePresetVM {
  LifeLengthPreset preset = LifeLengthPreset::Standard;
  std::string name;          // the sim's preset name
  double hoursPerLife = 0.0; // from the config
  std::string hoursText;     // "About 18 hours a life"
  bool isDefault = false;    // pacing.defaultPreset
  bool inConfig = false;     // false: the config lacks it and the default's hours apply
};

// The three presets in enum order, hours and default from the config.
std::vector<LifePresetVM> lifePresets(const SimConfig& cfg);

} // namespace ui
} // namespace ih
