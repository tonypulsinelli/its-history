// People: founding, birth, aging and death.
#include "Systems.h"
#include "NarrativeText.h"
#include "DetMath.h"

#include <algorithm>
#include <cmath>

namespace ih {
namespace sys {

double weekly(double annual) {
  if (annual <= 0) return 0;
  if (annual >= 1) return 1;
  return 1.0 - det::pow(1.0 - annual, 1.0 / kWeeksPerYear);
}

Traits randomTraits(World& w) {
  Traits t;
  auto r = [&] { return clamp01(w.rng.normal(0.5, 0.18)); };
  t.sociability = r();
  t.kindness = r();
  t.ambition = r();
  t.intelligence = r();
  t.conscientiousness = r();
  t.romanticism = r();
  t.familyDesire = r();
  t.frailty = r();
  return t;
}

static std::string firstNameFor(World& w, Sex s) {
  return s == Sex::Male ? w.rng.pick(w.cfg.names.male) : w.rng.pick(w.cfg.names.female);
}

PersonId spawnPerson(World& w, Sex sex, Day birthDay, const std::string& lastName, HouseholdId hh) {
  Person p;
  p.sex = sex;
  p.birthDay = birthDay;
  p.firstName = firstNameFor(w, sex);
  p.lastName = lastName;
  p.traits = randomTraits(w);
  PersonId id = w.addPerson(p);
  if (hh != kNone) joinHousehold(w, id, hh);
  return id;
}

static void bondFamily(World& w, PersonId a, PersonId b, double affinity, double familiarity) {
  Opinion& x = w.touch(a, b);
  Opinion& y = w.touch(b, a);
  x.affinity = clamp11(affinity + w.rng.normal(0, 0.08));
  y.affinity = clamp11(affinity + w.rng.normal(0, 0.08));
  x.familiarity = y.familiarity = familiarity;
}

static Traits inherit(World& w, const Person& m, const Person* f) {
  Traits t = randomTraits(w);
  const double noise = w.cfg.romance.traitInheritanceNoise;
  auto mixT = [&](double fresh, double mv, double fv) {
    double parents = f ? (mv + fv) * 0.5 : mv;
    return clamp01(parents * 0.6 + fresh * 0.4 + w.rng.normal(0, noise));
  };
  const Traits& mt = m.traits;
  const Traits ft = f ? f->traits : mt;
  t.sociability = mixT(t.sociability, mt.sociability, ft.sociability);
  t.kindness = mixT(t.kindness, mt.kindness, ft.kindness);
  t.ambition = mixT(t.ambition, mt.ambition, ft.ambition);
  t.intelligence = mixT(t.intelligence, mt.intelligence, ft.intelligence);
  t.conscientiousness = mixT(t.conscientiousness, mt.conscientiousness, ft.conscientiousness);
  t.frailty = mixT(t.frailty, mt.frailty, ft.frailty);
  // Children absorb the town's culture: a romantic town raises romantics, a
  // fearful one raises people who want fewer children.
  t.romanticism = clamp01(mixT(t.romanticism, mt.romanticism, ft.romanticism) + (w.culture.romance - 0.5) * 0.3);
  t.familyDesire = clamp01(mixT(t.familyDesire, mt.familyDesire, ft.familyDesire) - (w.culture.fear - 0.2) * 0.3);
  return t;
}

// Who attends a birth (Nana Bell Knew). No randomness: a clinic worker when the
// clinic is open (the midwife family's first), picked by the child's id; else the
// eldest present grown-up of narrative.midwifeFamily; else the mother's mother.
static PersonId birthAttendant(const World& w, PersonId motherId, PersonId child) {
  const std::string& family = w.cfg.narrative.midwifeFamily;
  std::vector<PersonId> nurses, midwives;
  for (PersonId id : w.living) {
    const Person& p = w.person(id);
    if (id == motherId || id == child || !p.present() || p.workplace == kNone) continue;
    const Building& b = w.building(p.workplace);
    if (b.kind != BuildingKind::Workplace || !b.open || b.workplaceDef < 0 ||
        w.cfg.town.workplaces[size_t(b.workplaceDef)].name != w.cfg.health.clinicWorkplace)
      continue;
    nurses.push_back(id);
    if (!family.empty() && p.lastName == family) midwives.push_back(id);
  }
  const std::vector<PersonId>& pool = midwives.empty() ? nurses : midwives;
  if (!pool.empty()) return pool[size_t(child) % pool.size()];
  PersonId eldest = kNone;
  if (!family.empty())
    for (PersonId id : w.living) {
      const Person& p = w.person(id);
      if (id == motherId || id == child || !p.present() || p.lastName != family ||
          p.ageYears(w.today) < w.cfg.population.adultAge)
        continue;
      if (eldest == kNone || p.birthDay < w.person(eldest).birthDay) eldest = id;
    }
  if (eldest != kNone) return eldest;
  const PersonId gran = w.person(motherId).mother;
  return gran != kNone && w.person(gran).present() ? gran : kNone;
}

PersonId giveBirth(World& w, PersonId motherId) {
  Person& mother = w.person(motherId);
  const PersonId fatherId = mother.pregnancyFather;
  mother.pregnancyDue = kNone;
  mother.pregnancyFather = kNone;

  std::string last = mother.lastName;
  if (mother.household != kNone) last = w.household(mother.household).familyName;

  Person child;
  child.sex = w.rng.chance(0.5) ? Sex::Female : Sex::Male;
  child.birthDay = w.today;
  child.firstName = firstNameFor(w, child.sex);
  child.lastName = last;
  child.mother = motherId;
  child.father = fatherId;
  child.traits = inherit(w, w.person(motherId), fatherId != kNone ? &w.person(fatherId) : nullptr);
  const PersonId id = w.addPerson(child);
  // (references may be invalidated by addPerson)
  w.person(motherId).children.push_back(id);
  if (fatherId != kNone) w.person(fatherId).children.push_back(id);
  if (w.person(motherId).household != kNone) joinHousehold(w, id, w.person(motherId).household);
  w.person(id).deliveredBy = birthAttendant(w, motherId, id);

  bondFamily(w, motherId, id, 0.75, 0.6);
  if (fatherId != kNone && w.person(fatherId).alive()) bondFamily(w, fatherId, id, 0.7, 0.5);
  if (w.person(id).household != kNone)
    for (PersonId m : w.household(w.person(id).household).members)
      if (m != id && m != motherId && m != fatherId) bondFamily(w, m, id, 0.4, 0.4);

  std::string text = w.nameOf(id) + " was born to " + w.nameOf(motherId);
  if (fatherId != kNone) text += " and " + w.nameOf(fatherId);
  const TextRef bornRef =
      fatherId != kNone
          ? simLine("fact.born_to_parents",
                    {textPerson("name", id), textPerson("mother", motherId), textPerson("father", fatherId)})
          : simLine("fact.born_to_mother", {textPerson("name", id), textPerson("mother", motherId)});
  const FactId f = w.addFact(FactKind::Birth, 0.35, bornRef, text, {id, motherId, fatherId});
  w.witness(f);
  if (w.eventFeed) {
    SimEvent e;
    e.kind = SimEventKind::Birth;
    e.subject = id;
    e.other = motherId;
    e.household = w.person(id).household;
    e.building = e.household != kNone ? w.household(e.household).home : kNone;
    e.fact = f;
    e.text = w.fact(f).text; // the rendered line, as the fact reads
    w.emit(std::move(e));
  }
  std::string record;
  if (narrBirthRecord(w, id, motherId, fatherId, record))
    w.addRecord(RecordKind::BirthRecord, id, kNone, w.townHall, record, {f});
  else
    w.addRecord(RecordKind::BirthRecord, id, kNone, w.townHall,
                simLine("record.birth", {textFact("fact", f), textDay("year", w.today)}),
                "Birth: " + text + ", " + w.yearLabel() + ".", {f});

  w.thisYear.births++;
  w.stats.births++;
  w.stats.lastBirth = w.today;
  if (fatherId != kNone && w.person(fatherId).soul != kNone) {
    w.soul(w.person(fatherId).soul).life.childrenTotal++;
    w.soul(w.person(fatherId).soul).ledger.childrenTotal++;
  }
  if (w.person(motherId).soul != kNone) {
    w.soul(w.person(motherId).soul).life.childrenTotal++;
    w.soul(w.person(motherId).soul).ledger.childrenTotal++;
  }
  w.living.push_back(id);
  onBirth(w, id);
  remarkOnLikeness(w, id);
  if (w.playerSoul != kNone) {
    const PersonId me = w.soul(w.playerSoul).current;
    if (me != kNone && me != id && (me == motherId || me == fatherId)) achievementHook(w, "birth", me, id);
  }
  return id;
}

void kill(World& w, PersonId id, const std::string& cause, DeathKind kind, const char* causeId) {
  Person& p = w.person(id);
  if (!p.alive()) return;
  // A mother close to term: the baby is delivered and survives.
  if (p.pregnancyDue != kNone && p.pregnancyDue - w.today <= 14) giveBirth(w, id);
  Person& dead = w.person(id);
  dead.deathDay = w.today;
  dead.causeOfDeath = cause;
  dead.causeId = causeId ? std::string(causeId) : causeIdOf(cause);
  dead.deathKind = kind;
  if (kind == DeathKind::Suicide) dead.suicide = true;
  dead.pregnancyDue = kNone;
  dead.pregnancyFather = kNone;
  w.thisYear.deaths++;
  w.stats.deaths++;
  if (w.eventFeed) {
    SimEvent e;
    e.kind = SimEventKind::Death;
    e.subject = id;
    e.household = dead.household;
    e.building = e.household != kNone ? w.household(e.household).home : kNone;
    e.deathKind = kind;
    e.text = cause;
    w.emit(std::move(e));
  }
  formMemoriesOf(w, id);
  const int knewThem = peopleWhoKnew(w, id); // before onDeathLegacy clears partner and household
  onDeathLegacy(w, id);
  if (w.person(id).soul != kNone) {
    deathLifeEvent(w, id); // a dying moment, from life_events.json if loaded
    achievementHook(w, "death", id, kNone);
    onPlayerLifeEnded(w, id, knewThem);
    onPlayerDeath(w, id);
  }
}

int desiredChildren(const World& w, const Person& p) {
  return int(w.cfg.romance.baseDesiredChildren * p.traits.familyDesire + 0.5);
}

bool npcWantsChild(const World& w, const Person& p) {
  return int(p.children.size() + p.adoptedChildren.size()) < desiredChildren(w, p); // adopted ones count (SIM-06)
}

static const char* illnessFor(World& w, double age) {
  if (age < 1) return "Infant illness";
  if (age > 70 && w.rng.chance(0.6)) return "Old age";
  static const char* causes[] = {"Illness", "Influenza", "Heart failure", "Cancer", "Pneumonia"};
  return causes[w.rng.range(0, 4)];
}

double medicineUse(const World& w, const Person& p) {
  const auto& hc = w.cfg.health;
  // The player's own medicine covers them fully; otherwise everyone (the player
  // included, before or after a course) gets the habitual rate of their temperament.
  if (p.soul != kNone && p.medicineUntil != kNone && p.medicineUntil >= w.today) return 1.0;
  double use = hc.npcMedicineBase + hc.npcMedicineScale * p.traits.conscientiousness;
  if (!w.clinicOpen) use *= hc.noClinicMedicineFactor;
  return clamp01(use);
}

double lifestyleFactor(const World& w, double score) {
  const auto& hc = w.cfg.health;
  const double s = clamp01(score);
  // Piecewise, so the neutral 0.5 is exactly x1 (NPCs keep their history).
  return s >= 0.5 ? 1.0 + (hc.lifestyleBest - 1.0) * (s - 0.5) * 2.0 : 1.0 + (hc.lifestyleWorst - 1.0) * (0.5 - s) * 2.0;
}

double annualIllnessRisk(const World& w, const Person& p) {
  const auto& pc = w.cfg.population;
  const auto& hc = w.cfg.health;
  const double age = p.ageYears(w.today);
  double annual = pc.mortalityBase + pc.gompertzA * det::exp(pc.gompertzB * age);
  if (age < 1) annual += pc.infantMortality;
  annual *= 1.0 + hc.frailtyEffect * (p.traits.frailty - 0.5);
  annual *= 1.0 - hc.medicineEffect * medicineUse(w, p);
  annual *= lifestyleFactor(w, p.lifestyle);
  if (age >= pc.maxAge) annual = 1.0;
  return annual;
}

void killBy(World& w, PersonId victim, PersonId killer, const std::string& cause, bool intentional) {
  if (!w.person(victim).alive()) return;
  w.person(victim).killedBy = killer;
  const SoulId soul = killer != kNone ? w.person(killer).soul : kNone;
  const std::string text = intentional ? w.nameOf(killer) + " killed " + w.nameOf(victim)
                                       : w.nameOf(victim) + " died in an accident caused by " + w.nameOf(killer);
  const TextRef ref = intentional
                          ? simLine("fact.killed", {textPerson("name", killer), textPerson("other", victim)})
                          : simLine("fact.died_in_accident", {textPerson("name", victim), textPerson("other", killer)});
  const FactId f = w.addFact(intentional ? FactKind::Killing : FactKind::Death, intentional ? 0.95 : 0.6, ref, text,
                             {killer, victim}, soul);
  w.witness(f);
  kill(w, victim, cause, intentional ? DeathKind::Killed : DeathKind::Accident, intentional ? "killed_by" : nullptr);
}

static double daily(double annual) {
  if (annual <= 0) return 0;
  if (annual >= 1) return 1;
  return 1.0 - det::pow(1.0 - annual, 1.0 / kDaysPerYear);
}

void dailyLife(World& w) {
  const auto& pc = w.cfg.population;
  const auto& hc = w.cfg.health;
  const int deathsBefore = w.stats.deaths;
  const std::vector<PersonId> snapshot = w.living;
  const double accidentToday = daily(hc.accidentPerYear); // the same for everyone: once a day, not per person
  for (PersonId id : snapshot) {
    if (!w.person(id).alive()) continue;
    // Births happen on the due day.
    if (w.person(id).pregnancyDue != kNone && w.today >= w.person(id).pregnancyDue) {
      giveBirth(w, id);
      if (w.rng.chance(pc.maternalMortality)) kill(w, id, "Childbirth", DeathKind::Childbirth);
      if (!w.person(id).alive()) continue;
    }
    // Illness is rolled once a week on each person's own weekday (days since birth),
    // with that week's chance: the same yearly odds, a seventh of the det::exp/pow
    // work, and the load spread evenly over the days (dailyLife was half the sim's CPU).
    const Day lived = w.today - w.person(id).birthDay;
    if (lived > 0 && lived % kDaysPerWeek == 0 && w.rng.chance(weekly(annualIllnessRisk(w, w.person(id))))) {
      const std::string cause = illnessFor(w, w.person(id).ageYears(w.today));
      kill(w, id, cause, causeIdOf(cause) == "old_age" ? DeathKind::OldAge : DeathKind::Illness);
      continue;
    }
    if (w.rng.chance(accidentToday)) {
      // Sometimes someone else is to blame.
      const auto& known = w.contacts(id);
      PersonId culprit = kNone;
      if (!known.empty() && w.rng.chance(hc.accidentCausedByOtherShare)) {
        const PersonId c = known[size_t(w.rng.range(0, int(known.size()) - 1))];
        if (w.person(c).alive() && w.person(c).ageYears(w.today) >= 16) culprit = c;
      }
      static const char* accidents[] = {"Car accident", "Fall", "Drowning", "Fire"};
      const char* what = accidents[w.rng.range(0, 3)];
      if (culprit != kNone) killBy(w, id, culprit, what, false);
      else kill(w, id, what, DeathKind::Accident);
    }
  }
  if (w.stats.deaths != deathsBefore) w.refreshLiving();
}

void weeklyViolence(World& w) {
  const auto& hc = w.cfg.health;
  const double p = weekly(hc.violencePerEnemyPerYear * (1.0 + 2.0 * w.culture.fear));
  std::vector<uint64_t> over;
  std::vector<std::pair<PersonId, PersonId>> killings;
  for (const auto& kv : w.feuds) {
    const PersonId a = PersonId(kv.first >> 32), b = PersonId(kv.first & 0xFFFFFFFFu);
    if (!w.person(a).alive() || !w.person(b).alive()) {
      over.push_back(kv.first);
      continue;
    }
    const Opinion* ab = w.opinion(a, b);
    const Opinion* ba = w.opinion(b, a);
    if (!ab || !ba || ab->affinity > hc.violenceThreshold || ba->affinity > hc.violenceThreshold) continue;
    // Either may strike; the less kind one is likelier to. The player never
    // kills on their own: that is the engine's call.
    const Person& pa = w.person(a);
    const Person& pb = w.person(b);
    const double ka = (pa.soul == kNone && pa.ageYears(w.today) >= 16) ? p * (1.5 - pa.traits.kindness) : 0;
    const double kb = (pb.soul == kNone && pb.ageYears(w.today) >= 16) ? p * (1.5 - pb.traits.kindness) : 0;
    const double roll = w.rng.uniform();
    if (roll < ka) killings.emplace_back(a, b);
    else if (roll < ka + kb) killings.emplace_back(b, a);
  }
  for (uint64_t k : over) w.feuds.erase(k);
  for (const auto& kv : killings)
    if (w.person(kv.first).alive() && w.person(kv.second).alive())
      killBy(w, kv.second, kv.first, "Killed by " + w.nameOf(kv.first), true);
  if (!killings.empty()) w.refreshLiving();
}

void generateTown(World& w) {
  const auto& tc = w.cfg.town;
  const auto& ec = w.cfg.economy;
  w.treasury = ec.startingTreasury;
  w.addFact(FactKind::Town, 0.9, simLine("fact.town_founded"), "The town was founded", {});

  auto addBuilding = [&](BuildingKind kind, const std::string& name, int def) {
    Building b;
    b.id = BuildingId(w.buildings.size());
    b.kind = kind;
    b.name = name;
    b.workplaceDef = def;
    b.condition = w.rng.uniform(80, 100);
    w.buildings.push_back(b);
    return b.id;
  };
  w.townHall = addBuilding(BuildingKind::TownHall, "Town Hall", -1);
  w.school = addBuilding(BuildingKind::School, "Schoolhouse", -1);
  w.cemetery = addBuilding(BuildingKind::Cemetery, "Cemetery", -1);
  for (size_t i = 0; i < tc.workplaces.size(); ++i)
    addBuilding(BuildingKind::Workplace, tc.workplaces[i].name, int(i));
  w.landmarks.clear();
  for (const LandmarkDef& d : tc.landmarks) { // no draw: founding the town's places costs no randomness
    Landmark l;
    l.name = d.name;
    w.landmarks.push_back(l);
  }
  // (Whether each one is open at founding is settled once the founders exist, below.)
  static const char* streets[] = {"Elm Street", "Mill Road", "Church Lane", "River Street", "Oak Avenue", "Main Street"};
  // (house names only; the town itself is always the same town)
  auto taken = [&](const std::string& n) {
    for (const auto& b : w.buildings)
      if (b.name == n) return true;
    return false;
  };
  int fallback = 0; // built-in names, skipping any the plan already used
  for (int i = 0; i < tc.houses; ++i) {
    std::string name;
    if (size_t(i) < tc.houseAddresses.size()) name = tc.houseAddresses[size_t(i)];
    else
      do {
        name = std::to_string(2 + 2 * (fallback / 6)) + " " + streets[fallback % 6];
        ++fallback;
      } while (taken(name) || std::find(tc.houseAddresses.begin(), tc.houseAddresses.end(), name) != tc.houseAddresses.end());
    addBuilding(BuildingKind::House, name, -1);
  }

  std::vector<std::string> familyNames = w.cfg.names.family;
  for (int h = 0; h < tc.initialHouseholds; ++h) {
    const BuildingId home = findFreeHouse(w);
    std::string family;
    if (!familyNames.empty()) {
      const int idx = w.rng.range(0, int(familyNames.size()) - 1);
      family = familyNames[size_t(idx)];
      familyNames.erase(familyNames.begin() + idx);
    } else {
      family = w.rng.pick(w.cfg.names.family);
    }
    const HouseholdId hh = w.addHousehold(family, home, ec.startingWealthPerHousehold * w.rng.uniform(0.5, 1.6));
    if (home != kNone) w.building(home).pastOwners.clear();

    const double roll = w.rng.uniform();
    auto adult = [&](Sex s, int minAge, int maxAge) {
      const Day bd = w.today - yearsToDays(w.rng.uniform(minAge, maxAge + 1));
      const PersonId id = spawnPerson(w, s, bd, family, hh);
      w.person(id).education = clamp01(w.person(id).traits.intelligence * w.rng.uniform(0.4, 1.0));
      return id;
    };
    PersonId a = kNone, b = kNone;
    if (roll < 0.15) { // single adult
      a = adult(w.rng.chance(0.5) ? Sex::Male : Sex::Female, 19, 45);
    } else if (roll < 0.30) { // elderly couple
      a = adult(Sex::Male, 60, 78);
      b = adult(Sex::Female, 58, 76);
    } else { // couple, maybe kids
      a = adult(Sex::Male, 22, 50);
      const double aAge = w.person(a).ageYears(w.today);
      b = adult(Sex::Female, std::max(19, int(aAge) - 8), std::min(48, int(aAge) + 4));
    }
    if (b != kNone) {
      w.person(a).partner = b;
      w.person(b).partner = a;
      w.person(a).partneredOn = w.person(b).partneredOn = w.today;
      w.person(a).married = w.person(b).married = true;
      bondFamily(w, a, b, 0.6, 0.9);
      w.touch(a, b).romance = 0.8;
      w.touch(b, a).romance = 0.8;
      const double motherAge = w.person(b).ageYears(w.today);
      if (roll >= 0.40 && motherAge > 20) {
        const int kids = std::min(5, w.rng.range(1, 1 + desiredChildren(w, w.person(b))));
        for (int k = 0; k < kids; ++k) {
          const double kidAge = w.rng.uniform(0, std::min(17.9, motherAge - 19));
          const PersonId c = spawnPerson(w, w.rng.chance(0.5) ? Sex::Male : Sex::Female,
                                         w.today - yearsToDays(kidAge), family, hh);
          Person& cp = w.person(c);
          cp.mother = b;
          cp.father = a;
          cp.traits = inherit(w, w.person(b), &w.person(a));
          cp.education = clamp01((kidAge - 5) / 13.0) * cp.traits.intelligence;
          w.person(a).children.push_back(c);
          w.person(b).children.push_back(c);
          bondFamily(w, a, c, 0.65, 0.8);
          bondFamily(w, b, c, 0.7, 0.8);
        }
        // siblings
        const auto& kids2 = w.person(b).children;
        for (size_t i = 0; i < kids2.size(); ++i)
          for (size_t j = i + 1; j < kids2.size(); ++j) bondFamily(w, kids2[i], kids2[j], 0.45, 0.8);
      }
      if (motherAge < w.cfg.romance.fertileMaxAge - 4 && w.rng.chance(0.3)) {
        w.person(b).pregnancyDue = w.today + w.rng.range(7, w.cfg.romance.pregnancyDays);
        w.person(b).pregnancyFather = a;
      }
    }
    if (home != kNone) w.building(home).pastOwners.push_back(a);
  }
  w.refreshLiving();
  // A founding town too small for a place opens without it (no fact: it was never open).
  for (size_t i = 0; i < w.landmarks.size() && i < tc.landmarks.size(); ++i)
    if (!tc.landmarks[i].natural) w.landmarks[i].open = w.population() >= tc.landmarks[i].minPopulationToOpen;
  // Acquaintances across town.
  for (PersonId id : w.living) {
    for (int k = 0; k < 6; ++k) {
      const PersonId other = w.rng.pick(w.living);
      if (other == id) continue;
      Opinion& o = w.touch(id, other);
      Opinion& r = w.touch(other, id);
      if (o.familiarity < 0.2) {
        o.familiarity = r.familiarity = w.rng.uniform(0.15, 0.45);
        o.affinity = clamp11(w.rng.normal(0.1, 0.25));
        r.affinity = clamp11(o.affinity + w.rng.normal(0, 0.1));
      }
    }
  }
  yearlyTown(w); // first job market, school opening
}

} // namespace sys
} // namespace ih
