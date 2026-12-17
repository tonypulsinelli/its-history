// "Your day" (UI-09): plan queue, activities, Autopilot and habits.
#include "ItsHistoryUI/DayPlan.h"

#include "ItsHistoryUI/ContentSafety.h"
#include "ItsHistoryUI/UIText.h"

namespace ih {
namespace ui {

namespace {

// Rounds to the nearest half hour without libm.
int halfHours(double hours) {
  if (!(hours > 0)) return 0;
  if (hours > 1e6) hours = 1e6; // keeps the cast in range (QA fuzz)
  return int(hours * 2.0 + 0.5);
}

std::string dayRowHint(const DayActivityInput& a) {
  std::string out = durationWords(a.hours);
  const std::string where = placeWords(a.place);
  if (where.empty()) return out;
  if (out.empty()) return where;
  return tr("ui.day.hint_pair", {{"first", out}, {"second", where}});
}

}  // namespace

std::string durationWords(double hours) {
  const int h = halfHours(hours);
  if (h <= 0) return "";
  if (h == 1) return tr("ui.day.duration_half");
  const int whole = h / 2;
  const bool half = (h % 2) != 0;
  return tr(half ? "ui.day.duration_hours_half" : "ui.day.duration_hours", {{"hours", whole}});
}

std::string placeWords(const std::string& place) {
  if (place == "home") return tr("ui.day.place_home");
  if (place == "school") return tr("ui.day.place_school");
  if (place == "work") return tr("ui.day.place_work");
  if (place == "diner") return tr("ui.day.place_diner");
  if (place == "park") return tr("ui.day.place_park");
  if (place == "cemetery") return tr("ui.day.place_cemetery");
  if (place == "anywhere") return tr("ui.day.place_anywhere");
  return "";
}

std::string dareTierWords(GplDareTier tier) {
  switch (tier) {
    case GplDareTier::Deadly: return tr("ui.day.dare_tier_deadly");
    case GplDareTier::Reckless: return tr("ui.day.dare_tier_reckless");
    case GplDareTier::Thrill: break;
  }
  return tr("ui.day.dare_tier_thrill");
}

DayPlanVM buildDayPlan(const std::vector<DayActivityInput>& queue,
                       const std::vector<DayActivityInput>& activities, bool autopilot,
                       const std::vector<DayHabitInput>& habits) {
  return buildDayPlan(queue, activities, autopilot, habits, {});
}

DayPlanVM buildDayPlan(const std::vector<DayActivityInput>& queue,
                       const std::vector<DayActivityInput>& activities, bool autopilot,
                       const std::vector<DayHabitInput>& habits, const std::vector<DayDareInput>& dares) {
  DayPlanVM p;
  p.title = tr("ui.day.title");
  p.queueHeading = tr("ui.day.queue_heading");
  p.queueEmpty = tr(autopilot ? "ui.day.queue_empty_autopilot" : "ui.day.queue_empty_manual");
  for (const DayActivityInput& a : queue) {
    DayRowVM r;
    r.id = a.id;
    r.label = safeText(a.label);
    r.hint = dayRowHint(a);
    if (a.fromAutopilot) r.tag = tr("ui.day.tag_autopilot");
    p.queue.push_back(r);
  }
  p.addHeading = tr("ui.day.add_heading");
  for (const DayActivityInput& a : activities) {
    DayRowVM r;
    r.id = a.id;
    r.label = safeText(a.label);
    r.hint = dayRowHint(a);
    p.activities.push_back(r);
  }
  p.autopilotLabel = tr("ui.day.autopilot_label");
  p.autopilotHint = tr(autopilot ? "ui.day.autopilot_hint_on" : "ui.day.autopilot_hint_off");
  p.autopilot = autopilot;
  p.habitsHeading = tr("ui.day.habits_heading");
  p.habitsHint = tr("ui.day.habits_hint");
  for (const DayHabitInput& h : habits) {
    DayRowVM r;
    r.id = h.id;
    r.label = safeText(h.label);
    r.on = h.on;
    r.good = h.healthPerSeason > 0;
    if (h.healthPerSeason > 0) r.hint = tr("ui.day.habit_good");
    else if (h.healthPerSeason < 0) r.hint = tr("ui.day.habit_bad");
    else r.hint = tr("ui.day.habit_neutral");
    r.tag = tr(h.on ? "ui.day.habit_on" : "ui.day.habit_off");
    r.enabled = h.allowed;
    if (!h.allowed) r.reason = tr("ui.day.habit_too_young");
    p.habits.push_back(r);
  }
  p.daresHeading = tr("ui.day.dares_heading");
  p.daresHint = tr("ui.day.dares_hint");
  for (const DayDareInput& d : dares) {
    DayRowVM r;
    r.id = d.id;
    r.label = safeText(d.label);
    std::string hint = dareTierWords(d.tier);
    const std::string where = placeWords(d.place);
    if (!where.empty()) hint = tr("ui.day.hint_pair", {{"first", hint}, {"second", where}});
    r.hint = hint;
    r.enabled = d.available && d.cooldownSeasonsLeft <= 0;
    if (!d.available) r.reason = safeText(d.reason.empty() ? tr("ui.day.dare_not_now") : d.reason);
    else if (d.cooldownSeasonsLeft > 0)
      r.reason = tr("ui.day.dare_cooldown", {{"seasons", d.cooldownSeasonsLeft}});
    p.dares.push_back(r);
  }
  return p;
}

std::vector<std::string> dayPlanStrings(const DayPlanVM& p) {
  std::vector<std::string> out = {p.title, p.queueHeading, p.queueEmpty, p.addHeading, p.autopilotLabel,
                                  p.autopilotHint, p.habitsHeading, p.habitsHint, p.daresHeading, p.daresHint};
  for (const std::vector<DayRowVM>* rows : {&p.queue, &p.activities, &p.habits, &p.dares}) {
    for (const DayRowVM& r : *rows) {
      out.push_back(r.label);
      out.push_back(r.hint);
      out.push_back(r.tag);
      out.push_back(r.reason);
    }
  }
  return out;
}

}  // namespace ui
}  // namespace ih
