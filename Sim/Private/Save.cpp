// Save files (SIM-03): the whole world, exact to the bit.
//
// Layout: "IHSAVE" magic, format version, entity counts (so every reference can
// be range-checked while reading), the config, then the world. Every field of
// World and the model goes through one io() per type; the same code writes and
// reads. When a field is added to the model, add it here and bump kVersion
// (older saves then need a migration branch in the reader).
#include "ItsHistory/Simulation.h"
#include "NarrativeText.h"
#include "SaveIO.h"

#include <algorithm>

namespace ih {
namespace save {

namespace {
constexpr char kMagic[6] = {'I', 'H', 'S', 'A', 'V', 'E'};
constexpr uint32_t kVersion = 21; // 2: careers, lifestyle, effort (SIM-11, SIM-12); 3: achievement counters;
                                  // 4: town house addresses in the config (SIM-14); 5: building plans (BLD-05);
                                  // 6: Person::laidOffOn (#63); 7: deathPlace, daredBy, loop gap rules;
                                  // 8: wills (Person::will, willRecord, homeAtDeath, RebirthPlan::heirHouse, RecordKind::Will);
                                  // 9: Haunting (RebirthPlan::enemies, hauntUntil);
                                  // 10: Building::owner (BLD-06);
                                  // 11: Person::keepsToSelf (SIM-22);
                                  // 12: Return to Sender, Family Resemblance, The Same Name (RebirthPlan::letter,
                                  //     killer, Person::middleName, Soul::pastEnemies)
                                  // 13: World::landmarks, town.landmarks, economy.rebuildLandmarkCost and
                                  //     narrative.newNeighborDays/nextDoorNumberGap in the config (NAR-11)
                                  // 14: Household flags and pets, World::townEventsHeld, stormUntil, floodUntil,
                                  //     weddings; calendar, pets, romance.weddingDelayWeeks in the config (NAR-11);
                                  // 15: OmenState::readInAlmanac, Person::leftHomeOn (SIM-26)
                                  // 16: Person::deliveredBy, Building::foundedBy/foundedPopulation, ledger
                                  //     matchesMade/recordsCorrected, Soul::lifeIntroductions/lifeWrongStories,
                                  //     economy.startBusinessCost, narrative.midwifeFamily (QA-19)
                                  // 17: TextRef on Fact and Record (SIM-27)
                                  // 18: health.medicineCourseCost, noClinicMedicineCostFactor, medicineRenewDays (QA-08)
                                  // 19: Person::causeId (SIM-28)
                                  // 20: World::peakPopulation/townHallFellOn, economy.publicRepairReserve and Town Hall fire (QA-23)
                                  // 21: adoption (SIM-06): Person::adoptiveParents/adoptedChildren/adoptedOn/partneredOn,
                                  //     FactKind::Adoption, RecordKind::AdoptionRecord, WorldStats::sameSexBonds/adoptions/
                                  //     adoptionsFromAway, romance orientation/adoption config
} // namespace

struct Access {
  template <class A> static void world(A& a, World& w);
  static void rebuildIndexes(World& w);
  static size_t contactLists(const World& w) { return w.contacts_.size(); }
};

template <class A> void io(A& a, Traits& t) {
  a.f64(t.sociability);
  a.f64(t.kindness);
  a.f64(t.ambition);
  a.f64(t.intelligence);
  a.f64(t.conscientiousness);
  a.f64(t.romanticism);
  a.f64(t.familyDesire);
  a.f64(t.frailty);
}

template <class A> void io(A& a, KnownFact& k) {
  a.ref(k.fact, Ref::Fact);
  a.e(k.source, KnowledgeSource::PublicRecord);
  a.day(k.learnedOn);
}

template <class A> void io(A& a, Memory& m) {
  a.ref(m.subject, Ref::Person);
  a.f64(m.impression);
  a.f64(m.strength);
  a.i32(m.hops);
  a.ref(m.toldBy, Ref::Person);
  refs(a, m.facts, Ref::Fact);
  a.day(m.formedOn);
}

template <class A> void io(A& a, Person& p) {
  a.ref(p.id, Ref::Person);
  a.str(p.firstName);
  a.str(p.lastName);
  a.e(p.sex, Sex::Male);
  a.day(p.birthDay);
  a.day(p.deathDay);
  a.str(p.causeOfDeath);
  a.str(p.causeId);
  a.u64(p.seed);
  a.e(p.deathKind, DeathKind::Suicide);
  a.b(p.suicide);
  a.ref(p.killedBy, Ref::Person);
  a.str(p.deathPlace);
  a.ref(p.daredBy, Ref::Person);
  a.day(p.medicineUntil);
  a.b(p.emigrated);
  io(a, p.traits);
  a.ref(p.mother, Ref::Person);
  a.ref(p.father, Ref::Person);
  refs(a, p.children, Ref::Person);
  a.ref(p.partner, Ref::Person);
  a.b(p.married);
  a.ref(p.household, Ref::Household);
  a.ref(p.workplace, Ref::Building);
  a.f64(p.education);
  a.day(p.pregnancyDue);
  a.ref(p.pregnancyFather, Ref::Person);
  a.ref(p.soul, Ref::Soul);
  a.ref(p.headstone, Ref::Record);
  vec(a, p.knowledge, 9, [](A& ar, KnownFact& k) { io(ar, k); });
  vec(a, p.memories, 40, [](A& ar, Memory& m) { io(ar, m); });
  a.f64(p.uncanny);
  strings(a, p.flags);
  a.day(p.laidOffOn);
  // map<string, Day>: written in key order, read back the same way.
  size_t n = p.lifeEventsFired.size();
  if (a.count(n, 8)) {
    if (A::kReading) {
      p.lifeEventsFired.clear();
      for (size_t i = 0; i < n && a.ok(); ++i) {
        std::string k;
        Day d = 0;
        a.str(k);
        a.day(d);
        p.lifeEventsFired[k] = d;
      }
    } else {
      for (auto& kv : p.lifeEventsFired) {
        std::string k = kv.first;
        a.str(k);
        a.day(kv.second);
      }
    }
  }
  refs(a, p.recognizedBy, Ref::Person);
  a.str(p.epitaph);
  a.ref(p.latePartner, Ref::Person);
  a.str(p.middleName);
  vec(a, p.will, 12, [](A& ar, WillClause& c) {
    ar.str(c.id);
    ar.ref(c.beneficiary, Ref::Person);
    ar.ref(c.house, Ref::Building);
  });
  a.ref(p.willRecord, Ref::Record);
  a.ref(p.homeAtDeath, Ref::Building);
  a.f64(p.lifestyle);
  a.f64(p.educationEffort);
  a.f64(p.workPerformance);
  a.ref(p.careerWorkplace, Ref::Building);
  a.i32(p.careerLevel);
  a.day(p.careerSince);
  a.day(p.jobBarredUntil);
  a.b(p.keepsToSelf);
  a.day(p.leftHomeOn);
  a.ref(p.deliveredBy, Ref::Person);
  a.ref(p.adoptiveParents[0], Ref::Person);
  a.ref(p.adoptiveParents[1], Ref::Person);
  refs(a, p.adoptedChildren, Ref::Person);
  a.day(p.adoptedOn);
  a.day(p.partneredOn);
}

template <class A> void io(A& a, Opinion& o) {
  a.f64(o.affinity);
  a.f64(o.familiarity);
  a.f64(o.romance);
  a.day(o.lastContact);
}

template <class A> void io(A& a, Household& h) {
  a.ref(h.id, Ref::Household);
  a.str(h.familyName);
  a.ref(h.home, Ref::Building);
  refs(a, h.members, Ref::Person);
  a.f64(h.wealth);
  a.b(h.dissolved);
  strings(a, h.flags);
  a.day(h.petDiesOn);
  a.day(h.petDiedOn);
}

template <class A> void io(A& a, Building& b) {
  a.ref(b.id, Ref::Building);
  a.e(b.kind, BuildingKind::Workplace);
  a.str(b.name);
  a.i32(b.workplaceDef);
  a.f64(b.condition);
  a.ref(b.occupant, Ref::Household);
  a.b(b.open);
  a.day(b.builtOn);
  a.i32(b.generation);
  refs(a, b.pastOwners, Ref::Person);
  a.str(b.planText);
  a.ref(b.owner, Ref::Household);
  a.ref(b.foundedBy, Ref::Person);
  a.i32(b.foundedPopulation);
}

template <class A> void i64(A& a, int64_t& v) {
  int32_t lo = int32_t(uint32_t(uint64_t(v) & 0xffffffffu)), hi = int32_t(uint32_t(uint64_t(v) >> 32));
  a.i32(lo);
  a.i32(hi);
  v = int64_t((uint64_t(uint32_t(hi)) << 32) | uint64_t(uint32_t(lo)));
}

template <class A> void io(A& a, TextRef& t) {
  a.str(t.templateId);
  int32_t variant = t.variant;
  a.i32(variant);
  t.variant = variant;
  vec(a, t.args, 18, [](A& ar, TextArg& x) {
    ar.str(x.name);
    ar.e(x.kind, TextArgKind::Template);
    i64(ar, x.id);
    i64(ar, x.number);
    ar.str(x.key);
  });
}

template <class A> void io(A& a, Record& r) {
  a.ref(r.id, Ref::Record);
  a.b(r.permanent);
  a.e(r.kind, RecordKind::AdoptionRecord);
  a.ref(r.subject, Ref::Person);
  a.ref(r.author, Ref::Person);
  a.ref(r.location, Ref::Building);
  a.day(r.writtenOn);
  a.str(r.text);
  refs(a, r.facts, Ref::Fact);
  a.f64(r.condition);
  a.b(r.destroyed);
  a.b(r.defaced);
  a.day(r.deliverOn);
  a.ref(r.addressedSoul, Ref::Soul);
  a.b(r.delivered);
  io(a, r.ref);
}

template <class A> void io(A& a, Fact& f) {
  a.ref(f.id, Ref::Fact);
  a.day(f.day);
  a.e(f.kind, FactKind::Adoption);
  a.f64(f.significance);
  a.str(f.text);
  // QA-15: saves written before the fix can hold kNone (-1) here (an achievement
  // granted during the time-skip). Read it as "nobody" and drop it, so those
  // saves load; new saves never write it.
  vec(a, f.actors, 4, [](A& ar, int32_t& x) { ar.ref(x, Ref::Person, true); });
  if (A::kReading) f.actors.erase(std::remove(f.actors.begin(), f.actors.end(), kNone), f.actors.end());
  a.ref(f.causedBySoul, Ref::Soul);
  io(a, f.ref);
}

template <class A> void io(A& a, LedgerTotals& l) {
  a.i32(l.bondsPrevented);
  a.i32(l.bondsBroken);
  a.i32(l.sabotages);
  a.i32(l.insults);
  a.i32(l.childrenTotal);
  a.i32(l.diariesWritten);
  a.i32(l.slips);
  a.i32(l.pastHeadstonesVisited);
  a.i32(l.pastRecordsRead);
  a.i32(l.pastStoriesHeard);
  a.i32(l.factsTold);
  a.i32(l.factsInked);
  a.i32(l.feuds);
  a.i32(l.friendships);
  a.i32(l.choicesUnlocked);
  a.i32(l.peakWealthRank);
  a.i32(l.matchesMade);
  a.i32(l.recordsCorrected);
}

template <class A> void io(A& a, Soul& s) {
  a.ref(s.id, Ref::Soul);
  refs(a, s.incarnations, Ref::Person);
  a.ref(s.current, Ref::Person);
  io(a, s.ledger);
  io(a, s.life);
  strings(a, s.achievements);
  refs(a, s.pastLifeFacts, Ref::Fact);
  vec(a, s.homes, 12, [](A& ar, HomeRef& h) {
    ar.ref(h.building, Ref::Building);
    ar.i32(h.generation);
    ar.ref(h.incarnation, Ref::Person);
  });
  a.i32(s.lastGapYears);
  a.str(s.lastCausalRule);
  vec(a, s.omens, 5, [](A& ar, OmenState& o) {
    ar.i32(o.def);
    ar.b(o.met);
    ar.b(o.readInAlmanac);
  });
  a.ref(s.almanac, Ref::Record);
  a.b(s.rebirthChoiceUnlocked);
  a.b(s.lastBirthChosen);
  a.i32(s.loopStreak);
  strings(a, s.loopsFired);
  vec(a, s.lifeFriendPairs, 8, [](A& ar, uint64_t& k) { ar.u64(k); });
  vec(a, s.lifeFeudPairs, 8, [](A& ar, uint64_t& k) { ar.u64(k); });
  refs(a, s.pastEnemies, Ref::Person);
  vec(a, s.lifeIntroductions, 8, [](A& ar, uint64_t& k) { ar.u64(k); });
  vec(a, s.lifeWrongStories, 8, [](A& ar, uint64_t& k) { ar.u64(k); });
}

template <class A> void io(A& a, TownCulture& c) {
  a.f64(c.trust);
  a.f64(c.romance);
  a.f64(c.prosperity);
  a.f64(c.fear);
  a.f64(c.memory);
}

template <class A> void io(A& a, YearCounters& c) {
  int* f[] = {&c.births,  &c.deaths,    &c.bonds,       &c.weddings,   &c.breakups,  &c.failedBonds,
              &c.sabotages, &c.feuds,   &c.friendships, &c.immigrants, &c.emigrants, &c.recordsWritten};
  for (int* x : f) {
    int32_t v = int32_t(*x);
    a.i32(v);
    *x = int(v);
  }
}

template <class A> void io(A& a, RebirthPlan& r) {
  a.b(r.active);
  a.ref(r.soul, Ref::Soul);
  a.ref(r.previous, Ref::Person);
  a.day(r.deathDay);
  a.i32(r.gapYears);
  a.day(r.earliestBirth);
  a.day(r.latestBirth);
  a.str(r.causalRule);
  a.ref(r.forcedMother, Ref::Person);
  a.ref(r.forcedNewborn, Ref::Person);
  a.ref(r.chosenMother, Ref::Person);
  a.b(r.choiceUnlocked);
  a.b(r.chosenByPlayer);
  a.b(r.epilogue);
  a.ref(r.heirHouse, Ref::Building);
  refs(a, r.enemies, Ref::Person);
  a.day(r.hauntUntil);
  a.ref(r.letter, Ref::Record);
  a.ref(r.killer, Ref::Person);
}

template <class A> void io(A& a, Rng& r) {
  for (auto& s : r.state) a.u64(s);
}

// std::map<uint64_t, T> in key order.
template <class A> bool keyHoldsPeople(A& a, uint64_t k);

// Every keyed map in World is keyed by a pair of person ids.
template <class A, class T, class F> void keyed(A& a, std::map<uint64_t, T>& m, size_t minItemBytes, F fn) {
  size_t n = m.size();
  if (!a.count(n, minItemBytes)) return;
  if (A::kReading) {
    m.clear();
    uint64_t prev = 0;
    for (size_t i = 0; i < n && a.ok(); ++i) {
      uint64_t k = 0;
      a.u64(k);
      if ((i > 0 && k <= prev) || !keyHoldsPeople(a, k)) a.fail("bad pair key");
      prev = k;
      fn(a, m[k]);
    }
  } else {
    for (auto& kv : m) {
      uint64_t k = kv.first;
      a.u64(k);
      fn(a, kv.second);
    }
  }
}

// A pair or directed key holds two person ids.
template <class A> bool keyHoldsPeople(A& a, uint64_t k) {
  const int32_t hi = int32_t(uint32_t(k >> 32)), lo = int32_t(uint32_t(k & 0xFFFFFFFFu));
  const int32_t n = a.limits[int(Ref::Person)];
  return hi >= 0 && hi < n && lo >= 0 && lo < n;
}

template <class A> void Access::world(A& a, World& w) {
  a.day(w.today);
  a.u64(w.seed);
  io(a, w.rng);
  io(a, w.textRng);
  vec(a, w.people, 60, [](A& ar, Person& p) { io(ar, p); });
  vec(a, w.households, 20, [](A& ar, Household& h) { io(ar, h); });
  vec(a, w.buildings, 30, [](A& ar, Building& b) { io(ar, b); });
  vec(a, w.landmarks, 10, [](A& ar, Landmark& l) {
    ar.str(l.name);
    ar.f64(l.condition);
    ar.b(l.open);
  });
  vec(a, w.records, 40, [](A& ar, Record& r) { io(ar, r); });
  vec(a, w.facts, 20, [](A& ar, Fact& f) { io(ar, f); });
  vec(a, w.souls, 40, [](A& ar, Soul& s) { io(ar, s); });
  io(a, w.culture);
  a.f64(w.treasury);
  a.i32(w.peakPopulation);
  a.day(w.townHallFellOn);
  a.ref(w.school, Ref::Building);
  a.ref(w.townHall, Ref::Building);
  a.ref(w.cemetery, Ref::Building);
  a.b(w.clinicOpen);
  a.day(w.playerRiskDay);
  {
    // map<string, Day>: written in key order, read back the same way.
    size_t n = w.townEventsHeld.size();
    if (a.count(n, 8)) {
      if (A::kReading) {
        w.townEventsHeld.clear();
        for (size_t i = 0; i < n && a.ok(); ++i) {
          std::string k;
          Day d = 0;
          a.str(k);
          a.day(d);
          w.townEventsHeld[k] = d;
        }
      } else {
        for (auto& kv : w.townEventsHeld) {
          std::string k = kv.first;
          a.str(k);
          a.day(kv.second);
        }
      }
    }
  }
  a.day(w.stormUntil);
  a.day(w.floodUntil);
  vec(a, w.weddings, 12, [](A& ar, Wedding& wd) {
    ar.ref(wd.a, Ref::Person);
    ar.ref(wd.b, Ref::Person);
    ar.day(wd.day);
  });
  keyed(a, w.courtships, 12, [](A& ar, Courtship& c) {
    ar.day(c.since);
    ar.ref(c.sabotagedBy, Ref::Soul);
  });
  keyed(a, w.feuds, 12, [](A& ar, Day& d) { ar.day(d); });
  vec(a, w.failedBonds, 16, [](A& ar, FailedBond& f) {
    ar.day(f.day);
    ar.ref(f.a, Ref::Person);
    ar.ref(f.b, Ref::Person);
    ar.ref(f.causedBySoul, Ref::Soul);
  });
  keyed(a, w.lastFailedBond, 12, [](A& ar, Day& d) { ar.day(d); });
  keyed(a, w.sabotageHeat, 16, [](A& ar, World::SabotageHeat& h) {
    ar.i32(h.repeats);
    ar.day(h.last);
  });
  io(a, w.rebirth);
  a.e(w.runState, RunState::Ended);
  a.e(w.runEnd, RunEnd::Retired);
  {
    WorldStats& s = w.stats;
    a.i32(s.births);
    a.i32(s.deaths);
    a.i32(s.bonds);
    a.i32(s.weddings);
    a.i32(s.immigrants);
    a.i32(s.emigrants);
    a.day(s.lastBirth);
    a.i32(s.sameSexBonds);
    a.i32(s.adoptions);
    a.i32(s.adoptionsFromAway);
  }
  io(a, w.thisYear);
  vec(a, w.history, 100, [](A& ar, YearSnapshot& y) {
    ar.i32(y.year);
    ar.i32(y.population);
    io(ar, y.counters);
    io(ar, y.culture);
    ar.i32(y.standingHouses);
    ar.i32(y.ruinedBuildings);
  });
  a.b(w.extinct);
  a.ref(w.playerSoul, Ref::Soul);
  a.i32(w.playerActionsUsed);
  refs(a, w.living, Ref::Person);

  // Opinions, sorted by key (the live table is unordered), and each person's
  // contact list in its exact order: iteration order drives the RNG.
  if (A::kReading) {
    size_t n = 0;
    if (a.count(n, 40)) {
      w.opinions_.clear();
      w.opinions_.reserve(n);
      uint64_t prev = 0;
      for (size_t i = 0; i < n && a.ok(); ++i) {
        uint64_t k = 0;
        a.u64(k);
        if ((i > 0 && k <= prev) || !keyHoldsPeople(a, k)) a.fail("bad opinion key");
        prev = k;
        io(a, w.opinions_[k]);
      }
    }
  } else {
    std::vector<uint64_t> keys;
    keys.reserve(w.opinions_.size());
    for (const auto& kv : w.opinions_) keys.push_back(kv.first); // collected, then sorted: order-free
    std::sort(keys.begin(), keys.end());
    size_t n = keys.size();
    a.count(n, 40);
    for (uint64_t k : keys) {
      a.u64(k);
      io(a, w.opinions_[k]);
    }
  }
  vec(a, w.contacts_, 4, [](A& ar, std::vector<PersonId>& c) { refs(ar, c, Ref::Person); });
}

void Access::rebuildIndexes(World& w) {
  w.knowIndex_.assign(w.people.size(), {});
  for (size_t i = 0; i < w.people.size(); ++i) {
    const auto& k = w.people[i].knowledge;
    for (size_t j = 0; j < k.size(); ++j) w.knowIndex_[i][k[j].fact] = j;
  }
}

namespace {

bool validate(const World& w, std::string& error) {
  auto bad = [&](const char* why) {
    error = std::string("inconsistent save: ") + why;
    return false;
  };
  for (size_t i = 0; i < w.people.size(); ++i)
    if (w.people[i].id != PersonId(i)) return bad("person ids");
  for (size_t i = 0; i < w.households.size(); ++i)
    if (w.households[i].id != HouseholdId(i)) return bad("household ids");
  for (size_t i = 0; i < w.buildings.size(); ++i)
    if (w.buildings[i].id != BuildingId(i)) return bad("building ids");
  for (size_t i = 0; i < w.records.size(); ++i)
    if (w.records[i].id != RecordId(i)) return bad("record ids");
  for (size_t i = 0; i < w.facts.size(); ++i)
    if (w.facts[i].id != FactId(i)) return bad("fact ids");
  for (size_t i = 0; i < w.souls.size(); ++i)
    if (w.souls[i].id != SoulId(i)) return bad("soul ids");
  for (const Building& b : w.buildings)
    if (b.workplaceDef < -1 || b.workplaceDef >= int(w.cfg.town.workplaces.size())) return bad("workplace kind");
  if (!w.landmarks.empty() && w.landmarks.size() != w.cfg.town.landmarks.size()) return bad("landmarks");
  for (const Soul& s : w.souls)
    for (const OmenState& o : s.omens)
      if (o.def < -1 || o.def >= int(w.cfg.rebirthChoice.omenPool.size())) return bad("omen");
  return true;
}

} // namespace
} // namespace save

std::string Simulation::save() const {
  World& w = *world_; // the writer only reads; io() is shared with the reader
  save::Out a;
  for (char c : save::kMagic) {
    uint8_t x = uint8_t(c);
    a.u8(x);
  }
  uint32_t version = save::kVersion;
  a.u32(version);
  int32_t counts[int(save::Ref::Count)] = {int32_t(w.people.size()),  int32_t(w.households.size()),
                                           int32_t(w.buildings.size()), int32_t(w.records.size()),
                                           int32_t(w.facts.size()),   int32_t(w.souls.size())};
  for (auto& c : counts) a.i32(c);
  SimConfig cfg = w.cfg;
  save::config(a, cfg);
  save::Access::world(a, w);
  return a.bytes;
}

bool Simulation::load(const std::string& bytes, std::string& error) {
  save::In a(bytes);
  for (char c : save::kMagic) {
    uint8_t x = 0;
    a.u8(x);
    if (x != uint8_t(c)) {
      error = "not an It's History save";
      return false;
    }
  }
  uint32_t version = 0;
  a.u32(version);
  if (version != save::kVersion) {
    error = "save format " + std::to_string(version) + " is not supported (this build reads " +
            std::to_string(save::kVersion) + ")";
    return false;
  }
  for (auto& lim : a.limits) {
    a.i32(lim);
    if (lim < 0) a.fail("negative count");
  }
  SimConfig cfg;
  save::config(a, cfg);
  if (!a.ok()) {
    error = a.error;
    return false;
  }
  std::unique_ptr<World> fresh(new World(cfg, 0));
  save::Access::world(a, *fresh);
  if (a.ok() && !a.atEnd()) a.fail("trailing bytes");
  if (!a.ok()) {
    error = a.error;
    return false;
  }
  const int32_t* lim = a.limits;
  const World& f = *fresh;
  if (int32_t(f.people.size()) != lim[0] || int32_t(f.households.size()) != lim[1] ||
      int32_t(f.buildings.size()) != lim[2] || int32_t(f.records.size()) != lim[3] ||
      int32_t(f.facts.size()) != lim[4] || int32_t(f.souls.size()) != lim[5] ||
      save::Access::contactLists(f) != f.people.size()) {
    error = "inconsistent save: entity counts";
    return false;
  }
  if (!save::validate(f, error)) return false;
  save::Access::rebuildIndexes(*fresh);

  // Life-event conditions resolve config values when compiled: recompile the
  // banks under the save's config if it differs from the one they were built for.
  std::shared_ptr<const NarrativeBank> bank = world_->narrative;
  if (bank && configToJson(world_->cfg) != configToJson(fresh->cfg)) {
    std::shared_ptr<NarrativeBank> rebuilt(new NarrativeBank());
    if (!sys::loadNarrativeBank(*rebuilt, bank->sources, fresh->cfg, error)) return false;
    bank = rebuilt;
  }

  // The running game's parts carry over; the history comes from the file. The
  // World object itself stays where it is, so hooks and callers that hold
  // `World&` (the likeness adapter, UI bindings) stay valid.
  World& w = *world_;
  PlayerAgent* agent = w.agent;
  auto onFact = std::move(w.onFact);
  auto onLifeEvent = std::move(w.onLifeEvent);
  auto onAchievement = std::move(w.onAchievement);
  auto likeness = std::move(w.likeness);
  const bool eventFeed = w.eventFeed; // the switch is the game's; the list and gap start over
  w = std::move(*fresh);
  w.eventFeed = eventFeed;
  w.agent = agent;
  w.onFact = std::move(onFact);
  w.onLifeEvent = std::move(onLifeEvent);
  w.onAchievement = std::move(onAchievement);
  w.likeness = std::move(likeness);
  w.narrative = bank;
  return true;
}

} // namespace ih
