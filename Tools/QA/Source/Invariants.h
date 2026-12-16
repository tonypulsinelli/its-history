#pragma once
// World invariants: things that must hold after every sim step, whatever the
// player does. A violation is a bug (or an undocumented rule) to file.
#include "ItsHistory/Simulation.h"

#include <map>
#include <string>
#include <vector>

namespace qa {

struct Violations {
  struct Kind { int count = 0; std::vector<std::string> examples; };
  std::map<std::string, Kind> byRule; // ordered: stable reports
  void add(const std::string& rule, const std::string& detail);
  int total() const;
};

// Soul::hasAchievement is defined in Sim/Private and not exported to other
// Unreal modules, so the harness checks achievements itself.
bool hasAchievement(const ih::Soul& s, const std::string& name);

// Full check of the world (cost grows with people ever lived; run every few weeks).
void checkWorld(const ih::Simulation& sim, Violations& v);
// End-of-run checks: achievements and loops were earned the way the rules say.
void checkRunEnd(const ih::Simulation& sim, Violations& v);

} // namespace qa
