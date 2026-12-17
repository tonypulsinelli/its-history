// Legacy: what survives a person. Memories in other minds, stories passed to
// children (fading and warping), records, headstones and estates.
#include "Systems.h"
#include "NarrativeText.h"

#include <algorithm>
#include <cmath>

namespace ih {
namespace sys {

std::vector<FactId> factsAbout(const World& w, PersonId knower, PersonId subject, size_t max) {
  std::vector<FactId> out;
  for (const auto& k : w.person(knower).knowledge) {
    const Fact& f = w.fact(k.fact);
    if (std::find(f.actors.begin(), f.actors.end(), subject) != f.actors.end()) out.push_back(f.id);
  }
  std::stable_sort(out.begin(), out.end(),
                   [&](FactId a, FactId b) { return w.fact(a).significance > w.fact(b).significance; });
  if (out.size() > max) out.resize(max);
  return out;
}

static void addMemory(World& w, PersonId holder, const Memory& m) {
  auto& mems = w.person(holder).memories;
  for (auto& existing : mems) {
    if (existing.subject != m.subject) continue;
    if (existing.strength < m.strength) existing = m;
    return;
  }
  mems.push_back(m);
  const int cap = w.cfg.knowledge.maxMemoriesPerPerson;
  if (int(mems.size()) > cap) {
    auto weakest = std::min_element(mems.begin(), mems.end(),
                                     [](const Memory& a, const Memory& b) { return a.strength < b.strength; });
    mems.erase(weakest);
  }
}

void formMemoriesOf(World& w, PersonId gone) {
  const auto& kc = w.cfg.knowledge;
  const std::vector<PersonId> contacts = w.contacts(gone);
  for (PersonId c : contacts) {
    if (c == gone || !w.person(c).alive()) continue;
    const Opinion* o = w.opinion(c, gone);
    if (!o || o->familiarity < kc.memoryMinFamiliarity) continue;
    Memory m;
    m.subject = gone;
    m.impression = o->affinity;
    m.strength = clamp01(o->familiarity * 1.2);
    m.hops = 0;
    m.facts = factsAbout(w, c, gone, 4);
    m.formedOn = w.today;
    addMemory(w, c, m);
  }
}

// The line id in sim_fallbacks.json ("" = no epitaph) and its built-in English.
// SIM-06: for estates, wills, mourning and epitaphs a child is a child, born or adopted.
static std::vector<PersonId> familyChildren(const Person& p) {
  std::vector<PersonId> out = p.children;
  out.insert(out.end(), p.adoptedChildren.begin(), p.adoptedChildren.end());
  return out;
}

static std::string epitaphFor(const World& w, const Person& p, double rep, std::string* id = nullptr) {
  const char* key = "";
  const char* text = "";
  if (rep > 0.45) {
    key = familyChildren(p).empty() ? "epitaph.beloved_by_all" : "epitaph.beloved_parent";
    text = familyChildren(p).empty() ? "Beloved by all who knew them" : "Beloved parent, missed by all";
  } else if (rep > 0.15) {
    key = familyChildren(p).empty() ? "epitaph.good_neighbor" : "epitaph.devoted_to_family";
    text = familyChildren(p).empty() ? "A good neighbor" : "Devoted to family";
  } else if (rep > -0.15) {
    key = "epitaph.rest_in_peace";
    text = "Rest in peace";
  }
  if (id) *id = key;
  (void)w;
  return text;
}

// ---- wills (SIM-07) ------------------------------------------------------------
// Clause ids are Narrative's (legacy_templates.json templates.Will).
namespace {
struct WillClauseSpec {
  const char* id;
  bool needsHouse, needsChildren, needsElder, needsBeneficiary;
};
const WillClauseSpec kWillClauses[] = {
    {"first_child_born_in_house", true, false, false, false},
    {"house_to_person", true, false, false, true},
    {"savings_split", false, true, false, false},
    {"savings_to_person", false, false, false, true},
    {"to_enemy_nothing", false, false, false, true},
    {"keepsake", false, false, false, true},
    {"town_bequest", false, false, false, false},
    {"epitaph_request", false, false, true, false},
    {"no_fuss", false, false, false, false},
};

const WillClauseSpec* willSpec(const std::string& id) {
  for (const auto& c : kWillClauses)
    if (id == c.id) return &c;
  return nullptr;
}

bool hasClause(const std::vector<WillClause>& clauses, const char* id) {
  for (const auto& c : clauses)
    if (c.id == id) return true;
  return false;
}

std::string plainClause(const World& w, PersonId testator, const WillClause& c) {
  const Person& t = w.person(testator);
  const std::string house = t.household != kNone && w.household(t.household).home != kNone
                                ? w.building(w.household(t.household).home).name
                                : "My house";
  const std::string other = c.beneficiary != kNone ? w.person(c.beneficiary).fullName() : "someone";
  if (c.id == "first_child_born_in_house") return house + " to the first child born in it after my death.";
  if (c.id == "house_to_person") return house + " to " + other + ".";
  if (c.id == "savings_split") return "My savings to my children, in equal shares.";
  if (c.id == "savings_to_person") return "My savings to " + other + ".";
  if (c.id == "to_enemy_nothing") return "To " + other + ", nothing.";
  if (c.id == "keepsake") return "A keepsake to " + other + ".";
  if (c.id == "town_bequest") return "Something to the town.";
  if (c.id == "epitaph_request") return "On my stone: " + t.epitaph;
  return "No fuss.";
}

bool willLegible(const World& w, const Person& p) {
  if (p.willRecord == kNone || p.will.empty()) return false;
  const Record& r = w.record(p.willRecord);
  return !r.destroyed && r.condition >= w.cfg.knowledge.recordLegibleBelowCondition;
}
} // namespace

bool willHas(const World& w, const Person& p, const char* id) { return willLegible(w, p) && hasClause(p.will, id); }

BuildingId willHouse(const World& w, const Person& p, const char* id) {
  if (!willLegible(w, p)) return kNone;
  for (const auto& c : p.will)
    if (c.id == id) return c.house;
  return kNone;
}

bool checkWill(const World& w, PersonId testator, const std::vector<WillClause>& in, std::vector<WillClause>& out) {
  out.clear();
  if (in.empty() || in.size() > sizeof(kWillClauses) / sizeof(kWillClauses[0])) return false;
  const Person& me = w.person(testator);
  const bool home = me.household != kNone && w.household(me.household).home != kNone;
  bool kids = false;
  for (PersonId c : familyChildren(me)) kids = kids || w.person(c).alive();
  const bool elder = me.ageYears(w.today) >= w.cfg.population.elderAge;
  for (const auto& c : in) {
    const WillClauseSpec* spec = willSpec(c.id);
    if (!spec || hasClause(out, spec->id)) return false;
    if ((spec->needsHouse && !home) || (spec->needsChildren && !kids)) return false;
    if (spec->needsElder && (!elder || me.epitaph.empty())) return false; // writeEpitaph first
    WillClause k{c.id, kNone, kNone};
    if (spec->needsHouse) k.house = w.household(me.household).home; // the house the will names
    if (spec->needsBeneficiary) {
      const PersonId b = c.beneficiary;
      if (b < 0 || b >= PersonId(w.people.size()) || b == testator || !w.person(b).alive()) return false;
      k.beneficiary = b;
    }
    out.push_back(k);
  }
  // One house, one estate: these pairs contradict each other.
  if (hasClause(out, "first_child_born_in_house") && hasClause(out, "house_to_person")) return false;
  if (hasClause(out, "savings_split") && hasClause(out, "savings_to_person")) return false;
  return true;
}

RecordId fileWill(World& w, PersonId testator, const std::vector<WillClause>& clauses) {
  w.person(testator).will = clauses;
  std::string text;
  if (!narrWill(w, testator, clauses, text)) {
    text = "THE LAST WILL OF " + w.person(testator).fullName();
    for (const auto& c : clauses) text += "\n" + plainClause(w, testator, c);
    text += "\nWitnessed at Town Hall, " + w.yearLabel() + ".";
  }
  const FactId f = w.addFact(FactKind::Town, 0.1, simLine("fact.made_will", {textPerson("name", testator)}),
                             w.nameOf(testator) + " made a will", {testator},
                             w.person(testator).soul);
  w.learn(testator, f, KnowledgeSource::Lived);
  const RecordId r = w.addRecord(RecordKind::Will, testator, testator, w.townHall, text, {f});
  w.person(testator).willRecord = r;
  return r;
}

// At death: the will is read to the household, and the estate follows it.
static void readWill(World& w, PersonId deadId, const std::vector<PersonId>& kin) {
  const Person& dead = w.person(deadId);
  if (!willLegible(w, dead)) return;
  const std::vector<WillClause> clauses = dead.will;
  const auto& lc = w.cfg.legacy;
  std::vector<PersonId> heard = kin, actors{deadId};
  for (const auto& c : clauses)
    if (c.beneficiary != kNone) {
      if (std::find(actors.begin(), actors.end(), c.beneficiary) == actors.end()) actors.push_back(c.beneficiary);
      if (w.person(c.beneficiary).alive()) heard.push_back(c.beneficiary);
    }
  std::string text;
  TextRef ref;
  if (!narrWillReading(w, deadId, clauses, text) || text.empty()) {
    text = "The will of " + dead.fullName() + " was read aloud";
    ref = simLine("fact.will_read", {textPerson("name", deadId)});
  }
  const FactId f = w.addFact(FactKind::Town, 0.45, ref, text, actors);
  w.witness(f, heard);
  w.record(dead.willRecord).facts.push_back(f);

  // The estate: the testator's share of the household's money.
  const HouseholdId hh = w.person(deadId).household;
  if (hh != kNone) {
    const double members = double(std::max<size_t>(1, w.household(hh).members.size()));
    double estate = std::max(0.0, w.household(hh).wealth / members);
    if (hasClause(clauses, "town_bequest") && estate > 0) {
      const double gift = estate * clamp01(lc.willTownBequestShare);
      w.household(hh).wealth -= gift;
      w.treasury += gift;
      estate -= gift;
    }
    for (const auto& c : clauses) {
      if (c.id == "savings_to_person" && estate > 0 && w.person(c.beneficiary).alive()) {
        const HouseholdId to = w.person(c.beneficiary).household;
        if (to != kNone && to != hh) {
          w.household(hh).wealth -= estate;
          w.household(to).wealth += estate;
          estate = 0;
        }
      } else if (c.id == "savings_split" && estate > 0) {
        std::vector<HouseholdId> heirs;
        for (PersonId ch : familyChildren(w.person(deadId)))
          if (w.person(ch).alive() && w.person(ch).household != kNone) heirs.push_back(w.person(ch).household);
        if (heirs.empty()) continue;
        const double each = estate / double(heirs.size());
        for (HouseholdId to : heirs)
          if (to != hh) { // a child at home keeps their share in the house
            w.household(hh).wealth -= each;
            w.household(to).wealth += each;
          }
        estate = 0;
      } else if (c.id == "house_to_person" && w.person(c.beneficiary).alive()) {
        // The heir moves in only if the house would otherwise stand empty. A will
        // about a house they no longer lived in is void.
        const HouseholdId to = w.person(c.beneficiary).household;
        const BuildingId home = w.household(hh).home;
        if (to == kNone || to == hh || home == kNone || home != c.house || w.household(hh).members.size() != 1) continue;
        const BuildingStage st = stageOf(w, w.building(home));
        if (st == BuildingStage::Ruin || st == BuildingStage::EmptyLot) continue;
        w.household(hh).home = kNone;
        w.building(home).occupant = kNone;
        moveHousehold(w, to, home);
      } else if (c.id == "first_child_born_in_house" && w.household(hh).members.size() == 1 &&
                 w.household(hh).home != kNone && w.household(hh).home == c.house) {
        // Lived alone: the family moves in to keep the house (Your Own Heir).
        const BuildingId home = w.household(hh).home;
        w.household(hh).home = kNone;
        w.building(home).occupant = kNone;
        keepHeirHouseInFamily(w, deadId, home);
        if (w.building(home).occupant == kNone) { // nobody to take it: it stays theirs, and empties
          w.household(hh).home = home;
          w.building(home).occupant = hh;
        }
      }
    }
  }
  // Words and memories, household or not.
  for (const auto& c : clauses) {
    if (c.id == "keepsake" && w.person(c.beneficiary).alive()) {
      Memory* mine = nullptr;
      for (auto& m : w.person(c.beneficiary).memories)
        if (m.subject == deadId) mine = &m;
      if (mine) {
        mine->strength = std::max(mine->strength, lc.willKeepsakeStrength);
        mine->impression = clamp11(mine->impression + lc.willKeepsakeWarmth);
        if (std::find(mine->facts.begin(), mine->facts.end(), f) == mine->facts.end()) mine->facts.push_back(f);
      } else {
        Memory m;
        m.subject = deadId;
        m.impression = clamp11(lc.willKeepsakeWarmth);
        m.strength = clamp01(lc.willKeepsakeStrength);
        m.facts = {f};
        m.formedOn = w.today;
        addMemory(w, c.beneficiary, m);
      }
    } else if (c.id == "to_enemy_nothing" && w.person(c.beneficiary).alive()) {
      for (auto& m : w.person(c.beneficiary).memories)
        if (m.subject == deadId) m.impression = clamp11(m.impression + lc.willSnubImpression);
    }
  }
}

int peopleWhoKnew(const World& w, PersonId deadId) {
  const Person& dead = w.person(deadId);
  int n = 0;
  for (PersonId c : familyChildren(dead)) n += w.person(c).alive();
  if (dead.partner != kNone && w.person(dead.partner).alive()) ++n;
  if (dead.household != kNone)
    for (PersonId m : w.household(dead.household).members) n += m != deadId && w.person(m).alive();
  if (n > 0) return n;
  for (PersonId c : w.contacts(deadId)) {
    if (c == deadId || !w.person(c).alive()) continue;
    const Opinion* o = w.opinion(c, deadId);
    if (!o || o->familiarity < w.cfg.legacy.unmarkedMinFamiliarity) continue;
    for (const auto& m : w.person(c).memories)
      if (m.subject == deadId && m.hops == 0) {
        ++n;
        break;
      }
  }
  return n;
}

void onDeathLegacy(World& w, PersonId deadId) {
  const auto& lc = w.cfg.legacy;
  const double rep = w.reputation(deadId);
  const Person& dead = w.person(deadId);
  const int age = int(dead.ageYears(w.today));
  w.person(deadId).homeAtDeath = dead.household != kNone ? w.household(dead.household).home : kNone;

  // Who mourns?
  int mourners = 0;
  std::vector<PersonId> kin;
  for (PersonId c : w.contacts(deadId)) {
    if (!w.person(c).alive()) continue;
    const Opinion* o = w.opinion(c, deadId);
    if (o && o->affinity >= 0.3 && o->familiarity >= 0.45) ++mourners;
  }
  for (PersonId c : familyChildren(dead))
    if (w.person(c).alive()) kin.push_back(c);
  if (dead.partner != kNone && w.person(dead.partner).alive()) kin.push_back(dead.partner);
  if (dead.household != kNone)
    for (PersonId m : w.household(dead.household).members)
      if (m != deadId) kin.push_back(m);

  // In-world text never names the method of a suicide (records, papers, gossip).
  const std::string how = dead.deathKind == DeathKind::Suicide ? "by suicide" : "(" + dead.causeOfDeath + ")";
  const std::string text = dead.fullName() + " died " + how + " at " + std::to_string(age);
  const TextRef deathRef =
      dead.deathKind == DeathKind::Suicide
          ? simLine("fact.died_suicide", {textPerson("name", deadId), textNumber("age", age)})
          : simLine("fact.died", {textPerson("name", deadId), textTemplate("cause", "Narrative_SimFallbacks/cause." + dead.causeId),
                                  textPerson("killer", dead.killedBy), textNumber("age", age)});
  const FactId f = w.addFact(FactKind::Death, std::min(1.0, 0.35 + 0.08 * mourners), deathRef, text, {deadId});
  w.witness(f, kin);
  std::string record;
  if (narrDeathRecord(w, deadId, record))
    w.addRecord(RecordKind::DeathRecord, deadId, kNone, w.townHall, record, {f});
  else
    w.addRecord(RecordKind::DeathRecord, deadId, kNone, w.townHall,
                simLine("record.death", {textFact("fact", f), textDay("year", w.today)}),
                "Death: " + text + ", " + w.yearLabel() + ".", {f});

  // Headstone: only on some paths. Someone has to pay for it and care.
  const double wealth = dead.household != kNone ? w.household(dead.household).wealth : 0.0;
  double chance = lc.headstoneBaseChance + lc.headstonePerMourner * std::min(mourners, 4);
  if (wealth > 150) chance += lc.headstoneWealthBonus;
  if (!kin.empty()) chance += 0.25;
  if (kin.empty() && mourners == 0 && wealth < 150) chance = 0; // alone and broke
  else if (peopleWhoKnew(w, deadId) == 0) chance = std::min(chance, lc.headstoneUnknownChance); // nobody really knew them
  if (stageOf(w, w.building(w.cemetery)) >= BuildingStage::Ruin) chance *= 0.3;
  const bool prepaid = !w.person(deadId).epitaph.empty(); // chosen and paid for in life
  if (w.rng.chance(chance) || prepaid) {
    std::string stone;
    TextRef stoneRef;
    if (prepaid) {
      stone = w.person(deadId).epitaph + "\n" + w.yearLabel(w.person(deadId).birthDay) + " - " + w.yearLabel();
    } else if (!narrHeadstone(w, deadId, rep, mourners, !kin.empty(), stone)) {
      stone = "HERE LIES " + w.person(deadId).fullName() + "\n" + w.yearLabel(w.person(deadId).birthDay) + " - " +
              w.yearLabel();
      std::string epitaphId;
      const std::string epitaph = epitaphFor(w, w.person(deadId), rep, &epitaphId);
      if (!epitaph.empty()) stone += "\n" + epitaph;
      stoneRef = epitaph.empty() ? simLine("record.headstone", {textPerson("name", deadId),
                                                                 textDay("born", w.person(deadId).birthDay),
                                                                 textDay("died", w.today)})
                                 : simLine("record.headstone_epitaph",
                                           {textPerson("name", deadId), textDay("born", w.person(deadId).birthDay),
                                            textDay("died", w.today), textTemplate("epitaph", "Narrative_SimFallbacks/" + epitaphId)});
    }
    const RecordId r = w.addRecord(RecordKind::Headstone, deadId, kNone, w.cemetery, stoneRef, stone, {f});
    if (rep < lc.hatedThreshold && w.rng.chance(lc.defaceChanceIfHated)) {
      w.record(r).defaced = true;
      w.record(r).text += "\n(someone has scratched a word into the stone)";
    }
    w.person(deadId).headstone = r;
  }

  readWill(w, deadId, kin);

  // Estate: if the household dies with them, heirs split what the will left.
  Person& d = w.person(deadId);
  if (d.household != kNone && w.household(d.household).members.size() == 1) {
    Household& h = w.household(d.household);
    std::vector<HouseholdId> heirs;
    for (PersonId c : familyChildren(d))
      if (w.person(c).alive() && w.person(c).household != kNone) heirs.push_back(w.person(c).household);
    if (!heirs.empty()) {
      for (HouseholdId hh : heirs) w.household(hh).wealth += h.wealth / double(heirs.size());
      h.wealth = 0;
    }
  }
  if (d.partner != kNone) {
    w.person(d.partner).latePartner = deadId;
    w.person(d.partner).partner = kNone;
    w.person(d.partner).married = false;
  }
  d.partner = kNone;
  d.workplace = kNone;
  const HouseholdId was = d.household;
  leaveHousehold(w, deadId);
  rehomeOrphans(w, was);
}

static void fadeMemories(World& w) {
  const auto& kc = w.cfg.knowledge;
  const double fade = kc.memoryFadePerYear * (1.5 - w.culture.memory);
  for (PersonId id : w.living) {
    auto& mems = w.person(id).memories;
    for (auto& m : mems) {
      double strongest = std::fabs(m.impression);
      for (FactId f : m.facts) strongest = std::max(strongest, w.fact(f).significance);
      m.strength -= fade * (1.0 - kc.strongEventFadeResist * strongest);
    }
    mems.erase(std::remove_if(mems.begin(), mems.end(), [&](const Memory& m) { return m.strength < kc.storyMinStrength; }),
               mems.end());
  }
}

static void tellStories(World& w) {
  const auto& kc = w.cfg.knowledge;
  for (PersonId teller : w.living) {
    const Person& t = w.person(teller);
    if (t.memories.empty() || t.ageYears(w.today) < 16) continue;
    if (!w.rng.chance(kc.storyChancePerYear * (0.5 + t.traits.sociability))) continue;
    // The story most worth telling: strong, and felt strongly.
    size_t best = 0;
    double bestScore = -1;
    for (size_t i = 0; i < t.memories.size(); ++i) {
      const double s = t.memories[i].strength * (0.3 + std::fabs(t.memories[i].impression));
      if (s > bestScore) {
        bestScore = s;
        best = i;
      }
    }
    const Memory told = t.memories[best];
    std::vector<PersonId> listeners;
    for (PersonId c : t.children)
      if (w.person(c).alive() && w.person(c).ageYears(w.today) >= 4) listeners.push_back(c);
    if (t.household != kNone)
      for (PersonId m : w.household(t.household).members)
        if (m != teller && w.person(m).ageYears(w.today) >= 4 &&
            std::find(listeners.begin(), listeners.end(), m) == listeners.end())
          listeners.push_back(m);
    for (PersonId l : listeners) {
      if (l == told.subject) continue;
      Memory m;
      m.subject = told.subject;
      m.hops = told.hops + 1;
      m.toldBy = teller;
      m.formedOn = w.today;
      m.strength = told.strength * kc.storyRetention;
      if (m.strength < kc.storyMinStrength) continue;
      // Warping: the story drifts toward the teller's feeling.
      const double sign = told.impression >= 0 ? 1.0 : -1.0;
      const double warpRoll = w.rng.uniform();
      const double noise = w.rng.normal(0, 0.08);
      m.impression = clamp11(told.impression + kc.storyWarp * sign * (1.0 - std::fabs(told.impression)) * warpRoll + noise);
      // Fading: details drop out, strong events survive.
      for (FactId f : told.facts)
        if (w.fact(f).significance >= 0.7 || w.rng.chance(kc.storyRetention)) m.facts.push_back(f);
      for (FactId f : m.facts) w.learn(l, f, KnowledgeSource::Told);
      addMemory(w, l, m);
    }
  }
}

static void decayRecords(World& w) {
  const auto& lc = w.cfg.legacy;
  for (auto& r : w.records) {
    if (r.destroyed || r.permanent) continue;
    double rate;
    const Building& where = w.building(r.location == kNone ? w.townHall : r.location);
    const BuildingStage st = stageOf(w, where);
    // The archive burned with Town Hall (QA-23), but papers filed while it's down are
    // kept somewhere makeshift: they wear as a neglected archive instead of vanishing.
    const bool archive = r.location == kNone || r.location == w.townHall;
    const bool waitingLetter = r.kind == RecordKind::DeadLetter && !r.delivered && r.deliverOn != kNone;
    if (st == BuildingStage::EmptyLot && !archive && !waitingLetter) {
      r.destroyed = true;
      continue;
    }
    const bool neglected = st >= BuildingStage::Derelict;
    if (r.kind == RecordKind::Headstone) rate = lc.headstoneDecayPerYear * (neglected ? 3.0 : 1.0);
    else if (r.location == w.townHall) rate = lc.archiveRecordDecayPerYear * (neglected ? 4.0 : 1.0);
    else rate = lc.houseRecordDecayPerYear * (neglected ? 3.0 : 1.0) * (where.occupant == kNone ? 1.5 : 1.0);
    r.condition -= rate;
    if (r.condition <= 0) {
      r.condition = 0;
      r.destroyed = true;
    }
  }
}

static void printNewspaper(World& w, Day yearStart) {
  bool paper = false;
  for (const auto& b : w.buildings)
    if (b.kind == BuildingKind::Workplace && b.open && w.cfg.town.workplaces[size_t(b.workplaceDef)].name == w.cfg.legacy.newspaperWorkplace)
      paper = true;
  if (!paper) return;
  std::vector<FactId> items;
  for (size_t i = w.facts.size(); i-- > 0;) {
    const Fact& f = w.facts[i];
    if (f.day < yearStart) break;
    if (f.significance >= 0.5 && f.kind != FactKind::Reincarnation && f.kind != FactKind::Achievement) items.push_back(f.id);
  }
  std::stable_sort(items.begin(), items.end(),
                   [&](FactId a, FactId b) { return w.fact(a).significance > w.fact(b).significance; });
  if (int(items.size()) > w.cfg.legacy.maxNewspaperItemsPerYear) items.resize(size_t(w.cfg.legacy.maxNewspaperItemsPerYear));
  if (items.empty()) return;
  std::string text;
  if (!narrNewspaper(w, items, w.today - kDaysPerYear, text)) {
    text = "THE TOWN COURIER, " + w.yearLabel(w.today - kDaysPerYear) + " in review:";
    for (FactId f : items) text += "\n- " + w.fact(f).text;
  }
  w.addRecord(RecordKind::Newspaper, kNone, kNone, w.townHall, text, items);
}

// QA-09: knowledge held by people who are gone (dead or moved away for good) is
// never read again: their memories were formed and a player's past self copied
// theirs into Soul::pastLifeFacts the day they died. Without this a 600-year
// town keeps 1.5 million dead entries and a 43 MB save.
static void forgetTheGone(World& w) {
  for (const Person& p : w.people) {
    if (p.alive()) continue;
    // Died today: next year's paper still covers today (its window is inclusive).
    if (p.deathDay != kNone && p.deathDay >= w.today) continue;
    if (!p.knowledge.empty()) w.forgetAll(p.id);
    w.dropGoneTies(p.id);
  }
}

void yearlyLegacy(World& w) {
  fadeMemories(w);
  tellStories(w);
  decayRecords(w);
  printNewspaper(w, w.today - kDaysPerYear); // the year's obituaries read the dead's ties: before forgetting
  forgetTheGone(w);
}

void deliverDeadLetters(World& w) {
  // By index: a moment fired on delivery may write new records.
  for (size_t i = 0; i < w.records.size(); ++i) {
    Record& r = w.records[i];
    if (r.kind != RecordKind::DeadLetter || r.delivered || r.destroyed || r.deliverOn == kNone) continue;
    if (w.today < r.deliverOn || r.addressedSoul == kNone) continue;
    const PersonId cur = w.soul(r.addressedSoul).current;
    if (cur == kNone || cur == r.author || !w.person(cur).alive()) continue;
    // It waits until the new self can read it (and can meet the moment that comes with it).
    if (w.person(cur).ageYears(w.today) < w.cfg.population.schoolStartAge) continue;
    r.delivered = true;
    for (FactId f : r.facts) w.learn(cur, f, KnowledgeSource::Read);
    grant(w, r.addressedSoul, "Dead Letter");
    HookCtx ctx;
    ctx.record = RecordId(i);
    recordLifeEvent(w, cur, ctx); // may add records: `r` is not used after this
  }
}

} // namespace sys
} // namespace ih
