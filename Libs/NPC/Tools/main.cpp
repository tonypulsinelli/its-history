// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library tool.
//   ihnpc_tool --dump-config [file]   write the default tuning (Data/NPC/townsfolk.json)
//   ihnpc_tool [--households N] [--seed S] [--day D] [--weekday W] [--season spring|summer|autumn|winter]
//             [--rain R] [--snow S] [--funeral] [--wedding] [--tuning file] [--people N] [--at HH:MM]
// prints a planned day for a made-up town, a street snapshot, and the day's hash.
#include "ItsHistoryNPC/Behaviour.h"
#include "ItsHistoryNPC/Planner.h"
#include "ItsHistoryNPC/Tuning.h"
#include "SyntheticTown.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

using namespace ihnpc;

namespace {

std::string clock(const Tuning& t, int planMinute) {
  int m = (planMinute + int(t.dayStartHour * 60.0 + 0.5)) % kMinutesPerDay;
  char buf[8];
  std::snprintf(buf, sizeof buf, "%02d:%02d", m / 60, m % 60);
  return buf;
}

std::string placeName(const Town& town, Id id) {
  if (id == kNone) return "the street";
  for (const Place& p : town.places) if (p.id == id) return p.name;
  return "#" + std::to_string(id);
}

bool readFile(const std::string& path, std::string& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

} // namespace

int main(int argc, char** argv) {
  int households = 30, day = 3, weekday = -1, people = 12;
  uint64_t seed = 1;
  Season season = Season::Summer;
  double rain = 0.0, snow = 0.0;
  bool funeral = false, wedding = false;
  std::string tuningPath, at = "17:30";
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--dump-config") {
      std::string path = i + 1 < argc ? argv[i + 1] : "";
      std::string json = toJson(Tuning::defaults());
      if (path.empty()) { std::fputs(json.c_str(), stdout); return 0; }
      std::ofstream f(path, std::ios::binary);
      f << json;
      std::printf("wrote %s\n", path.c_str());
      return f ? 0 : 1;
    }
    if (a == "--households") households = std::atoi(next().c_str());
    else if (a == "--seed") seed = std::strtoull(next().c_str(), nullptr, 10);
    else if (a == "--day") day = std::atoi(next().c_str());
    else if (a == "--weekday") weekday = std::atoi(next().c_str());
    else if (a == "--people") people = std::atoi(next().c_str());
    else if (a == "--rain") rain = std::atof(next().c_str());
    else if (a == "--snow") snow = std::atof(next().c_str());
    else if (a == "--funeral") funeral = true;
    else if (a == "--wedding") wedding = true;
    else if (a == "--tuning") tuningPath = next();
    else if (a == "--at") at = next();
    else if (a == "--season") {
      std::string s = next();
      season = s == "spring" ? Season::Spring : s == "autumn" ? Season::Autumn : s == "winter" ? Season::Winter : Season::Summer;
    } else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
  }

  Tuning tuning = Tuning::defaults();
  if (!tuningPath.empty()) {
    std::string text, err;
    if (!readFile(tuningPath, text) || !fromJson(text, tuning, err)) {
      std::fprintf(stderr, "can't load %s: %s\n", tuningPath.c_str(), err.c_str());
      return 1;
    }
  }

  Town town = synth::makeTown(households, seed, tuning);
  town.cal.dayIndex = day;
  town.cal.weekday = weekday >= 0 ? weekday : day % 7;
  town.cal.season = season;
  town.cal.weather.rain = rain;
  town.cal.weather.snow = snow;
  Id cemetery = kNone, church = kNone;
  for (const Place& p : town.places) {
    if (p.role == Role::Cemetery) cemetery = p.id;
    if (p.role == Role::Church) church = p.id;
  }
  if ((funeral && town.people.empty()) || (wedding && town.people.size() < 4)) {
    std::fprintf(stderr, "--funeral needs at least 1 person and --wedding at least 4 (got %zu)\n", town.people.size());
    return 2;
  }
  if (funeral) {
    // The town buries person 0's partner's friend: say, a well-known elder.
    TownEvent e;
    e.kind = EventKind::Funeral; e.place = cemetery; e.startMin = tuning.planMinute(10.0); e.durationMin = 75;
    e.subject = town.people[0].id;
    for (const Tie& t : town.people[0].ties) if (t.kin) e.principals.push_back(t.other);
    e.significance = 0.8;
    town.events.push_back(e);
    for (Person& p : town.people) {
      for (const Tie& t : p.ties) if (t.other == e.subject && (t.kin || t.affinity > 0.5)) { p.grief = t.kin ? 0.8 : 0.4; p.grievingFor = e.subject; }
    }
  }
  if (wedding) {
    TownEvent e;
    e.kind = EventKind::Wedding; e.place = church; e.startMin = tuning.planMinute(14.0); e.durationMin = 150;
    e.principals = {town.people[2].id, town.people[3].id};
    e.significance = 0.6;
    town.events.push_back(e);
  }

  TownDay plan = planDay(town, tuning);
  std::string bad = validate(plan);
  static const char* seasons[] = {"spring", "summer", "autumn", "winter"};
  std::printf("Townsfolk day %d (weekday %d, %s, rain %.2f, snow %.2f): %zu people, %zu gatherings%s\n\n", day,
              town.cal.weekday, seasons[int(season)], rain, snow, town.people.size(), plan.gatherings.size(),
              bad.empty() ? "" : (" INVALID: " + bad).c_str());

  for (int k = 0; k < people && k < int(plan.plans.size()); ++k) {
    const DayPlan& d = plan.plans[size_t(k)];
    const Person& p = town.people[size_t(d.person)];
    std::printf("#%d %s, %.0f, %s, mood %s\n", p.id, toString(p.stage), p.age, p.work == kNone ? "no job" : placeName(town, p.work).c_str(), toString(d.mood));
    for (const Block& b : d.blocks) {
      std::string where = b.act == Activity::Travel ? placeName(town, b.from) + " -> " + placeName(town, b.place) : placeName(town, b.place);
      std::string with = b.with != kNone ? " with #" + std::to_string(b.with) : "";
      std::string g = b.gathering >= 0 ? " [group of " + std::to_string(plan.gatherings[size_t(b.gathering)].members.size()) + "]" : "";
      std::printf("  %s-%s  %-9s %s%s%s\n", clock(tuning, b.start).c_str(), clock(tuning, b.end).c_str(), toString(b.act),
                  where.c_str(), with.c_str(), g.c_str());
    }
  }

  // Street snapshot: who you'd see outdoors.
  int hh = 0, mm = 0;
  std::sscanf(at.c_str(), "%d:%d", &hh, &mm);
  int minute = tuning.planMinute(double(hh) + double(mm) / 60.0);
  std::map<std::string, int> acts, all;
  int outdoors = 0;
  for (const Person& p : town.people) {
    Whereabouts w = whereabouts(plan, town, tuning, p.id, minute);
    all[toString(w.act)]++;
    if (!w.outdoors) continue;
    ++outdoors;
    acts[std::string(toString(w.act)) + " (" + w.anim + ")"]++;
  }
  std::printf("\nOutdoors at %s: %d of %zu\n", at.c_str(), outdoors, town.people.size());
  for (const auto& a : acts) std::printf("  %3d  %s\n", a.second, a.first.c_str());
  std::printf("Everyone at %s:", at.c_str());
  for (const auto& a : all) std::printf(" %s %d", a.first.c_str(), a.second);
  std::printf("\n");
  std::printf("\nTownDay hash %016llx\n", (unsigned long long)hashTownDay(plan));
  return bad.empty() ? 0 : 1;
}
