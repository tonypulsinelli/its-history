// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
// Builds a townsfolk Town from the sim's World. Header-only, so the library
// itself never depends on Sim/: the UE wrapper and ihnpc_simday include this.
// Call it between sim steps (never during the time-skip, when the sim runs on
// a worker thread).
#pragma once

#include "ItsHistory/World.h"
#include "ItsHistoryNPC/Types.h"
#include "ItsHistoryNPC/TownLayout.h"
#include "ItsHistoryNPC/Tuning.h"

#include <algorithm>
#include <map>

namespace ihnpc {
namespace fromsim {


// Copies the numbers the sim owns into the tuning (call after loading it).
inline void syncTuning(Tuning& t, const ih::World& w) {
  t.retireAge = double(w.cfg.population.retireAge);
  t.bands.enemyAffinity = w.cfg.social.enemyThreshold;
  t.bands.friendAffinity = w.cfg.social.friendThreshold;
}

// Who each person's partner was most recently (Bond/Wedding facts, cleared by
// a Breakup). The sim clears Person::partner at a death, so this is how the
// widowed are found.
inline std::map<Id, Id> lastPartners(const ih::World& w) {
  std::map<Id, Id> out;
  for (const ih::Fact& f : w.facts) {
    if (f.actors.size() < 2) continue;
    const Id a = f.actors[0], b = f.actors[1];
    if (f.kind == ih::FactKind::Bond || f.kind == ih::FactKind::Wedding) {
      out[a] = b;
      out[b] = a;
    } else if (f.kind == ih::FactKind::Breakup) {
      auto ia = out.find(a);
      if (ia != out.end() && ia->second == b) out.erase(ia);
      auto ib = out.find(b);
      if (ib != out.end() && ib->second == a) out.erase(ib);
    }
  }
  return out;
}

inline Id partnerAt(const std::map<Id, Id>& partners, Id person) {
  auto it = partners.find(person);
  return it == partners.end() ? kNone : it->second;
}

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
    // Not Building::stage(): it isn't exported from the sim's Unreal module.
    // Same as stage() > Ruin while emptyLotBelow <= ruinBelow (stage() isn't exported to UE).
    p.standing = b.condition >= w.cfg.buildings.ruinBelow && b.condition >= w.cfg.buildings.emptyLotBelow;
    out.push_back(p);
  }
  for (const Place& l : landmarks) out.push_back(l);
  return out;
}

inline Id homeOf(const ih::World& w, const ih::Person& p) {
  if (p.household == ih::kNone) return kNone;
  return w.households[size_t(p.household)].home;
}

inline Person person(const ih::World& w, const Tuning& t, const ih::Person& p, const std::map<Id, Id>& partners) {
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
    const bool family = w.closeKin(p.id, m.subject) || partnerAt(partners, m.subject) == p.id;
    double scale = family ? t.griefKin : t.griefFriend * m.impression;
    double g = m.strength * fade * scale;
    if (g > o.grief) { o.grief = g > 1.0 ? 1.0 : g; o.grievingFor = m.subject; }
  }
  return o;
}

// Funerals, weddings and new babies from the sim's facts on days [fromDay, toDay).
inline bool standing(const ih::World& w, Id building) {
  if (building == kNone || building >= Id(w.buildings.size())) return building != kNone; // landmarks: the game's call
  const double c = w.building(building).condition;
  return c >= w.cfg.buildings.ruinBelow && c >= w.cfg.buildings.emptyLotBelow;
}

