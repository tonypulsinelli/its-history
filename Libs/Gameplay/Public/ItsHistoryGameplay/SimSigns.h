// Reads this life's Signs out of a running sim (GPL-05). IT'S HISTORY - a game by Apoth/TP.
//
// Header-only and the one place in Libs/Gameplay that needs the sim's public
// headers: only the UE glue (UIHGameplaySubsystem) and the sim run
// (Tools/GameplaySimRun.cpp) include it. The library itself never does, so it
// still builds and links without the sim. Reads only, never writes: whether an
// omen is met is the sim's (Fate.cpp weeklyOmens), and the counts mirror the
// sim's own test (Fate.cpp omenMet) so progress and "met" agree.
#pragma once

#include "ItsHistory/World.h"
#include "ItsHistoryGameplay/Omens.h"

#include <string>
#include <vector>

// 1 once the sim keeps an explicit "read in the Almanac" flag per omen
// (asked of Sim: ih::OmenState::readInAlmanac). The UE Build.cs detects it;
// until then the read state comes from the Almanac record's facts (below).
#ifndef IHG_SIM_OMEN_READ
#define IHG_SIM_OMEN_READ 0
#endif

namespace ihg {

// One omen of the player's current life.
struct SimSign {
  int def = -1;     // index into the sim's RebirthChoiceConfig::omenPool
  std::string id;   // OmenDef::id ("beloved")
  std::string kind; // OmenDef::kind ("friends")
  int param = 0;
  bool met = false;  // the sim's OmenState::met
  bool read = false; // the player's current self has read it in the Almanac
  SignReading reading;
};

// The counts for `me` (the player's current incarnation), as Fate.cpp omenMet
// would see them today.
inline OmenCounts omenCountsFromSim(const ih::World& w, ih::PersonId me) {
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
  }
  c.married = p.married;
  c.children = int(p.children.size());
  c.ageYears = p.ageYears(w.today);
  if (p.soul != ih::kNone) {
    const ih::Soul& s = w.soul(p.soul);
    c.diaries = s.life.diariesWritten;
    c.pastHeadstone = s.life.pastHeadstonesVisited > 0;
    c.pastRecord = s.life.pastRecordsRead > 0;
    c.pastStory = s.life.pastStoriesHeard > 0;
    // Fate.cpp livesInPastHome: a home some other incarnation lived in, same building generation.
    if (p.household != ih::kNone) {
      const ih::BuildingId home = w.households[size_t(p.household)].home;
      if (home != ih::kNone)
        for (const ih::HomeRef& h : s.homes)
          if (h.building == home && h.generation == w.building(home).generation && h.incarnation != me)
            c.homeAgain = true;
    }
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
  const OmenCounts c = omenCountsFromSim(w, s.current);
  const auto& pool = w.cfg.rebirthChoice.omenPool;
  for (size_t i = 0; i < s.omens.size(); ++i) {
    const ih::OmenState& o = s.omens[i];
    if (o.def < 0 || o.def >= int(pool.size())) continue;
    const ih::OmenDef& d = pool[size_t(o.def)];
    SimSign g;
    g.def = o.def;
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
