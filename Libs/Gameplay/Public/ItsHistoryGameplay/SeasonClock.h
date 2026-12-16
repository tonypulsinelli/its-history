// The season-day clock: every day you play is a season you live.
//
// One played day (one visual day/night cycle) covers ClockConfig::
// simDaysPerPlayedDay sim days (91 = 13 weeks = one season; 4 per 364-day sim
// year). Played hours run 0..24 from dawn; the clock face shows
// dawnHour + playedHour, the same as FIHDate::Hour in the UE contract.
// Routines are scheduled in clock-face hours; consequences are per season.
#pragma once

#include "ItsHistoryGameplay/Config.h"

#include <cstdint>

namespace ihg {

enum class Season : uint8_t { Spring, Summer, Autumn, Winter };
const char* toString(Season s);

struct ClockTime {
  int64_t playedDay = 0;   // index of the played day since the founding
  Season season = Season::Spring;
  double playedHour = 0.0; // 0..24 since dawn
  double clockHour = 5.0;  // 0..24 on the clock face
};

class SeasonClock {
public:
  explicit SeasonClock(const ClockConfig& c) : cfg_(c) {}

  // Sim day (ih::Day, days since founding) plus progress through it (0..1).
  ClockTime at(int64_t simDay, double dayFraction = 0.0) const;
  int64_t playedDayOf(int64_t simDay) const;
  // First sim day of a played day, and the sim day at a clock-face hour of it.
  int64_t firstSimDay(int64_t playedDay) const;
  double simDayAtClockHour(int64_t playedDay, double clockHour) const;
  // Played hours from `from` to the next time the clock face shows `clockHour`.
  double hoursUntil(const ClockTime& from, double clockHour) const;

  double simDaysPerPlayedHour() const { return double(cfg_.simDaysPerPlayedDay) / 24.0; }
  // Real seconds per played hour at Normal speed, given the sim's
  // ih::realSecondsPerSimDay for the chosen preset.
  double realSecondsPerPlayedHour(double realSecondsPerSimDay) const {
    return realSecondsPerSimDay * simDaysPerPlayedHour();
  }
  // Played days per sim year (4 at the default).
  double playedDaysPerYear() const { return 364.0 / double(cfg_.simDaysPerPlayedDay); }

  // Is the character asleep at this clock hour (bedtime..wake, by stage)?
  bool isNight(Stage s, double clockHour) const;
  // Played hours from clockHour until this stage's wake hour (a night's sleep
  // ends there, whatever the sleep activity's nominal hours).
  double hoursUntilWake(Stage s, double clockHour) const;

private:
  ClockConfig cfg_;
};

} // namespace ihg