inline std::vector<TownEvent> events(const ih::World& w, const Tuning& t, ih::Day fromDay, ih::Day toDay, Id church,
                                     const std::map<Id, Id>& partners) {
  std::vector<TownEvent> out;
  for (size_t k = w.facts.size(); k-- > 0;) {
    const ih::Fact& f = w.facts[k];
    if (f.day >= toDay) continue;
    if (f.day < fromDay) break; // facts are in day order
    if (f.actors.empty()) continue;
    TownEvent e;
    e.significance = f.significance;
    if (f.kind == ih::FactKind::Death) {
      // Every death writes one single-actor Death fact (the obituary). An
      // accident caused by someone also writes {killer, victim}: skip that one.
      if (f.actors.size() != 1) continue;
      e.kind = EventKind::Funeral;
      e.place = w.cemetery;
      e.subject = f.actors[0];
      const Id widowed = partnerAt(partners, e.subject);
      for (ih::PersonId q : w.living) if (w.closeKin(q, e.subject) || q == widowed) e.principals.push_back(q);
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
    if (e.place == kNone || !standing(w, e.place)) continue;
    const EventTuning* et = t.eventFor(e.kind);
    if (!et) continue;
    e.startMin = t.planMinute(et->startHour);
    e.durationMin = int(et->hours * 60.0 + 0.5);
    // One event of a kind per time slot: stagger later ones by their own length.
    // (Facts are walked newest first here; the order is reversed at the end.)
    int same = 0;
    for (const TownEvent& x : out) same += x.kind == e.kind ? 1 : 0;
    e.startMin += same * (e.durationMin + int(t.eventGapMinutes + 0.5));
    if (e.startMin + e.durationMin > t.planMinute(t.eventLatestEndHour - 1.0 / 60.0) + 1) continue;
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
  for (const Place& l : landmarks) if (l.role == Role::Church && l.standing && (church == kNone || l.id < church)) church = l.id;
  const std::map<Id, Id> partners = lastPartners(w);
  for (ih::PersonId id : w.living) out.people.push_back(person(w, t, w.person(id), partners));
  out.events = events(w, t, eventsFrom, eventsTo, church, partners);
  return out;
}

// --- what people talk about (NPC-04) ---------------------------------------

// The Death fact of `subject` (single-actor Death facts only; caused accidents
// carry {killer, victim}), newest first; kNone if none.
inline ih::FactId deathFactOf(const ih::World& w, ih::PersonId subject) {
  for (size_t k = w.facts.size(); k-- > 0;) {
    const ih::Fact& f = w.facts[k];
    if (f.kind == ih::FactKind::Death && f.actors.size() == 1 && f.actors[0] == subject) return f.id;
  }
  return ih::kNone;
}

// A fact `speaker` might gossip about to `listener`: something they know that
// is worth telling (knowledge.gossipMinSignificance), learned within
// `withinDays`, not about the listener (that's not gossip, that's rude), not a
// suicide (whose method never appears in text). The newest `pool` candidates
// are kept and one is chosen by `salt`. kNone if nothing fits.
inline ih::FactId gossipFact(const ih::World& w, ih::PersonId speaker, ih::PersonId listener, ih::Day withinDays, uint64_t salt,
                             int pool = 6) {
  if (speaker < 0 || size_t(speaker) >= w.people.size()) return ih::kNone;
  const ih::Person& p = w.person(speaker);
  ih::FactId picks[16];
  int n = 0;
  if (pool > 16) pool = 16;
  for (size_t k = p.knowledge.size(); k-- > 0 && n < pool;) {
    const ih::KnownFact& kf = p.knowledge[k];
    if (kf.fact < 0 || size_t(kf.fact) >= w.facts.size()) continue;
    if (w.today - kf.learnedOn > withinDays) break; // learning order: older from here on
    const ih::Fact& f = w.fact(kf.fact);
    if (f.significance < w.cfg.knowledge.gossipMinSignificance) continue;
    bool aboutListener = false;
    for (ih::PersonId a : f.actors) aboutListener = aboutListener || a == listener;
    if (aboutListener) continue;
    if (f.kind == ih::FactKind::Death && f.actors.size() == 1 && w.person(f.actors[0]).deathKind == ih::DeathKind::Suicide) continue;
    picks[n++] = f.id;
  }
  if (n == 0) return ih::kNone;
  uint64_t h = salt + 0x9E3779B97F4A7C15ull;
  h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9ull;
  h = (h ^ (h >> 27)) * 0x94D049BB133111EBull;
  h ^= h >> 31;
  return picks[h % uint64_t(n)];
}

// The season from the sim's week (13 weeks each, spring first).
inline Season seasonOfWeek(int week) { return Season((week / 13) & 3); }

} // namespace fromsim
} // namespace ihnpc
