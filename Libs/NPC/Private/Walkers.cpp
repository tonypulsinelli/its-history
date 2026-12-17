// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
#include "ItsHistoryNPC/Walkers.h"

#include "ItsHistoryNPC/Behaviour.h"
#include "ItsHistoryNPC/TownLayout.h"

#include "Hash.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>

namespace ihnpc {

namespace {

// The town director's hash and jitter (Game/Source/ItsHistory/Private/
// IHTownDirector.cpp: Hash2, Rand01, StreetPointNear, UpdatePeople's WSeed),
// copied bit for bit so an off-screen walker stands where the director would
// spawn them. Keep in step with the director. Single-precision on purpose:
// the director works in float; with -ffp-contract=off / fp:precise every
// compiler gets the same bits.
uint32_t directorHash2(uint32_t a, uint32_t b) {
  uint32_t h = a * 2654435761u ^ (b + 0x9E3779B9u + (a << 6) + (a >> 2));
  h ^= h >> 16;
  h *= 0x7feb352du;
  h ^= h >> 15;
  h *= 0x846ca68bu;
  h ^= h >> 16;
  return h;
}
// The director's StreetPointNear shift (cm in, metres out, as GetPavementNear divides).
double directorShiftMetres(uint32_t seed, float jitterCm) {
  const float r = float(directorHash2(seed, 11u) & 0xFFFFu) / 65535.f;
  const float shiftCm = (r - 0.5f) * 2.f * jitterCm;
  return double(shiftCm) / 100.0;
}
// PlaceSpot's jitters, the director's constants (not ours to tune).
const float kJitterNearHomeCm = 500.f;
const float kJitterAtPlaceCm = 350.f;

struct Lookup {
  std::map<Id, const Place*> places;
  std::map<Id, const Person*> people;
  const Place* hall = nullptr; // the director's fallback home
  explicit Lookup(const Town& town) {
    for (const Place& p : town.places) {
      places.emplace(p.id, &p);
      if (!hall && p.role == Role::TownHall && p.id < kLandmarkIdBase) hall = &p;
    }
    for (const Person& p : town.people) people.emplace(p.id, &p);
  }
  const Place* place(Id id) const {
    auto it = places.find(id);
    return it == places.end() ? nullptr : it->second;
  }
};

Pt at(const Place& p) {
  Pt q;
  q.x = p.x;
  q.y = p.y;
  q.z = p.z;
  return q;
}

// PlaceSpot for a walk's end (no gathering ring while travelling).
bool spotOf(const StreetGraph& g, const Tuning& t, const Lookup& L, const Person& who, Id place, bool door,
            uint32_t seed, Pt& out) {
  if (place >= kLandmarkIdBase) {
    const Place* p = L.place(place);
    if (!p) return false;
    out = at(*p);
    return true;
  }
  const Place* base = nullptr;
  float jitter = kJitterAtPlaceCm;
  if (place == kNone) {
    base = L.place(who.home);
    jitter = kJitterNearHomeCm;
  } else {
    base = L.place(place);
  }
  if (!base) base = L.hall; // the director's DoorOf falls back to the town hall's door
  if (!base) return false;
  const Pt d = at(*base);
  if (door && place != kNone) { out = d; return true; }
  if (!pavementNear(g, t, d, directorShiftMetres(seed, jitter), out)) { out = d; return true; }
  out.z = d.z; // GetPavementNear keeps the door's height
  return true;
}

bool endsOf(const TownDay& day, const Town& town, const StreetGraph& g, const Tuning& t, const Lookup& L, const Journey& j,
            bool alight, Pt& from, Pt& to) {
  auto pi = L.people.find(j.person);
  if (pi == L.people.end()) return false;
  const Person& who = *pi->second;
  // Goes in at the end of the walk (the director's bEntersPlace / bIndoorGoal)?
  bool enters;
  if (j.arriveMinute < kMinutesPerDay) {
    enters = !whereabouts(day, town, t, j.person, j.arriveMinute).outdoors;
  } else {
    enters = j.to != kNone && j.to < kLandmarkIdBase;
  }
  const uint32_t wseed = directorHash2(uint32_t(j.person), uint32_t(day.dayIndex) + 91u);
  if (alight) {
    // Out of the car by the pavement near where they're going, walking to the spot (as GetWhereabouts says).
    if (!spotOf(g, t, L, who, j.to, false, wseed, to)) return false;
    return spotOf(g, t, L, who, j.to, false, wseed + 3u, from);
  }
  if (j.mode == TravelMode::Drive && j.boardMinute > j.departMinute) {
    // Seen setting off: the only walk is back to the car, in at its door (as GetWhereabouts says).
    const bool carDoor = j.carAt != kNone && j.carAt < kLandmarkIdBase;
    if (!spotOf(g, t, L, who, j.carAt, carDoor, wseed, to)) return false;
    return spotOf(g, t, L, who, j.from, false, wseed + 3u, from);
  }
  const bool door = enters && j.to != kNone && j.to < kLandmarkIdBase;
  if (!spotOf(g, t, L, who, j.to, door, wseed, to)) return false;
  if (!spotOf(g, t, L, who, j.from, false, wseed + 3u, from)) return false;
  return true;
}

// The walk as the game's RouteProvider hands it to the director: exactly from
// and to at the ends.
std::vector<Pt> routeOf(const StreetGraph& g, const Tuning& t, const Pt& from, const Pt& to) {
  std::vector<Pt> r = walkRoute(g, t, from, to);
  if (r.empty()) r.push_back(from);
  r.front() = from;
  if (r.size() < 2) r.push_back(to);
  else r.back() = to;
  return r;
}

double segLen(const Pt& a, const Pt& b) { return std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y)); }

