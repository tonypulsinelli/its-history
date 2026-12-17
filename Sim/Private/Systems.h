#pragma once
// Internal: the systems that advance the world. Not part of the public API.
#include "ItsHistory/Simulation.h"

namespace ih {
namespace sys {

inline double clamp01(double v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
inline double clamp11(double v) { return v < -1 ? -1 : (v > 1 ? 1 : v); }
// Converts an annual probability to a weekly one (linear approximation is
// avoided so long gaps stay faithful to the annual rate).
double weekly(double annual);

// --- Life.cpp: people, birth, death, town founding ------------------------
void generateTown(World& w);
Traits randomTraits(World& w);
PersonId spawnPerson(World& w, Sex sex, Day birthDay, const std::string& lastName, HouseholdId hh);
PersonId giveBirth(World& w, PersonId mother);
// Every death goes through here. `kind` is the sim's own judgement of how it
// happened; causal loops trust it, never the cause text.
// causeId: the cause as an id; nullptr = causeIdOf(cause).
void kill(World& w, PersonId p, const std::string& cause, DeathKind kind = DeathKind::Illness, const char* causeId = nullptr);
void dailyLife(World& w);      // births on the due day, illness and accidents
void weeklyViolence(World& w); // feuds that turn deadly
double medicineUse(const World& w, const Person& p);
double annualIllnessRisk(const World& w, const Person& p);
void killBy(World& w, PersonId victim, PersonId killer, const std::string& cause, bool intentional);
bool npcWantsChild(const World& w, const Person& p);
int desiredChildren(const World& w, const Person& p);

// --- Social.cpp: interactions, gossip, romance, bonds ---------------------
void weeklySocial(World& w);
void interact(World& w, PersonId a, PersonId b, double bias);
void formBond(World& w, PersonId a, PersonId b);
void breakBond(World& w, PersonId a, PersonId b, SoulId causedBy, bool rumors);
void recordFailedBond(World& w, PersonId a, PersonId b, SoulId causedBy);
bool romanticallyEligible(const World& w, const Person& a, const Person& b);
// SIM-33: may a and b share any romance at all (a crush, a date, a romance line)?
// Both alive, a man and a woman (Tony, 17 Dec), not close kin. No age or partner test.
bool romanceAllowed(const World& w, const Person& a, const Person& b);
void yearlySocial(World& w);
// SIM-06: couples who qualify roll to adopt (RomanceConfig adopt*); run yearly from yearlyTown.
void yearlyAdoptions(World& w);
// The couple a and b (same household) adopt `child`: links, fee, household, fact and record.
PersonId adopt(World& w, PersonId a, PersonId b, PersonId child);
// Marries the couples whose World::weddings day has come (and drops broken ones).
void holdWeddings(World& w);
// The wedding is still on: the two are each other's partners, unmarried and present.
bool weddingOn(const World& w, const Wedding& wd);

// --- Town.cpp: economy, jobs, school, buildings, housing, migration -------
void weeklyEconomy(World& w);
void weeklyBuildings(World& w);
// Event feed (SIM-04): a building's stage changed; nothing if the feed is off or before == after.
void emitStage(World& w, const Building& b, BuildingStage before, BuildingStage after);
void yearlyTown(World& w);
void moveHousehold(World& w, HouseholdId hh, BuildingId house);
void leaveHousehold(World& w, PersonId p);
void joinHousehold(World& w, PersonId p, HouseholdId hh);
BuildingId findFreeHouse(World& w);
HouseholdId newHouseholdFor(World& w, PersonId p, const std::string& familyName);
void emigrate(World& w, PersonId p);
// Children left in a household with no adult are taken in by kin, else fostered.
void rehomeOrphans(World& w, HouseholdId hh);
BuildingStage stageOf(const World& w, const Building& b);
BuildingStage landmarkStage(const World& w, const Landmark& l);
// Calendar, weather and pets (NAR-11): run each week before the life events.
void weeklyTownLife(World& w);
// A TownConfig calendar event is on today (inside its window and held this year).
bool townEventOn(const World& w, const std::string& name);

// --- Legacy.cpp: memories, stories, records, headstones -------------------
void formMemoriesOf(World& w, PersonId gone);
void onDeathLegacy(World& w, PersonId dead);
// Living people who really knew `dead` (QA-21): kin, or a first-hand memory with
// familiarity at least legacy.unmarkedMinFamiliarity. Call after formMemoriesOf.
int peopleWhoKnew(const World& w, PersonId dead);
// Wills (SIM-07). checkWill: false if the clauses can't be a will for `testator`
// (unknown or repeated ids, a missing or invalid beneficiary, a clause whose need
// isn't met, or two clauses that contradict); else `out` is the will with
// beneficiaries cleared where a clause takes none. fileWill keeps it on the
// person and files the record at Town Hall.
bool checkWill(const World& w, PersonId testator, const std::vector<WillClause>& in, std::vector<WillClause>& out);
RecordId fileWill(World& w, PersonId testator, const std::vector<WillClause>& clauses);
// Your Own Heir: the will keeps the house in the family. If `house` stands empty
// (and isn't a ruin or an empty lot), the testator's nearest kin household moves
// in, preferring one with a woman of childbearing age.
void keepHeirHouseInFamily(World& w, PersonId testator, BuildingId house);
// True if the person's will, still legible at Town Hall, has clause `id`.
bool willHas(const World& w, const Person& p, const char* id);
// The house a legible will's clause `id` names (kNone if none).
BuildingId willHouse(const World& w, const Person& p, const char* id);
void yearlyLegacy(World& w);
void deliverDeadLetters(World& w);
std::vector<FactId> factsAbout(const World& w, PersonId knower, PersonId subject, size_t max);

// --- Afterlife.cpp: reincarnation, gap, causal rules ----------------------
void onPlayerDeath(World& w, PersonId dead);
void onBirth(World& w, PersonId child);
void weeklyAfterlife(World& w);
int rollGapYears(World& w, PersonId dead);

// --- Fate.cpp: town culture, achievements, extinction ---------------------
void grant(World& w, SoulId s, const std::string& achievement);
void yearlyCulture(World& w);
void yearlyAchievements(World& w);
void updateWealthRank(World& w);
// Likeness (World::likeness): a newborn said to have an ancestor's face, and
// people who remember a past self seeing it in the player's current one.
void remarkOnLikeness(World& w, PersonId newborn);
// Gameplay levers (SIM-10..12).
double lifestyleFactor(const World& w, double healthScore);
int careerLevelOf(const World& w, const Person& p); // 0 without a job
double performanceOf(const World& w, const Person& p);
bool applyForJob(World& w, PersonId pid, BuildingId at); // SIM-23
void yearlyCareers(World& w);
void yearlyRecognition(World& w);
void checkExtinction(World& w);
void onIncarnated(World& w, PersonId child);
// `knewThem` = peopleWhoKnew(dead), counted before onDeathLegacy clears the
// partner and household.
void onPlayerLifeEnded(World& w, PersonId dead, int knewThem);
bool isPastSelf(const World& w, SoulId s, PersonId p);
bool livesInPastHome(const World& w, SoulId soul); // the incarnation lives in a home a past self had
void drawOmens(World& w, PersonId child);
void weeklyOmens(World& w);

} // namespace sys
} // namespace ih
