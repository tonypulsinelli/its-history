#pragma once
// Targeted probes of the player API: exploits, robustness and rules that a
// sweep would only hit by luck. Each probe sets up a world, pokes one thing
// and reports what happened.
#include "ItsHistory/Simulation.h"

#include <string>
#include <vector>

namespace qa {

struct ProbeResult {
  std::string id;
  std::string status;   // pass, FAIL, info
  std::string severity; // S1 crash/corruption, S2 exploit/broken rule, S3 balance, S4 note
  std::string title;
  std::string detail;   // what happened, with a repro line
};

std::vector<ProbeResult> runProbes(const ih::SimConfig& cfg);

} // namespace qa
