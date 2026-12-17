// Where the player could ask for work in a running sim (GPL-12). IT'S HISTORY - a game by Apoth/TP.
//
// Header-only and, like SimSigns.h, needs the sim's public headers: only the UE
// glue (UIHGameplaySubsystem) and the sim run (Tools/GameplaySimRun.cpp)
// include it. Reads only. The hire itself is the sim's
// (PlayerApi::applyForJob, SIM-23, Town.cpp applyForJob); these mirror its
// tests so the player only asks where the sim could say yes. No random draws.
#pragma once

#include "ItsHistory/World.h"
#include "ItsHistoryGameplay/Career.h"

#include <vector>

namespace ihg {

// The sim's performanceOf (Town.cpp): the player's own lever when set, else
// judged from traits and education.
inline double simPerformanceOf(const ih::World& w, const ih::Person& p) {
  double v = p.workPerformance;
  if (!(v >= 0.0)) {
    const auto& k = w.cfg.career;
    v = k.npcConscientiousness * p.traits.conscientiousness + k.npcAmbition * p.traits.ambition +
        k.npcEducation * p.education;
  }
  return v < 0 ? 0 : (v > 1 ? 1 : v);
}

// True for someone who should look for work: alive, of working age
// (population.adultAge up to retireAge), no job, not barred after quitting or a
// firing, and not of school age while the school is open (pupils study).
inline bool simJobSeeker(const ih::World& w, ih::PersonId pid) {
  if (pid < 0 || pid >= ih::PersonId(w.people.size())) return false;
  const ih::Person& p = w.person(pid);
  const auto& pc = w.cfg.population;
  const double age = p.ageYears(w.today);
  if (!p.alive() || p.workplace != ih::kNone || age < double(pc.adultAge) || age >= double(pc.retireAge)) return false;
  if (p.jobBarredUntil != ih::kNone && w.today < p.jobBarredUntil) return false;
  const bool schoolOpen = w.school != ih::kNone && w.building(w.school).open;
  return !(schoolOpen && age >= double(pc.schoolStartAge) && age < double(pc.schoolEndAge));
}

// Every workplace the sim would consider `pid` for (open, schooled enough, not
// their own), in w.buildings order, with its free slots and weakest worker.
inline std::vector<JobOpening> simJobOpenings(const ih::World& w, ih::PersonId pid) {
  std::vector<JobOpening> out;
  if (pid < 0 || pid >= ih::PersonId(w.people.size())) return out;
  const ih::Person& me = w.person(pid);
  const auto& pc = w.cfg.population;
  for (const ih::Building& b : w.buildings) {
    if (b.kind != ih::BuildingKind::Workplace || !b.open || b.workplaceDef < 0) continue;
    if (size_t(b.workplaceDef) >= w.cfg.town.workplaces.size() || b.id == me.workplace) continue;
    const ih::WorkplaceDef& def = w.cfg.town.workplaces[size_t(b.workplaceDef)];
    if (me.education < def.minEducation) continue;
    JobOpening o;
    o.building = int(b.id);
    o.wage = def.wageMultiplier;
    int taken = 0;
    for (ih::PersonId id : w.living) {
      const ih::Person& p = w.person(id);
      if (p.workplace != b.id || id == pid || p.ageYears(w.today) >= double(pc.retireAge)) continue;
      ++taken;
      const double perf = simPerformanceOf(w, p);
      if (perf < o.weakestPerformance) o.weakestPerformance = perf;
    }
    o.freeSlots = def.jobSlots > taken ? def.jobSlots - taken : 0;
    out.push_back(o);
  }
  return out;
}

// The workplace to ask at (pickOpening over simJobOpenings), or ih::kNone when
// `pid` isn't a job seeker or nowhere would take them.
inline ih::BuildingId simPickWorkplace(const ih::World& w, ih::PersonId pid, bool outdoWeakest) {
  if (!simJobSeeker(w, pid)) return ih::kNone;
  const std::vector<JobOpening> openings = simJobOpenings(w, pid);
  const int i = pickOpening(openings, simPerformanceOf(w, w.person(pid)), outdoWeakest);
  return i < 0 ? ih::kNone : ih::BuildingId(openings[size_t(i)].building);
}

} // namespace ihg
