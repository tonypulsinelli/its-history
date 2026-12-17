// IT'S HISTORY (a game by Apoth/TP) - Vehicles and traffic library.
// The day's trips: household cars commute, run errands and go out, kids ride
// bikes in fair weather, the town bus runs its loop, the school bus its two
// runs, police patrol, vans deliver to open shops and visitors come in on the
// county road. Every choice is a hash of (world seed, played day, vehicle key,
// hour, ...): the same day always plans the same trips.
#include "ItsHistoryVehicles/Traffic.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace ihveh {

namespace {

const char* const kPurposeNames[] = {"commute", "school", "errand", "leisure", "delivery",
                                     "bus", "school_bus", "patrol", "visitor", "return"};

// Planning shape (not tuning: they keep the day's structure sane).
const int kMaxOutingsPerCar = 3;     // outbound trips a household vehicle makes a day
const double kLastDepartHour = 23.0; // nobody sets out later than this
const double kLastReturnHour = 23.75;
const double kBikeShare = 0.5;       // a bike rides at this share of the hourly demand

double clamp01(double v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
double lerp(double a, double b, double t) { return a + (b - a) * t; }

// Pseudo-angle of (dx, dy) in [0, 4): monotonic in the true angle, no trig.
double pseudoAngle(double dx, double dy) {
  double s = std::fabs(dx) + std::fabs(dy);
  if (s < 1e-12) return 0;
  double p = dx / s; // -1..1
  return dy >= 0 ? 1.0 - p : 3.0 + p;
}

struct Picker {
  std::vector<std::string> addr;
  std::vector<double> weight;
  double total = 0;
  void add(const std::string& a, double w) {
    if (w <= 0) return;
    addr.push_back(a);
    weight.push_back(w);
    total += w;
  }
  bool empty() const { return addr.empty(); }
  const std::string& pick(uint64_t h) const {
    double u = unit(h) * total;
    for (size_t i = 0; i < addr.size(); ++i) {
      if (u < weight[i]) return addr[i];
      u -= weight[i];
    }
    return addr.back();
  }
};

} // namespace

const char* toString(Purpose p) { return size_t(p) < size_t(Purpose::Count) ? kPurposeNames[size_t(p)] : "?"; }

std::vector<std::string> busLoop(const Roads& roads) {
  // One stop per arterial / downtown / residential edge that has lots (the
  // lot nearest the middle of the edge), at most ten, ordered around town.
  std::map<int, int> bestByEdge; // edge -> driveway index
  std::map<int, double> bestScore;
  for (size_t i = 0; i < roads.driveways.size(); ++i) {
    const ParkingSpot& s = roads.driveways[i];
    if (s.lane < 0 || s.address.empty()) continue;
    const Lane& l = roads.lanes[size_t(s.lane)];
    if (l.roadClass != "arterial" && l.roadClass != "downtown" && l.roadClass != "residential") continue;
    double score = std::fabs(s.along - l.length / 2.0);
    if (!bestByEdge.count(l.edge) || score < bestScore[l.edge]) { bestByEdge[l.edge] = int(i); bestScore[l.edge] = score; }
  }
  std::vector<int> picks;
  for (const auto& kv : bestByEdge) picks.push_back(kv.second);
  const size_t maxStops = 10;
  if (picks.size() > maxStops) {
    std::vector<int> thin;
    for (size_t k = 0; k < maxStops; ++k) thin.push_back(picks[k * picks.size() / maxStops]);
    picks.swap(thin);
  }
  if (picks.empty()) return {};
  double cx = 0, cy = 0;
  for (int i : picks) { cx += roads.driveways[size_t(i)].pos.x; cy += roads.driveways[size_t(i)].pos.y; }
  cx /= double(picks.size());
  cy /= double(picks.size());
  std::vector<std::pair<double, int>> order;
  for (int i : picks)
    order.push_back(std::make_pair(pseudoAngle(roads.driveways[size_t(i)].pos.x - cx, roads.driveways[size_t(i)].pos.y - cy), i));
  std::sort(order.begin(), order.end());
  std::vector<std::string> out;
  for (const auto& o : order) out.push_back(roads.driveways[size_t(o.second)].address);
  return out;
}

std::vector<Trip> planTrips(const Config& c, const Roads& roads, const Town& town, const Fleet& fleet,
                            int64_t playedDay, const Conditions& cond) {
  const TrafficConfig& tc = c.traffic;
  std::vector<Trip> trips;
  const int season = cond.season < 0 ? 0 : (cond.season > 3 ? 3 : cond.season);
  const uint64_t day = hash(town.worldSeed, uint64_t(playedDay), 0x7472697073ull /* "trips" */);
  const double weatherMul = lerp(1.0, tc.rainTripMul, clamp01(cond.rain)) * lerp(1.0, tc.snowTripMul, clamp01(cond.snow));
  const double bikeWeather = lerp(1.0, tc.rainBikeMul, clamp01(cond.rain > cond.snow ? cond.rain : cond.snow));

  // Addresses the roads know (a trip needs a spot to start and end at).
  std::map<std::string, int> spotOf;
  for (size_t i = 0; i < roads.driveways.size(); ++i)
    if (!spotOf.count(roads.driveways[i].address)) spotOf[roads.driveways[i].address] = int(i);
  auto known = [&](const std::string& a) { return !a.empty() && spotOf.count(a) > 0; };

  // Destinations.
  Picker work, shops, leisure, homesWithKids, anyHome;
  std::string school, townHall;
  for (const Workplace& w : town.workplaces) {
    if (!known(w.address)) continue;
    if (w.open && w.workers > 0) work.add(w.address, double(w.workers));
    if (w.open && w.kind == "Shop") { shops.add(w.address, 1.0); leisure.add(w.address, 1.0); }
    if (w.kind == "School" && school.empty()) school = w.address;
    if (w.kind == "TownHall" && townHall.empty()) townHall = w.address;
    if (w.kind != "Shop" && w.kind != "Workplace") leisure.add(w.address, 0.5); // civic, cemetery, ...
  }
  std::map<std::string, const Home*> homeOf;
  for (const Home& h : town.homes) {
    if (!known(h.address)) continue;
    homeOf[h.address] = &h;
    if (h.household == 0) continue;
    anyHome.add(h.address, 1.0);
    leisure.add(h.address, 0.15); // visiting friends
    if (h.children > 0) homesWithKids.add(h.address, double(h.children));
  }
  if (shops.empty()) shops = leisure;

  auto add = [&](uint32_t v, double hour, Purpose p, const Place& from, const Place& to) -> Trip& {
    Trip t;
    t.vehicle = v;
    t.departHour = hour;
    t.purpose = p;
    t.from = from;
    t.to = to;
    trips.push_back(t);
    return trips.back();
  };
  auto at = [](const std::string& a) { Place p; p.address = a; return p; };
  Place edge;
  edge.edgeOfTown = true;

  std::vector<std::string> loop = busLoop(roads);
  int busIndex = 0, schoolBusIndex = 0;
  std::vector<uint32_t> visitors;

  for (const Vehicle& veh : fleet.vehicles) {
    if (veh.role == Role::Abandoned || veh.onBlocks || veh.model < 0 || size_t(veh.model) >= c.models.size()) continue;
    const Kind kind = c.models[size_t(veh.model)].kind;
    const uint64_t vs = hash(day, veh.key);

    switch (veh.role) {
      case Role::Household: {
        if (!known(veh.home)) break;
        const Home* home = homeOf.count(veh.home) ? homeOf[veh.home] : nullptr;
        const bool bike = kind == Kind::Bike;
        const double mul = bike ? tc.bikeSeasonMul[season] * bikeWeather * kBikeShare : tc.seasonMul[season] * weatherMul;
        double busyUntil = 0;
        int outings = 0;
        bool commuted = false;
        for (int h = 0; h < 24 && outings < kMaxOutingsPerCar; ++h) {
          if (double(h + 1) <= busyUntil) continue;
          const uint64_t hh = hash(vs, uint64_t(h));
          if (unit(hash(hh, 1)) >= tc.hourly[h] * mul) continue;
          double depart = double(h) + unit(hash(hh, 2));
          if (depart < busyUntil) depart = busyUntil;
          if (depart > kLastDepartHour) break;
          const double u3 = unit(hash(hh, 3)), u4 = unit(hash(hh, 4));
          Purpose p;
          std::string dest;
          double back;
          if (bike) {
            p = Purpose::Leisure;
            dest = (!school.empty() && h >= 7 && h <= 8 && u3 < 0.5) ? school : leisure.empty() ? "" : leisure.pick(hash(hh, 5));
            back = depart + 0.5 + u4 * 1.5;
          } else if (h >= 6 && h <= 9 && !commuted && !work.empty() && u3 < 0.75) {
            p = Purpose::Commute;
            dest = work.pick(hash(hh, 5));
            back = 16.5 + u4 * 1.5;
            commuted = true;
          } else if (h >= 7 && h <= 8 && home && home->children > 0 && !school.empty() && u3 < 0.9) {
            p = Purpose::School;
            dest = school;
            back = depart + 0.15 + u4 * 0.15;
          } else if ((h >= 17 && u3 < 0.6) || u3 < 0.3) {
            p = Purpose::Leisure;
            dest = leisure.empty() ? "" : leisure.pick(hash(hh, 5));
            back = depart + 0.75 + u4 * 2.0;
          } else {
            p = Purpose::Errand;
            dest = shops.empty() ? "" : shops.pick(hash(hh, 5));
            back = depart + 0.25 + u4 * 0.75;
          }
          if (dest.empty() || dest == veh.home) continue;
          if (back < depart + 0.1) back = depart + 0.1;
          if (back > kLastReturnHour) back = kLastReturnHour;
          add(veh.id, depart, p, at(veh.home), at(dest));
          add(veh.id, back, Purpose::Return, at(dest), at(veh.home));
          busyUntil = back + 0.25;
          ++outings;
        }
        break;
      }
      case Role::TownBus: {
        if (loop.size() < 2) break;
        // Several buses share the timetable: bus k takes every k-th departure.
        const int buses = fleet.count(Role::TownBus);
        const std::string base = known(veh.home) ? veh.home : loop[0];
        int k = 0;
        for (double hr = tc.busFirstHour; hr <= tc.busLastHour + 1e-9 && tc.busHeadwayH > 0; hr += tc.busHeadwayH, ++k) {
          if (buses > 1 && k % buses != busIndex) continue;
          Trip& t = add(veh.id, hr, Purpose::Bus, at(base), at(base));
          t.stops = loop;
        }
        ++busIndex;
        break;
      }
      case Role::SchoolBus: {
        if (school.empty() || homesWithKids.empty() || schoolBusIndex > 0) break; // one school bus runs
        ++schoolBusIndex;
        const std::string base = known(veh.home) ? veh.home : school;
        std::vector<std::string> pickups;
        for (int i = 0; i < 12 && pickups.size() < 5; ++i) {
          const std::string& a = homesWithKids.pick(hash(vs, 0x5c, uint64_t(i)));
          if (std::find(pickups.begin(), pickups.end(), a) == pickups.end()) pickups.push_back(a);
        }
        const double morning = tc.schoolBusHours[0], afternoon = tc.schoolBusHours[1];
        Trip& am = add(veh.id, morning, Purpose::SchoolBus, at(base), at(base));
        am.stops = pickups;
        am.stops.push_back(school);
        Trip& pm = add(veh.id, afternoon, Purpose::SchoolBus, at(base), at(base));
        pm.stops.push_back(school);
        for (size_t i = pickups.size(); i-- > 0;) pm.stops.push_back(pickups[i]);
        break;
      }
      case Role::Police: {
        const std::string base = known(veh.home) ? veh.home : !townHall.empty() ? townHall : (anyHome.empty() ? "" : anyHome.pick(vs));
        if (base.empty() || anyHome.empty()) break;
        const double hours[3] = {9.0, 14.0, 20.0};
        for (int i = 0; i < 3; ++i) {
          Trip& t = add(veh.id, hours[i] + unit(hash(vs, 0x70, uint64_t(i))) * 1.5, Purpose::Patrol, at(base), at(base));
          for (int s = 0; s < 3; ++s) t.stops.push_back(anyHome.pick(hash(vs, 0x71, uint64_t(i), uint64_t(s))));
        }
        break;
      }
      case Role::Delivery: {
        if (shops.empty()) break;
        const Place base = known(veh.home) ? at(veh.home) : edge;
        Trip& t = add(veh.id, 7.0 + unit(hash(vs, 0x64)) * 3.0, Purpose::Delivery, base, base);
        const int n = 2 + int(unit(hash(vs, 0x65)) * 3.0);
        for (int s = 0; s < n * 3 && int(t.stops.size()) < n; ++s) {
          const std::string& a = shops.pick(hash(vs, 0x66, uint64_t(s)));
          if (std::find(t.stops.begin(), t.stops.end(), a) == t.stops.end()) t.stops.push_back(a);
        }
        break;
      }
      case Role::Visitor:
        visitors.push_back(veh.id);
        break;
      default:
        break;
    }
  }

  // Visitors: drive in on the county road, stop somewhere, drive out again.
  if (!visitors.empty() && !leisure.empty()) {
    double peak = 0;
    for (double v : tc.hourly) peak = v > peak ? v : peak;
    std::vector<double> busyUntil(visitors.size(), 0.0);
    size_t next = 0;
    for (int h = 0; h < 24 && peak > 0; ++h) {
      const double expected = tc.visitorsPerHour * tc.hourly[h] / peak * tc.seasonMul[season] * weatherMul;
      int n = int(std::floor(expected));
      if (unit(hash(day, 0x7615, uint64_t(h))) < expected - double(n)) ++n;
      for (int i = 0; i < n; ++i) {
        const uint64_t vh = hash(day, 0x7616, uint64_t(h), uint64_t(i));
        const double depart = double(h) + unit(hash(vh, 1));
        if (depart > kLastDepartHour) break;
        // The next visitor car that is free (round robin).
        size_t found = visitors.size();
        for (size_t k = 0; k < visitors.size(); ++k) {
          size_t j = (next + k) % visitors.size();
          if (busyUntil[j] <= depart) { found = j; break; }
        }
        if (found == visitors.size()) continue;
        next = found + 1;
        const std::string dest = leisure.pick(hash(vh, 2));
        double back = depart + 0.4 + unit(hash(vh, 3)) * 1.6;
        if (back > kLastReturnHour) back = kLastReturnHour;
        add(visitors[found], depart, Purpose::Visitor, edge, at(dest));
        add(visitors[found], back, Purpose::Return, at(dest), edge);
        busyUntil[found] = back + 0.25;
      }
    }
  }

  std::stable_sort(trips.begin(), trips.end(), [](const Trip& a, const Trip& b) {
    if (a.departHour != b.departHour) return a.departHour < b.departHour;
    return a.vehicle < b.vehicle;
  });
  return trips;
}

std::vector<Trip> mergeNpcDrives(const Config& c, const Roads& roads, const Fleet& fleet, std::vector<Trip> planned,
                                 const std::vector<NpcDrive>& drives) {
  std::set<std::string> lots;
  for (const ParkingSpot& p : roads.driveways) lots.insert(p.address);

  // Each person's home = the `from` of their first journey (drives come
  // sorted by depart time from NPC life; sort again to be safe).
  std::vector<NpcDrive> ds = drives;
  std::stable_sort(ds.begin(), ds.end(), [](const NpcDrive& a, const NpcDrive& b) {
    if (a.departHour != b.departHour) return a.departHour < b.departHour;
    return a.person < b.person;
  });
  std::map<uint64_t, std::string> homeOf;
  for (const NpcDrive& d : ds)
    if (d.person != 0 && !homeOf.count(d.person)) homeOf[d.person] = d.from;

  // Homes NPC life speaks for: their guessed household trips go.
  std::set<std::string> npcHomes;
  for (const auto& kv : homeOf) npcHomes.insert(kv.second);
  std::vector<Trip> out;
  out.reserve(planned.size() + ds.size());
  for (Trip& t : planned) {
    const Vehicle& v = fleet.vehicles[t.vehicle];
    const bool household = v.role == Role::Household;
    if (household && npcHomes.count(v.home)) continue;
    out.push_back(std::move(t));
  }

  // Give each person a vehicle of the right kind at their home, in order of
  // their first departure (ties by person id), first come first served.
  std::map<uint64_t, int> vehicleOf;             // person -> fleet index, -1 none
  std::set<uint32_t> taken;
  std::map<uint32_t, std::string> where;         // vehicle -> address it is at now
  for (const NpcDrive& d : ds) {
    if (d.person == 0 || vehicleOf.count(d.person)) continue;
    const std::string& home = homeOf[d.person];
    int pick = -1;
    for (const Vehicle& v : fleet.vehicles) {
      if (v.role != Role::Household || v.home != home || taken.count(v.id)) continue;
      if (v.model < 0 || size_t(v.model) >= c.models.size()) continue;
      if (d.bike != (c.models[size_t(v.model)].kind == Kind::Bike)) continue;
      pick = int(v.id);
      break;
    }
    vehicleOf[d.person] = pick;
    if (pick >= 0) {
      taken.insert(uint32_t(pick));
      where[uint32_t(pick)] = home;
    }
  }

  for (const NpcDrive& d : ds) {
    auto it = vehicleOf.find(d.person);
    if (it == vehicleOf.end() || it->second < 0) continue;
    if (!lots.count(d.to)) continue;
    const uint32_t vid = uint32_t(it->second);
    std::string& at = where[vid];
    if (at == d.to) continue;                    // already there
    Trip t;
    t.vehicle = vid;
    t.departHour = d.departHour;
    t.purpose = d.purpose;
    t.person = d.person;
    t.from.address = at;                         // where the vehicle is, even if they walked a leg
    t.to.address = d.to;
    at = d.to;
    out.push_back(std::move(t));
  }

  std::stable_sort(out.begin(), out.end(), [](const Trip& a, const Trip& b) {
    if (a.departHour != b.departHour) return a.departHour < b.departHour;
    return a.vehicle < b.vehicle;
  });
  return out;
}

} // namespace ihveh