// The way along the route at `alpha` (the segment pointAlong lands on).
void headingAt(const std::vector<Pt>& r, double alpha, double& hx, double& hy) {
  hx = 1;
  hy = 0;
  const double total = routeLength(r);
  const double want = total * (alpha < 0 ? 0 : alpha > 1 ? 1 : alpha);
  double run = 0;
  bool found = false;
  for (size_t k = 0; k + 1 < r.size(); ++k) {
    const double l = segLen(r[k], r[k + 1]);
    if (l <= 0) continue;
    hx = (r[k + 1].x - r[k].x) / l;
    hy = (r[k + 1].y - r[k].y) / l;
    found = true;
    if (run + l >= want) return;
    run += l;
  }
  if (!found && r.size() >= 2) {
    const double l = segLen(r.front(), r.back());
    if (l > 0) { hx = (r.back().x - r.front().x) / l; hy = (r.back().y - r.front().y) / l; }
  }
}

// Inside some street's carriageway (not a footpath)?
bool onCarriageway(const StreetGraph& g, double x, double y) {
  for (const StreetGraph::Edge& e : g.edges) {
    if (e.pedestrianOnly) continue;
    const double hw2 = e.halfWidth * e.halfWidth;
    for (size_t k = 0; k + 1 < e.shape.size(); ++k) {
      const Pt& a = e.shape[k];
      const Pt& b = e.shape[k + 1];
      const double vx = b.x - a.x, vy = b.y - a.y;
      const double l2 = vx * vx + vy * vy;
      double u = l2 > 0 ? ((x - a.x) * vx + (y - a.y) * vy) / l2 : 0.0;
      if (u < 0) u = 0;
      if (u > 1) u = 1;
      const double dx = x - (a.x + vx * u), dy = y - (a.y + vy * u);
      if (dx * dx + dy * dy < hw2) return true;
    }
  }
  return false;
}

