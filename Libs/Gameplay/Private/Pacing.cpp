#include "ItsHistoryGameplay/Pacing.h"

#include "ItsHistoryGameplay/Actions.h"

#include <cmath>

namespace ihg {

Speed effectiveSpeed(Speed requested, Activity a) {
  if (requested == Speed::Ultra && a == Activity::Awake) return Speed::Fast;
  return requested;
}

double speedMultiplier(const PacingConfig& cfg, Speed s) {
  switch (s) {
    case Speed::Paused: return 0.0;
    case Speed::Normal: return 1.0;
    case Speed::Fast: return cfg.fastMultiplier;
    case Speed::Ultra: return cfg.ultraMultiplier;
  }
  return 1.0;
}

PacingOutput direct(const PacingConfig& cfg, const PacingInput& in) {
  PacingOutput o;
  if (in.moment) {
    // Moments always play at Normal; the player's override ends here.
    o.speed = Speed::Normal;
    o.pause = cfg.pauseOnMoments && in.momentPauses;
    return o;
  }
  Speed s;
  if (in.playerOverride) {
    s = in.playerSpeed;
  } else if (in.stage == Stage::Infant && cfg.infancyFast) {
    s = Speed::Fast;
  } else if (in.activity != Activity::Awake && in.queueEmpty && !in.beatPending) {
    s = Speed::Ultra;
  } else {
    s = Speed::Normal;
  }
  // A causal-loop day plays no faster than Normal, and can't be skipped.
  if (in.markedDay && s != Speed::Paused) s = Speed::Normal;
  o.speed = effectiveSpeed(s, in.activity);
  o.offerSkip = !in.markedDay && in.activity == Activity::Awake && in.stage != Stage::Infant && in.queueEmpty && !in.beatPending &&
                !in.notableNearby && int(in.mood) >= int(MoodBand::Okay) && in.calmHours >= cfg.calmHoursForSkip;
  o.offerLiveOut = !in.markedDay && in.stage == Stage::Elder && in.queueEmpty;
  return o;
}

int pickSkip(double now, const std::vector<SkipTarget>& targets) {
  int best = -1;
  if (std::isnan(now)) return best; // no "now", no Skip (QA-LF-GPL, Pacing.cpp:52)
  for (size_t i = 0; i < targets.size(); ++i) {
    // A NaN or infinite target is never a place to skip to.
    if (!std::isfinite(targets[i].playedHour) || targets[i].playedHour <= now) continue;
    if (best < 0 || targets[i].playedHour < targets[size_t(best)].playedHour) best = int(i);
  }
  return best;
}

std::vector<const MilestoneDef*> ageMilestonesCrossed(const GameplayConfig& cfg, double fromAge, double toAge) {
  std::vector<const MilestoneDef*> out;
  for (const MilestoneDef& m : cfg.milestones)
    if (m.kind == "age" && m.age > fromAge && m.age <= toAge) out.push_back(&m);
  return out;
}

const MilestoneDef* milestoneForEvent(const GameplayConfig& cfg, const std::string& event) {
  for (const MilestoneDef& m : cfg.milestones)
    if (m.kind == "event" && m.event == event) return &m;
  return nullptr;
}

bool isMarkedPlayedDay(const SeasonClock& clock, int64_t today, const std::vector<int64_t>& dueDays,
                       double markDaysBefore) {
  const int64_t pd = clock.playedDayOf(today);
  for (int64_t due : dueDays) {
    if (clock.playedDayOf(due) == pd) return true;
    if (today <= due && double(due - today) <= markDaysBefore) return true;
  }
  return false;
}

Stage LifeModel::stageAt(double age) const {
  if (age < childFrom) return Stage::Infant;
  if (age < adolescentFrom) return Stage::Child;
  if (age < adultFrom) return Stage::Adolescent;
  if (age < elderFrom) return Stage::Adult;
  return Stage::Elder;
}

double presetHoursPerLife(const PacingConfig& cfg, double realSecondsPerSimDay) {
  return realSecondsPerSimDay * cfg.brief.referenceLifeYears * 364.0 / 3600.0;
}

bool briefCards(const PacingConfig& cfg, double realSecondsPerSimDay) {
  return presetHoursPerLife(cfg, realSecondsPerSimDay) < cfg.brief.belowHoursPerLife;
}

PacingConfig paceFor(const PacingConfig& cfg, double realSecondsPerSimDay, int simDaysPerPlayedDay) {
  PacingConfig p = cfg;
  if (!briefCards(cfg, realSecondsPerSimDay)) {
    const NormalDayConfig& n = cfg.normalDay;
    if (simDaysPerPlayedDay > 0 && std::isfinite(realSecondsPerSimDay) && realSecondsPerSimDay > 0 && n.minMinutes > 0) {
      const double hours = presetHoursPerLife(cfg, realSecondsPerSimDay);
      double t = n.toHours > n.fromHours ? (hours - n.fromHours) / (n.toHours - n.fromHours) : 0.0;
      t = t < 0 ? 0 : t > 1 ? 1 : t;
      const double minutes = n.minMinutes + (n.maxMinutes - n.minMinutes) * t;
      p.normalScale = minutes * 60.0 / (double(simDaysPerPlayedDay) * realSecondsPerSimDay);
    }
    return p;
  }
  const BriefCardsConfig& b = cfg.brief;
  p.dawnCardSeconds = b.skipDawnCards ? 0.0 : cfg.dawnCardSeconds * b.cardScale;
  p.beatSeconds = b.skipBeats ? 0.0 : cfg.beatSeconds * b.cardScale;
  p.milestoneSeconds = cfg.milestoneSeconds * b.cardScale;
  p.normalScale = b.normalScale;
  return p;
}

double normalDayMinutes(const PacingConfig& pace, double realSecondsPerSimDay, int simDaysPerPlayedDay) {
  if (realSecondsPerSimDay <= 0 || simDaysPerPlayedDay <= 0) return 0.0;
  return double(simDaysPerPlayedDay) * realSecondsPerSimDay * pace.normalScale / 60.0;
}

LifeEstimate estimateLife(const GameplayConfig& cfg, const LifeModel& life, double realSecondsPerSimDay,
                          double lifeYears, PlayStyle style) {
  LifeEstimate e;
  const SeasonClock clock(cfg.clock);
  const PacingConfig pace = paceFor(cfg.pacing, realSecondsPerSimDay, cfg.clock.simDaysPerPlayedDay);
  const double secPerHourNormal = clock.realSecondsPerPlayedHour(realSecondsPerSimDay) * pace.normalScale;
  const double fast = pace.fastMultiplier, ultra = pace.ultraMultiplier;
  const double daysPerYear = clock.playedDaysPerYear();
  const int totalDays = int(lifeYears * daysPerYear + 0.5);
  const double skipShare = style == PlayStyle::Skipper ? 0.4 : 0.0;
  for (int d = 0; d < totalDays; ++d) {
    const double age = (double(d) + 0.5) / daysPerYear;
    const Stage st = life.stageAt(age);
    double normalH = 0, fastH = 0, ultraH = 0, cardS = pace.dawnCardSeconds;
    if (st == Stage::Infant && pace.infancyFast) {
      fastH = 24.0;
    } else {
      double sleepH = 0;
      for (int h = 0; h < 24; ++h)
        if (clock.isNight(st, cfg.clock.dawnHour + double(h) + 0.5)) sleepH += 1.0;
      const bool school = age >= life.schoolFrom && age < life.schoolUntil;
      const bool work = age >= life.workFrom && age < life.retireAt;
      const Obligation ob = obligationFor(cfg, st, school, work);
      const double obH = ob.kind == ObligationKind::None ? 0.0 : ob.hours();
      if (ob.kind != ObligationKind::None) cardS += pace.beatSeconds;
      const double freeH = 24.0 - sleepH - obH;
      ultraH = sleepH + obH + freeH * skipShare;
      normalH = freeH * (1.0 - skipShare);
    }
    e.normalHours += normalH * secPerHourNormal / 3600.0;
    e.fastHours += fastH * secPerHourNormal / fast / 3600.0;
    e.ultraHours += ultraH * secPerHourNormal / ultra / 3600.0;
    e.cardHours += cardS / 3600.0;
  }
  e.cardHours += double(life.ageMilestones + life.eventMilestones) * pace.milestoneSeconds / 3600.0;
  e.playedDays = double(totalDays);
  e.realHours = e.normalHours + e.fastHours + e.ultraHours + e.cardHours;
  return e;
}

double DayPace::clockSeconds() const {
  double t = 0.0;
  for (double h : hourSeconds) t += h;
  return t;
}

double DayPace::secondsAt(double playedHour) const {
  if (!(playedHour > 0.0)) return 0.0;
  if (playedHour >= 24.0) return clockSeconds();
  double t = 0.0;
  const int whole = int(playedHour);
  for (int h = 0; h < whole; ++h) t += hourSeconds[h];
  return t + hourSeconds[whole] * (playedHour - double(whole));
}

DayPace dayPace(const GameplayConfig& cfg, const PacingConfig& pace, double secPerNormalHour, Stage st,
                const Obligation& ob, PlayStyle style) {
  DayPace d;
  const SeasonClock clock(cfg.clock);
  const double skipShare = style == PlayStyle::Skipper ? 0.4 : 0.0;
  const double normal = secPerNormalHour, fast = secPerNormalHour / pace.fastMultiplier,
               ultra = secPerNormalHour / pace.ultraMultiplier;
  for (int h = 0; h < 24; ++h) {
    double clockHour = cfg.clock.dawnHour + double(h) + 0.5;
    if (clockHour >= 24.0) clockHour -= 24.0;
    if (st == Stage::Infant && pace.infancyFast) d.hourSeconds[h] = fast;
    else if (clock.isNight(st, cfg.clock.dawnHour + double(h) + 0.5) || ob.covers(clockHour)) d.hourSeconds[h] = ultra;
    else d.hourSeconds[h] = normal * (1.0 - skipShare) + ultra * skipShare;
  }
  return d;
}

double calibrateNormalScale(const GameplayConfig& cfg, const LifeModel& life, double realSecondsPerSimDay,
                            double lifeYears, double presetHours) {
  GameplayConfig c = cfg;
  c.pacing.normalScale = 1.0;
  c.pacing.brief.normalScale = 1.0;
  c.pacing.normalDay.minMinutes = 0.0;
  const LifeEstimate e = estimateLife(c, life, realSecondsPerSimDay, lifeYears, PlayStyle::LeanBack);
  const double clockHours = e.realHours - e.cardHours; // cards don't scale with the clock
  if (clockHours <= 0) return 1.0;
  const double target = presetHours - e.cardHours;
  return target > 0 ? target / clockHours : 1.0;
}

} // namespace ihg
