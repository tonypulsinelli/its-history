// IT'S HISTORY (a game by Apoth/TP) - Vehicles and traffic library.
// Builds an ihveh::Town from the sim's World. Header-only, so the library itself
// never depends on Sim/: the UE wrapper and ihv_simfleet include this. Call it
// between sim steps (never during the time-skip, when the sim runs on a
// worker thread). Reads only; vehicles never feed back into the sim.
#pragma once

#include "ItsHistory/World.h"
#include "ItsHistoryVehicles/Vehicles.h"

#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace ihveh {
namespace fromsim {

// Children of bike age (Home::children).
constexpr double kBikeMinAge = 7.0;
constexpr double kBikeMaxAge = 18.0; // exclusive: 7..17

inline const char* workplaceKind(ih::BuildingKind k) {
  switch (k) {
    case ih::BuildingKind::School: return "School";
    case ih::BuildingKind::TownHall: return "TownHall";
    case ih::BuildingKind::Cemetery: return "Cemetery";
    case ih::BuildingKind::Workplace: return "Workplace";
    default: return "House";
  }
}

// `districts`: lots.json address -> district ("outskirts", "the_flats", ...),
// optional (pickups are likelier out there).
inline Town town(const Config& c, const ih::World& w, const std::map<std::string, std::string>* districts = nullptr) {
  Town out;
  out.worldSeed = w.seed;
  out.year = w.year();
  out.population = w.population();

  // Household wealth rank among living households with a home (0 poorest .. 1 richest).
  std::vector<std::pair<double, ih::HouseholdId>> ranked;
  for (const ih::Household& h : w.households)
    if (!h.dissolved && h.home != ih::kNone) ranked.push_back({h.wealth, h.id});
  std::sort(ranked.begin(), ranked.end()); // ties by id: stable on every compiler
  std::map<ih::HouseholdId, double> rank;
  for (size_t i = 0; i < ranked.size(); ++i)
    rank[ranked[i].second] = ranked.size() > 1 ? double(i) / double(ranked.size() - 1) : 0.5;

  // Workers per building, pupils.
  std::map<ih::BuildingId, int> workers;
  const ih::PopulationConfig& pc = w.cfg.population;
  for (ih::PersonId id : w.living) {
    const ih::Person& p = w.person(id);
    if (p.workplace != ih::kNone) {
      ++workers[p.workplace];
    } else if (w.school != ih::kNone) {
      const double age = p.ageYears(w.today);
      if (age >= double(pc.schoolStartAge) && age < double(pc.schoolEndAge)) {
        ++out.pupils;
        ++workers[w.school];
      }
    }
  }

  double wearSum = 0.0;
  for (const ih::Building& b : w.buildings) {
    const double wear = std::min(100.0, std::max(0.0, 100.0 - b.condition));
    wearSum += wear;
    if (b.kind == ih::BuildingKind::House) {
      Home h;
      h.address = b.name;
      h.building = uint64_t(b.id);
      h.generation = b.generation;
      h.wear = wear;
      if (districts) {
        auto it = districts->find(b.name);
        if (it != districts->end()) h.district = it->second;
      }
      if (b.occupant != ih::kNone && size_t(b.occupant) < w.households.size()) {
        const ih::Household& hh = w.household(b.occupant);
        h.household = uint64_t(b.occupant) + 1;
        auto r = rank.find(b.occupant);
        h.wealth01 = r != rank.end() ? r->second : 0.5;
        for (ih::PersonId m : hh.members) {
          const ih::Person& p = w.person(m);
          if (!p.present()) continue;
          const double age = p.ageYears(w.today);
          if (age >= c.fleet.driverMinAge && age <= c.fleet.driverMaxAge) ++h.drivers;
          if (age >= kBikeMinAge && age < kBikeMaxAge) ++h.children;
        }
      }
      out.homes.push_back(h);
    } else {
      Workplace wp;
      wp.address = b.name;
      wp.building = uint64_t(b.id);
      wp.kind = workplaceKind(b.kind);
      wp.open = b.open;
      auto it = workers.find(b.id);
      wp.workers = it != workers.end() ? it->second : 0;
      out.workplaces.push_back(wp);
    }
  }
  out.meanWear = w.buildings.empty() ? 0.0 : wearSum / double(w.buildings.size());
  return out;
}

} // namespace fromsim
} // namespace ihveh
