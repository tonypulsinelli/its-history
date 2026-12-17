#include "ItsHistory/World.h"
#include "NarrativeText.h"

#include <algorithm>
#include <cstring>

namespace ih {

PersonId World::addPerson(Person p) {
  p.id = PersonId(people.size());
  // Stable appearance seed: depends only on the world seed and the id, never on
  // the RNG stream, so the character library can rebuild faces from a save.
  p.seed = mix64(seed ^ mix64(uint64_t(p.id) + 1));
  people.push_back(std::move(p));
  contacts_.emplace_back();
  knowIndex_.emplace_back();
  return people.back().id;
}

HouseholdId World::addHousehold(const std::string& familyName, BuildingId home, double wealth) {
  Household h;
  h.id = HouseholdId(households.size());
  h.familyName = familyName;
  h.home = home;
  h.wealth = wealth;
  households.push_back(h);
  if (home != kNone) building(home).occupant = h.id;
  return h.id;
}

LifeStage World::stageOf(const Person& p) const {
  const double age = p.ageYears(today);
  if (age < 4) return LifeStage::Infant;
  if (age < 13) return LifeStage::Child;
  if (age < cfg.population.adultAge) return LifeStage::Adolescent;
  if (age < cfg.population.elderAge) return LifeStage::Adult;
  return LifeStage::Elder;
}

void World::refreshLiving() {
  living.clear();
  for (const auto& p : people)
    if (p.alive()) living.push_back(p.id);
}

uint64_t World::dirKey(PersonId from, PersonId to) { return (uint64_t(uint32_t(from)) << 32) | uint32_t(to); }

uint64_t World::pairKey(PersonId a, PersonId b) { return a < b ? dirKey(a, b) : dirKey(b, a); }

Opinion* World::opinion(PersonId from, PersonId to) {
  auto it = opinions_.find(dirKey(from, to));
  return it == opinions_.end() ? nullptr : &it->second;
}

const Opinion* World::opinion(PersonId from, PersonId to) const {
  auto it = opinions_.find(dirKey(from, to));
  return it == opinions_.end() ? nullptr : &it->second;
}

Opinion& World::touch(PersonId from, PersonId to) {
  auto key = dirKey(from, to);
  auto it = opinions_.find(key);
  if (it != opinions_.end()) return it->second;
  contacts_[size_t(from)].push_back(to);
  Opinion& o = opinions_[key];
  o.lastContact = today;
  return o;
}

const std::vector<PersonId>& World::contacts(PersonId p) const { return contacts_[size_t(p)]; }

double World::reputation(PersonId p) const {
  double sum = 0, weight = 0;
  for (PersonId other : contacts_[size_t(p)]) {
    const Opinion* o = opinion(other, p);
    if (!o) continue;
    sum += o->affinity * o->familiarity;
    weight += o->familiarity;
  }
  return weight > 0 ? sum / weight : 0.0;
}

FactId World::addFact(FactKind kind, double significance, const std::string& text,
                      const std::vector<PersonId>& actors, SoulId causedBy) {
  return addFact(kind, significance, TextRef{}, text, actors, causedBy);
}

FactId World::addFact(FactKind kind, double significance, const TextRef& ref, const std::string& english,
                      const std::vector<PersonId>& actors, SoulId causedBy) {
  const std::string text = ref.empty() ? english : say(ref, english);
  Fact f;
  f.ref = ref;
  f.id = FactId(facts.size());
  f.day = today;
  f.kind = kind;
  f.significance = significance;
  f.text = text;
  f.actors = actors;
  f.causedBySoul = causedBy;
  facts.push_back(f);
  if (onFact) onFact(facts.back());
  if (eventFeed) {
    SimEvent e;
    e.kind = SimEventKind::Fact;
    e.fact = f.id;
    e.factKind = kind;
    e.subject = actors.empty() ? kNone : actors[0];
    e.text = text;
    emit(std::move(e));
  }
  return f.id;
}

const char* toString(SimEventKind k) {
  switch (k) {
    case SimEventKind::Fact: return "Fact";
    case SimEventKind::LifeEvent: return "LifeEvent";
    case SimEventKind::Achievement: return "Achievement";
    case SimEventKind::Birth: return "Birth";
    case SimEventKind::Death: return "Death";
    case SimEventKind::Moved: return "Moved";
    case SimEventKind::LeftTown: return "LeftTown";
    case SimEventKind::BuildingStage: return "BuildingStage";
    case SimEventKind::Rebirth: return "Rebirth";
    case SimEventKind::RunEnded: return "RunEnded";
  }
  return "?";
}

static GapSummary::BuildingChange buildingState(const World& w, const Building& b) {
  GapSummary::BuildingChange c;
  c.building = b.id;
  c.conditionBefore = c.conditionAfter = b.condition;
  c.stageBefore = c.stageAfter = b.stage(w.cfg.buildings.ruinBelow, w.cfg.buildings.emptyLotBelow);
  c.generationBefore = c.generationAfter = b.generation;
  c.occupantBefore = c.occupantAfter = b.occupant;
  return c;
}

void World::beginGap() {
  gapStart.clear();
  if (!eventFeed) return;
  for (const auto& b : buildings) gapStart.push_back(buildingState(*this, b));
}

void World::endGap(PersonId rebornAs, const std::string& causalRule) {
  if (!eventFeed || rebirth.soul == kNone) {
    gapStart.clear();
    return;
  }
  GapSummary g;
  g.valid = true;
  g.soul = rebirth.soul;
  g.previous = rebirth.previous;
  g.rebornAs = rebornAs;
  g.deathDay = rebirth.deathDay;
  g.endDay = today;
  g.gapYears = (today - rebirth.deathDay) / kDaysPerYear;
  g.causalRule = causalRule;
  g.beforeKnown = !gapStart.empty();
  for (const auto& b : buildings) {
    GapSummary::BuildingChange c = buildingState(*this, b);
    if (size_t(b.id) < gapStart.size()) {
      const auto& s = gapStart[size_t(b.id)];
      c.conditionBefore = s.conditionBefore;
      c.stageBefore = s.stageBefore;
      c.generationBefore = s.generationBefore;
      c.occupantBefore = s.occupantBefore;
    } else if (g.beforeKnown) { // built during the gap
      c.conditionBefore = 0;
      c.stageBefore = BuildingStage::EmptyLot;
      c.occupantBefore = kNone;
    }
    g.buildings.push_back(c);
  }
  for (const auto& p : people) {
    if (p.id != rebornAs && p.birthDay >= g.deathDay && p.birthDay <= today) g.births.push_back(p.id);
    if (p.id != g.previous && p.deathDay != kNone && p.deathDay >= g.deathDay && p.deathDay <= today)
      g.deaths.push_back(p.id);
  }
  for (const auto& f : facts)
    if (f.day >= g.deathDay && f.day <= today && (f.kind == FactKind::MovedIn || f.kind == FactKind::MovedOut))
      g.moves.push_back(f.id);
  g.remembered = soul(g.soul).pastLifeFacts;
  lastGap = std::move(g);
  gapStart.clear();
}

const KnownFact* World::knowledgeOf(PersonId p, FactId f) const {
  const auto& idx = knowIndex_[size_t(p)];
  auto it = idx.find(f);
  if (it == idx.end()) return nullptr;
  return &people[size_t(p)].knowledge[it->second];
}

bool World::knows(PersonId p, FactId f) const { return knowledgeOf(p, f) != nullptr; }

size_t World::forgetAll(PersonId p) {
  if (p == kNone || size_t(p) >= people.size()) return 0;
  Person& who = people[size_t(p)];
  const size_t n = who.knowledge.size();
  std::vector<KnownFact>().swap(who.knowledge); // give the memory back
  std::unordered_map<FactId, size_t>().swap(knowIndex_[size_t(p)]);
  return n;
}

size_t World::dropGoneTies(PersonId p) {
  if (p == kNone || size_t(p) >= people.size()) return 0;
  const Person& who = people[size_t(p)];
  if (who.alive() || who.soul != kNone) return 0;
  size_t n = 0;
  for (PersonId c : contacts_[size_t(p)]) {
    const Person& other = people[size_t(c)];
    if (other.alive() || other.soul != kNone) continue; // the living, and past selves, keep theirs
    if (other.deathDay != kNone && other.deathDay >= today) continue; // still due an obituary
    n += opinions_.erase(dirKey(p, c));
    n += opinions_.erase(dirKey(c, p));
  }
  // Their own list goes; ties to the living or to past selves stay in the table,
  // read from the other side.
  std::vector<PersonId> keep;
  for (PersonId c : contacts_[size_t(p)])
    if (opinions_.count(dirKey(p, c))) keep.push_back(c);
  keep.shrink_to_fit();
  contacts_[size_t(p)].swap(keep);
  return n;
}

void World::learn(PersonId p, FactId f, KnowledgeSource src) {
  if (p == kNone || f == kNone) return;
  auto& idx = knowIndex_[size_t(p)];
  if (idx.count(f)) return;
  Person& who = people[size_t(p)];
  idx[f] = who.knowledge.size();
  who.knowledge.push_back(KnownFact{f, src, today});
  // A past life's pencil fact, now known for real in this life: inked.
  if (who.soul != kNone && soul(who.soul).current == p) {
    Soul& s = soul(who.soul);
    if (std::binary_search(s.pastLifeFacts.begin(), s.pastLifeFacts.end(), f)) {
      s.life.factsInked++;
      s.ledger.factsInked++;
    }
  }
  // Learning of a scandal changes how you see whoever caused it.
  const Fact& fact = facts[size_t(f)];
  if ((fact.kind == FactKind::Sabotage || fact.kind == FactKind::Insult || fact.kind == FactKind::Killing) &&
      !fact.actors.empty()) {
    const PersonId culprit = fact.actors[0];
    if (culprit != p && culprit != kNone) {
      const double hit = fact.kind == FactKind::Sabotage ? cfg.knowledge.scandalOpinionHit
                         : fact.kind == FactKind::Killing ? cfg.health.killingOpinionHit
                                                          : cfg.knowledge.insultOpinionHit;
      Opinion& o = touch(p, culprit);
      o.affinity = o.affinity - hit < -1.0 ? -1.0 : o.affinity - hit;
      if (o.familiarity < 0.1) o.familiarity = 0.1;
      touch(culprit, p);
    }
  }
}

void World::witness(FactId f, const std::vector<PersonId>& extra) {
  const Fact& fact = facts[size_t(f)];
  std::vector<PersonId> ids = fact.actors;
  ids.insert(ids.end(), extra.begin(), extra.end());
  for (PersonId a : ids) {
    if (a < 0 || a >= PersonId(people.size()) || !people[size_t(a)].alive()) continue;
    learn(a, f, KnowledgeSource::Lived);
    if (cfg.knowledge.witnessHouseholdShare > 0) {
      const HouseholdId hh = people[size_t(a)].household;
      if (hh != kNone)
        for (PersonId m : households[size_t(hh)].members) learn(m, f, KnowledgeSource::Lived);
    }
  }
}

RecordId World::addRecord(RecordKind kind, PersonId subject, PersonId author, BuildingId location,
                          const std::string& text, const std::vector<FactId>& factIds) {
  Record r;
  r.id = RecordId(records.size());
  r.kind = kind;
  r.subject = subject;
  r.author = author;
  r.location = location;
  r.writtenOn = today;
  r.text = text;
  r.facts = factIds;
  records.push_back(r);
  thisYear.recordsWritten++;
  return r.id;
}

RecordId World::addRecord(RecordKind kind, PersonId subject, PersonId author, BuildingId location,
                          const TextRef& ref, const std::string& english, const std::vector<FactId>& factIds) {
  const RecordId r = addRecord(kind, subject, author, location, ref.empty() ? english : say(ref, english), factIds);
  records[size_t(r)].ref = ref;
  return r;
}

std::string World::say(const TextRef& ref, const std::string& english) const {
  return sys::sayLine(*this, ref, english);
}

std::string World::nameOf(PersonId id) const {
  if (id == kNone) return "nobody";
  return people[size_t(id)].fullName();
}

bool World::isDescendantOf(PersonId p, PersonId ancestor, int maxDepth) const {
  if (p == kNone || ancestor == kNone || maxDepth <= 0) return false;
  const Person& x = people[size_t(p)];
  if (x.mother == ancestor || x.father == ancestor) return true;
  return isDescendantOf(x.mother, ancestor, maxDepth - 1) || isDescendantOf(x.father, ancestor, maxDepth - 1);
}

bool World::isFamilyDescendantOf(PersonId p, PersonId ancestor, int maxDepth) const {
  if (p == kNone || ancestor == kNone || maxDepth <= 0) return false;
  const Person& x = people[size_t(p)];
  for (PersonId par : {x.mother, x.father, x.adoptiveParents[0], x.adoptiveParents[1]})
    if (par == ancestor) return true;
  for (PersonId par : {x.mother, x.father, x.adoptiveParents[0], x.adoptiveParents[1]})
    if (isFamilyDescendantOf(par, ancestor, maxDepth - 1)) return true;
  return false;
}

bool World::adoptiveKin(PersonId a, PersonId b) const {
  if (a == b) return false;
  const Person& x = people[size_t(a)];
  const Person& y = people[size_t(b)];
  auto hasParent = [](const Person& p, PersonId par, bool adoptiveOnly) {
    if (par == kNone) return false;
    if (p.adoptiveParents[0] == par || p.adoptiveParents[1] == par) return true;
    return !adoptiveOnly && (p.mother == par || p.father == par);
  };
  if (hasParent(x, b, true) || hasParent(y, a, true)) return true;
  for (PersonId par : x.adoptiveParents)
    if (hasParent(y, par, false)) return true;
  for (PersonId par : y.adoptiveParents)
    if (hasParent(x, par, false)) return true;
  return false;
}

bool World::closeKin(PersonId a, PersonId b) const {
  if (a == b) return true;
  const Person& x = people[size_t(a)];
  const Person& y = people[size_t(b)];
  if (x.mother == b || x.father == b || y.mother == a || y.father == a) return true;
  if (x.mother != kNone && (x.mother == y.mother)) return true;
  if (x.father != kNone && (x.father == y.father)) return true;
  if (isDescendantOf(a, b, 3) || isDescendantOf(b, a, 3)) return true;
  if (adoptiveKin(a, b)) return true;
  // first cousins share a grandparent
  auto grands = [&](const Person& p) {
    std::vector<PersonId> g;
    for (PersonId par : {p.mother, p.father})
      if (par != kNone) {
        g.push_back(people[size_t(par)].mother);
        g.push_back(people[size_t(par)].father);
      }
    return g;
  };
  auto gx = grands(x), gy = grands(y);
  for (PersonId g : gx)
    if (g != kNone && std::find(gy.begin(), gy.end(), g) != gy.end()) return true;
  return false;
}

static inline uint64_t hd(double d) {
  // Quantize so the hash is stable while still catching divergence.
  return uint64_t(int64_t(d * 1e6));
}

uint64_t hashWorld(const World& w) {
  uint64_t h = 0xC0FFEEull;
  auto add = [&](uint64_t v) { h = mix64(h ^ v); };
  add(uint64_t(w.today));
  for (auto s : w.rng.state) add(s);
  for (const auto& p : w.people) {
    add(uint64_t(p.id));
    add(uint64_t(p.deathDay + 1));
    add(uint64_t(p.partner + 1));
    add(uint64_t(p.household + 1));
    add(uint64_t(p.workplace + 1));
    add(hd(p.education));
    add(p.knowledge.size());
    add(p.memories.size());
    add(p.emigrated);
  }
  for (const auto& b : w.buildings) {
    add(hd(b.condition));
    add(uint64_t(b.occupant + 1));
  }
  for (const auto& l : w.landmarks) add(hd(l.condition) ^ uint64_t(l.open));
  add(uint64_t(int64_t(w.stormUntil)) ^ (uint64_t(int64_t(w.floodUntil)) << 32));
  for (const auto& wd : w.weddings) add(uint64_t(wd.a + 1) ^ (uint64_t(wd.day) << 32));
  for (const auto& hh : w.households) add(uint64_t(int64_t(hh.petDiesOn)) ^ hh.flags.size());
  for (const auto& r : w.records) add(hd(r.condition) ^ uint64_t(r.destroyed));
  add(w.facts.size());
  add(hd(w.treasury));
  add(hd(w.culture.romance) ^ hd(w.culture.fear));
  return h;
}

} // namespace ih
