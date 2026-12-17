// The town: households, housing, jobs, school, buildings and migration.
#include "Systems.h"
#include "NarrativeText.h"

#include <algorithm>
#include <cmath>

namespace ih {
namespace sys {

BuildingStage stageOf(const World& w, const Building& b) {
  return b.stage(w.cfg.buildings.ruinBelow, w.cfg.buildings.emptyLotBelow);
}

BuildingStage landmarkStage(const World& w, const Landmark& l) {
  Building b; // same thresholds as a building
  b.condition = l.condition;
  return stageOf(w, b);
}

static bool habitable(const World& w, const Building& b) {
  return stageOf(w, b) != BuildingStage::Ruin && stageOf(w, b) != BuildingStage::EmptyLot;
}

void leaveHousehold(World& w, PersonId pid) {
  Person& p = w.person(pid);
  if (p.household == kNone) return;
  Household& h = w.household(p.household);
  h.members.erase(std::remove(h.members.begin(), h.members.end(), pid), h.members.end());
  p.household = kNone;
  if (h.members.empty()) {
    h.dissolved = true;
    const BuildingId home = h.home;
    if (home != kNone) {
      w.building(home).occupant = kNone;
      h.home = kNone;
    }
    w.treasury += h.wealth * 0.5; // unclaimed estates go to the town
    h.wealth = 0;
    for (auto& b : w.buildings) // lots it owned go back to the town
      if (b.owner == h.id) b.owner = kNone;
    // A house a will left to the first child born in it stays in the family.
    if (home != kNone && w.rebirth.active && w.rebirth.heirHouse == home) keepHeirHouseInFamily(w, w.rebirth.previous, home);
  }
}

// SIM-26: does this household hold a (living, present) parent of pid?
static bool hasParentOf(const World& w, HouseholdId hh, PersonId pid) {
  if (hh == kNone) return false;
  const Person& p = w.person(pid);
  for (PersonId m : w.household(hh).members)
    if (m != pid && (m == p.mother || m == p.father)) return true;
  return false;
}

void joinHousehold(World& w, PersonId pid, HouseholdId hh) {
  if (w.person(pid).household == hh) return;
  // Lots the player bought follow them to their new household (only the player buys).
  const HouseholdId old = w.person(pid).household;
  // SIM-26: leaving a parent's household for one without a parent in it is
  // leaving home: a fact, the day, and a permanent flag the life events read.
  // (Covers a new household, a partner's home, a couple's new house; children who
  // move with a parent join after that parent, so they don't count.)
  if (hasParentOf(w, old, pid) && !hasParentOf(w, hh, pid)) {
    Person& p = w.person(pid);
    if (!p.hasFlag("leftHome")) p.flags.push_back("leftHome");
    p.leftHomeOn = w.today;
    const FactId f = w.addFact(FactKind::MovedOut, 0.2, simLine("fact.moved_out_of_family_home", {textPerson("name", pid)}),
                               w.nameOf(pid) + " moved out of the family home", {pid});
    w.witness(f);
  }
  if (old != kNone && w.person(pid).soul != kNone)
    for (auto& b : w.buildings)
      if (b.owner == old) b.owner = hh;
  leaveHousehold(w, pid);
  w.person(pid).household = hh;
  w.household(hh).members.push_back(pid);
  const BuildingId home = w.household(hh).home;
  if (home != kNone && w.person(pid).soul != kNone)
    w.soul(w.person(pid).soul).homes.push_back(HomeRef{home, w.building(home).generation, pid});
}

HouseholdId newHouseholdFor(World& w, PersonId pid, const std::string& familyName) {
  double wealth = 0;
  const HouseholdId old = w.person(pid).household;
  if (old != kNone) { // take a share of the family's wealth
    Household& h = w.household(old);
    wealth = h.wealth / double(std::max<size_t>(1, h.members.size()));
    h.wealth -= wealth;
  }
  const HouseholdId hh = w.addHousehold(familyName, kNone, wealth);
  joinHousehold(w, pid, hh);
  return hh;
}

BuildingId findFreeHouse(World& w) {
  BuildingId best = kNone;
  for (const auto& b : w.buildings) {
    if (b.kind != BuildingKind::House || b.occupant != kNone || b.owner != kNone || !habitable(w, b)) continue;
    if (best == kNone || b.condition > w.building(best).condition) best = b.id;
  }
  return best;
}

void moveHousehold(World& w, HouseholdId hhId, BuildingId house) {
  Household& hh = w.household(hhId);
  if (w.eventFeed && hh.home != house) {
    SimEvent e;
    e.kind = SimEventKind::Moved;
    e.household = hhId;
    e.subject = hh.members.empty() ? kNone : hh.members[0];
    e.building = house;
    e.fromBuilding = hh.home;
    w.emit(std::move(e));
  }
  if (hh.home != kNone) w.building(hh.home).occupant = kNone;
  hh.home = house;
  if (house == kNone) return;
  Building& b = w.building(house);
  b.occupant = hhId;
  // New residents may throw out papers left by whoever lived here before.
  for (auto& r : w.records) {
    if (r.location != house || r.destroyed) continue;
    if (r.kind != RecordKind::Diary && r.kind != RecordKind::Letter) continue;
    bool ours = false;
    for (PersonId m : hh.members) ours = ours || r.author == m;
    if (!ours && w.rng.chance(w.cfg.legacy.newOccupantDiscardChance)) r.destroyed = true;
  }
  std::string names;
  std::vector<PersonId> movers;
  for (PersonId m : hh.members) {
    const Person& p = w.person(m);
    if (p.ageYears(w.today) >= w.cfg.population.adultAge) {
      b.pastOwners.push_back(m);
      movers.push_back(m);
    }
    if (p.soul != kNone) w.soul(p.soul).homes.push_back(HomeRef{house, b.generation, m});
  }
  if (movers.empty() && !hh.members.empty()) movers.push_back(hh.members[0]);
  for (size_t i = 0; i < movers.size(); ++i)
    names += (i == 0 ? "" : i + 1 == movers.size() ? " and " : ", ") + w.nameOf(movers[i]);
  TextRef moved = textList(simLine("fact.moved_in", {textBuilding("place", int32_t(house))}), "people", movers);
  const FactId f = w.addFact(FactKind::MovedIn, 0.3, moved, names + " moved into " + b.name, hh.members);
  w.witness(f);
  const PersonId head = hh.members.empty() ? kNone : hh.members[0];
  std::string record;
  if (narrDeed(w, house, head, record)) {
    w.addRecord(RecordKind::Deed, head, kNone, w.townHall, record, {f});
  } else {
    TextRef deed = textList(simLine("record.deed", {textBuilding("place", int32_t(house)), textDay("year", w.today)}),
                            "people", movers);
    w.addRecord(RecordKind::Deed, head, kNone, w.townHall, deed,
                "Deed: " + b.name + " to " + names + ", " + w.yearLabel() + ".", {f});
  }
}

void rehomeOrphans(World& w, HouseholdId hhId) {
  if (hhId == kNone) return;
  const Household& hh = w.household(hhId);
  if (hh.dissolved || hh.members.empty()) return;
  for (PersonId m : hh.members)
    if (w.person(m).ageYears(w.today) >= w.cfg.population.adultAge) return;
  const std::vector<PersonId> kids = hh.members;
  auto usable = [&](PersonId p) {
    if (p == kNone || !w.person(p).alive() || w.person(p).household == kNone || w.person(p).household == hhId) return false;
    if (w.person(p).ageYears(w.today) < w.cfg.population.adultAge) return false;
    return w.household(w.person(p).household).home != kNone;
  };
  // Kin first: grandparents, grown siblings, aunts and uncles.
  PersonId guardian = kNone;
  const Person& k0 = w.person(kids[0]);
  std::vector<PersonId> kin;
  for (PersonId par : {k0.mother, k0.father}) {
    if (par == kNone) continue;
    const Person& pp = w.person(par);
    kin.push_back(pp.mother);
    kin.push_back(pp.father);
    for (PersonId gp : {pp.mother, pp.father})
      if (gp != kNone)
        for (PersonId sib : w.person(gp).children)
          if (sib != par) kin.push_back(sib);
    for (PersonId sib : pp.children) kin.push_back(sib);
  }
  for (PersonId c : kin)
    if (usable(c)) {
      guardian = c;
      break;
    }
  HouseholdId target = guardian != kNone ? w.person(guardian).household : kNone;
  if (target == kNone) { // foster: the smallest household with a home and an adult
    size_t bestSize = 1000;
    for (const auto& h : w.households) {
      if (h.dissolved || h.home == kNone || h.id == hhId || h.members.empty()) continue;
      bool adult = false;
      for (PersonId m : h.members) adult = adult || w.person(m).ageYears(w.today) >= w.cfg.population.adultAge;
      if (adult && h.members.size() < bestSize) {
        bestSize = h.members.size();
        target = h.id;
      }
    }
  }
  if (target == kNone) return;
  const std::string family = w.household(target).familyName;
  for (PersonId k : kids) {
    joinHousehold(w, k, target);
    for (PersonId m : w.household(target).members)
      if (m != k) {
        Opinion& o = w.touch(m, k);
        if (o.familiarity < 0.4) o.familiarity = 0.4;
        Opinion& r = w.touch(k, m);
        if (r.familiarity < 0.4) r.familiarity = 0.4;
      }
  }
  std::string names;
  for (size_t i = 0; i < kids.size(); ++i)
    names += (i == 0 ? "" : i + 1 == kids.size() ? " and " : ", ") + w.nameOf(kids[i]);
  const TextRef ref = textList(simLine("fact.taken_in", {textKey("family", family)}), "people", kids);
  const FactId f = w.addFact(FactKind::MovedIn, 0.4, ref, names + " were taken in by the " + family + " family", kids);
  w.witness(f, w.household(target).members);
}

void emigrate(World& w, PersonId pid) {
  Person& p = w.person(pid);
  if (!p.alive() || p.soul != kNone) return;
  formMemoriesOf(w, pid);
  const FactId f = w.addFact(FactKind::MovedOut, 0.3, simLine("fact.left_town", {textPerson("name", pid)}),
                             w.nameOf(pid) + " left town", {pid});
  w.witness(f);
  if (w.eventFeed) {
    SimEvent e;
    e.kind = SimEventKind::LeftTown;
    e.subject = pid;
    e.household = p.household;
    e.fact = f;
    w.emit(std::move(e));
  }
  if (p.partner != kNone) w.person(p.partner).partner = kNone;
  p.partner = kNone;
  p.married = false;
  p.workplace = kNone;
  p.pregnancyDue = kNone;
  const HouseholdId was = p.household;
  leaveHousehold(w, pid);
  rehomeOrphans(w, was);
  w.person(pid).emigrated = true;
  w.thisYear.emigrants++;
  w.stats.emigrants++;
}

static double wageOf(const World& w, const Person& p) {
  const Building& b = w.building(p.workplace);
  const double mul = b.workplaceDef >= 0 ? w.cfg.town.workplaces[size_t(b.workplaceDef)].wageMultiplier : 1.0;
  const double career = 1.0 + w.cfg.career.wageStepPerLevel * double(std::max(1, careerLevelOf(w, p)) - 1);
  return w.cfg.economy.baseWagePerWeek * mul * (0.6 + p.education) * career;
}

int careerLevelOf(const World&, const Person& p) {
  if (p.workplace == kNone) return 0;
  // A new workplace (hired, or moved jobs) starts at level 1.
  return p.careerWorkplace == p.workplace ? std::max(1, std::min(p.careerLevel, 99)) : 1;
}

double performanceOf(const World& w, const Person& p) {
  if (p.workPerformance >= 0.0) return clamp01(p.workPerformance);
  const auto& k = w.cfg.career;
  return clamp01(k.npcConscientiousness * p.traits.conscientiousness + k.npcAmbition * p.traits.ambition +
                 k.npcEducation * p.education);
}

// Yearly: promotions and firings. The sim rolls both (COL-08); the player only
// sets how hard they work (PlayerApi::setWorkPerformance).
void yearlyCareers(World& w) {
  const auto& k = w.cfg.career;
  for (PersonId id : w.living) {
    Person& p = w.person(id);
    if (p.workplace == kNone) continue;
    if (p.careerWorkplace != p.workplace) {
      p.careerWorkplace = p.workplace;
      p.careerLevel = 1;
      p.careerSince = w.today;
      continue; // judged after a full year
    }
    const double perf = performanceOf(w, p);
    if (perf < k.fireBelow) {
      if (w.rng.chance(k.fireChance)) {
        const BuildingId was = p.workplace;
        p.workplace = kNone;
        p.careerLevel = 0;
        p.careerWorkplace = kNone;
        p.jobBarredUntil = w.today + k.jobBarDays;
        const FactId f = w.addFact(FactKind::Town, 0.3,
                                   simLine("fact.let_go", {textPerson("name", id), textBuilding("place", int32_t(was))}),
                                   w.nameOf(id) + " was let go from " + w.building(was).name, {id});
        w.witness(f);
      }
      continue;
    }
    if (perf >= k.promoteAbove && p.careerLevel < k.maxLevel &&
        w.today - p.careerSince >= k.yearsPerPromotion * kDaysPerYear && w.rng.chance(k.promoteChance)) {
      p.careerLevel++;
      p.careerSince = w.today;
      if (p.careerLevel >= 3) {
        const FactId f = w.addFact(
            FactKind::Town, 0.2 + 0.05 * p.careerLevel,
            simLine("fact.promoted", {textPerson("name", id), textBuilding("place", int32_t(p.workplace))}),
            w.nameOf(id) + " was promoted at " + w.building(p.workplace).name, {id});
        w.witness(f);
      }
    }
  }
}

void weeklyEconomy(World& w) {
  const auto& ec = w.cfg.economy;
  const auto& pc = w.cfg.population;
  const bool schoolOpen = w.school != kNone && w.building(w.school).open;
  for (PersonId id : w.living) {
    Person& p = w.person(id);
    const double age = p.ageYears(w.today);
    if (schoolOpen && age >= pc.schoolStartAge && age < pc.schoolEndAge)
      p.education = clamp01(p.education + ec.schoolEducationPerWeek * (0.5 + p.traits.intelligence) * p.educationEffort);
    if (p.workplace != kNone && p.household != kNone) {
      const double wage = wageOf(w, p);
      w.household(p.household).wealth += wage * (1.0 - ec.taxRate);
      w.treasury += wage * ec.taxRate;
    }
  }
  for (auto& h : w.households) {
    if (h.dissolved) continue;
    h.wealth -= ec.livingCostPerMemberPerWeek * double(h.members.size());
    if (h.wealth < 0) h.wealth = 0;
  }
}

void emitStage(World& w, const Building& b, BuildingStage before, BuildingStage after) {
  if (!w.eventFeed || before == after) return;
  SimEvent e;
  e.kind = SimEventKind::BuildingStage;
  e.building = b.id;
  e.household = b.occupant;
  e.stageBefore = before;
  e.stageAfter = after;
  e.text = b.name;
  w.emit(std::move(e));
}

static const char* stageLineId(BuildingStage s) {
  switch (s) {
    case BuildingStage::Pristine: return "fact.now_well_kept";
    case BuildingStage::Worn: return "fact.now_worn";
    case BuildingStage::Shabby: return "fact.now_shabby";
    case BuildingStage::Derelict: return "fact.now_derelict";
    case BuildingStage::Ruin: return "fact.now_ruin";
    case BuildingStage::EmptyLot: return "fact.now_empty_lot";
  }
  return "fact.now_derelict";
}

static void stageFact(World& w, Building& b, BuildingStage before, BuildingStage after) {
  emitStage(w, b, before, after);
  if (after <= before) return;
  if (after < BuildingStage::Derelict) return;
  std::string text = b.name + " is now " + toString(after);
  const FactId f = w.addFact(FactKind::Building, after >= BuildingStage::Ruin ? 0.45 : 0.25,
                             simLine(stageLineId(after), {textBuilding("place", int32_t(b.id))}), text, {});
  if (b.occupant != kNone) w.witness(f, w.household(b.occupant).members);
  if (after == BuildingStage::EmptyLot) {
    const bool hall = b.id == w.townHall;
    if (hall) {
      w.townHallLostOn = w.today;
      b.open = false;
    }
    // At Town Hall, sealed letters still waiting for their day are in the safe.
    for (auto& r : w.records)
      if (r.location == b.id && !r.permanent && !(hall && r.kind == RecordKind::DeadLetter && !r.delivered))
        r.destroyed = true;
  }
}

static void weeklyLandmarks(World& w);

void weeklyBuildings(World& w) {
  weeklyLandmarks(w);
  const auto& bc = w.cfg.buildings;
  const auto& ec = w.cfg.economy;
  for (auto& b : w.buildings) {
    const BuildingStage before = stageOf(w, b);
    if (before == BuildingStage::EmptyLot) continue;
    bool used = false;
    double repairBudget = 0, diligence = 0.5, costPerPoint = ec.publicRepairCostPerPoint;
    double* purse = nullptr;
    if (b.kind == BuildingKind::House) {
      used = b.occupant != kNone;
      if (used) {
        Household& h = w.household(b.occupant);
        purse = &h.wealth;
        double c = 0;
        int adults = 0;
        for (PersonId m : h.members)
          if (w.person(m).ageYears(w.today) >= w.cfg.population.adultAge) {
            c += w.person(m).traits.conscientiousness;
            ++adults;
          }
        diligence = adults ? c / adults : 0.2;
        costPerPoint = ec.houseRepairCostPerPoint;
      }
    } else {
      used = b.open;
      if (b.kind == BuildingKind::Cemetery || b.kind == BuildingKind::TownHall) used = w.population() > 0;
      if (used) purse = &w.treasury;
      diligence = 0.4 + w.culture.prosperity * 0.6;
    }
    b.condition -= used ? bc.decayOccupiedPerWeek : bc.decayEmptyPerWeek;
    bool repaired = false;
    if (used && purse && b.condition < bc.maintainTarget) {
      const double points = bc.repairPerWeek * (0.5 + diligence);
      repairBudget = points * costPerPoint;
      if (*purse >= repairBudget) {
        *purse -= repairBudget;
        b.condition += points;
        repaired = true;
      }
    }
    // A listed house (SIM-17): the town keeps it up when its people can't, or it stands empty.
    if (!repaired && b.listed && bc.treasuryKeepsListed && w.population() > 0 && b.condition < bc.maintainTarget) {
      const double cost = bc.repairPerWeek * ec.publicRepairCostPerPoint;
      if (w.treasury >= cost) {
        w.treasury -= cost;
        b.condition += bc.repairPerWeek;
      }
    }
    if (b.condition < 0) b.condition = 0;
    if (b.condition > 100) b.condition = 100;
    stageFact(w, b, before, stageOf(w, b));
  }
}

// Landmarks wear like public buildings and are kept up from the treasury while
// they're in use; natural ones (the falls, the lake) never change.
static void weeklyLandmarks(World& w) {
  const auto& bc = w.cfg.buildings;
  const size_t n = std::min(w.landmarks.size(), w.cfg.town.landmarks.size());
  for (size_t i = 0; i < n; ++i) {
    if (w.cfg.town.landmarks[i].natural) continue;
    Landmark& l = w.landmarks[i];
    const BuildingStage before = landmarkStage(w, l);
    if (before == BuildingStage::EmptyLot) continue;
    const bool used = l.open && w.population() > 0;
    l.condition -= used ? bc.decayOccupiedPerWeek : bc.decayEmptyPerWeek;
    if (used && l.condition < bc.maintainTarget) {
      const double diligence = 0.4 + w.culture.prosperity * 0.6; // as for other public buildings
      const double points = bc.repairPerWeek * (0.5 + diligence);
      const double cost = points * w.cfg.economy.publicRepairCostPerPoint;
      if (w.treasury >= cost) {
        w.treasury -= cost;
        l.condition += points;
      }
    }
    l.condition = std::max(0.0, std::min(100.0, l.condition));
    const BuildingStage after = landmarkStage(w, l);
    if (after > before && after >= BuildingStage::Derelict)
      w.addFact(FactKind::Building, after >= BuildingStage::Ruin ? 0.45 : 0.25,
                simLine(stageLineId(after), {textKey("place", l.name)}), l.name + " is now " + toString(after), {});
  }
}

static void openAndCloseLandmarks(World& w) {
  const int pop = w.population();
  const size_t n = std::min(w.landmarks.size(), w.cfg.town.landmarks.size());
  for (size_t i = 0; i < n; ++i) {
    const LandmarkDef& def = w.cfg.town.landmarks[i];
    if (def.natural) continue;
    Landmark& l = w.landmarks[i];
    const int need = l.open ? def.minPopulationToOpen : def.minPopulationToOpen + def.minPopulationToOpen / 10 + 1;
    BuildingStage st = landmarkStage(w, l);
    if ((st == BuildingStage::Ruin || st == BuildingStage::EmptyLot) && pop >= need &&
        w.treasury >= w.cfg.economy.rebuildLandmarkCost) {
      // The town grew back into it.
      w.treasury -= w.cfg.economy.rebuildLandmarkCost;
      l.condition = 80;
      w.addFact(FactKind::Building, 0.45, simLine("fact.rebuilt", {textKey("place", l.name)}), l.name + " was rebuilt",
                {});
      st = landmarkStage(w, l);
    }
    const bool standing = st != BuildingStage::Ruin && st != BuildingStage::EmptyLot;
    const bool shouldOpen = pop >= need && standing;
    if (shouldOpen == l.open) continue;
    l.open = shouldOpen;
    w.addFact(FactKind::Town, 0.6, simLine(shouldOpen ? "fact.opened" : "fact.closed", {textKey("place", l.name)}),
              l.name + (shouldOpen ? " opened its doors" : " closed down"), {});
  }
}

static void openAndClose(World& w) {
  openAndCloseLandmarks(w);
  const int pop = w.population();
  for (auto& b : w.buildings) {
    bool shouldOpen = b.open;
    if (b.kind == BuildingKind::Workplace) {
      const auto& def = w.cfg.town.workplaces[size_t(b.workplaceDef)];
      // Hysteresis: a closed business needs a bit more than the minimum to reopen.
      const int need = b.open ? def.minPopulationToOpen : def.minPopulationToOpen + def.minPopulationToOpen / 10 + 1;
      shouldOpen = pop >= need && habitable(w, b);
      // A business the player started stays open while its founder is around to run it.
      if (b.foundedBy != kNone && w.person(b.foundedBy).present()) shouldOpen = habitable(w, b);
    } else if (b.kind == BuildingKind::School) {
      int kids = 0;
      for (PersonId id : w.living) {
        const double a = w.person(id).ageYears(w.today);
        if (a >= w.cfg.population.schoolStartAge && a < w.cfg.population.schoolEndAge) ++kids;
      }
      const int need = b.open ? w.cfg.town.schoolMinChildren : w.cfg.town.schoolMinChildren + 3;
      shouldOpen = kids >= need && habitable(w, b);
    } else {
      continue;
    }
    if (shouldOpen != b.open) {
      b.open = shouldOpen;
      const FactId f =
          w.addFact(FactKind::Town, 0.6,
                    simLine(shouldOpen ? "fact.opened" : "fact.closed", {textBuilding("place", int32_t(b.id))}),
                    b.name + (shouldOpen ? " opened its doors" : " closed down"), {});
      (void)f;
    }
  }
  bool clinic = false;
  for (const auto& b : w.buildings)
    if (b.kind == BuildingKind::Workplace && b.open &&
        w.cfg.town.workplaces[size_t(b.workplaceDef)].name == w.cfg.health.clinicWorkplace)
      clinic = true;
  w.clinicOpen = clinic;
}

static void jobMarket(World& w) {
  const auto& pc = w.cfg.population;
  std::vector<int> used(w.buildings.size(), 0);
  for (PersonId id : w.living) {
    Person& p = w.person(id);
    if (p.workplace == kNone) continue;
    const Building& b = w.building(p.workplace);
    if (!b.open) {
      p.workplace = kNone;
      p.laidOffOn = w.today; // the place closed under them
    } else if (p.ageYears(w.today) >= pc.retireAge) p.workplace = kNone;
    else used[size_t(p.workplace)]++;
  }
  std::vector<PersonId> seekers;
  for (PersonId id : w.living) {
    const Person& p = w.person(id);
    const double age = p.ageYears(w.today);
    if (p.workplace == kNone && age >= pc.adultAge && age < pc.retireAge &&
        (p.jobBarredUntil == kNone || w.today >= p.jobBarredUntil))
      seekers.push_back(id);
  }
  std::stable_sort(seekers.begin(), seekers.end(), [&](PersonId a, PersonId b) {
    const Person& x = w.person(a);
    const Person& y = w.person(b);
    // SIM-23: the player gets the first look at openings, so a life with poor
    // grades still finds work (the lowest jobs ask for no schooling).
    const bool px = x.soul != kNone && x.soul == w.playerSoul;
    const bool py = y.soul != kNone && y.soul == w.playerSoul;
    if (px != py) return px;
    return x.education * (0.5 + x.traits.ambition) > y.education * (0.5 + y.traits.ambition);
  });
  for (PersonId id : seekers) {
    Person& p = w.person(id);
    BuildingId best = kNone;
    double bestWage = -1;
    for (const auto& b : w.buildings) {
      if (b.kind != BuildingKind::Workplace || !b.open) continue;
      const auto& def = w.cfg.town.workplaces[size_t(b.workplaceDef)];
      if (used[size_t(b.id)] >= def.jobSlots || p.education < def.minEducation) continue;
      if (def.wageMultiplier > bestWage) {
        bestWage = def.wageMultiplier;
        best = b.id;
      }
    }
    if (best != kNone) {
      p.workplace = best;
      // A hiring starts a career there afresh, even at a place worked before.
      p.careerWorkplace = best;
      p.careerLevel = 1;
      p.careerSince = w.today;
      used[size_t(best)]++;
    }
  }
}

// SIM-23: PlayerApi::applyForJob. Hired if there's a free slot; if the place is
// full, only by outdoing its weakest worker (who is let go). No random draws.
bool applyForJob(World& w, PersonId pid, BuildingId at) {
  const auto& pc = w.cfg.population;
  if (at < 0 || at >= BuildingId(w.buildings.size())) return false;
  const Building& b = w.building(at);
  if (b.kind != BuildingKind::Workplace || !b.open || b.workplaceDef < 0) return false;
  Person& me = w.person(pid);
  const double age = me.ageYears(w.today);
  if (!me.alive() || age < pc.adultAge || age >= pc.retireAge || me.workplace == at) return false;
  if (me.jobBarredUntil != kNone && w.today < me.jobBarredUntil) return false;
  const auto& def = w.cfg.town.workplaces[size_t(b.workplaceDef)];
  if (me.education < def.minEducation) return false;
  int taken = 0;
  PersonId weakest = kNone;
  double weakestPerf = 2.0;
  for (PersonId id : w.living) {
    const Person& o = w.person(id);
    if (o.workplace != at || id == pid) continue;
    if (o.ageYears(w.today) >= pc.retireAge) continue; // retiring at the year's market: not a slot
    ++taken;
    const double perf = performanceOf(w, o);
    if (perf < weakestPerf) {
      weakestPerf = perf;
      weakest = id;
    }
  }
  if (taken >= def.jobSlots) {
    if (weakest == kNone || performanceOf(w, me) <= weakestPerf) return false;
    Person& out = w.person(weakest);
    out.workplace = kNone;
    out.careerLevel = 0;
    out.careerWorkplace = kNone;
    out.laidOffOn = w.today;
    const FactId lf = w.addFact(FactKind::Town, 0.2,
                                simLine("fact.lost_place", {textPerson("name", weakest), textBuilding("place", int32_t(b.id))}),
                                w.nameOf(weakest) + " lost a place at " + b.name, {weakest});
    w.witness(lf);
  }
  Person& p = w.person(pid);
  p.workplace = at;
  p.careerWorkplace = at;
  p.careerLevel = 1;
  p.careerSince = w.today;
  const FactId f = w.addFact(FactKind::Town, 0.25,
                             simLine("fact.taken_on", {textPerson("name", pid), textBuilding("place", int32_t(b.id))}),
                             w.nameOf(pid) + " was taken on at " + b.name, {pid}, p.soul);
  w.witness(f);
  return true;
}

static BuildingId buildOrRebuildHouse(World& w) {
  const auto& ec = w.cfg.economy;
  for (auto& b : w.buildings) {
    if (b.kind != BuildingKind::House || b.occupant != kNone || b.owner != kNone || habitable(w, b)) continue;
    if (w.treasury < ec.rebuildHouseCost) return kNone;
    w.treasury -= ec.rebuildHouseCost;
    const BuildingStage before = stageOf(w, b);
    if (before == BuildingStage::EmptyLot) {
      b.generation++;
      b.pastOwners.clear();
      b.builtOn = w.today;
      b.listed = false; // a new house on the lot
      b.listedOn = kNone;
    }
    b.condition = 80;
    emitStage(w, b, before, stageOf(w, b));
    w.addFact(FactKind::Building, 0.35, simLine("fact.rebuilt", {textBuilding("place", int32_t(b.id))}),
              b.name + " was rebuilt", {});
    return b.id;
  }
  int houses = 0;
  for (const auto& b : w.buildings) houses += b.kind == BuildingKind::House;
  if (houses >= w.cfg.town.maxHouses || w.treasury < ec.newHouseCost) return kNone;
  w.treasury -= ec.newHouseCost;
  Building b;
  b.id = BuildingId(w.buildings.size());
  b.kind = BuildingKind::House;
  // The town plan's next growth lot, in order; past its end, more of New Road.
  const int grown = houses - w.cfg.town.houses;
  const auto& plan = w.cfg.town.newHouseAddresses;
  if (grown >= 0 && size_t(grown) < plan.size()) b.name = plan[size_t(grown)];
  else
    for (int n = houses;; ++n) { // more of New Road, never a name already standing or planned
      b.name = std::to_string(2 + 2 * n) + " New Road";
      bool taken = std::find(plan.begin(), plan.end(), b.name) != plan.end();
      for (const auto& other : w.buildings) taken = taken || other.name == b.name;
      if (!taken) break;
    }
  b.condition = 95;
  b.builtOn = w.today;
  w.buildings.push_back(b);
  emitStage(w, w.buildings.back(), BuildingStage::EmptyLot, stageOf(w, w.buildings.back()));
  w.addFact(FactKind::Building, 0.35, simLine("fact.built", {textBuilding("place", int32_t(b.id))}), b.name + " was built",
            {});
  return b.id;
}

static void housing(World& w) {
  // Ruined homes are abandoned.
  for (auto& h : w.households) {
    if (h.dissolved || h.home == kNone) continue;
    if (!habitable(w, w.building(h.home))) {
      if (w.eventFeed) {
        SimEvent e;
        e.kind = SimEventKind::Moved;
        e.household = h.id;
        e.subject = h.members.empty() ? kNone : h.members[0];
        e.fromBuilding = h.home; // building stays kNone: homeless until a house is found
        w.emit(std::move(e));
      }
      w.building(h.home).occupant = kNone;
      h.home = kNone;
    }
  }
  // Homeless households look for a place, the town builds if it can.
  for (auto& h : w.households) {
    if (h.dissolved || h.home != kNone || h.members.empty()) continue;
    BuildingId house = findFreeHouse(w);
    if (house == kNone) house = buildOrRebuildHouse(w);
    if (house != kNone) moveHousehold(w, h.id, house);
  }
  // Couples lodging with family get a place of their own if one can be found or built.
  for (PersonId id : std::vector<PersonId>(w.living)) {
    const Person& f = w.person(id);
    if (f.sex != Sex::Female || f.partner == kNone || f.household == kNone) continue;
    const Household& h = w.household(f.household);
    bool others = h.home == kNone;
    for (PersonId m : h.members) {
      const Person& o = w.person(m);
      if (m != id && m != f.partner && o.mother != id && o.father != id &&
          o.ageYears(w.today) >= w.cfg.population.adultAge)
        others = true;
    }
    if (!others) continue;
    BuildingId house = findFreeHouse(w);
    if (house == kNone) house = buildOrRebuildHouse(w);
    if (house == kNone) break;
    const PersonId partner = f.partner;
    const std::vector<PersonId> kids = f.children;
    const HouseholdId nh = newHouseholdFor(w, id, w.person(partner).lastName);
    joinHousehold(w, partner, nh);
    for (PersonId k : kids)
      if (w.person(k).alive() && w.person(k).ageYears(w.today) < 18) joinHousehold(w, k, nh);
    moveHousehold(w, nh, house);
  }
  // Grown children move out when there's a free house.
  const std::vector<PersonId> snapshot = w.living;
  for (PersonId id : snapshot) {
    Person& p = w.person(id);
    if (p.partner != kNone || p.household == kNone || p.ageYears(w.today) < 21) continue;
    const Household& h = w.household(p.household);
    if (h.members.size() < 2) continue;
    if (!w.rng.chance(0.15 + 0.3 * p.traits.ambition)) continue;
    const BuildingId house = findFreeHouse(w);
    if (house == kNone) break;
    const HouseholdId nh = newHouseholdFor(w, id, p.lastName);
    moveHousehold(w, nh, house);
  }
}

static void immigration(World& w) {
  const auto& pc = w.cfg.population;
  if (w.population() < pc.immigrationMinPopulation) return;
  const double appeal = std::min(1.0, double(w.population()) / std::max(1, pc.immigrationFullPopulation));
  const double expected =
      pc.immigrationFamiliesPerYear * (0.5 + w.culture.prosperity) * (1.0 - w.culture.fear) * appeal;
  int families = int(expected);
  if (w.rng.chance(expected - families)) ++families;
  for (int i = 0; i < families; ++i) {
    const BuildingId house = findFreeHouse(w);
    if (house == kNone) return;
    const std::string family = w.rng.pick(w.cfg.names.family);
    const HouseholdId hh = w.addHousehold(family, kNone, w.cfg.economy.startingWealthPerHousehold);
    const Sex s = w.rng.chance(0.5) ? Sex::Male : Sex::Female;
    const PersonId a = spawnPerson(w, s, w.today - yearsToDays(w.rng.uniform(20, 40)), family, hh);
    w.person(a).education = clamp01(w.person(a).traits.intelligence * w.rng.uniform(0.5, 1.0));
    std::vector<PersonId> members{a};
    if (w.rng.chance(0.7)) {
      const Sex s2 = s == Sex::Male ? Sex::Female : Sex::Male;
      const PersonId b = spawnPerson(w, s2, w.person(a).birthDay + yearsToDays(w.rng.uniform(-4, 4)), family, hh);
      w.person(b).education = clamp01(w.person(b).traits.intelligence * w.rng.uniform(0.5, 1.0));
      w.person(a).partner = b;
      w.person(b).partner = a;
      w.person(a).married = w.person(b).married = true;
      for (auto pr : {std::make_pair(a, b), std::make_pair(b, a)}) {
        Opinion& o = w.touch(pr.first, pr.second);
        o.affinity = 0.6;
        o.familiarity = 0.9;
        o.romance = 0.8;
      }
      members.push_back(b);
      const PersonId mom = s == Sex::Female ? a : b;
      const PersonId dad = s == Sex::Female ? b : a;
      const int kids = w.rng.range(0, 2);
      for (int k = 0; k < kids; ++k) {
        const Sex kidSex = w.rng.chance(0.5) ? Sex::Male : Sex::Female;
        const Day kidBirth = w.today - yearsToDays(w.rng.uniform(0, 12));
        const PersonId c = spawnPerson(w, kidSex, kidBirth, family, hh);
        w.person(c).mother = mom;
        w.person(c).father = dad;
        w.person(mom).children.push_back(c);
        w.person(dad).children.push_back(c);
        for (PersonId par : {mom, dad}) {
          w.touch(par, c).affinity = 0.7;
          w.touch(par, c).familiarity = 0.8;
          w.touch(c, par).affinity = 0.6;
          w.touch(c, par).familiarity = 0.8;
        }
        members.push_back(c);
      }
    }
    moveHousehold(w, hh, house);
    const FactId f = w.addFact(FactKind::MovedIn, 0.4, simLine("fact.family_moved_to_town", {textKey("family", family)}),
                               "The " + family + " family moved to town", members);
    w.witness(f);
    w.thisYear.immigrants += int(members.size());
    w.stats.immigrants += int(members.size());
    w.refreshLiving();
  }
}

static void emigration(World& w) {
  const auto& pc = w.cfg.population;
  // Households with no home of their own may give up on the town.
  for (auto& h : w.households) {
    if (h.dissolved || h.home != kNone || h.members.empty()) continue;
    bool hasPlayer = false;
    for (PersonId m : h.members) hasPlayer = hasPlayer || w.person(m).soul != kNone;
    if (hasPlayer || !w.rng.chance(pc.emigrationHomelessPerYear)) continue;
    const std::vector<PersonId> members = h.members;
    for (PersonId m : members) emigrate(w, m);
  }
  // Young singles leave a fearful or poor town.
  const std::vector<PersonId> snapshot = w.living;
  for (PersonId id : snapshot) {
    const Person& p = w.person(id);
    if (!p.alive() || p.partner != kNone || p.soul != kNone) continue;
    const double age = p.ageYears(w.today);
    if (age < 18 || age > 40) continue;
    double chance = pc.emigrationFearPerYear * w.culture.fear * 2.0;
    if (p.workplace == kNone) chance += pc.emigrationPovertyPerYear * (1.5 - w.culture.prosperity);
    if (w.rng.chance(chance)) emigrate(w, id);
  }
  w.refreshLiving();
}

// Town Hall burns down, rarely (Allegedly, SIM-16); the town rebuilds it once the
// lot has stood empty long enough, however it was lost (fire, or neglect in an
// emptied town). The archive goes with it, not the Almanac. Yearly, after the
// town's founding (Simulation::step), never during generateTown.
void townHallFate(World& w) {
  if (w.townHall == kNone || w.population() == 0) return;
  Building& b = w.building(w.townHall);
  const auto& bc = w.cfg.buildings;
  const BuildingStage before = stageOf(w, b);
  if (before == BuildingStage::EmptyLot) {
    const double cost = w.cfg.economy.rebuildTownHallCost;
    if (w.townHallLostOn == kNone || w.today - w.townHallLostOn < Day(bc.townHallRebuildYears) * kDaysPerYear ||
        w.treasury < cost)
      return;
    w.treasury -= cost;
    b.condition = 100.0;
    b.open = true;
    b.generation++; // a new building on the old site
    b.pastOwners.clear();
    b.builtOn = w.today;
    w.townHallLostOn = kNone;
    emitStage(w, b, before, stageOf(w, b));
    w.witness(w.addFact(FactKind::Town, 0.5, simLine("fact.town_hall_rebuilt", {textBuilding("place", int32_t(b.id))}),
                        b.name + " was rebuilt", {}), w.living);
    return;
  }
  if (bc.townHallFireChancePerYear <= 0 || !w.rng.chance(bc.townHallFireChancePerYear)) return;
  w.witness(w.addFact(FactKind::Town, 0.7, simLine("fact.town_hall_burned", {textBuilding("place", int32_t(b.id))}),
                      b.name + " burned down", {}), w.living); // the whole town sees the smoke
  b.condition = 0.0;
  b.open = false;
  w.townHallLostOn = w.today;
  emitStage(w, b, before, stageOf(w, b)); // the fire is the fact; the archive goes with the lot
  // Sealed letters still waiting for their day are in the safe (a loop depends on them).
  for (auto& r : w.records)
    if (r.location == b.id && !r.permanent && !(r.kind == RecordKind::DeadLetter && !r.delivered)) r.destroyed = true;
}

// The house's longest resident, as near as the town can tell: the eldest of the
// household living there, else whoever lived there last.
static PersonId longestResident(const World& w, const Building& b) {
  PersonId best = kNone;
  if (b.occupant != kNone)
    for (PersonId m : w.household(b.occupant).members)
      if (w.person(m).alive() && (best == kNone || w.person(m).birthDay < w.person(best).birthDay)) best = m;
  if (best == kNone && !b.pastOwners.empty()) best = b.pastOwners.back();
  return best;
}

// Heritage listing (SIM-17): now and then the town puts one old, well-kept,
// lived-in house on its historic register, with a permanent plaque by the door.
void heritageListing(World& w) {
  const auto& bc = w.cfg.buildings;
  if (w.population() == 0 || bc.heritageListChancePerYear <= 0) return;
  if (!w.rng.chance(bc.heritageListChancePerYear)) return;
  std::vector<BuildingId> eligible;
  for (const Building& b : w.buildings) {
    if (b.kind != BuildingKind::House || b.listed || b.occupant == kNone) continue;
    if (stageOf(w, b) > BuildingStage::Worn) continue;
    if (w.today - b.builtOn < Day(bc.heritageMinAgeYears) * kDaysPerYear) continue;
    eligible.push_back(b.id);
  }
  if (eligible.empty()) return;
  const BuildingId id = w.rng.pick(eligible);
  Building& b = w.building(id);
  b.listed = true;
  b.listedOn = w.today;
  const PersonId resident = longestResident(w, b);
  const std::vector<PersonId>& home = w.household(b.occupant).members;
  const FactId f = w.addFact(FactKind::Building, 0.45, simLine("fact.heritage_listed", {textBuilding("place", int32_t(id))}),
                             b.name + " was put on the town's historic register", home);
  w.witness(f);
  std::string text;
  if (!narrHeritagePlaque(w, id, resident, text)) {
    TextCtx c;
    c.subject = resident;
    c.house = id;
    c.yearDay = w.today;
    c.bornDay = b.builtOn;
    text = expandText(w, "HISTORIC REGISTER\n{house}. Built {born}. Listed {year}. Longest at home here: {name}.", c);
  }
  const RecordId r = w.addRecord(RecordKind::HeritagePlaque, resident, kNone, id, text, {f});
  w.record(r).permanent = true;
}

void yearlyTown(World& w) {
  openAndClose(w);
  yearlyCareers(w);
  jobMarket(w);
  housing(w);
  immigration(w);
  emigration(w);
}


// ---- calendar, weather and pets (NAR-11) ------------------------------------

static int dayOfYearOf(Day d) { return int(((d % kDaysPerYear) + kDaysPerYear) % kDaysPerYear); }

// "12 River Street" is on "River Street".
static bool addressOnStreet(const std::string& address, const std::string& street) {
  size_t i = 0;
  while (i < address.size() && address[i] >= '0' && address[i] <= '9') ++i;
  return i > 0 && i + 1 < address.size() && address[i] == ' ' && address.compare(i + 1, std::string::npos, street) == 0;
}

bool townEventOn(const World& w, const std::string& name) {
  const int doy = dayOfYearOf(w.today);
  for (const TownEventDef& e : w.cfg.calendar.events) {
    if (e.name != name) continue;
    if (doy < e.startDayOfYear || doy >= e.startDayOfYear + e.lengthDays) return false;
    const auto it = w.townEventsHeld.find(name);
    return it != w.townEventsHeld.end() && it->second >= w.today - (doy - e.startDayOfYear);
  }
  return false;
}

// The river rises: houses on the flood streets take damage and their people live it.
static void flood(World& w) {
  const auto& kc = w.cfg.calendar;
  w.floodUntil = w.today + kc.floodDays;
  std::vector<PersonId> actors;
  for (Building& b : w.buildings) {
    if (b.kind != BuildingKind::House) continue;
    bool wet = false;
    for (const std::string& st : kc.floodStreets) wet = wet || addressOnStreet(b.name, st);
    if (!wet) continue;
    b.condition = std::max(0.0, b.condition - kc.floodHouseDamage);
    if (b.occupant == kNone) continue;
    for (PersonId m : w.household(b.occupant).members)
      if (w.person(m).present()) actors.push_back(m);
  }
  std::string where;
  for (size_t i = 0; i < kc.floodStreets.size(); ++i)
    where += (i == 0 ? "" : i + 1 == kc.floodStreets.size() ? " and " : ", ") + kc.floodStreets[i];
  const TextRef ref = kc.floodStreets.empty() ? simLine("fact.flood_low_streets")
                                              : textKeys(simLine("fact.flood"), "streets", kc.floodStreets);
  const FactId f = w.addFact(FactKind::Town, 0.6, ref,
                             "The river flooded " + (where.empty() ? std::string("the low streets") : where), actors);
  w.witness(f);
}

void weeklyTownLife(World& w) {
  const auto& kc = w.cfg.calendar;
  const int doy = dayOfYearOf(w.today);
  // Calendar events: held once a year when their window opens, if the town is big enough.
  for (const TownEventDef& e : kc.events) {
    if (doy < e.startDayOfYear || doy >= e.startDayOfYear + e.lengthDays) continue;
    const Day windowStart = w.today - (doy - e.startDayOfYear);
    const auto it = w.townEventsHeld.find(e.name);
    if (it != w.townEventsHeld.end() && it->second >= windowStart) continue; // already on this year
    if (w.population() < e.minPopulation) continue; // too small a town this week
    w.townEventsHeld[e.name] = w.today;
    w.addFact(FactKind::Town, 0.3, simLine("fact.town_event_held", {textKey("event", e.title)}), e.title + " was held", {});
  }
  // Weather: exactly one World::rng draw per week, whatever the season or the town.
  // u < storm chance is a storm (for the week); u < chance x floodShareOfStorms also floods.
  const int season = doy / (kDaysPerYear / 4); // 0 spring .. 3 winter
  const double chance = season == 0 ? kc.stormChanceSpring : season == 1 ? kc.stormChanceSummer
                      : season == 2 ? kc.stormChanceAutumn : kc.stormChanceWinter;
  const double u = w.rng.uniform();
  if (u < chance) {
    w.stormUntil = w.today + kDaysPerWeek;
    if (u < chance * kc.floodShareOfStorms) {
      if (w.floodUntil != kNone && w.today < w.floodUntil) w.floodUntil = w.today + kc.floodDays; // still under water
      else flood(w);
    }
  }
  // Pets: one dies when its days are up; once a year, households may take one in.
  for (Household& h : w.households)
    if (h.petDiesOn != kNone && w.today >= h.petDiesOn) {
      h.petDiesOn = kNone;
      h.petDiedOn = w.today;
    }
  if (w.today % kDaysPerYear == 0) {
    const auto& pc = w.cfg.pets;
    for (Household& h : w.households) {
      if (h.dissolved || h.home == kNone || h.members.empty() || h.petDiesOn != kNone) continue;
      if (!w.rng.chance(pc.chancePerYear)) continue;
      const double years = w.rng.uniform(pc.lifespanYearsMin, pc.lifespanYearsMax);
      h.petDiesOn = w.today + std::max(Day(kDaysPerWeek), yearsToDays(years));
      if (!h.hasFlag("pet")) h.flags.push_back("pet");
    }
  }
}

} // namespace sys
} // namespace ih
