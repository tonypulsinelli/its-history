#pragma once
// "Your day" (card UI-09): the plan queue, the activities the player can add,
// the Autopilot switch and the habits menu, on Gameplay's views
// (IHGameplayTypes.h: GetQueue, GetActivities, IsAutopilot, GetHabits).
//
// Engine-independent and sim-free, like GameplayCards: plain inputs mirror
// the Unreal views. Every string passes ContentSafety. Habits are lifestyle
// (Tony: smoking and drinking shorten a life only a little), never a way to
// choose a death, and the words never say otherwise.
#include <string>
#include <vector>

namespace ih {
namespace ui {

struct DayActivityInput {
  std::string id;
  std::string label;   // Gameplay's: "Eat at the diner"
  double hours = 0;    // how long it takes
  std::string place;   // home, school, work, diner, park, cemetery, anywhere
  bool fromAutopilot = false;  // queue only
};

struct DayHabitInput {
  std::string id;
  std::string label;   // Gameplay's: "Smoke"
  bool on = false;
  bool allowed = true; // old enough
  double healthPerSeason = 0;
};

struct DayRowVM {
  std::string id;
  std::string label;
  std::string hint;    // "1 hour, at the diner" / "Healthier: +2 a season"
  std::string tag;     // queue: "Autopilot"; habits: "On" / "Off"
  bool enabled = true;
  std::string reason;  // why not, when !enabled
  bool on = false;     // habits only
  bool good = false;   // habits: helps health (tint)
};

struct DayPlanVM {
  std::string title;            // "Your day"
  std::string queueHeading;     // "Next up"
  std::string queueEmpty;       // shown when nothing is queued
  std::vector<DayRowVM> queue;
  std::string addHeading;       // "Add to your day"
  std::vector<DayRowVM> activities;
  std::string autopilotLabel;   // "Autopilot"
  std::string autopilotHint;
  bool autopilot = false;
  std::string habitsHeading;    // "Habits"
  std::string habitsHint;
  std::vector<DayRowVM> habits;
};

// "half an hour", "1 hour", "1 and a half hours", "8 hours".
std::string durationWords(double hours);
// "at home", "at the diner", "anywhere"; empty for an unknown place.
std::string placeWords(const std::string& place);

DayPlanVM buildDayPlan(const std::vector<DayActivityInput>& queue,
                       const std::vector<DayActivityInput>& activities, bool autopilot,
                       const std::vector<DayHabitInput>& habits);

// Every string on the plan, for the content checks.
std::vector<std::string> dayPlanStrings(const DayPlanVM& p);

}  // namespace ui
}  // namespace ih
