// Tests for "Your day" (Libs/UI DayPlan.cpp, card UI-09).
#include "ItsHistoryUI/ContentSafety.h"
#include "ItsHistoryUI/DayPlan.h"
#include "TestFramework.h"

using namespace ih::ui;

TEST_CASE(ui_day_duration_and_place_words) {
  CHECK(durationWords(0.5) == "half an hour");
  CHECK(durationWords(1) == "1 hour");
  CHECK(durationWords(1.5) == "1 and a half hours");
  CHECK(durationWords(8) == "8 hours");
  CHECK(durationWords(2.5) == "2 and a half hours");
  CHECK(durationWords(0) == "");
  CHECK(placeWords("diner") == "at the diner");
  CHECK(placeWords("anywhere") == "anywhere");
  CHECK(placeWords("moon") == "");
}

TEST_CASE(ui_day_plan_rows) {
  const std::vector<DayActivityInput> queue = {{"eat_out", "Eat at the diner", 1, "diner", false},
                                               {"sleep", "Sleep", 8, "home", true}};
  const std::vector<DayActivityInput> acts = {{"nap", "Nap", 1, "home", false}, {"chat", "Chat", 1, "anywhere", false}};
  const std::vector<DayHabitInput> habits = {{"exercise", "Exercise", true, true, 2},
                                             {"smoking", "Smoke", false, false, -1}};
  const DayPlanVM p = buildDayPlan(queue, acts, true, habits);
  CHECK(p.title == "Your day");
  CHECK(p.queue.size() == 2);
  CHECK(p.queue[0].hint == "1 hour, at the diner");
  CHECK(p.queue[0].tag.empty());
  CHECK(p.queue[1].tag == "Autopilot");
  CHECK(p.activities.size() == 2 && p.activities[1].hint == "1 hour, anywhere");
  CHECK(p.autopilot && p.autopilotHint.find("On:") == 0);
  CHECK(p.habits.size() == 2);
  CHECK(p.habits[0].on && p.habits[0].good && p.habits[0].tag == "On" && p.habits[0].enabled);
  CHECK(!p.habits[1].enabled && p.habits[1].reason == "Not old enough yet." && !p.habits[1].good);
  CHECK(p.habits[1].hint == "Hard on your health over the years");
  CHECK(buildDayPlan({}, acts, false, habits).queueEmpty.find("turn on Autopilot") != std::string::npos);
}

TEST_CASE(ui_day_plan_strings_are_clean) {
  const DayPlanVM p = buildDayPlan({{"x", "Eat", 0.5, "home", false}}, {{"y", "Night out", 2, "diner", false}}, false,
                                   {{"heavy_drinking", "Drink heavily", true, true, -1}});
  for (const std::string& s : dayPlanStrings(p)) {
    CHECK_MSG(!containsIntimateWording(s), s);
    CHECK_MSG(s.find("die") == std::string::npos && s.find("death") == std::string::npos, s);
  }
}

TEST_CASE(ui_day_plan_dares) {
  std::vector<DayDareInput> dares(3);
  dares[0].id = "cart";
  dares[0].label = "Ride the cart down Church Lane";
  dares[0].place = "park";
  dares[1].id = "falls";
  dares[1].label = "Jump at the Falls";
  dares[1].tier = GplDareTier::Deadly;
  dares[1].place = "the_falls";
  dares[1].cooldownSeasonsLeft = 2;
  dares[2].id = "girders";
  dares[2].label = "Walk the bridge girders";
  dares[2].tier = GplDareTier::Reckless;
  dares[2].available = false;
  dares[2].reason = "You're too young.";
  const DayPlanVM p = buildDayPlan({}, {}, false, {}, dares);
  CHECK(p.daresHeading == "Dares" && p.dares.size() == 3);
  CHECK(p.dares[0].enabled && p.dares[0].hint == "A dare, in the park" && p.dares[0].reason.empty());
  CHECK(!p.dares[1].enabled && p.dares[1].hint == "A real risk" && p.dares[1].reason == "Not again for 2 seasons.");
  CHECK(!p.dares[2].enabled && p.dares[2].hint == "A reckless dare" && p.dares[2].reason == "You're too young.");
  // The old overload has no dares; every string stays clean.
  CHECK(buildDayPlan({}, {}, false, {}).dares.empty());
  for (const std::string& s : dayPlanStrings(p)) {
    CHECK_MSG(!containsIntimateWording(s), s);
    CHECK_MSG(s.find("die") == std::string::npos && s.find("death") == std::string::npos, s);
  }
}
