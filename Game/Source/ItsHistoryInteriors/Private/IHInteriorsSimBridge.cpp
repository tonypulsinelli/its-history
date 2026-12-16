// Fills ihi::House from the sim's const World (Interiors studio, INT-03). It's History, a game by Apoth/TP.
#include "IHInteriorsSimBridge.h"

#include <algorithm>

namespace ihint {

namespace {

bool contains(const std::vector<ih::PersonId>& v, ih::PersonId id) {
  return std::find(v.begin(), v.end(), id) != v.end();
}

bool validPerson(const ih::World& w, ih::PersonId id) { return id >= 0 && size_t(id) < w.people.size(); }

} // namespace

const char* recordKindId(ih::RecordKind k) {
  switch (k) {
    case ih::RecordKind::BirthRecord: return "BirthRecord";
    case ih::RecordKind::DeathRecord: return "DeathRecord";
    case ih::RecordKind::MarriageRecord: return "MarriageRecord";
    case ih::RecordKind::Deed: return "Deed";
    case ih::RecordKind::Newspaper: return "Newspaper";
    case ih::RecordKind::Diary: return "Diary";
    case ih::RecordKind::Letter: return "Letter";
    case ih::RecordKind::DeadLetter: return "DeadLetter";
    case ih::RecordKind::Headstone: return "Headstone";
    case ih::RecordKind::Almanac: return "Almanac";
    case ih::RecordKind::Will: return "Will";
  }
  return "";
}

SimBridge::SimBridge(const ih::World& w) : w_(w) {
  for (const ih::Record& r : w.records)
    if (r.location >= 0) recordsAt_[r.location].push_back(r.id);
  for (const ih::Person& p : w.people)
    if (p.deathDay != ih::kNone && p.homeAtDeath >= 0) diedAt_[p.homeAtDeath].push_back(p.id);
}

bool SimBridge::isHouse(ih::BuildingId id) const {
  return id >= 0 && size_t(id) < w_.buildings.size() && w_.buildings[size_t(id)].kind == ih::BuildingKind::House;
}

ih::PersonId SimBridge::currentSelf() const {
  if (w_.playerSoul < 0 || size_t(w_.playerSoul) >= w_.souls.size()) return ih::kNone;
  return w_.soul(w_.playerSoul).current;
}

std::vector<ih::PersonId> SimBridge::aliveMembers(const ih::Building& b) const {
  std::vector<ih::PersonId> out;
  if (b.occupant < 0 || size_t(b.occupant) >= w_.households.size()) return out;
  const ih::Household& h = w_.household(b.occupant);
  if (h.dissolved) return out;
  for (ih::PersonId m : h.members)
    if (validPerson(w_, m) && w_.person(m).alive()) out.push_back(m);
  return out;
}

ihi::Occupant SimBridge::occupant(const ih::Person& p, ih::Day asOf) const {
  ihi::Occupant o;
  o.age = int(p.ageYears(asOf));
  o.conscientiousness = p.traits.conscientiousness;
  o.intelligence = p.traits.intelligence;
  o.ambition = p.traits.ambition;
  o.sociability = p.traits.sociability;
  o.romanticism = p.traits.romanticism;
  o.lifestyle = p.lifestyle;
  o.education = p.education;
  if (p.workplace >= 0 && size_t(p.workplace) < w_.buildings.size()) o.job = w_.building(p.workplace).name;
  o.player = p.id == currentSelf();
  return o;
}

bool SimBridge::isPastSelf(const ih::Building& b) const {
  if (w_.playerSoul < 0 || size_t(w_.playerSoul) >= w_.souls.size()) return false;
  const ih::Soul& soul = w_.soul(w_.playerSoul);
  // Every home an incarnation lived in, children included, in this generation of the house.
  for (const ih::HomeRef& h : soul.homes)
    if (h.building == b.id && h.generation == b.generation && h.incarnation != soul.current) return true;
  // Adults who owned it (pastOwners is cleared when the lot is rebuilt, so this generation only).
  for (ih::PersonId o : b.pastOwners)
    if (validPerson(w_, o) && w_.person(o).soul == w_.playerSoul && o != soul.current) return true;
  return false;
}

bool SimBridge::hadChildren(const ih::Building& b, const std::vector<ih::PersonId>& members) const {
  // The sim doesn't record where a child grew up, so: a child lives here now, or one of the
  // adults who lived here (this generation) had a child born after the house was built.
  // The town's first houses (generation 0, built on day 0) count children born before founding.
  for (ih::PersonId m : members)
    if (w_.person(m).ageYears(w_.today) < double(w_.cfg.population.adultAge)) return true;
  auto bornHere = [&](ih::PersonId parent) {
    if (!validPerson(w_, parent)) return false;
    for (ih::PersonId c : w_.person(parent).children)
      if (validPerson(w_, c) && (b.generation == 0 || w_.person(c).birthDay >= b.builtOn)) return true;
    return false;
  };
  for (ih::PersonId o : b.pastOwners)
    if (bornHere(o)) return true;
  for (ih::PersonId m : members)
    if (bornHere(m)) return true;
  return false;
}

int SimBridge::daysSinceDeath(const ih::Building& b, const std::vector<ih::PersonId>& members) const {
  const auto it = diedAt_.find(b.id);
  if (it == diedAt_.end()) return -1;
  int best = -1;
  for (ih::PersonId d : it->second) {
    const ih::Person& dead = w_.person(d);
    if (dead.deathDay < b.builtOn) continue; // an earlier generation of the house
    bool ours = members.empty();          // an empty house: whoever died here last
    for (ih::PersonId m : members) {
      const ih::Person& p = w_.person(m);
      // The dead have left the household, so "this household" = close family of someone here.
      if (p.latePartner == d || p.partner == d || p.mother == d || p.father == d || dead.mother == m ||
          dead.father == m || (dead.mother >= 0 && dead.mother == p.mother) || (dead.father >= 0 && dead.father == p.father))
        ours = true;
    }
    if (!ours) continue;
    const int days = int(w_.today - dead.deathDay);
    if (days >= 0 && (best < 0 || days < best)) best = days;
  }
  return best;
}

void SimBridge::fillLastTags(const ih::Building& b, const ihi::Tuning& tuning, ihi::House& out) const {
  // TODO(Sim, INT-03): the sim doesn't remember the household that last lived here, or the
  // day it left. Rebuilt from Building::pastOwners: the last adult owner, their partner, and
  // their children under 18, as they were on the day the owner died here (or today if they
  // moved out). Jobs of the dead are gone (death clears Person::workplace) and a dissolved
  // household's wealth is 0, so job_* and wealthy/poor tags can be lost. Ask: a snapshot per
  // building (last household id, day it left), or ihi::tagsFor stored at the move-out.
  if (b.pastOwners.empty()) return;
  const ih::PersonId lastId = b.pastOwners.back();
  if (!validPerson(w_, lastId)) return;
  const ih::Person& last = w_.person(lastId);
  const ih::Day asOf = (last.deathDay != ih::kNone && last.homeAtDeath == b.id) ? last.deathDay : w_.today;
  auto aliveOn = [&](const ih::Person& p) {
    return p.birthDay <= asOf && (p.deathDay == ih::kNone || p.deathDay >= asOf);
  };

  ihi::House prev;
  prev.recipe = out.recipe;
  prev.buildingId = out.buildingId;
  prev.generation = out.generation;
  prev.wear = out.wear;
  prev.occupants.push_back(occupant(last, asOf));
  prev.occupants.back().player = false;
  const ih::PersonId partner = last.partner != ih::kNone ? last.partner : last.latePartner;
  if (validPerson(w_, partner) && contains(b.pastOwners, partner) && aliveOn(w_.person(partner))) {
    prev.occupants.push_back(occupant(w_.person(partner), asOf));
    prev.occupants.back().player = false;
    prev.married = last.married || w_.person(partner).married;
  }
  for (ih::PersonId c : last.children) {
    if (!validPerson(w_, c)) continue;
    const ih::Person& child = w_.person(c);
    if (!aliveOn(child) || child.ageYears(asOf) >= double(w_.cfg.population.adultAge)) continue;
    prev.occupants.push_back(occupant(child, asOf));
    prev.occupants.back().player = false;
  }
  if (last.household >= 0 && size_t(last.household) < w_.households.size() && !w_.household(last.household).dissolved)
    prev.wealth = w_.household(last.household).wealth;
  prev.hadChildren = out.hadChildren;
  out.lastTags = ihi::tagsFor(prev, tuning);
}

bool SimBridge::fill(ih::BuildingId id, const ihi::Tuning& tuning, ihi::House& out) const {
  if (!isHouse(id)) return false;
  const ih::Building& b = w_.building(id);
  out.buildingId = id;
  out.generation = b.generation;
  out.wear = std::min(100.0, std::max(0.0, 100.0 - b.condition));
  out.occupants.clear();
  out.records.clear();
  out.lastTags.clear();
  out.married = false;
  out.wealth = ihi::House().wealth;

  const std::vector<ih::PersonId> members = aliveMembers(b);
  for (ih::PersonId m : members) {
    const ih::Person& p = w_.person(m);
    out.occupants.push_back(occupant(p, w_.today));
    out.married = out.married || p.married;
  }
  if (!members.empty()) out.wealth = w_.household(b.occupant).wealth;
  out.daysSinceDeath = daysSinceDeath(b, members);
  out.pastSelf = isPastSelf(b);
  out.hadChildren = hadChildren(b, members);

  const auto rec = recordsAt_.find(id);
  if (rec != recordsAt_.end()) {
    for (ih::RecordId r : rec->second) {
      const ih::Record& record = w_.record(r);
      ihi::RecordIn in;
      in.id = record.id;
      in.kind = recordKindId(record.kind);
      in.destroyed = record.destroyed;
      in.byOccupant = record.author >= 0 && contains(members, record.author);
      out.records.push_back(in);
    }
  }
  if (members.empty()) fillLastTags(b, tuning, out);
  return true;
}

uint64_t SimBridge::signature(ih::BuildingId id, int stage) const {
  if (!isHouse(id)) return 0;
  const ih::Building& b = w_.building(id);
  uint64_t h = ihi::mix(0x494E5430334B4559ull, uint64_t(int64_t(id)));
  h = ihi::mix(h, uint64_t(int64_t(stage)));
  h = ihi::mix(h, uint64_t(int64_t(b.generation)));
  h = ihi::mix(h, uint64_t(int64_t(b.occupant)));
  for (ih::PersonId m : aliveMembers(b)) h = ihi::mix(h, uint64_t(int64_t(m)));
  h = ihi::mix(h, uint64_t(int64_t(currentSelf())));
  h = ihi::mix(h, isPastSelf(b) ? 1u : 0u);
  const auto rec = recordsAt_.find(id);
  if (rec != recordsAt_.end())
    for (ih::RecordId r : rec->second)
      h = ihi::mix(h, uint64_t(int64_t(r)) * 2u + (w_.record(r).destroyed ? 1u : 0u));
  return h;
}

} // namespace ihint
