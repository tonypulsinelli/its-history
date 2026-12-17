// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
// Builds a townsfolk Town from the sim's World. Header-only, so the library
// itself never depends on Sim/: the UE wrapper and ihnpc_simday include this.
// Call it between sim steps (never during the time-skip, when the sim runs on
// a worker thread).
#pragma once

#include "ItsHistory/Simulation.h"
#include "ItsHistory/World.h"
#include "ItsHistoryNPC/Behaviour.h"
#include "ItsHistoryNPC/Speech.h"
#include "ItsHistoryNPC/Types.h"
#include "ItsHistoryNPC/TownLayout.h"
#include "ItsHistoryNPC/Tuning.h"

#include <algorithm>
#include <map>
#include <string>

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
  out.cal.townSeed = w.seed;
  out.places = places(w, t, landmarks);
  Id church = kNone;
  for (const Place& l : landmarks) if (l.role == Role::Church && l.standing && (church == kNone || l.id < church)) church = l.id;
  const std::map<Id, Id> partners = lastPartners(w);
  for (ih::PersonId id : w.living) out.people.push_back(person(w, t, w.person(id), partners));
  out.events = events(w, t, eventsFrom, eventsTo, church, partners);
  return out;
}

// --- what people talk about (NPC-04) ---------------------------------------

// The newest Death fact about `subject`: {dead}, or {killer, victim} for a
// caused accident. kNone if none.
inline ih::FactId deathFactOf(const ih::World& w, ih::PersonId subject) {
  for (size_t k = w.facts.size(); k-- > 0;) {
    const ih::Fact& f = w.facts[k];
    if (f.kind != ih::FactKind::Death || f.actors.empty()) continue;
    if (f.actors.back() == subject) return f.id;
  }
  return ih::kNone;
}

// Who `p` was last with (alive or dead): Person::partner, or for the dead the
// partner of their last Bond/Wedding (the sim clears it at death).
inline ih::PersonId lastPartnerOf(const ih::World& w, ih::PersonId p) {
  if (p < 0 || size_t(p) >= w.people.size()) return ih::kNone;
  if (w.person(p).partner != ih::kNone) return w.person(p).partner;
  for (size_t k = w.facts.size(); k-- > 0;) {
    const ih::Fact& f = w.facts[k];
    if (f.actors.size() < 2 || (f.kind != ih::FactKind::Wedding && f.kind != ih::FactKind::Bond && f.kind != ih::FactKind::Breakup)) continue;
    const ih::PersonId other = f.actors[0] == p ? f.actors[1] : f.actors[1] == p ? f.actors[0] : ih::kNone;
    if (other == ih::kNone) continue;
    return f.kind == ih::FactKind::Breakup ? ih::kNone : other;
  }
  return ih::kNone;
}