uint64_t fingerprint(const TownDay& day, const std::vector<Journey>& js) {
  using detail::mix;
  uint64_t h = mix(uint64_t(uint32_t(day.dayIndex)) ^ (uint64_t(js.size()) << 32));
  for (const Journey& j : js) {
    h = mix(h ^ uint64_t(uint32_t(j.person)));
    h = mix(h ^ (uint64_t(uint32_t(j.from)) << 32) ^ uint64_t(uint32_t(j.to)));
    h = mix(h ^ (uint64_t(uint32_t(j.departMinute)) << 32) ^ uint64_t(uint32_t(j.arriveMinute)));
    h = mix(h ^ uint64_t(j.mode) ^ (uint64_t(uint32_t(j.boardMinute)) << 8) ^ (uint64_t(uint32_t(j.carAt)) << 32));
    h = mix(h ^ uint64_t(uint32_t(j.alightMinute)));
  }
  return h | 1u; // never 0 (an empty cache)
}

} // namespace

bool walkerEnds(const TownDay& day, const Town& town, const StreetGraph& g, const Tuning& t, const Journey& j, Pt& from,
                Pt& to, bool alight) {
  const Lookup L(town);
  return endsOf(day, town, g, t, L, j, alight, from, to);
}

std::vector<Walker> walkersAt(const TownDay& day, const Town& town, const StreetGraph& g, const Tuning& t,
                              const std::vector<Journey>& journeys, int minute, WalkerCache* cache) {
  std::vector<Walker> out;
  // Whereabouts clamps the minute to the plan day; so do we.
  if (minute < 0) minute = 0;
  if (minute >= kMinutesPerDay) minute = kMinutesPerDay - 1;
  WalkerCache local;
  WalkerCache& c = cache ? *cache : local;
  const uint64_t key = fingerprint(day, journeys);
  // Two walks per journey at most: the walk (or back to the car), and getting out of it.
  if (c.key != key || c.state.size() != 2 * journeys.size()) {
    c.clear();
    c.key = key;
    c.state.assign(2 * journeys.size(), 0);
    c.routes.assign(2 * journeys.size(), std::vector<Pt>());
  }
  std::unique_ptr<Lookup> L; // built only when a route is
  for (size_t k = 0; k < journeys.size(); ++k) {
    const Journey& j = journeys[k];
    if (minute < j.departMinute || minute >= j.arriveMinute || inCar(j, minute)) continue; // walking to the car counts
    if (j.arriveMinute <= j.departMinute) continue;
    const bool alight = alighting(j, minute);
    const size_t slot = 2 * k + (alight ? 1 : 0);
    if (c.state[slot] == 0) {
      if (!L) L.reset(new Lookup(town));
      Pt from, to;
      if (endsOf(day, town, g, t, *L, j, alight, from, to)) {
        c.routes[slot] = routeOf(g, t, from, to);
        c.state[slot] = 1;
      } else {
        c.state[slot] = 2;
      }
    }
    if (c.state[slot] != 1) continue;
    const std::vector<Pt>& r = c.routes[slot];
    Walker w;
    w.person = j.person;
    w.mode = j.mode == TravelMode::Drive ? TravelMode::Walk : j.mode; // walking to the car
    w.journey = k;
    // To the car, from the car, or the whole walk (as GetWhereabouts' TravelAlpha).
    const int walkStart = alight ? j.alightMinute : j.departMinute;
    const int walkEnd = boarding(j, minute) ? j.boardMinute : j.arriveMinute;
    w.alpha = double(minute - walkStart) / double(walkEnd - walkStart);
    const Pt p = pointAlong(r, w.alpha);
    w.x = p.x;
    w.y = p.y;
    w.z = r.front().z + (r.back().z - r.front().z) * w.alpha; // GetRoute's even slope
    headingAt(r, w.alpha, w.headingX, w.headingY);
    w.onRoad = !g.empty() && onCarriageway(g, w.x, w.y);
    out.push_back(w);
  }
  std::sort(out.begin(), out.end(), [](const Walker& a, const Walker& b) { return a.person < b.person; });
  return out;
}

} // namespace ihnpc
