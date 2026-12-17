// Reads this life's Signs out of a running sim (GPL-05). IT'S HISTORY - a game by Apoth/TP.
//
// Header-only and the one place in Libs/Gameplay that needs the sim's public
// headers: only the UE glue (UIHGameplaySubsystem) and the sim run
// (Tools/GameplaySimRun.cpp) include it. The library itself never does, so it
// still builds and links without the sim. Reads only, never writes: whether an
// omen is met is the sim's (Fate.cpp weeklyOmens), and the counts mirror the
// sim's own test (Fate.cpp omenMet) so progress and "met" agree.
#pragma once

#include "ItsHistory/Simulation.h" // ih::livesInPastHome, once Sim makes it public (SIM-26)
#include "ItsHistory/World.h"
#include "ItsHistoryGameplay/Omens.h"

#include <algorithm>
#include <string>
#include <vector>

// 1 once the sim keeps an explicit "read in the Almanac" flag per omen
// (asked of Sim: ih::OmenState::readInAlmanac). The UE Build.cs detects it;
// until then the read state comes from the Almanac record's facts (below).
#ifndef IHG_SIM_OMEN_READ
#define IHG_SIM_OMEN_READ 0
#endif

// Sim's public ih::livesInPastHome(const World&, SoulId) (SIM-26, PR #188).
// 1: call it. 0: use the copy below. Unset (simrun, or a build that doesn't
// detect it): the call below finds the sim's function by argument-dependent
// lookup when Simulation.h declares it (a non-template beats the template
// copy) and the copy otherwise, so both builds read the same rule.
// The UE Build.cs sets it from "bool livesInPastHome(const World&" in Simulation.h.
#ifndef IHG_SIM_PAST_HOME
#define IHG_SIM_PAST_HOME -1
#endif

