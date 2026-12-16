// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
// Builds a townsfolk Town from the sim's World. Header-only, so the library
// itself never depends on Sim/: the UE wrapper and ihtf_simday include this.
// Call it between sim steps (never during the time-skip, when the sim runs on
// a worker thread).
#pragma once

#include "ItsHistory/World.h"
#include "ItsHistoryTownsfolk/Types.h"
#include "ItsHistoryTownsfolk/Tuning.h"

#include <algorithm>

namespace ihtf {
namespace fromsim {

// Landmarks the sim doesn't model (church, park, bar) get ids from here up;
// the game maps them to level actors.
constexpr Id kLandmarkIdBase = 100000;

inline Stage stageOf(ih::LifeStage s) {
  switch (s) {
    case ih::LifeStage::Infant: return Stage::Infant;
    case ih::LifeStage::Child: return Stage::Child;
    case ih::LifeStage::Adolescent: return Stage::Teen;
    case ih::LifeStage::Adult: return Stage::Adult;
    default: return Stage::Elder;
  }
}

inline Role roleOf(const ih::Building& b, const Tuning& t) {
  switch (b.kind) {
    case ih::BuildingKind::House: return Role::Home;
    case ih::BuildingKind::School: return Role::School;
    case ih::BuildingKind::TownHall: return Role::TownHall;
    case ih::BuildingKind::Cemetery: return Role::Cemetery;
    default: return t.roleForName(b.name, Role::Work);
  }
}

// One Place per sim building (positions left at 0: the game fills them from
// its lots), plus `landmarks` the level provides.
inline std::vector<Place> places(const ih::World& w, const Tuning& t, const std::vector<Place>& landmarks) {
  std::vector<Place> out;
  for (const ih::Building& b : w.buildings) {
    Place p;
    p.id = b.id;
    p.role = roleOf(b, t);
    p.name = b.name;
    p.open = b.open;
    ih::BuildingStage st = b.stage(w.cfg.buildings.ruinBelow, w.cfg.buildings.emptyLotBelow);
    p.standing = st != ih::BuildingStage::Ruin && st != ih::BuildingStage::EmptyLot;
    out.push_back(p);
  }
  for (const Place& l : landmarks) out.push_back(l);
  return out;
}

inline Id homeOf(const ih::World& w, const ih::Person& p) {
  if (p.household == ih::kNone) return kNone;
  return w.households[size_t(p.household)].home;
}

inline Person person(const ih::World& w, const Tuning& t, const ih::Person& p) {
  Person o;
  o.id = p.id;
  o.stage = stageOf(w.stageOf(p));
  o.age = p.ageYears(w.today);
  o.seed = p.seed;
  o.home = homeOf(w, p);
  o.work = p.workplace;
  const ih::PopulationConfig& pc = w.cfg.population;
  if (o.work == ih::kNone && w.school != ih::kNone && o.age >= double(pc.schoolStartAge) && o.age < double(pc.schoolEndAge))
    o.work = w.school;
  o.partner = p.partner;
  o.pregnant = p.pregnancyDue != ih::kNone;
  o.player = w.playerSoul != ih::kNone && w.soul(w.playerSoul).current == p.id;
  o.sociability = p.traits.sociability;
  o.kindness = p.traits.kindness;
  o.conscientiousness = p.traits.conscientiousness;
  o.frailty = p.traits.frailty;
  for (ih::PersonId other : w.contacts(p.id)) {
    const ih::Opinion* op = w.opinion(p.id, other);
    if (!op) continue;
    const ih::Person& q = w.person(other);
    if (!q.present() && q.deathDay == ih::kNone) continue; // moved away
    Tie tie;
    tie.other = other;
    tie.affinity = op->affinity;
    tie.familiarity = op->familiarity;
    tie.kin = w.closeKin(p.id, other);
    tie.feud = w.feuds.count(ih::World::pairKey(p.id, other)) > 0;
    o.ties.push_back(tie);
  }
  std::sort(o.ties.begin(), o.ties.end(), [](const Tie& a, const Tie& b) { return a.other < b.other; });
  // Grief: the freshest, strongest loss.
  for (const ih::Memory& m : p.memories) {
    const ih::Person& d = w.person(m.subject);
    if (m.hops != 0 || d.deathDay == ih::kNone || m.impression <= 0.0) continue;
    double days = double(w.today - d.deathDay);
    double fade = 1.0 - days / t.griefSimDays;
    if (fade <= 0.0) continue;
    double scale = w.closeKin(p.id, m.subject) || p.partner == m.subject ? t.griefKin : t.griefFriend * m.impression;
    double g = m.strength * fade * scale;
    if (g > o.grief) { o.grief = g > 1.0 ? 1.0 : g; o.grievingFor = m.subject; }
  }
  return o;
}

// Funerals, weddings and new babies from the sim's facts on days [fromDay, toDay).
inline std::vector<TownEvent> events(const ih::World& w, const Tuning& t, ih::Day fromDay, ih::Day toDay, Id church) {
  std::vector<TownEvent> out;
  for (size_t k = w.facts.size(); k-- > 0;) {
    const ih::Fact& f = w.facts[k];
    if (f.day >= toDay) continue;
    if (f.day < fromDay) break; // facts are in day order
    if (f.actors.empty()) continue;
    TownEvent e;
    e.significance = f.significance;
    if (f.kind == ih::FactKind::Death) {
      e.kind = EventKind::Funeral;
      e.place = w.cemetery;
      e.subject = f.actors[0];
      for (ih::PersonId q : w.living) if (w.closeKin(q, e.subject) || w.person(e.subject).partner == q) e.principals.push_back(q);
    } else if (f.kind == ih::FactKind::Wedding) {
      e.kind = EventKind::Wedding;
      e.place = church != kNone ? church : w.townHall;
      e.principals = f.actors;
    } else if (f.kind == ih::FactKind::Birth) {
      e.kind = EventKind::Birth;
      e.subject = f.actors[0];
      e.place = homeOf(w, w.person(e.subject));
      for (size_t a = 1; a < f.actors.size(); ++a) if (f.actors[a] != ih::kNone) e.principals.push_back(f.actors[a]);
    } else {
      continue;
    }
    if (e.place == kNone) continue;
    const EventTuning* et = t.eventFor(e.kind);
    if (!et) continue;
    e.startMin = t.planMinute(et->startHour);
    e.durationMin = int(et->hours * 60.0 + 0.5);
    // One event of a kind per time slot: stagger later ones by their own length.
    int same = 0;
    for (const TownEvent& x : out) same += x.kind == e.kind ? 1 : 0;
    e.startMin += same * (e.durationMin + 15);
    if (e.startMin + e.durationMin > kMinutesPerDay - 120) continue;
    out.push_back(e);
  }
  std::reverse(out.begin(), out.end());
  return out;
}

inline Town town(const ih::World& w, const Tuning& t, const Calendar& cal, const std::vector<Place>& landmarks,
                 ih::Day eventsFrom, ih::Day eventsTo) {
  Town out;
  out.cal = cal;
  out.places = places(w, t, landmarks);
  Id church = kNone;
  for (const Place& l : landmarks) if (l.role == Role::Church) church = l.id;
  for (ih::PersonId id : w.living) out.people.push_back(person(w, t, w.person(id)));
  out.events = events(w, t, eventsFrom, eventsTo, church);
  return out;
}

// The season from the sim's week (13 weeks each, spring first).
inline Season seasonOfWeek(int week) { return Season((week / 13) & 3); }

} // namespace fromsim
} // namespace ihtf
