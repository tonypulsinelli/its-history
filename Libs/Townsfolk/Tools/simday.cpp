// IT'S HISTORY (a game by Apoth/TP) - plan a day for a real simulated town.
//   ihtf_simday [--seed S] [--years Y] [--people N] [--at HH:MM]
// Runs the sim core (no player) for Y years, converts the town with
// Adapters/FromSim.h, plans the visual day and prints what the street looks like.
// Build with -DIHTF_WITH_SIM=ON.
#include "FromSim.h"
#include "ItsHistory/Simulation.h"
#include "ItsHistoryTownsfolk/Behaviour.h"
#include "ItsHistoryTownsfolk/Planner.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

using namespace ihtf;

int main(int argc, char** argv) {
  uint64_t seed = 1;
  int years = 30, show = 6;
  std::string at = "17:30";
  for (int i = 1; i + 1 < argc; i += 2) {
    std::string a = argv[i];
    if (a == "--seed") seed = std::strtoull(argv[i + 1], nullptr, 10);
    else if (a == "--years") years = std::atoi(argv[i + 1]);
    else if (a == "--people") show = std::atoi(argv[i + 1]);
    else if (a == "--at") at = argv[i + 1];
  }
  const int visualDaySimDays = 91; // UIHSettings::VisualDaySimDays default

  ih::SimConfig cfg;
  ih::Simulation sim(cfg, seed);
  sim.generateTown();
  sim.stepYears(years);
  const ih::World& w = sim.world();
  Tuning tuning = Tuning::defaults();
  fromsim::syncTuning(tuning, w);

  // Landmarks the level would add, near the middle of town.
  std::vector<Place> landmarks;
  const char* names[] = {"St. Agnes", "Riverside Park", "Tavern"};
  for (int k = 0; k < 3; ++k) {
    Place p;
    p.id = fromsim::kLandmarkIdBase + k;
    p.name = names[k];
    p.role = tuning.roleForName(names[k], Role::Park);
    landmarks.push_back(p);
  }
  Calendar cal;
  cal.dayIndex = w.today / visualDaySimDays;
  cal.weekday = cal.dayIndex % 7;
  cal.season = fromsim::seasonOfWeek((w.today / ih::kDaysPerWeek) % ih::kWeeksPerYear);
  Town town = fromsim::town(w, tuning, cal, landmarks, w.today - visualDaySimDays, w.today + 1);
  // Lay lots out like the slice's director: two rows, 30 m apart; civic buildings at the ends.
  for (Place& p : town.places) {
    if (p.id >= fromsim::kLandmarkIdBase) { p.x = 200.0 + 60.0 * double(p.id - fromsim::kLandmarkIdBase); p.y = 70.0; continue; }
    p.x = double(p.id / 2) * 22.0;
    p.y = (p.id % 2) ? 30.0 : -30.0;
  }

  TownDay day = planDay(town, tuning);
  std::string bad = validate(day);
  std::printf("Seed %llu, %s (sim day %d), visual day %d, weekday %d, %s: %zu people, %zu places, %zu events, %zu gatherings%s\n",
              (unsigned long long)seed, w.yearLabel().c_str(), w.today, cal.dayIndex, cal.weekday, toString(cal.season),
              town.people.size(), town.places.size(), town.events.size(), day.gatherings.size(),
              bad.empty() ? "" : (" INVALID: " + bad).c_str());
  for (const TownEvent& e : town.events) {
    int n = 0;
    for (const Gathering& g : day.gatherings)
      if (g.place == e.place && g.start == e.startMin) n = int(g.members.size());
    std::printf("  %s of %s: %d come\n", toString(e.kind), e.subject != kNone ? w.nameOf(e.subject).c_str() : w.nameOf(e.principals[0]).c_str(), n);
  }
  // Funerals are for the dead, and the widowed lead them.
  int wrong = 0;
  for (const TownEvent& e : town.events) {
    if (e.kind != EventKind::Funeral) continue;
    if (w.person(e.subject).deathDay == ih::kNone) { ++wrong; std::printf("  BUG: funeral for the living %s\n", w.nameOf(e.subject).c_str()); }
  }
  if (wrong) bad = "funeral for someone alive";
  int grieving = 0;
  for (const DayPlan& p : day.plans) grieving += p.mood == Mood::Grieving ? 1 : 0;
  std::printf("  grieving today: %d\n", grieving);

  for (const char* t : {"07:45", "10:00", "12:30", "17:30", "21:00", "02:00", at.c_str()}) {
    int hh = 0, mm = 0;
    std::sscanf(t, "%d:%d", &hh, &mm);
    int minute = tuning.planMinute(double(hh) + double(mm) / 60.0);
    std::map<std::string, int> all;
    int out = 0;
    for (const Person& p : town.people) {
      Whereabouts wh = whereabouts(day, town, tuning, p.id, minute);
      all[toString(wh.act)]++;
      out += wh.outdoors ? 1 : 0;
    }
    std::printf("  %s  outdoors %3d |", t, out);
    for (const auto& a : all) std::printf(" %s %d", a.first.c_str(), a.second);
    std::printf("\n");
  }
  int shown = 0;
  for (const DayPlan& d : day.plans) {
    if (shown >= show) break;
    const Person* pp = &town.people[0];
    for (const Person& q : town.people) if (q.id == d.person) pp = &q;
    const Person& p = *pp;
    if (p.stage == Stage::Infant || d.person % 7 != 0) continue;
    ++shown;
    std::printf("\n%s (%s, %.0f), mood %s\n", w.nameOf(p.id).c_str(), toString(p.stage), p.age, toString(d.mood));
    for (const Block& b : d.blocks) {
      if (b.act == Activity::Travel) continue;
      auto name = [&](Id id) -> std::string {
        if (id == kNone) return "the street";
        for (const Place& q : town.places) if (q.id == id) return q.role == Role::Home ? (q.name.empty() ? "a house" : q.name) : q.name;
        return "?";
      };
      int s = (b.start + 300) % 1440, e = (b.end + 300) % 1440;
      std::printf("  %02d:%02d-%02d:%02d %-9s %s%s\n", s / 60, s % 60, e / 60, e % 60, toString(b.act), name(b.place).c_str(),
                  b.with != kNone ? (" with " + w.nameOf(b.with)).c_str() : "");
    }
  }
  std::printf("\nTownDay hash %016llx\n", (unsigned long long)hashTownDay(day));
  return bad.empty() ? 0 : 1;
}
