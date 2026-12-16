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

static std::string epitaphFor(const World& w, const Person& p, double rep) {
  if (rep > 0.45) return p.children.empty() ? "Beloved by all who knew them" : "Beloved parent, missed by all";
  if (rep > 0.15) return p.children.empty() ? "A good neighbor" : "Devoted to family";
  if (rep > -0.15) return "Rest in peace";
  (void)w;
  return "";
}

void onDeathLegacy(World& w, PersonId deadId) {
  const auto& lc = w.cfg.legacy;
  const double rep = w.reputation(deadId);
  const Person& dead = w.person(deadId);
  const int age = int(dead.ageYears(w.today));

  // Who mourns?
  int mourners = 0;
  std::vector<PersonId> kin;
  for (PersonId c : w.contacts(deadId)) {
    if (!w.person(c).alive()) continue;
    const Opinion* o = w.opinion(c, deadId);
    if (o && o->affinity >= 0.3 && o->familiarity >= 0.45) ++mourners;
  }
  for (PersonId c : dead.children)
    if (w.person(c).alive()) kin.push_back(c);
  if (dead.partner != kNone && w.person(dead.partner).alive()) kin.push_back(dead.partner);
  if (dead.household != kNone)
    for (PersonId m : w.household(dead.household).members)
      if (m != deadId) kin.push_back(m);

  // In-world text never names the method of a suicide (records, papers, gossip).
  const std::string how = dead.deathKind == DeathKind::Suicide ? "by suicide" : "(" + dead.causeOfDeath + ")";
  const std::string text = dead.fullName() + " died " + how + " at " + std::to_string(age);
  const FactId f = w.addFact(FactKind::Death, std::min(1.0, 0.35 + 0.08 * mourners), text, {deadId});
  w.witness(f, kin);
  std::string record;
  if (!narrDeathRecord(w, deadId, record)) record = "Death: " + text + ", " + w.yearLabel() + ".";
  w.addRecord(RecordKind::DeathRecord, deadId, kNone, w.townHall, record, {f});

  // Headstone: only on some paths. Someone has to pay for it and care.
  const double wealth = dead.household != kNone ? w.household(dead.household).wealth : 0.0;
  double chance = lc.headstoneBaseChance + lc.headstonePerMourner * std::min(mourners, 4);
  if (wealth > 150) chance += lc.headstoneWealthBonus;
  if (!kin.empty()) chance += 0.25;
  if (kin.empty() && mourners == 0 && wealth < 150) chance = 0; // alone and broke
  if (stageOf(w, w.building(w.cemetery)) >= BuildingStage::Ruin) chance *= 0.3;
  const bool prepaid = !w.person(deadId).epitaph.empty(); // chosen and paid for in life
  if (w.rng.chance(chance) || prepaid) {
    std::string stone;
    if (prepaid) {
      stone = w.person(deadId).epitaph + "\n" + w.yearLabel(w.person(deadId).birthDay) + " - " + w.yearLabel();
    } else if (!narrHeadstone(w, deadId, rep, mourners, !kin.empty(), stone)) {
      stone = "HERE LIES " + w.person(deadId).fullName() + "\n" + w.yearLabel(w.person(deadId).birthDay) + " - " +
              w.yearLabel();
      const std::string epitaph = epitaphFor(w, w.person(deadId), rep);
      if (!epitaph.empty()) stone += "\n" + epitaph;
    }
    const RecordId r = w.addRecord(RecordKind::Headstone, deadId, kNone, w.cemetery, stone, {f});
    if (rep < lc.hatedThreshold && w.rng.chance(lc.defaceChanceIfHated)) {
      w.record(r).defaced = true;
      w.record(r).text += "\n(someone has scratched a word into the stone)";
    }
    w.person(deadId).headstone = r;
  }

  // Estate: if the household dies with them, heirs split the wealth.
  Person& d = w.person(deadId);
  if (d.household != kNone && w.household(d.household).members.size() == 1) {
    Household& h = w.household(d.household);
    std::vector<HouseholdId> heirs;
    for (PersonId c : d.children)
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
    if (st == BuildingStage::EmptyLot) {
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

void yearlyLegacy(World& w) {
  fadeMemories(w);
  tellStories(w);
  decayRecords(w);
  printNewspaper(w, w.today - kDaysPerYear);
}

void deliverDeadLetters(World& w) {
  for (auto& r : w.records) {
    if (r.kind != RecordKind::DeadLetter || r.delivered || r.destroyed || r.deliverOn == kNone) continue;
    if (w.today < r.deliverOn || r.addressedSoul == kNone) continue;
    const PersonId cur = w.soul(r.addressedSoul).current;
    if (cur == kNone || cur == r.author || !w.person(cur).alive()) continue;
    r.delivered = true;
    for (FactId f : r.facts) w.learn(cur, f, KnowledgeSource::Read);
    grant(w, r.addressedSoul, "Dead Letter");
  }
}

} // namespace sys
} // namespace ih
