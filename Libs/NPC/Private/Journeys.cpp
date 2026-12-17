// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
#include "ItsHistoryNPC/Journeys.h"

#include "Hash.h"
#include "ItsHistoryNPC/Behaviour.h"
#include "ItsHistoryNPC/TownLayout.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace ihnpc {

using namespace detail;

const char* toString(TravelMode m) {
  static const char* names[] = {"Walk", "Bike", "Drive"};
  return size_t(m) < size_t(TravelMode::Count) ? names[size_t(m)] : "?";
}

std::vector<Journey> journeys(const TownDay& day, const Town& town, const Tuning& t) {
  std::map<Id, const Person*> people;
  for (const Person& p : town.people) people.emplace(p.id, &p);
  std::map<Id, const Place*> places;
  for (const Place& p : town.places) places.emplace(p.id, &p);
  auto metresBetween = [&](Id a, Id b) {
    auto ia = places.find(a), ib = places.find(b);
    if (a == kNone || b == kNone || ia == places.end() || ib == places.end()) return 0.0;
    const double dx = ia->second->x - ib->second->x, dy = ia->second->y - ib->second->y;
    return std::sqrt(dx * dx + dy * dy) * t.detour;
  };

  std::vector<Journey> out;
  for (const DayPlan& plan : day.plans) {
    auto pi = people.find(plan.person);
    if (pi == people.end()) continue;
    const Person& p = *pi->second;
    if (p.player || p.stage == Stage::Infant) continue;
    for (size_t k = 0; k < plan.blocks.size(); ++k) {
      const Block& b = plan.blocks[k];
      if (b.act != Activity::Travel) continue;
      Journey j;
      j.person = p.id;
      j.from = b.from;
      j.to = b.place;
      if (places.count(j.from)) j.fromName = places[j.from]->name;
      if (places.count(j.to)) j.toName = places[j.to]->name;
      j.departMinute = b.start;
      j.arriveMinute = b.end;
      double h = double(b.start) / 60.0 + t.dayStartHour;
      while (h >= 24.0) h -= 24.0;
      while (h < 0.0) h += 24.0;
      j.departHour = h;
      j.purpose = k + 1 < plan.blocks.size() ? plan.blocks[k + 1].act : Activity::AtHome;
      j.metres = metresBetween(j.from, j.to);
      out.push_back(j);
    }
  }
  std::stable_sort(out.begin(), out.end(), [](const Journey& a, const Journey& b) {
    return a.departMinute != b.departMinute ? a.departMinute < b.departMinute : a.person < b.person;
  });

  // One car per household: the first adult (by departure) who needs a long trip
  // takes it and keeps it for the day. Older children and teens may cycle long
  // trips; everyone else walks.
  std::map<Id, Id> driverOf; // home -> person
  for (Journey& j : out) {
    const Person& p = *people[j.person];
    const bool canDrive = (p.stage == Stage::Adult || p.stage == Stage::Elder) && p.age >= t.journeys.minDriverAge &&
                          p.age <= t.journeys.maxDriverAge && p.home != kNone;
    if (canDrive && j.metres >= t.journeys.driveOverMetres) {
      auto it = driverOf.find(p.home);
      if (it == driverOf.end()) it = driverOf.emplace(p.home, p.id).first;
      if (it->second == p.id) { j.mode = TravelMode::Drive; continue; }
    }
    if (canDrive && driverOf.count(p.home) && driverOf[p.home] == p.id && j.metres > 0.0) {
      j.mode = TravelMode::Drive; // the driver's other trips: the car is with them
      continue;
    }
    if ((p.stage == Stage::Teen || p.stage == Stage::Child) && p.age >= t.journeys.minBikeAge &&
        j.metres >= t.journeys.bikeOverMetres) {
      Roll r(p.seed, uint64_t(uint32_t(day.dayIndex)), kSaltJourney);
      if (r.next() < t.journeys.bikeShare) j.mode = TravelMode::Bike;
    }
  }
  // When boarding: a driver who was outdoors just before (seen on screen) walks
  // a little first, so they don't vanish; from indoors they're in the car at once.
  const int board = t.journeys.boardMinutes > 0.0 ? int(t.journeys.boardMinutes + 0.5) : 0;
  for (Journey& j : out) {
    j.boardMinute = j.departMinute;
    if (j.mode == TravelMode::Drive) {
      j.carAt = j.from != kNone ? j.from : people[j.person]->home;
      if (places.count(j.carAt)) j.carAtName = places[j.carAt]->name;
    }
    // Not from a landmark: there's no door to go in at (or lot to park on), so
    // they'd only stand and vanish later; the car simply leaves from there.
    if (j.mode == TravelMode::Drive && board > 0 && j.departMinute > 0 && j.carAt < kLandmarkIdBase &&
        whereabouts(day, town, t, j.person, j.departMinute - 1).outdoors)
      j.boardMinute = j.departMinute + std::min(board, (j.arriveMinute - j.departMinute) / 2); // the car gets half the trip at least
    if (j.boardMinute < j.departMinute) j.boardMinute = j.departMinute;
    // Getting out: arriving somewhere they'll be seen outdoors (not a landmark,
    // which has no kerb of its own), they walk the last bit from the car, which
    // keeps at least half of what's left of the trip.
    j.alightMinute = j.arriveMinute;
    if (j.mode == TravelMode::Drive && board > 0 && j.to != kNone && j.to < kLandmarkIdBase &&
        j.arriveMinute < kMinutesPerDay && whereabouts(day, town, t, j.person, j.arriveMinute).outdoors)
      j.alightMinute = j.arriveMinute - std::min(board, (j.arriveMinute - j.boardMinute) / 2);
    if (j.alightMinute < j.boardMinute) j.alightMinute = j.boardMinute;
    auto clockOf = [&](int m) {
      double h = double(m) / 60.0 + t.dayStartHour;
      while (h >= 24.0) h -= 24.0;
      while (h < 0.0) h += 24.0;
      return h;
    };
    j.boardHour = clockOf(j.boardMinute);
    j.alightHour = clockOf(j.alightMinute);
  }
  return out;
}

JourneyIndex indexJourneys(const std::vector<Journey>& js) {
  JourneyIndex out;
  for (size_t k = 0; k < js.size(); ++k) out.byPerson[js[k].person].push_back(k);
  return out;
}

const Journey* journeyAt(const std::vector<Journey>& js, const JourneyIndex& index, Id person, int minute) {
  const auto it = index.byPerson.find(person);
  if (it == index.byPerson.end()) return nullptr;
  for (size_t k : it->second) {
    if (k >= js.size()) continue;
    const Journey& j = js[k];
    if (j.departMinute <= minute && minute < j.arriveMinute) return &j;
  }
  return nullptr;
}

} // namespace ihnpc
