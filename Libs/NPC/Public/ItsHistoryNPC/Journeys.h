// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
// The day's journeys between places, and how each is made (on foot, by bike,
// or driving the household car), from the planned Travel blocks. For the
// Vehicles studio: a Drive journey is a car trip with this person at the wheel
// (Libs/Vehicles ihveh::Trip with Trip::person = id + 1); for the game: a driver
// is in the car, not on the pavement, for that walk's time.
#pragma once

#include "ItsHistoryNPC/Tuning.h"
#include "ItsHistoryNPC/Types.h"

#include <map>
#include <string>
#include <vector>

namespace ihnpc {

enum class TravelMode : uint8_t { Walk, Bike, Drive, Count };
const char* toString(TravelMode m);

struct Journey {
  Id person = kNone;
  Id from = kNone, to = kNone;      // place ids (kNone = the street near home)
  std::string fromName, toName;     // Place::name (sim Building::name = lots.json address; landmark names)
  int departMinute = 0;             // plan minute the walk starts
  int arriveMinute = 0;             // plan minute it ends
  double departHour = 0.0;          // clock hour 0..24
  Activity purpose = Activity::AtHome; // what they do on arrival
  TravelMode mode = TravelMode::Walk;
  double metres = 0.0;              // straight line x detour (the planner's walk estimate)
  // Drive only: the plan minute the driver is in the car. Until then they walk
  // (seen setting off), when they were outdoors just before leaving; else it is
  // departMinute (they leave from indoors, straight into the car).
  // While boarding (departMinute <= minute < boardMinute) they walk back to
  // the car, parked at `carAt` (where they set out from; their home when that's
  // the street outside it), and go in there at boardMinute.
  int boardMinute = 0;
  double boardHour = 0.0;           // boardMinute as a clock hour 0..24
  // Drive, arriving somewhere they'll stay outdoors: from alightMinute they're
  // out of the car (it stops by the pavement there) and walk the last bit to
  // the spot; else alightMinute = arriveMinute (straight indoors).
  int alightMinute = 0;
  double alightHour = 0.0;          // alightMinute as a clock hour 0..24
  Id carAt = kNone;                 // Drive: where the car waits (place id)
  std::string carAtName;            // its Place::name (address) for Vehicles
};

// Every journey in the day (players and infants left out), sorted by
// departMinute then person. Deterministic: who drives is decided per household
// (one car each): its first adult to need a long trip keeps the car all day.
// Simplifications: the car goes wherever its driver goes after the claim
// (even from a place they walked to), and stays theirs all day. About a
// quarter of journeys are 0 m steps between a home and the street outside it
// (from or to = kNone): always Walk; Vehicles can skip them.
std::vector<Journey> journeys(const TownDay& day, const Town& town, const Tuning& t);

// True while `person` is inside the car on journey `j` at `minute`.
inline bool inCar(const Journey& j, int minute) {
  return j.mode == TravelMode::Drive && minute >= j.boardMinute && minute < j.alightMinute;
}

// True while a driver walks back to the car before getting in.
inline bool boarding(const Journey& j, int minute) {
  return j.mode == TravelMode::Drive && minute >= j.departMinute && minute < j.boardMinute;
}

// True while a driver, out of the car, walks the last bit to where they're going.
inline bool alighting(const Journey& j, int minute) {
  return j.mode == TravelMode::Drive && minute >= j.alightMinute && minute < j.arriveMinute;
}

// Each person's journeys (indices into the list journeys() returned), in order.
struct JourneyIndex {
  std::map<Id, std::vector<size_t>> byPerson;
};
JourneyIndex indexJourneys(const std::vector<Journey>& js);

// The journey `person` is on at plan minute `minute` (departMinute <= minute <
// arriveMinute), or nullptr. With it the game keeps drivers off the pavement:
// inCar() from boardMinute to alightMinute; boarding() before that (walking
// back to the car), alighting() after it (walking the last bit from the car).
const Journey* journeyAt(const std::vector<Journey>& js, const JourneyIndex& index, Id person, int minute);

} // namespace ihnpc
