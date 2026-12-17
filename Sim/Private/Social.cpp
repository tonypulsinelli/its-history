// Social life: who meets whom, opinions, gossip, courtship, bonds, children.
#include "Systems.h"
#include "NarrativeText.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace ih {
namespace sys {

static bool isPlayer(const Person& p) { return p.soul != kNone; }

// A friendship or feud the player's current self is part of goes on the soul's ledger.
// Each pair counts once a life, however often it drifts across the line.
static void countForPlayer(World& w, PersonId a, PersonId b, int LedgerTotals::*field) {
  if (w.playerSoul == kNone) return;
  Soul& s = w.soul(w.playerSoul);
  if (s.current == kNone || (s.current != a && s.current != b)) return;
  std::vector<uint64_t>& seen = field == &LedgerTotals::friendships ? s.lifeFriendPairs : s.lifeFeudPairs;
  const uint64_t key = World::pairKey(a, b);
  const auto at = std::lower_bound(seen.begin(), seen.end(), key);
  if (at != seen.end() && *at == key) return;
  seen.insert(at, key);
  s.life.*field += 1;
  s.ledger.*field += 1;
}

// SIM-06: orientation without a random draw. A few bits of the person's stable
// seed (mixed with a salt, so it is independent of the appearance genome) pick a
// number in [0, 1e6); below sameSexOnlyShare*1e6 they are drawn only to their own
// sex, below (sameSexOnly + bothSexes)*1e6 to both, else only to the other sex.
// The same for NPCs and player characters (whose agent still accepts or refuses).
bool attractedTo(const World& w, const Person& p, Sex sex) {
  const auto& rc = w.cfg.romance;
  const uint64_t roll = mix64(p.seed ^ 0x0A77AC7ED5EEDull) % 1000000ull;
  const int64_t sameOnly = int64_t(rc.sameSexOnlyShare * 1e6 + 0.5);
  const int64_t both = int64_t(rc.bothSexesShare * 1e6 + 0.5);
  if (int64_t(roll) < sameOnly) return sex == p.sex;
  if (int64_t(roll) < sameOnly + both) return true;
  return sex != p.sex;
}

bool romanticallyEligible(const World& w, const Person& a, const Person& b) {
  const auto& rc = w.cfg.romance;
  if (!a.alive() || !b.alive()) return false;
  if (!attractedTo(w, a, b.sex) || !attractedTo(w, b, a.sex)) return false; // SIM-06
  if (a.partner != kNone || b.partner != kNone) return false;
  const double ageA = a.ageYears(w.today), ageB = b.ageYears(w.today);
  if (ageA < rc.minAge || ageB < rc.minAge) return false;
  if (std::fabs(ageA - ageB) > rc.maxAgeGapYears) return false;
  if (w.closeKin(a.id, b.id)) return false;
  return true;
}

static double compatibility(const Traits& a, const Traits& b) {
  const double d = std::fabs(a.kindness - b.kindness) + std::fabs(a.sociability - b.sociability) +
                   std::fabs(a.ambition - b.ambition) + std::fabs(a.intelligence - b.intelligence);
  return 1.0 - d / 4.0; // 0..1
}

static void gossip(World& w, PersonId from, PersonId to) {
  const Person& a = w.person(from);
  const auto& kc = w.cfg.knowledge;
  int scanned = 0;
  for (size_t i = a.knowledge.size(); i-- > 0 && scanned < 16; ++scanned) {
    const FactId f = a.knowledge[i].fact;
    if (w.fact(f).significance < kc.gossipMinSignificance) continue;
    if (w.knows(to, f)) continue;
    w.learn(to, f, KnowledgeSource::Told);
    return;
  }
}

void interact(World& w, PersonId aId, PersonId bId, double bias) {
  if (aId == bId) return;
  const auto& sc = w.cfg.social;
  const auto& rc = w.cfg.romance;
  Person& a = w.person(aId);
  Person& b = w.person(bId);
  Opinion& ab = w.touch(aId, bId);
  Opinion& ba = w.touch(bId, aId);
  const double before = ab.affinity;
  const double compat = compatibility(a.traits, b.traits);
  const double kind = (a.traits.kindness + b.traits.kindness) * 0.5;
  const double argueChance =
      sc.argumentBaseChance * (1.6 - kind) * (1.0 + w.culture.fear * 0.5) * (1.0 - w.culture.trust * 0.3);
  double delta;
  bool argued = false;
  if (w.rng.chance(argueChance)) {
    argued = true;
    delta = -sc.affinityStep * 2.0;
  } else {
    delta = sc.affinityStep * (0.25 + (compat - 0.5) * sc.compatibilityScale + (kind - 0.5));
  }
  delta += bias;
  ab.affinity = clamp11(ab.affinity + delta + w.rng.normal(0, sc.affinityStep * 0.3));
  ba.affinity = clamp11(ba.affinity + delta + w.rng.normal(0, sc.affinityStep * 0.3));
  ab.familiarity = clamp01(ab.familiarity + sc.familiarityStep);
  ba.familiarity = clamp01(ba.familiarity + sc.familiarityStep);
  ab.lastContact = ba.lastContact = w.today;

  if (romanticallyEligible(w, a, b)) {
    const double cultureMul = 0.5 + w.culture.romance;
    if (argued) {
      ab.romance = clamp01(ab.romance - rc.romanceStep);
      ba.romance = clamp01(ba.romance - rc.romanceStep);
    } else {
      if (ab.affinity >= rc.attractionMinAffinity)
        ab.romance = clamp01(ab.romance + rc.romanceStep * a.traits.romanticism * cultureMul * (0.5 + compat));
      if (ba.affinity >= rc.attractionMinAffinity)
        ba.romance = clamp01(ba.romance + rc.romanceStep * b.traits.romanticism * cultureMul * (0.5 + compat));
    }
    if (ab.romance >= rc.courtingThreshold && ba.romance >= rc.courtingThreshold) {
      const uint64_t key = World::pairKey(aId, bId);
      if (!w.courtships.count(key)) w.courtships[key] = Courtship{w.today, kNone};
    }
  }

  // Friendships and feuds become facts the town knows.
  if (before < sc.friendThreshold && ab.affinity >= sc.friendThreshold && ba.affinity >= sc.friendThreshold) {
    const FactId f = w.addFact(FactKind::Friendship, 0.2, simLine("fact.friends", {textPerson("name", aId), textPerson("other", bId)}),
                               w.nameOf(aId) + " and " + w.nameOf(bId) + " became friends",
                               {aId, bId});
    w.witness(f);
    w.thisYear.friendships++;
    countForPlayer(w, aId, bId, &LedgerTotals::friendships);
  } else if (before > sc.enemyThreshold && ab.affinity <= sc.enemyThreshold && ba.affinity <= sc.enemyThreshold) {
    const FactId f = w.addFact(FactKind::Feud, 0.45, simLine("fact.enemies", {textPerson("name", aId), textPerson("other", bId)}),
                               w.nameOf(aId) + " and " + w.nameOf(bId) + " became enemies",
                               {aId, bId});
    w.witness(f);
    w.thisYear.feuds++;
    countForPlayer(w, aId, bId, &LedgerTotals::feuds);
    w.feuds[World::pairKey(aId, bId)] = w.today;
  }

  if (w.rng.chance(w.cfg.knowledge.gossipChance * a.traits.sociability)) gossip(w, aId, bId);
  if (w.rng.chance(w.cfg.knowledge.gossipChance * b.traits.sociability)) gossip(w, bId, aId);
}

void recordFailedBond(World& w, PersonId a, PersonId b, SoulId causedBy) {
  const uint64_t key = World::pairKey(a, b);
  auto it = w.lastFailedBond.find(key);
  if (it != w.lastFailedBond.end() && w.today - it->second < kDaysPerYear) {
    // Already counted this year; a player's hand still claims it.
    if (causedBy != kNone) {
      for (size_t i = w.failedBonds.size(); i-- > 0;)
        if (World::pairKey(w.failedBonds[i].a, w.failedBonds[i].b) == key) {
          if (w.failedBonds[i].causedBySoul == kNone) {
            w.failedBonds[i].causedBySoul = causedBy;
            w.soul(causedBy).ledger.bondsPrevented++;
            w.soul(causedBy).life.bondsPrevented++;
          }
          break;
        }
    }
    return;
  }
  w.lastFailedBond[key] = w.today;
  w.failedBonds.push_back(FailedBond{w.today, a, b, causedBy});
  w.thisYear.failedBonds++;
  if (causedBy != kNone) {
    w.soul(causedBy).ledger.bondsPrevented++;
    w.soul(causedBy).life.bondsPrevented++;
  }
}

void formBond(World& w, PersonId aId, PersonId bId) {
  w.person(aId).partner = bId;
  w.person(bId).partner = aId;
  w.person(aId).partneredOn = w.person(bId).partneredOn = w.today;
  w.thisYear.bonds++;
  w.stats.bonds++;
  if (w.person(aId).sex == w.person(bId).sex) w.stats.sameSexBonds++;
  const FactId f = w.addFact(FactKind::Bond, 0.5, simLine("fact.couple", {textPerson("name", aId), textPerson("other", bId)}),
                             w.nameOf(aId) + " and " + w.nameOf(bId) + " became a couple",
                             {aId, bId});
  w.witness(f);

  // Housing: a free house if there is one, else whoever already heads a
  // home takes the other in, else they lodge with family.
  Person& a = w.person(aId);
  const Person& b = w.person(bId);
  // The family name: usually the man's; a same-sex couple's is usually the first's.
  const PersonId first = a.sex == b.sex ? aId : a.sex == Sex::Male ? aId : bId;
  const std::string family = w.rng.chance(0.75) ? w.person(first).lastName : w.person(aId == first ? bId : aId).lastName;
  auto soleOccupant = [&](const Person& p) {
    return p.household != kNone && w.household(p.household).members.size() == 1 &&
           w.household(p.household).home != kNone;
  };
  if (soleOccupant(a)) {
    joinHousehold(w, bId, a.household);
  } else if (soleOccupant(b)) {
    joinHousehold(w, aId, b.household);
  } else {
    const BuildingId house = findFreeHouse(w);
    if (house != kNone) {
      const HouseholdId hh = newHouseholdFor(w, aId, family);
      joinHousehold(w, bId, hh);
      moveHousehold(w, hh, house);
    } else {
      // Lodge with the household that has more room (fewer members).
      const Person& pa = w.person(aId);
      const Person& pb = w.person(bId);
      if (pa.household == kNone) joinHousehold(w, aId, pb.household);
      else if (pb.household == kNone) joinHousehold(w, bId, pa.household);
      else if (w.household(pa.household).members.size() <= w.household(pb.household).members.size())
        joinHousehold(w, bId, pa.household);
      else
        joinHousehold(w, aId, pb.household);
    }
  }
}

void breakBond(World& w, PersonId aId, PersonId bId, SoulId causedBy, bool rumors) {
  Person& a = w.person(aId);
  Person& b = w.person(bId);
  if (a.partner != bId) return;
  a.partner = b.partner = kNone;
  a.married = b.married = false;
  w.thisYear.breakups++;
  w.touch(aId, bId).romance = 0.05;
  w.touch(bId, aId).romance = 0.05;
  const FactId f = w.addFact(FactKind::Breakup, 0.55, simLine(rumors ? "fact.breakup_rumors" : "fact.breakup", {textPerson("name", aId), textPerson("other", bId)}),
                             w.nameOf(aId) + " and " + w.nameOf(bId) + " split up" + (rumors ? " amid ugly rumors" : ""),
                             {aId, bId}, causedBy);
  w.witness(f);
  recordFailedBond(w, aId, bId, causedBy);
  if (causedBy != kNone) {
    w.soul(causedBy).ledger.bondsBroken++;
    w.soul(causedBy).life.bondsBroken++;
  }
  // One of them moves out (prefer the one who isn't the player, then the man;
  // of two women or two men, b).
  PersonId leaver = a.sex == b.sex ? bId : b.sex == Sex::Male ? bId : aId;
  if (w.person(leaver).soul != kNone) leaver = leaver == aId ? bId : aId;
  const BuildingId house = findFreeHouse(w);
  if (house != kNone) {
    const HouseholdId hh = newHouseholdFor(w, leaver, w.person(leaver).lastName);
    moveHousehold(w, hh, house);
  } else {
    const PersonId mom = w.person(leaver).mother;
    if (mom != kNone && w.person(mom).alive() && w.person(mom).household != kNone &&
        w.person(mom).household != w.person(leaver).household) {
      joinHousehold(w, leaver, w.person(mom).household);
    } else if (w.person(leaver).soul == kNone) {
      emigrate(w, leaver);
    }
  }
}

static bool accepts(World& w, const Person& self, const Person& other) {
  if (isPlayer(self) && w.agent) return w.agent->acceptsBond(w, self, other);
  return self.partner == kNone;
}

static void updateCourtships(World& w) {
  const auto& rc = w.cfg.romance;
  std::vector<uint64_t> done;
  for (auto& kv : w.courtships) {
    const PersonId a = PersonId(kv.first >> 32), b = PersonId(kv.first & 0xFFFFFFFFu);
    Person& pa = w.person(a);
    Person& pb = w.person(b);
    if (!pa.alive() || !pb.alive()) {
      done.push_back(kv.first);
      continue;
    }
    if (pa.partner != kNone || pb.partner != kNone) {
      // One of them settled with someone else.
      if (pa.partner != b) recordFailedBond(w, a, b, kv.second.sabotagedBy);
      done.push_back(kv.first);
      continue;
    }
    const Opinion* ab = w.opinion(a, b);
    const Opinion* ba = w.opinion(b, a);
    const double ra = ab ? ab->romance : 0, rb = ba ? ba->romance : 0;
    if (ra < rc.courtingThreshold * 0.6 || rb < rc.courtingThreshold * 0.6) {
      recordFailedBond(w, a, b, kv.second.sabotagedBy);
      done.push_back(kv.first);
      continue;
    }
    if (ra >= rc.bondThreshold && rb >= rc.bondThreshold) {
      const bool okA = accepts(w, pa, pb), okB = accepts(w, pb, pa);
      if (okA && okB) {
        formBond(w, a, b);
      } else {
        // A rejection. If the player refused, the failure is theirs.
        SoulId cause = kv.second.sabotagedBy;
        if (!okA && isPlayer(pa)) cause = pa.soul;
        if (!okB && isPlayer(pb)) cause = pb.soul;
        w.touch(a, b).romance = 0.1;
        w.touch(b, a).romance = 0.1;
        recordFailedBond(w, a, b, cause);
      }
      done.push_back(kv.first);
    }
  }
  for (uint64_t k : done) w.courtships.erase(k);
}

static void conceptions(World& w) {
  const auto& rc = w.cfg.romance;
  for (PersonId id : w.living) {
    Person& f = w.person(id);
    if (f.sex != Sex::Female || f.partner == kNone || f.pregnancyDue != kNone) continue;
    const Person& m = w.person(f.partner);
    if (!m.alive() || m.sex != Sex::Male) continue; // two women adopt instead (SIM-06)
    const double af = f.ageYears(w.today), am = m.ageYears(w.today);
    if (af < rc.fertileMinAge || af > rc.fertileMaxAge || am < rc.fertileMinAge || am > 70) continue;
    auto playerWants = [&](const Person& p) { return isPlayer(p) && w.agent && w.agent->wantsChild(w, p); };
    auto wants = [&](const Person& p, const Person& partner) {
      if (isPlayer(p) && w.agent) return w.agent->wantsChild(w, p);
      if (npcWantsChild(w, p)) return true;
      // The player wants another: a fond partner goes along, up to a few more than they wanted.
      if (!playerWants(partner)) return false;
      const Opinion* o = w.opinion(p.id, partner.id);
      return o && o->affinity >= rc.partnerYieldMinAffinity &&
             int(p.children.size()) < std::min(desiredChildren(w, p) + rc.partnerYieldExtraChildren,
                                               rc.partnerYieldMaxChildren);
    };
    if (!wants(f, m) || !wants(m, f)) continue;
    double chance = rc.conceptionChancePerWeek;
    if (af > 35) chance *= 1.0 - (af - 35) / 12.0;
    const bool ownHome = f.household != kNone && w.household(f.household).home != kNone &&
                         w.household(f.household).members.size() <= 2 + f.children.size();
    if (!ownHome) chance *= rc.crowdedConceptionMultiplier;
    chance *= (0.6 + 0.8 * w.culture.romance) * (1.0 - 0.5 * w.culture.fear);
    if (!w.rng.chance(chance)) continue;
    f.pregnancyDue = w.today + rc.pregnancyDays;
    f.pregnancyFather = m.id;
    const FactId fact = w.addFact(FactKind::Conception, 0.25,
                                  simLine("fact.expecting", {textPerson("name", id), textPerson("other", m.id)}),
                                  w.nameOf(id) + " is expecting a child with " +
                                                                  w.nameOf(m.id), {id, m.id});
    w.witness(fact);
  }
}

static void partnersDrift(World& w) {
  // Unhappy couples may split on their own (yearly rate applied weekly).
  const auto& rc = w.cfg.romance;
  const double p = weekly(rc.breakupChancePerYear);
  for (PersonId id : w.living) {
    Person& a = w.person(id);
    if (a.partner == kNone || a.partner < id) continue;
    const Opinion* ab = w.opinion(id, a.partner);
    const Opinion* ba = w.opinion(a.partner, id);
    const double aff = std::min(ab ? ab->affinity : 0, ba ? ba->affinity : 0);
    if (aff < rc.breakupAffinity && w.rng.chance(p * 4)) breakBond(w, id, a.partner, kNone, false);
  }
}

// Singles seek out whoever they are most drawn to, or try someone new.
static PersonId romanticTarget(World& w, const Person& p) {
  PersonId best = kNone;
  double bestScore = 0;
  for (PersonId c : w.contacts(p.id)) {
    const Person& o = w.person(c);
    if (!romanticallyEligible(w, p, o)) continue;
    const Opinion* op = w.opinion(p.id, c);
    const double score = op->romance + op->affinity * 0.5;
    if (score > bestScore) {
      bestScore = score;
      best = c;
    }
  }
  if (best != kNone && w.rng.chance(0.75)) return best;
  for (int tries = 0; tries < 8; ++tries) {
    const PersonId c = w.rng.pick(w.living);
    if (romanticallyEligible(w, p, w.person(c))) return c;
  }
  return kNone;
}

static bool sameHousehold(const World& w, PersonId a, PersonId b) {
  const PersonId h = w.person(a).household;
  return h != kNone && h == w.person(b).household;
}

// SIM-22: everyone outside the household forgets a little of someone who keeps
// to themselves. No random draws, so the hash is unchanged while nobody does.
static void fadeTheSolitary(World& w) {
  const double fade = w.cfg.social.keepToSelfFadePerWeek;
  for (PersonId id : w.living) {
    if (!w.person(id).keepsToSelf) continue;
    for (PersonId c : w.contacts(id)) {
      if (c == id || sameHousehold(w, id, c)) continue;
      Opinion* o = w.opinion(c, id);
      if (o) o->familiarity = clamp01(o->familiarity - fade);
    }
  }
}

void weeklySocial(World& w) {
  holdWeddings(w); // after the week's life events, which saw the wedding as upcoming
  const auto& sc = w.cfg.social;
  // Contexts: who shares a workplace or a classroom this week.
  std::map<BuildingId, std::vector<PersonId>> work;
  std::vector<PersonId> pupils;
  const auto& pc = w.cfg.population;
  const bool schoolOpen = w.school != kNone && w.building(w.school).open;
  for (PersonId id : w.living) {
    const Person& p = w.person(id);
    if (p.workplace != kNone) work[p.workplace].push_back(id);
    const double age = p.ageYears(w.today);
    if (schoolOpen && age >= pc.schoolStartAge && age < pc.schoolEndAge) pupils.push_back(id);
  }
  for (PersonId id : w.living) {
    const Person& p = w.person(id);
    if (!p.alive() || p.ageYears(w.today) < 3) continue;
    const int n = std::max(1, int(sc.interactionsPerWeek * (0.5 + p.traits.sociability) + w.rng.uniform()));
    for (int k = 0; k < n; ++k) {
      std::vector<double> weights{sc.householdWeight, sc.peerWeight, sc.neighborWeight,
                                  sc.romanceSeekWeight * p.traits.romanticism};
      const std::vector<PersonId>* peers = nullptr;
      if (p.workplace != kNone) peers = &work[p.workplace];
      else if (std::find(pupils.begin(), pupils.end(), id) != pupils.end()) peers = &pupils;
      if (!peers || peers->size() < 2) weights[1] = 0;
      if (p.household == kNone || w.household(p.household).members.size() < 2) weights[0] = 0;
      const bool single = p.partner == kNone && p.ageYears(w.today) >= w.cfg.romance.minAge;
      if (!single || (p.soul != kNone && w.agent)) weights[3] = 0; // the player courts by choice
      const int ctx = w.rng.weighted(weights);
      PersonId other = kNone;
      if (ctx == 0) other = w.rng.pick(w.household(p.household).members);
      else if (ctx == 1) other = w.rng.pick(*peers);
      else if (ctx == 2) other = w.rng.pick(w.living);
      else other = romanticTarget(w, p);
      if (other == kNone || other == id || !w.person(other).alive()) continue;
      if (w.person(other).ageYears(w.today) < 3) continue;
      // Someone who keeps to themselves (SIM-22) only deals with their household.
      if ((p.keepsToSelf || w.person(other).keepsToSelf) && !sameHousehold(w, id, other)) continue;
      interact(w, id, other, 0.0);
    }
  }
  fadeTheSolitary(w);
  updateCourtships(w);
  partnersDrift(w);
  conceptions(w);
}

bool weddingOn(const World& w, const Wedding& wd) {
  if (wd.a == kNone || wd.b == kNone) return false;
  const Person& a = w.person(wd.a);
  const Person& b = w.person(wd.b);
  return a.present() && b.present() && a.partner == wd.b && b.partner == wd.a && !a.married && !b.married;
}

void holdWeddings(World& w) {
  std::vector<Wedding> later;
  for (const Wedding& wd : w.weddings) {
    if (wd.day > w.today) {
      if (weddingOn(w, wd)) later.push_back(wd);
      continue;
    }
    if (!weddingOn(w, wd)) continue; // they parted, died or left before the day
    const PersonId id = wd.a, bId = wd.b;
    w.person(id).married = w.person(bId).married = true;
    const FactId f = w.addFact(FactKind::Wedding, 0.6, simLine("fact.married", {textPerson("name", id), textPerson("other", bId)}),
                               w.nameOf(id) + " married " + w.nameOf(bId), {id, bId});
    w.witness(f);
    std::string record;
    if (narrMarriageRecord(w, id, bId, record))
      w.addRecord(RecordKind::MarriageRecord, id, kNone, w.townHall, record, {f});
    else
      w.addRecord(RecordKind::MarriageRecord, id, kNone, w.townHall,
                  simLine("record.marriage", {textPerson("name", id), textPerson("other", bId), textDay("year", w.today)}),
                  "Marriage of " + w.nameOf(id) + " and " + w.nameOf(bId) + ", " + w.yearLabel() + ".", {f});
    w.thisYear.weddings++;
    w.stats.weddings++;
    if (w.playerSoul != kNone && w.soul(w.playerSoul).current != kNone) {
      // Cupid, Unlicensed: a couple the player's living self introduced.
      Soul& s = w.soul(w.playerSoul);
      const uint64_t key = World::pairKey(id, bId);
      auto at = std::lower_bound(s.lifeIntroductions.begin(), s.lifeIntroductions.end(), key);
      if (at != s.lifeIntroductions.end() && *at == key) {
        s.lifeIntroductions.erase(at);
        s.life.matchesMade++;
        s.ledger.matchesMade++;
      }
    }
  }
  w.weddings.swap(later);
}

void yearlySocial(World& w) {
  // Weddings are set (held weddingDelayWeeks later, holdWeddings), and opinions
  // of people you no longer see soften.
  const auto& rc = w.cfg.romance;
  for (PersonId id : w.living) {
    Person& a = w.person(id);
    if (a.partner == kNone || a.married || a.partner < id) continue;
    bool set = false;
    for (const Wedding& wd : w.weddings) set = set || wd.a == id || wd.b == id;
    if (set) continue; // already engaged
    if (w.rng.chance(rc.weddingChancePerYear * (0.6 + 0.8 * w.culture.trust))) {
      Wedding wd;
      wd.a = id;
      wd.b = a.partner;
      wd.day = w.today + std::max(0, rc.weddingDelayWeeks) * kDaysPerWeek;
      w.weddings.push_back(wd);
    }
  }
  holdWeddings(w); // a delay of 0 weeks marries them today, as before
  const double decay = w.cfg.social.opinionDecayPerYear;
  for (PersonId id : w.living) {
    for (PersonId other : w.contacts(id)) {
      Opinion* o = w.opinion(id, other);
      if (!o || w.today - o->lastContact < kDaysPerYear) continue;
      o->affinity *= (1.0 - decay);
      o->familiarity *= (1.0 - decay * 2.0); // faces fade too
      o->romance *= 0.5;
    }
  }
}

// ---- adoption (SIM-06) --------------------------------------------------------------

// Distinct children of either partner, born or adopted.
static int coupleChildren(const World& w, PersonId a, PersonId b) {
  std::vector<PersonId> kids;
  for (PersonId p : {a, b}) {
    const Person& q = w.person(p);
    kids.insert(kids.end(), q.children.begin(), q.children.end());
    kids.insert(kids.end(), q.adoptedChildren.begin(), q.adoptedChildren.end());
  }
  std::sort(kids.begin(), kids.end());
  return int(std::unique(kids.begin(), kids.end()) - kids.begin());
}

// A couple who could adopt this year (before the roll): see RomanceConfig.
static bool mayAdopt(const World& w, const Person& a, const Person& b) {
  const auto& rc = w.cfg.romance;
  const double adult = w.cfg.population.adultAge;
  if (!a.alive() || !b.alive() || a.partner != b.id || b.partner != a.id) return false;
  for (const Person* p : {&a, &b}) {
    const double age = p->ageYears(w.today);
    if (age < adult || age > rc.adoptMaxAge || p->pregnancyDue != kNone) return false;
  }
  if (a.household == kNone || a.household != b.household) return false;
  const Household& h = w.household(a.household);
  if (h.home == kNone || h.wealth < rc.adoptionCost) return false;
  if (coupleChildren(w, a.id, b.id) >= rc.adoptMaxChildren) return false;
  if (a.sex != b.sex) {
    if (a.partneredOn == kNone || w.today - a.partneredOn < Day(rc.adoptAfterYearsTogetherNoChildren) * kDaysPerYear)
      return false;
    for (PersonId c : a.children)
      if (w.person(c).mother == b.id || w.person(c).father == b.id) return false; // they have one together
  }
  // Both want a child; with the player, their agent decides and the partner goes along.
  const bool playerA = a.soul != kNone && w.agent, playerB = b.soul != kNone && w.agent;
  if (playerA || playerB) return w.agent->wantsChild(w, playerA ? a : b);
  return npcWantsChild(w, a) && npcWantsChild(w, b);
}

// A minor orphan in town (no living parent, never adopted), youngest first.
static PersonId orphanToAdopt(const World& w) {
  PersonId best = kNone;
  for (PersonId id : w.living) {
    const Person& c = w.person(id);
    if (!c.alive() || c.ageYears(w.today) >= w.cfg.population.adultAge) continue;
    if (c.adoptiveParents[0] != kNone || c.adoptiveParents[1] != kNone || c.partner != kNone) continue;
    if ((c.mother != kNone && w.person(c.mother).alive()) || (c.father != kNone && w.person(c.father).alive())) continue;
    if (c.soul != kNone) continue; // never the player's character
    // Already taken in by kin or a foster family (rehomeOrphans): they stay where they are.
    if (c.household != kNone) {
      bool grownUp = false;
      for (PersonId m : w.household(c.household).members)
        grownUp = grownUp || w.person(m).ageYears(w.today) >= w.cfg.population.adultAge;
      if (grownUp) continue;
    }
    if (best == kNone || c.birthDay > w.person(best).birthDay) best = id; // w.living is in id order: ties keep the lower id
  }
  return best;
}

PersonId adopt(World& w, PersonId aId, PersonId bId, PersonId child) {
  const HouseholdId hh = w.person(aId).household;
  Person& c = w.person(child);
  c.adoptiveParents = {{aId, bId}};
  c.adoptedOn = w.today;
  w.person(aId).adoptedChildren.push_back(child);
  w.person(bId).adoptedChildren.push_back(child);
  w.household(hh).wealth -= w.cfg.romance.adoptionCost;
  w.treasury += w.cfg.romance.adoptionCost;
  joinHousehold(w, child, hh);
  // Like orphans taken in (rehomeOrphans): the household knows the child; the parents are fond of them.
  for (PersonId m : w.household(hh).members) {
    if (m == child) continue;
    const bool parent = m == aId || m == bId;
    const double fam = parent ? 0.6 : 0.4;
    Opinion& o = w.touch(m, child);
    if (o.familiarity < fam) o.familiarity = fam;
    Opinion& r = w.touch(child, m);
    if (r.familiarity < fam) r.familiarity = fam;
    if (parent) {
      if (o.affinity < 0.6) o.affinity = 0.6;
      if (r.affinity < 0.5) r.affinity = 0.5;
    }
  }
  const FactId f = w.addFact(FactKind::Adoption, 0.4,
                             simLine("fact.adopted_by_couple",
                                     {textPerson("name", child), textPerson("parent", aId), textPerson("partner", bId)}),
                             w.nameOf(child) + " was adopted by " + w.nameOf(aId) + " and " + w.nameOf(bId),
                             {child, aId, bId});
  w.witness(f);
  w.addRecord(RecordKind::AdoptionRecord, child, kNone, w.townHall,
              simLine("record.adoption_couple", {textPerson("name", child), textPerson("parent", aId),
                                                 textPerson("partner", bId), textDay("year", w.today)}),
              "Adoption: " + w.nameOf(child) + ", to " + w.nameOf(aId) + " and " + w.nameOf(bId) + ", " +
                  w.yearLabel() + ".",
              {f});
  w.stats.adoptions++;
  return child;
}

void yearlyAdoptions(World& w) {
  const auto& rc = w.cfg.romance;
  const std::vector<PersonId> couples = w.living; // people may arrive below
  bool arrived = false;
  for (PersonId id : couples) {
    const PersonId bId = w.person(id).partner;
    if (bId == kNone || bId < id) continue; // each couple once, from the lower id
    if (!mayAdopt(w, w.person(id), w.person(bId))) continue;
    if (!w.rng.chance(rc.adoptChancePerYear)) continue;
    const HouseholdId hh = w.person(id).household;
    PersonId child = orphanToAdopt(w);
    if (child == kNone) {
      if (!w.rng.chance(rc.adoptInfantFromAwayChance)) continue;
      // A baby from away, created like an immigrant's child.
      const Sex sex = w.rng.chance(0.5) ? Sex::Male : Sex::Female;
      const Day born = w.today - yearsToDays(w.rng.uniform(0, 1));
      child = spawnPerson(w, sex, born, w.household(hh).familyName, kNone); // may reallocate people
      w.thisYear.immigrants++;
      w.stats.immigrants++;
      w.stats.adoptionsFromAway++;
      arrived = true;
    }
    adopt(w, id, bId, child);
  }
  if (arrived) w.refreshLiving();
}

} // namespace sys
} // namespace ih
