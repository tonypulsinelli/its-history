#include "Invariants.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace ih;

namespace qa {

void Violations::add(const std::string& rule, const std::string& detail) {
  Kind& k = byRule[rule];
  ++k.count;
  if (k.examples.size() < 3) k.examples.push_back(detail);
}

int Violations::total() const {
  int n = 0;
  for (const auto& kv : byRule) n += kv.second.count;
  return n;
}

bool hasAchievement(const Soul& s, const std::string& name) {
  return std::find(s.achievements.begin(), s.achievements.end(), name) != s.achievements.end();
}

static bool finite(double d) { return std::isfinite(d); }
static std::string day(const World& w) { return "day " + std::to_string(w.today) + " (" + w.yearLabel() + ")"; }
static bool validPerson(const World& w, PersonId p) { return p >= 0 && p < PersonId(w.people.size()); }

void checkWorld(const Simulation& sim, Violations& v) {
  const World& w = sim.world();
  const std::string when = day(w);

  // living: sorted, unique, alive, complete.
  for (size_t i = 0; i < w.living.size(); ++i) {
    const PersonId id = w.living[i];
    if (!validPerson(w, id)) { v.add("living.bad_id", when); continue; }
    if (i && w.living[i - 1] >= id) v.add("living.not_sorted", when);
    if (!w.person(id).alive()) v.add("living.has_dead", w.nameOf(id) + " " + when);
  }
  size_t aliveCount = 0;
  for (const Person& p : w.people) aliveCount += p.alive();
  if (aliveCount != w.living.size())
    v.add("living.incomplete", std::to_string(aliveCount) + " alive vs " + std::to_string(w.living.size()) + " listed, " + when);

  for (PersonId id : w.living) {
    if (!validPerson(w, id)) continue;
    const Person& p = w.person(id);
    const double a = p.ageYears(w.today);
    if (a < 0 || a > 120) v.add("person.age_out_of_range", p.fullName() + " age " + std::to_string(a) + ", " + when);
    if (p.partner != kNone) {
      if (!validPerson(w, p.partner)) v.add("partner.bad_id", p.fullName() + ", " + when);
      else {
        const Person& q = w.person(p.partner);
        if (q.partner != id) v.add("partner.not_symmetric", p.fullName() + " -> " + q.fullName() + ", " + when);
        if (!q.alive()) v.add("partner.is_gone", p.fullName() + " partnered to gone " + q.fullName() + ", " + when);
        if (w.closeKin(id, p.partner)) v.add("partner.close_kin", p.fullName() + " + " + q.fullName() + ", " + when);
      }
    }
    if (p.pregnancyDue != kNone) {
      if (p.sex != Sex::Female) v.add("pregnancy.not_female", p.fullName() + ", " + when);
      if (p.pregnancyDue < w.today) v.add("pregnancy.overdue", p.fullName() + " due " + std::to_string(p.pregnancyDue) + ", " + when);
      if (p.pregnancyFather != kNone && !validPerson(w, p.pregnancyFather)) v.add("pregnancy.bad_father", p.fullName());
    }
    if (p.household == kNone) v.add("household.none", p.fullName() + ", " + when);
    else if (p.household < 0 || p.household >= HouseholdId(w.households.size())) v.add("household.bad_id", p.fullName());
    else {
      const Household& h = w.households[size_t(p.household)];
      if (h.dissolved) v.add("household.dissolved_but_lived_in", p.fullName() + " in " + h.familyName + ", " + when);
      if (std::find(h.members.begin(), h.members.end(), id) == h.members.end())
        v.add("household.member_missing", p.fullName() + " not listed in " + h.familyName + ", " + when);
    }
    for (PersonId c : w.contacts(id)) {
      const Opinion* o = w.opinion(id, c);
      if (!o) { v.add("opinion.contact_without_opinion", p.fullName()); continue; }
      if (!finite(o->affinity) || o->affinity < -1 || o->affinity > 1) v.add("opinion.affinity_range", std::to_string(o->affinity));
      if (!finite(o->familiarity) || o->familiarity < 0 || o->familiarity > 1) v.add("opinion.familiarity_range", std::to_string(o->familiarity));
      if (!finite(o->romance) || o->romance < 0 || o->romance > 1) v.add("opinion.romance_range", std::to_string(o->romance));
    }
    for (const Memory& m : p.memories) {
      if (!finite(m.impression) || m.impression < -1 || m.impression > 1) v.add("memory.impression_range", std::to_string(m.impression));
      if (!finite(m.strength) || m.strength < 0 || m.strength > 1) v.add("memory.strength_range", std::to_string(m.strength));
      if (!validPerson(w, m.subject)) v.add("memory.bad_subject", p.fullName());
    }
    if (!finite(w.reputation(id))) v.add("reputation.not_finite", p.fullName());
    if (!finite(p.uncanny) || p.uncanny < 0) v.add("person.uncanny_range", std::to_string(p.uncanny));
  }

  // Family links, every person ever lived.
  for (const Person& p : w.people) {
    for (PersonId par : {p.mother, p.father}) {
      if (par == kNone) continue;
      if (!validPerson(w, par)) { v.add("family.bad_parent", p.fullName()); continue; }
      const auto& kids = w.person(par).children;
      if (std::find(kids.begin(), kids.end(), p.id) == kids.end())
        v.add("family.parent_missing_child", w.nameOf(par) + " lacks " + p.fullName());
      if (w.person(par).birthDay >= p.birthDay) v.add("family.parent_younger", w.nameOf(par) + " / " + p.fullName());
    }
    if (p.deathDay != kNone) {
      if (p.deathDay < p.birthDay) v.add("death.before_birth", p.fullName());
      if (p.deathKind == DeathKind::None) v.add("death.kind_none", p.fullName() + " (" + p.causeOfDeath + ")");
      if (p.deathKind == DeathKind::Suicide && p.soul == kNone) v.add("death.npc_suicide", p.fullName());
    }
  }

  for (const Household& h : w.households) {
    if (h.dissolved) continue;
    if (h.home != kNone && (h.home < 0 || h.home >= BuildingId(w.buildings.size()))) v.add("household.bad_home", h.familyName);
    else if (h.home != kNone && w.building(h.home).occupant != h.id)
      v.add("household.home_not_theirs", h.familyName + " -> " + w.building(h.home).name + ", " + when);
  }

  for (const Building& b : w.buildings) {
    if (!finite(b.condition) || b.condition < 0 || b.condition > 100) v.add("building.condition_range", b.name + " " + std::to_string(b.condition));
    if (b.occupant != kNone) {
      if (b.occupant < 0 || b.occupant >= HouseholdId(w.households.size())) v.add("building.bad_occupant", b.name);
      else if (w.households[size_t(b.occupant)].dissolved) v.add("building.occupied_by_dissolved", b.name + ", " + when);
      else if (w.households[size_t(b.occupant)].home != b.id) v.add("building.occupant_lives_elsewhere", b.name + ", " + when);
      if (b.kind != BuildingKind::House) v.add("building.non_house_occupied", b.name);
    }
  }

  for (const Record& r : w.records) {
    if (!finite(r.condition) || r.condition < 0 || r.condition > 100) v.add("record.condition_range", std::to_string(r.condition));
    if (r.permanent && (r.destroyed || r.condition < 100)) v.add("record.permanent_decayed", r.text.substr(0, 40));
    for (FactId f : r.facts)
      if (f < 0 || f >= FactId(w.facts.size())) v.add("record.bad_fact", std::to_string(f));
  }

  // Id lists hold real ids only: the save format refuses kNone inside them (SIM-03).
  for (const Fact& f : w.facts)
    for (PersonId p : f.actors)
      if (!validPerson(w, p)) v.add("fact.bad_actor", "fact " + std::to_string(f.id) + " \"" + f.text.substr(0, 60) + "\" has actor " + std::to_string(p));
  for (const Household& h : w.households)
    for (PersonId p : h.members)
      if (!validPerson(w, p)) v.add("household.bad_member", h.familyName);

  const TownCulture& c = w.culture;
  for (double d : {c.trust, c.romance, c.prosperity, c.fear, c.memory})
    if (!finite(d) || d < 0 || d > 1) v.add("culture.range", std::to_string(d) + ", " + when);
  if (!finite(w.treasury)) v.add("town.treasury_not_finite", when);

  // The player.
  if (w.playerSoul != kNone) {
    const Soul& s = w.soul(w.playerSoul);
    if (w.runState == RunState::Alive && (s.current == kNone || !w.person(s.current).alive()))
      v.add("run.alive_without_body", when);
    if (w.runState == RunState::Afterlife && !w.rebirth.active) v.add("run.afterlife_without_plan", when);
    if (w.runState == RunState::Ended && w.runEnd == RunEnd::None) v.add("run.ended_without_reason", when);
  }
  if (w.population() == 0 && w.runState != RunState::Ended && w.runState != RunState::NotStarted)
    v.add("run.empty_town_still_running", when);
}

void checkRunEnd(const Simulation& sim, Violations& v) {
  const World& w = sim.world();
  if (w.playerSoul == kNone) return;
  const Soul& s = w.soul(w.playerSoul);
  // Each incarnation after a same-day loop must have a qualifying predecessor.
  for (size_t i = 1; i < s.incarnations.size(); ++i) {
    const Person& prev = w.person(s.incarnations[i - 1]);
    const Person& cur = w.person(s.incarnations[i]);
    if (cur.birthDay < prev.birthDay) v.add("soul.incarnations_out_of_order", cur.fullName());
    // Loops land on a child (own_father/own_mother) or a grandchild (own_grandchild).
    auto parentOf = [&](PersonId parent) {
      if (parent == kNone) return false;
      const Person& p = w.person(parent);
      return parent == prev.id || p.father == prev.id || p.mother == prev.id;
    };
    const bool loopBirth = parentOf(cur.father) || parentOf(cur.mother);
    // A descendant can also be an ordinary rebirth after a normal gap; only a
    // birth inside the 2-year gap has to be a same-day loop.
    if (prev.deathDay == kNone) v.add("soul.previous_still_alive", prev.fullName() + " -> " + cur.fullName());
    const bool insideGap = prev.deathDay != kNone && cur.birthDay - prev.deathDay < 2 * kDaysPerYear;
    const bool sameDayLoop = loopBirth && prev.deathDay == cur.birthDay;
    if (sameDayLoop && prev.suicide) v.add("loop.rewarded_suicide", prev.fullName() + " -> " + cur.fullName());
    if (insideGap && loopBirth && !sameDayLoop)
      v.add("loop.not_same_day", prev.fullName() + " died " + std::to_string(prev.deathDay) + ", child born " +
                                     std::to_string(cur.birthDay));
    if (insideGap && !loopBirth)
      v.add("gap.under_two_years_without_loop", prev.fullName() + " -> " + cur.fullName());
  }
  auto has = [&](const char* a) { return hasAchievement(s, a); };
  if (has("Your Own Father")) {
    bool ok = false;
    for (size_t i = 1; i < s.incarnations.size(); ++i) {
      const Person& prev = w.person(s.incarnations[i - 1]);
      const Person& cur = w.person(s.incarnations[i]);
      ok = ok || (cur.father == prev.id && prev.sex == Sex::Male && !prev.suicide);
    }
    if (!ok) v.add("achievement.own_father_unearned", "seed " + std::to_string(w.seed));
  }
  if (has("Your Own Mother")) {
    bool ok = false;
    for (size_t i = 1; i < s.incarnations.size(); ++i) {
      const Person& prev = w.person(s.incarnations[i - 1]);
      const Person& cur = w.person(s.incarnations[i]);
      ok = ok || (cur.mother == prev.id && prev.deathKind == DeathKind::Childbirth);
    }
    if (!ok) v.add("achievement.own_mother_unearned", "seed " + std::to_string(w.seed));
  }
  if (has("Extinction") && w.runEnd != RunEnd::Extinction) v.add("achievement.extinction_without_extinction", "");
  for (size_t i = 0; i < s.achievements.size(); ++i)
    for (size_t j = 0; j < i; ++j)
      if (s.achievements[i] == s.achievements[j]) v.add("achievement.duplicate", s.achievements[i]);
}

} // namespace qa
