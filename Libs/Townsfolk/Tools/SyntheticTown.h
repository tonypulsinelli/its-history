// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
// A made-up town for tests and the tool: households on two streets, the sim's
// workplaces, and landmarks, with friendships and kin. Not the sim: for a real
// town use ihtf_simday (IHTF_WITH_SIM=ON).
#pragma once

#include "ItsHistoryTownsfolk/Tuning.h"
#include "ItsHistoryTownsfolk/Types.h"

#include <algorithm>
#include <cstdint>

namespace ihtf {
namespace synth {

inline uint64_t smix(uint64_t z) {
  z += 0x9E3779B97F4A7C15ull;
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}
inline double sunit(uint64_t& s) {
  s = smix(s);
  return double(s >> 11) * (1.0 / 9007199254740992.0);
}

inline void tie(Person& a, Id b, double aff, double fam, bool kin) {
  Tie t;
  t.other = b; t.affinity = aff; t.familiarity = fam; t.kin = kin;
  a.ties.push_back(t);
}

// `households` families; ids: buildings 0.. (houses first), people 0..
inline Town makeTown(int households, uint64_t seed, const Tuning& tuning) {
  Town town;
  uint64_t s = seed;
  // Houses along two streets, 25 m apart, facing each other.
  for (int h = 0; h < households; ++h) {
    Place p;
    p.id = h; p.role = Role::Home; p.name = "House " + std::to_string(h);
    p.x = double(h / 2) * 25.0; p.y = (h % 2) ? 30.0 : -30.0;
    town.places.push_back(p);
  }
  const char* civic[] = {"School", "Town Hall", "Cemetery"};
  const Role civicRole[] = {Role::School, Role::TownHall, Role::Cemetery};
  Id id = households;
  for (int k = 0; k < 3; ++k) {
    Place p; p.id = id++; p.role = civicRole[k]; p.name = civic[k];
    p.x = 80.0 + 120.0 * k; p.y = 90.0;
    town.places.push_back(p);
  }
  const char* work[] = {"Hollow Creek Farms", "Lumber Mill", "Corner Store", "Diner", "Clinic", "Newspaper", "Auto Shop", "St. Agnes", "Riverside Park", "Tavern"};
  for (int k = 0; k < 10; ++k) {
    Place p; p.id = id++; p.name = work[k]; p.role = tuning.roleForName(work[k], Role::Work);
    p.x = 40.0 + 70.0 * k; p.y = (k % 2) ? -110.0 : 110.0;
    if (k == 0) { p.x = 900.0; p.y = 400.0; } // the farm is out of town
    town.places.push_back(p);
  }
  auto placeOf = [&](Role r) { for (const Place& p : town.places) if (p.role == r) return p.id; return kNone; };
  std::vector<Id> jobs;
  for (const Place& p : town.places) if (p.role != Role::Home && p.role != Role::Cemetery && p.role != Role::Park && p.role != Role::Church) jobs.push_back(p.id);
  const Id school = placeOf(Role::School);

  Id pid = 0;
  for (int h = 0; h < households; ++h) {
    std::vector<Id> fam;
    double r = sunit(s);
    int adults = r < 0.2 ? 1 : 2;
    double base = 22.0 + sunit(s) * 50.0;
    for (int a = 0; a < adults; ++a) {
      Person p;
      p.id = pid++;
      p.age = base + sunit(s) * 4.0;
      p.stage = p.age >= 61 ? Stage::Elder : Stage::Adult;
      p.home = h;
      p.seed = smix(seed ^ (uint64_t(p.id) * 977u));
      p.sociability = sunit(s); p.kindness = sunit(s); p.conscientiousness = sunit(s); p.frailty = sunit(s);
      double jr = sunit(s);
      if (p.age < tuning.retireAge && jr < 0.85) p.work = jobs[size_t(sunit(s) * double(jobs.size())) % jobs.size()];
      town.people.push_back(p);
      fam.push_back(p.id);
    }
    if (adults == 2) {
      town.people[size_t(fam[0])].partner = fam[1];
      town.people[size_t(fam[1])].partner = fam[0];
    }
    int kids = base < 50.0 ? int(sunit(s) * 3.5) : 0;
    for (int k = 0; k < kids; ++k) {
      Person p;
      p.id = pid++;
      p.age = sunit(s) * (base - 20.0 < 17.0 ? base - 20.0 : 17.0);
      if (p.age < 0.1) p.age = 0.1;
      p.stage = p.age < 1.0 ? Stage::Infant : p.age < 13.0 ? Stage::Child : Stage::Teen;
      p.home = h;
      p.seed = smix(seed ^ (uint64_t(p.id) * 977u));
      p.sociability = sunit(s); p.kindness = sunit(s); p.conscientiousness = sunit(s); p.frailty = sunit(s) * 0.5;
      if (p.age >= 5.0) p.work = school;
      town.people.push_back(p);
      fam.push_back(p.id);
    }
    for (Id a : fam) for (Id b : fam) if (a != b) tie(town.people[size_t(a)], b, 0.6 + sunit(s) * 0.4, 0.9, true);
  }
  // Friendships and the odd feud.
  const size_t n = town.people.size();
  for (size_t a = 0; a < n; ++a) {
    for (int k = 0; k < 5; ++k) {
      size_t b = size_t(sunit(s) * double(n)) % n;
      if (b == a) continue;
      Person& pa = town.people[a];
      Person& pb = town.people[b];
      bool known = false;
      for (const Tie& t : pa.ties) known = known || t.other == pb.id;
      if (known) continue;
      bool kidA = pa.stage == Stage::Child || pa.stage == Stage::Teen, kidB = pb.stage == Stage::Child || pb.stage == Stage::Teen;
      if (kidA != kidB) continue;
      double aff = sunit(s) * 1.2 - 0.25;
      double fam = 0.2 + sunit(s) * 0.7;
      tie(pa, pb.id, aff, fam, false);
      tie(pb, pa.id, aff, fam, false);
      if (aff < -0.2) { pa.ties.back().feud = true; pb.ties.back().feud = true; }
    }
  }
  for (Person& p : town.people) std::sort(p.ties.begin(), p.ties.end(), [](const Tie& x, const Tie& y) { return x.other < y.other; });
  return town;
}

} // namespace synth
} // namespace ihtf