namespace ihg {

namespace simsigns_detail {

// Copy of Fate.cpp livesInPastHome for sims that keep it private: the soul's
// current incarnation lives in a home another incarnation lived in, same
// building generation. A template, so the sim's own function wins overload
// resolution when it is declared.
template <class WorldT>
bool livesInPastHome(const WorldT& w, ih::SoulId sid) {
  const ih::Soul& s = w.soul(sid);
  if (s.current == ih::kNone) return false;
  const ih::Person& p = w.person(s.current);
  if (p.household == ih::kNone) return false;
  const ih::BuildingId home = w.households[size_t(p.household)].home;
  if (home == ih::kNone) return false;
  for (const ih::HomeRef& h : s.homes)
    if (h.building == home && h.generation == w.building(home).generation && h.incarnation != s.current) return true;
  return false;
}

inline bool pastHome(const ih::World& w, ih::SoulId sid) {
#if IHG_SIM_PAST_HOME == 1
  return ih::livesInPastHome(w, sid);
#elif IHG_SIM_PAST_HOME == 0
  return simsigns_detail::livesInPastHome<ih::World>(w, sid);
#else
  return livesInPastHome(w, sid); // ADL: ih::livesInPastHome if declared, else the copy
#endif
}

inline bool isPastSelf(const ih::World& w, ih::SoulId sid, ih::PersonId p) {
  return p >= 0 && p < ih::PersonId(w.people.size()) && w.person(p).soul == sid && w.soul(sid).current != p;
}

} // namespace simsigns_detail

// One omen of the player's current life.
struct SimSign {
  int def = -1;     // index into the sim's RebirthChoiceConfig::omenPool
  int index = -1;   // position in Soul::omens (the Almanac's order)
  std::string id;   // OmenDef::id ("beloved")
  std::string kind; // OmenDef::kind ("friends")
  int param = 0;
  bool met = false;  // the sim's OmenState::met
  bool read = false; // the player's current self has read it in the Almanac
  SignReading reading;
};

// The counts for `me` (the player's current incarnation), as Fate.cpp omenMet
// would see them today, plus the partial steps for the yes/no omens (GPL-10).
// pastLifeSteps = also scan records and memories for own_grave, own_hand and
// own_name (simSigns asks only when one of those is dealt).
inline OmenCounts omenCountsFromSim(const ih::World& w, ih::PersonId me, bool pastLifeSteps = true) {
  OmenCounts c;
  if (me < 0 || me >= ih::PersonId(w.people.size())) return c;
  const ih::Person& p = w.person(me);
  const auto& sc = w.cfg.social;
  for (ih::PersonId o : w.contacts(me)) {
    if (!w.person(o).alive()) continue;
    const ih::Opinion* mine = w.opinion(me, o);
    const ih::Opinion* theirs = w.opinion(o, me);
    if (!mine || !theirs) continue;
    if (mine->affinity >= sc.friendThreshold && theirs->affinity >= sc.friendThreshold) ++c.friendsNow;
    if (mine->affinity <= sc.enemyThreshold && theirs->affinity <= sc.enemyThreshold) c.hasEnemy = true;
    // sworn_enemy: the milder side of a dislike both ways, as a share of the threshold.
    const double milder = std::max(mine->affinity, theirs->affinity);
    if (milder < 0 && sc.enemyThreshold < 0) c.enemyNear = std::max(c.enemyNear, std::min(1.0, milder / sc.enemyThreshold));
    if (!p.married && p.partner == ih::kNone && w.courtships.count(ih::World::pairKey(me, o))) c.courting = true;
  }
  c.married = p.married;
  c.coupled = !p.married && p.partner != ih::kNone;
  c.children = int(p.children.size());
  c.ageYears = p.ageYears(w.today);
  if (p.soul != ih::kNone) {
    const ih::Soul& s = w.soul(p.soul);
    c.diaries = s.life.diariesWritten;
    c.pastHeadstone = s.life.pastHeadstonesVisited > 0;
    c.pastRecord = s.life.pastRecordsRead > 0;
    c.pastStory = s.life.pastStoriesHeard > 0;
    // Fate.cpp livesInPastHome: a home some other incarnation lived in, same building generation.
    c.homeAgain = s.current == me && simsigns_detail::pastHome(w, p.soul);
  }
  if (p.soul != ih::kNone && pastLifeSteps) {
    const ih::SoulId sid = p.soul;
    const ih::BuildingId home = p.household != ih::kNone ? w.households[size_t(p.household)].home : ih::kNone;
    const double legible = w.cfg.knowledge.recordLegibleBelowCondition;
    for (const ih::Record& r : w.records) {
      if (r.destroyed) continue;
      bool known = false;
      for (const ih::FactId f : r.facts) known = known || w.knows(me, f);
      // own_grave: a past self's stone still stands, and this self knows what it says.
      if (r.kind == ih::RecordKind::Headstone && simsigns_detail::isPastSelf(w, sid, r.subject) && known)
        c.knowsPastHeadstone = true;
      // own_hand: words by a past self's hand that PlayerApi::readRecord would still show.
      if (simsigns_detail::isPastSelf(w, sid, r.author) && r.condition >= legible &&
          !(r.kind == ih::RecordKind::DeadLetter && !r.delivered)) {
        if (known) c.knowsPastRecord = true;
        if (home != ih::kNone && r.location == home) c.pastRecordAtHome = true;
      }
    }
    // own_name: someone in this life carries a second-hand memory of a past self
    // (the sim counts a story only from someone who never met you: Memory::hops > 0).
    const auto carries = [&](ih::PersonId o) {
      if (o == me || o < 0 || o >= ih::PersonId(w.people.size()) || !w.person(o).alive()) return false;
      for (const ih::Memory& m : w.person(o).memories)
        if (m.hops > 0 && simsigns_detail::isPastSelf(w, sid, m.subject)) return true;
      return false;
    };
    for (ih::PersonId o : w.contacts(me))
      if (carries(o)) c.pastStoryNearby = true;
    if (p.household != ih::kNone)
      for (ih::PersonId o : w.households[size_t(p.household)].members)
        if (carries(o)) c.pastStoryNearby = c.pastStoryAtHome = true;
  }
  return c;
}

// Has the player's current self read omen `index` in the Almanac? Fate.cpp
// drawOmens writes one Omen fact per omen into the Almanac record, in the
// same order as Soul::omens, and PlayerApi::readRecord teaches them to the
// reader (as PublicRecord: the Almanac is kept at the town hall).
inline bool omenReadInAlmanac(const ih::World& w, const ih::Soul& s, size_t index) {
#if IHG_SIM_OMEN_READ
  return index < s.omens.size() && s.omens[index].readInAlmanac;
#else
  if (s.current == ih::kNone || s.almanac == ih::kNone || s.almanac >= ih::RecordId(w.records.size())) return false;
  const ih::Record& r = w.records[size_t(s.almanac)];
  if (r.facts.size() != s.omens.size() || index >= r.facts.size()) return false;
  const ih::KnownFact* k = w.knowledgeOf(s.current, r.facts[index]);
  return k && (k->source == ih::KnowledgeSource::PublicRecord || k->source == ih::KnowledgeSource::Read);
#endif
}

// The player's current life's omens, in Soul::omens order (empty between lives,
// before the run starts, or with rebirthChoice off).
inline std::vector<SimSign> simSigns(const ih::World& w, const SignsConfig& cfg) {
  std::vector<SimSign> out;
  if (w.playerSoul == ih::kNone || w.playerSoul >= ih::SoulId(w.souls.size())) return out;
  const ih::Soul& s = w.soul(w.playerSoul);
  if (s.current == ih::kNone) return out;
  const auto& pool = w.cfg.rebirthChoice.omenPool;
  bool pastLife = false;
  for (const ih::OmenState& o : s.omens)
    if (o.def >= 0 && o.def < int(pool.size())) {
      const std::string& k = pool[size_t(o.def)].kind;
      pastLife = pastLife || k == "past_headstone" || k == "past_record" || k == "past_story";
    }
  const OmenCounts c = omenCountsFromSim(w, s.current, pastLife);
  for (size_t i = 0; i < s.omens.size(); ++i) {
    const ih::OmenState& o = s.omens[i];
    if (o.def < 0 || o.def >= int(pool.size())) continue;
    const ih::OmenDef& d = pool[size_t(o.def)];
    SimSign g;
    g.def = o.def;
    g.index = int(i);
    g.id = d.id;
    g.kind = d.kind;
    g.param = d.param;
    g.met = o.met;
    g.read = omenReadInAlmanac(w, s, i);
    g.reading = readSign(cfg, d.kind, d.param, c, o.met);
    out.push_back(g);
  }
  return out;
}

} // namespace ihg
