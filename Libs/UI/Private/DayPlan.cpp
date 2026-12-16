// "Your day" (UI-09): plan queue, activities, Autopilot and habits.
#include "ItsHistoryUI/DayPlan.h"

#include "ItsHistoryUI/ContentSafety.h"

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
  if (!where.empty()) out += out.empty() ? where : ", " + where;
  return out;
}

}  // namespace

std::string durationWords(double hours) {
  const int h = halfHours(hours);
  if (h <= 0) return "";
  if (h == 1) return "half an hour";
  const int whole = h / 2;
  const bool half = (h % 2) != 0;
  if (whole == 1 && !half) return "1 hour";
  if (whole == 1 && half) return "1 and a half hours";
  return std::to_string(whole) + (half ? " and a half hours" : " hours");
}

std::string placeWords(const std::string& place) {
  if (place == "home") return "at home";
  if (place == "school") return "at school";
  if (place == "work") return "at work";
  if (place == "diner") return "at the diner";
  if (place == "park") return "in the park";
  if (place == "cemetery") return "at the cemetery";
  if (place == "anywhere") return "anywhere";
  return "";
}

std::string dareTierWords(GplDareTier tier) {
  switch (tier) {
    case GplDareTier::Deadly: return "A real risk";
    case GplDareTier::Reckless: return "A reckless dare";
    case GplDareTier::Thrill: break;
  }
  return "A dare";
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
  p.title = "Your day";
  p.queueHeading = "Next up";
  p.queueEmpty = autopilot ? "Nothing planned. Autopilot will look after your needs."
                           : "Nothing planned. Add something below, or turn on Autopilot.";
  for (const DayActivityInput& a : queue) {
    DayRowVM r;
    r.id = a.id;
    r.label = safeText(a.label);
    r.hint = dayRowHint(a);
    if (a.fromAutopilot) r.tag = "Autopilot";
    p.queue.push_back(r);
  }
  p.addHeading = "Add to your day";
  for (const DayActivityInput& a : activities) {
    DayRowVM r;
    r.id = a.id;
    r.label = safeText(a.label);
    r.hint = dayRowHint(a);
    p.activities.push_back(r);
  }
  p.autopilotLabel = "Autopilot";
  p.autopilotHint = autopilot ? "On: you eat, sleep and wash when you need to. Your plans come first."
                              : "Off: only what you plan happens.";
  p.autopilot = autopilot;
  p.habitsHeading = "Habits";
  p.habitsHint = "Habits change your health a little every season.";
  for (const DayHabitInput& h : habits) {
    DayRowVM r;
    r.id = h.id;
    r.label = safeText(h.label);
    r.on = h.on;
    r.good = h.healthPerSeason > 0;
    if (h.healthPerSeason > 0) r.hint = "Healthier over the years";
    else if (h.healthPerSeason < 0) r.hint = "Hard on your health over the years";
    else r.hint = "No effect on your health";
    r.tag = h.on ? "On" : "Off";
    r.enabled = h.allowed;
    if (!h.allowed) r.reason = "Not old enough yet.";
    p.habits.push_back(r);
  }
  p.daresHeading = "Dares";
  p.daresHint = "A dare opens a card first. Risky ones show the odds, and the town decides, not you.";
  for (const DayDareInput& d : dares) {
    DayRowVM r;
    r.id = d.id;
    r.label = safeText(d.label);
    std::string hint = dareTierWords(d.tier);
    const std::string where = placeWords(d.place);
    if (!where.empty()) hint += ", " + where;
    r.hint = hint;
    r.enabled = d.available && d.cooldownSeasonsLeft <= 0;
    if (!d.available) r.reason = safeText(d.reason.empty() ? std::string("Not now.") : d.reason);
    else if (d.cooldownSeasonsLeft > 0)
      r.reason = d.cooldownSeasonsLeft == 1 ? std::string("Not again until next season.")
                                            : "Not again for " + std::to_string(d.cooldownSeasonsLeft) + " seasons.";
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
