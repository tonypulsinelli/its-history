// IT'S HISTORY (a game by Apoth/TP) - Vehicles and traffic library.
//   ihv_simfleet [--seed S] [--years Y] [--every N]
// Runs the sim core (no player) and prints the town's fleet every N years,
// converted with Adapters/FromSim.h: counts by role and how many household
// cars are the same car as last time. Build with -DIHV_WITH_SIM=ON.
#include "FromSim.h"
#include "ItsHistory/Simulation.h"

#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>

using namespace ihveh;

int main(int argc, char** argv) {
  uint64_t seed = 1;
  int years = 60, every = 5;
  for (int i = 1; i + 1 < argc; i += 2) {
    const std::string a = argv[i];
    if (a == "--seed") seed = std::strtoull(argv[i + 1], nullptr, 10);
    else if (a == "--years") years = std::atoi(argv[i + 1]);
    else if (a == "--every") every = std::atoi(argv[i + 1]);
  }
  if (every < 1) every = 1;
  const Config c = defaultConfig();
  ih::SimConfig cfg;
  ih::Simulation sim(cfg, seed);
  sim.generateTown();
  std::set<uint64_t> lastKeys;
  for (int y = 0; y <= years; y += every) {
    if (y > 0) sim.stepYears(every);
    const ih::World& w = sim.world();
    const Town town = fromsim::town(c, w);
    const Fleet f = buildFleet(c, town);
    std::set<uint64_t> keys;
    int kept = 0, cars = 0;
    for (const Vehicle& v : f.vehicles) {
      if (v.role != Role::Household || c.models[size_t(v.model)].kind == Kind::Bike) continue;
      ++cars;
      keys.insert(v.key);
      kept += lastKeys.count(v.key) ? 1 : 0;
    }
    std::printf("%s pop %d homes %zu meanWear %.1f: %zu vehicles, cars %d (%d same as %d years ago), bikes+other %d, "
                "abandoned %d, bus %d, school bus %d, police %d, delivery %d, visitors %d\n",
                w.yearLabel().c_str(), town.population, town.homes.size(), town.meanWear, f.vehicles.size(), cars, kept,
                every, f.count(Role::Household) - cars, f.count(Role::Abandoned), f.count(Role::TownBus),
                f.count(Role::SchoolBus), f.count(Role::Police), f.count(Role::Delivery), f.count(Role::Visitor));
    lastKeys = keys;
  }
  return 0;
}
