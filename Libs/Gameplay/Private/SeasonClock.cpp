#include "ItsHistoryGameplay/SeasonClock.h"

namespace ihg {

const char* toString(Season s) {
  switch (s) {
    case Season::Spring: return "Spring";
    case Season::Summer: return "Summer";
    case Season::Autumn: return "Autumn";
    case Season::Winter: return "Winter";
  }
  return "?";
}

static double wrap24(double h) {
  while (h >= 24.0) h -= 24.0;
  while (h < 0.0) h += 24.0;
  return h;
}

int64_t SeasonClock::playedDayOf(int64_t simDay) const {
  const int64_t n = cfg_.simDaysPerPlayedDay;
  return simDay >= 0 ? simDay / n : -((-simDay + n - 1) / n);
}

int64_t SeasonClock::firstSimDay(int64_t playedDay) const { return playedDay * cfg_.simDaysPerPlayedDay; }

ClockTime SeasonClock::at(int64_t simDay, double dayFraction) const {
  ClockTime t;
  t.playedDay = playedDayOf(simDay);
  const int64_t into = simDay - firstSimDay(t.playedDay);
  t.playedHour = (double(into) + dayFraction) / simDaysPerPlayedHour();
  t.clockHour = wrap24(cfg_.dawnHour + t.playedHour);
  // Seasons follow the sim year (364 days) so they stay in step even if a
  // designer picks a played day that isn't a whole season.
  const int64_t dayOfYear = ((simDay % 364) + 364) % 364;
  t.season = Season(int(dayOfYear / 91) % 4);
  return t;
}

double SeasonClock::simDayAtClockHour(int64_t playedDay, double clockHour) const {
  const double played = wrap24(clockHour - cfg_.dawnHour);
  return double(firstSimDay(playedDay)) + played * simDaysPerPlayedHour();
}

double SeasonClock::hoursUntil(const ClockTime& from, double clockHour) const {
  double d = wrap24(clockHour - from.clockHour);
  return d;
}

bool SeasonClock::isNight(Stage s, double clockHour) const {
  const double bed = cfg_.bedtimeHour.at(s);
  const double wake = cfg_.wakeHour.at(s);
  const double h = wrap24(clockHour);
  return bed > wake ? (h >= bed || h < wake) : (h >= bed && h < wake);
}

double SeasonClock::hoursUntilWake(Stage s, double clockHour) const {
  return wrap24(cfg_.wakeHour.at(s) - clockHour);
}

} // namespace ihg