// A fact `speaker` might gossip about to `listener`: something they know that
// is worth telling (knowledge.gossipMinSignificance), learned within
// `withinDays`, not about the listener (that's not gossip, that's rude), not a
// suicide (whose method never appears in text). The newest `pool` candidates
// are kept and one is chosen by `salt`. kNone if nothing fits.
// `deaths` false leaves deaths out (no one brings them up at a wedding).
inline ih::FactId gossipFact(const ih::World& w, ih::PersonId speaker, ih::PersonId listener, ih::Day withinDays, uint64_t salt,
                             bool deaths = true, int pool = 6) {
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
    // Not about the listener or the speaker themselves.
    bool involved = false;
    for (ih::PersonId a : f.actors) involved = involved || a == listener || a == speaker;
    if (involved) continue;
    const bool death = f.kind == ih::FactKind::Death || f.kind == ih::FactKind::Killing;
    if (death) {
      if (!deaths) continue;
      // A caused accident is {killer, victim}, and the gossip bank speaks of
      // actors[0]: it would bury the living. The victim's own {dead} fact tells it.
      if (f.kind == ih::FactKind::Death && f.actors.size() != 1) continue;
      // Nobody breaks a death to the family as gossip.
      bool family = false;
      for (ih::PersonId a : f.actors) family = family || w.closeKin(a, listener) || lastPartnerOf(w, a) == listener;
      if (family) continue;
    }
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

// Partners or courting (Data/Narrative/interactions.json band "partner").
inline bool partnered(const ih::World& w, ih::PersonId a, ih::PersonId b) {
  return w.person(a).partner == b || w.courtships.count(ih::World::pairKey(a, b)) > 0;
}

// `actor`'s band toward `target`.
inline Band bandBetween(const ih::World& w, const Tuning& t, ih::PersonId actor, ih::PersonId target) {
  const ih::Opinion* o = w.opinion(actor, target);
  return bandOf(t, o ? o->affinity : 0.0, o ? o->familiarity : 0.0, partnered(w, actor, target), w.closeKin(actor, target));
}

// Simulation::gossipLine picks its wording with World::textRng, which the sim
// saves and also uses for epitaphs and life-event text. Speech is shown, never
// stored, so it borrows the stream seeded by `salt` and puts it back: the same
// turn always says the same words, and saved text never depends on how long
// the game ran.
inline std::string gossipLineFor(ih::Simulation& sim, ih::FactId fact, ih::PersonId teller, uint64_t salt) {
  ih::World& w = sim.world();
  const ih::Rng saved = w.textRng;
  w.textRng = ih::Rng(ih::mix64(salt ^ 0x6A09E667F3BCC909ull));
  std::string line = sim.gossipLine(fact, teller);
  w.textRng = saved;
  return line;
}

// Tokens for lines about someone else (npc_lines.json): {name}, {first} and
// the pronouns of `who`, plus {other_first} = the one spoken to.
inline std::map<std::string, std::string> aboutTokens(const ih::World& w, ih::PersonId who, ih::PersonId listener) {
  const ih::Person& p = w.person(who);
  const bool he = p.sex == ih::Sex::Male;
  return {{"name", p.fullName()},
          {"first", p.firstName},
          {"he_she", he ? "he" : "she"},
          {"He_She", he ? "He" : "She"},
          {"him_her", he ? "him" : "her"},
          {"his_her", he ? "his" : "her"},
          {"other_first", w.person(listener).firstName}};
}

inline Feeling feelingBetween(const ih::World& w, const Tuning& t, ih::PersonId actor, ih::PersonId target) {
  const ih::Opinion* o = w.opinion(actor, target);
  return feelingOf(t, bandBetween(w, t, actor, target), o ? o->affinity : 0.0);
}

// Condolences (and their answers) about `dead`; `speaker` talks to `listener`.
inline std::string condoleLine(const ih::World& w, const Tuning& t, const NpcLines& lines, ih::PersonId dead,
                               ih::PersonId speaker, ih::PersonId listener, bool reply, uint64_t salt) {
  const ih::PersonId n = ih::PersonId(w.people.size());
  if (dead < 0 || dead >= n || speaker < 0 || speaker >= n || listener < 0 || listener >= n) return std::string();
  const ih::Person& d = w.person(dead);
  const bool child = d.ageYears(d.deathDay != ih::kNone ? d.deathDay : w.today) < 16.0;
  return pickNpcLine(lines, reply ? LineKind::CondolenceReply : LineKind::Condolence, feelingBetween(w, t, speaker, listener),
                     child, aboutTokens(w, dead, listener), salt);
}

// Wedding congratulations to a newlywed (reply: the newlywed answering);
// `spouse` is the newlywed's new partner.
inline std::string congratsLine(const ih::World& w, const Tuning& t, const NpcLines& lines, ih::PersonId spouse,
                                ih::PersonId speaker, ih::PersonId listener, bool reply, uint64_t salt) {
  const ih::PersonId n = ih::PersonId(w.people.size());
  if (spouse < 0 || spouse >= n || speaker < 0 || speaker >= n || listener < 0 || listener >= n) return std::string();
  const ih::Person& sp = w.person(spouse);
  const std::map<std::string, std::string> tokens = {
      {"first", sp.firstName}, {"name", sp.fullName()}, {"other_first", w.person(listener).firstName}};
  return pickNpcLine(lines, reply ? LineKind::WeddingCongratsReply : LineKind::WeddingCongrats,
                     feelingBetween(w, t, speaker, listener), false, tokens, salt);
}

// The other half of a wedding's couple.
inline ih::PersonId spouseAt(const TownEvent& e, ih::PersonId newlywed) {
  if (e.kind != EventKind::Wedding || e.principals.size() < 2) return ih::kNone;
  if (e.principals[0] == newlywed) return ih::PersonId(e.principals[1]);
  if (e.principals[1] == newlywed) return ih::PersonId(e.principals[0]);
  return ih::kNone;
}

// The words of one conversation turn (planChats). Narrative writes them all:
// small talk from interactions.json's talk lines by band (a reply is the other
// side of the opener's interaction, so {first} is still the one who opened);
// condolences and wedding congratulations from npc_lines.json (about the
// funeral's dead, or the newlywed's spouse); gossip from the sim's gossip bank.
// Gossip with nothing worth telling falls back to small talk. Empty when
// nothing fits. Graveside memories use npc_lines.json's remember bank, goodbyes its farewell bank. `withinDays`:
// how recent gossip must be.
inline std::string chatLine(ih::Simulation& sim, const Town& town, const TownDay& day, const Tuning& t, const TalkBank& bank,
                            const NpcLines& lines, int g, const ChatTurn& c, int withinDays) {
  const ih::World& w = sim.world();
  const ih::PersonId n = ih::PersonId(w.people.size());
  if (c.topic == Talk::None || c.speaker < 0 || c.speaker >= n || c.listener < 0 || c.listener >= n) return std::string();
  auto saltOf = [&](int turn) {
    return (uint64_t(uint32_t(day.dayIndex)) << 32) ^ (uint64_t(uint32_t(g)) << 12) ^ uint64_t(uint32_t(turn));
  };
  const uint64_t salt = saltOf(c.turn);
  const bool inDay = g >= 0 && size_t(g) < day.gatherings.size();
  const TownEvent* event = inDay ? eventOf(town, day.gatherings[size_t(g)]) : nullptr;
  Talk topic = c.topic;
  if (topic == Talk::Gossip) {
    const bool wedding = inDay && day.gatherings[size_t(g)].act == Activity::Wedding;
    const ih::FactId f = gossipFact(w, ih::PersonId(c.speaker), ih::PersonId(c.listener), withinDays, salt, !wedding);
    if (f != ih::kNone) {
      std::string line = gossipLineFor(sim, f, ih::PersonId(c.speaker), salt);
      if (!line.empty()) return line;
    }
    topic = Talk::SmallTalk;
  } else if (topic == Talk::Remember) {
    // A graveside memory of the funeral's dead, by the speaker's feeling toward them.
    if (!event || event->kind != EventKind::Funeral) return std::string();
    const ih::PersonId dead = ih::PersonId(event->subject);
    if (dead < 0 || dead >= n) return std::string();
    const ih::Person& d = w.person(dead);
    const bool child = d.ageYears(d.deathDay != ih::kNone ? d.deathDay : w.today) < 16.0;
    // The sim clears `partner` at death and keeps `latePartner`: a widow remembers a spouse.
    const ih::PersonId speaker = ih::PersonId(c.speaker);
    const ih::Opinion* o = w.opinion(speaker, dead);
    const Feeling feeling = w.person(speaker).latePartner == dead ? feelingOf(t, Band::Partner, o ? o->affinity : 0.0)
                                                                  : feelingBetween(w, t, speaker, dead);
    return pickNpcLine(lines, LineKind::Remember, feeling, child,
                       aboutTokens(w, dead, ih::PersonId(c.listener)), salt);
  } else if (topic == Talk::Farewell) {
    const std::map<std::string, std::string> bye = {{"other_first", w.person(ih::PersonId(c.listener)).firstName}};
    std::string line = pickNpcLine(lines, LineKind::Farewell, feelingBetween(w, t, ih::PersonId(c.speaker), ih::PersonId(c.listener)),
                                   false, bye, salt);
    if (!line.empty()) return line;
    topic = Talk::SmallTalk;
  } else if (topic == Talk::Condole) {
    if (!event || event->kind != EventKind::Funeral) return std::string();
    return condoleLine(w, t, lines, ih::PersonId(event->subject), ih::PersonId(c.speaker), ih::PersonId(c.listener), c.reply, salt);
  } else if (topic == Talk::Congratulate) {
    // The newlywed is the one congratulated: the listener, or the speaker of a reply.
    const ih::PersonId newlywed = ih::PersonId(c.reply ? c.speaker : c.listener);
    const ih::PersonId spouse = event ? spouseAt(*event, newlywed) : ih::kNone;
    std::string line = congratsLine(w, t, lines, spouse, ih::PersonId(c.speaker), ih::PersonId(c.listener), c.reply, salt);
    if (!line.empty()) return line;
    topic = Talk::SmallTalk;
  }
  if (topic != Talk::SmallTalk) return std::string();
  const ih::PersonId actor = ih::PersonId(c.reply ? c.listener : c.speaker);
  const ih::PersonId target = ih::PersonId(c.reply ? c.speaker : c.listener);
  const std::map<std::string, std::string> tokens = {{"first", w.person(actor).firstName},
                                                     {"other_first", w.person(target).firstName}};
  // A reply answers the opener's line: the same pair, so the opener's salt.
  const uint64_t pairSalt = c.reply ? saltOf(c.turn - 1) : salt;
  return pickLine(bank, bandBetween(w, t, actor, target), c.reply, tokens, pairSalt);
}

// What an NPC says when greeting the player (Reaction::say == Greet): a
// greeting from npc_lines.json (now and then about the time of day or the
// season), or interactions.json's talk lines if Narrative's greetings aren't loaded.
inline std::string greetLine(const ih::World& w, const Tuning& t, const TalkBank& bank, const NpcLines& lines, Band band,
                             ih::PersonId npc, ih::PersonId player, int minute, Season season, uint64_t salt) {
  const ih::PersonId n = ih::PersonId(w.people.size());
  if (npc < 0 || npc >= n || player < 0 || player >= n) return std::string();
  const ih::Opinion* o = w.opinion(npc, player);
  const std::map<std::string, std::string> hello = {{"other_first", w.person(player).firstName}};
  std::string line = pickGreeting(lines, t, feelingOf(t, band, o ? o->affinity : 0.0), minute, season, hello, salt);
  if (!line.empty()) return line;
  const std::map<std::string, std::string> tokens = {{"first", w.person(npc).firstName},
                                                     {"other_first", w.person(player).firstName}};
  return pickLine(bank, band, false, tokens, salt);
}

// What an NPC says to the player at the player's family funeral or own wedding
// (Reaction::say == Condole / Congratulate): the event of the NPC's gathering
// `g`, when the player is among its family or couple and the NPC isn't. Empty
// otherwise, or when nothing fits.
inline std::string honourLine(const ih::World& w, const Tuning& t, const NpcLines& lines, const Town& town, const TownDay& day,
                              int g, Talk say, ih::PersonId npc, ih::PersonId player, uint64_t salt) {
  if (g < 0 || size_t(g) >= day.gatherings.size()) return std::string();
  const TownEvent* e = eventOf(town, day.gatherings[size_t(g)]);
  if (!e) return std::string();
  bool playerHonoured = false, npcHonoured = false;
  for (Id p : e->principals) {
    playerHonoured = playerHonoured || p == player;
    npcHonoured = npcHonoured || p == npc;
  }
  if (!playerHonoured || npcHonoured) return std::string(); // family don't condole family; the spouse doesn't congratulate
  if (say == Talk::Condole && e->kind == EventKind::Funeral)
    return condoleLine(w, t, lines, ih::PersonId(e->subject), npc, player, false, salt);
  if (say == Talk::Congratulate && e->kind == EventKind::Wedding)
    return congratsLine(w, t, lines, spouseAt(*e, player), npc, player, false, salt);
  return std::string();
}

// The season from the sim's week (13 weeks each, spring first).
inline Season seasonOfWeek(int week) { return Season((week / 13) & 3); }

// The played day's calendar: it starts at sim day firstSimDay and covers
// simDaysPerDay sim days (UIHSettings::VisualDaySimDays; 364 since GPL-14, a
// year, so the seasons pass inside the day; 91 = one season all day).
inline void setPlayedDay(Calendar& cal, ih::Day firstSimDay, int simDaysPerDay) {
  int yd = int(firstSimDay % ih::kDaysPerYear);
  if (yd < 0) yd += ih::kDaysPerYear;
  cal.firstYearDay = yd;
  cal.simDaysPerDay = simDaysPerDay > 0 ? simDaysPerDay : 1;
  cal.season = seasonAt(cal, 0);
}

} // namespace fromsim
} // namespace ihnpc
