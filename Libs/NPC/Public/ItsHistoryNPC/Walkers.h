// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
// Who is out walking or cycling right now, and where, on or off screen. For the
// Vehicles studio: cars yield to these (ihveh::Traffic::setObstacles takes the
// same metres, pos = {x, y}); a driver is listed only while walking to the car
// (before Journey::boardMinute, mode Walk), never once inside it.
//
// Positions follow the walk the town director gives an on-screen person: the
// same ends (a pavement spot near the place they leave, the door they go in at
// or a pavement spot near where they stop outside, a landmark's spot), the same
// street route (Streets.h walkRoute) and the same progress along it
// (Behaviour.h Whereabouts::travelAlpha). Cyclists ride the walking route (the
// game has no cycle lanes). Plain arithmetic only (sqrt, no trig).
#pragma once

#include "ItsHistoryNPC/Journeys.h"
#include "ItsHistoryNPC/Streets.h"
#include "ItsHistoryNPC/Tuning.h"
#include "ItsHistoryNPC/Types.h"

#include <cstdint>
#include <vector>

namespace ihnpc {

struct Walker {
  Id person = kNone;
  double x = 0, y = 0, z = 0;        // metres, the frame of Town places and the street graph
  double headingX = 1, headingY = 0; // unit vector the way they're going (2D)
  TravelMode mode = TravelMode::Walk; // Walk or Bike
  // Off the pavement: inside a carriageway (within halfWidth of a street's
  // centre line that isn't pedestrianOnly), i.e. crossing. Always false
  // without a street graph.
  bool onRoad = false;
  double alpha = 0;                  // progress along the walk, 0..1 (travelAlpha)
  size_t journey = 0;                // index into the journeys passed in
};

// The two ends of a journey's walk, as the game's town director places them
// (IHTownDirector UpdatePeople / PlaceSpot / StreetPointNear):
//  - from: a landmark's spot; else a pavement spot near the place's door (near
//    the home's door for kNone), shifted along the street by the director's
//    per-person-and-day jitter (3.5 m at a place, 5 m near home);
//  - to: the door, when they go in at the end of the walk; else as `from`.
// z is the door's (or landmark's) height. Without a pavement nearby the
// director falls back to its own grid; here the end is the door itself.
// alight: the getting-out walk of a Drive journey (NPC-16, from alightMinute
// to arriveMinute): from = a kerb spot by the destination (where the car
// stops), to = the destination's own outdoor spot.
// False when a place can't be found (not in town.places, or no home).
bool walkerEnds(const TownDay& day, const Town& town, const StreetGraph& g, const Tuning& t, const Journey& j,
                Pt& from, Pt& to, bool alight = false);

// Routes per journey, kept between calls by the caller (one per town/day).
// Rebuilt by itself when the journeys or the day change; call clear() when the
// street graph or place positions change without a new plan (a data reload).
struct WalkerCache {
  uint64_t key = 0;                 // fingerprint of the day and journeys the routes are for
  std::vector<uint8_t> state;       // per journey walk (2 x journey + getting out): 0 not built, 1 built, 2 no route (skip)
  std::vector<std::vector<Pt>> routes;
  void clear() { key = 0; state.clear(); routes.clear(); }
};

// Everyone walking or cycling (not inside a car) at plan minute `minute`: every
// journey with departMinute <= minute < arriveMinute (journeys() leaves out
// players and infants; infants in arms ride with their carer). Sorted by
// person. Deterministic. Empty when nobody is out (the small hours).
// Cost without a cache: one walkRoute per walker; with one, a route is built
// once per journey and each call is a scan of the journeys plus a point test
// against the street graph per walker.
std::vector<Walker> walkersAt(const TownDay& day, const Town& town, const StreetGraph& g, const Tuning& t,
                              const std::vector<Journey>& journeys, int minute, WalkerCache* cache = nullptr);

} // namespace ihnpc
