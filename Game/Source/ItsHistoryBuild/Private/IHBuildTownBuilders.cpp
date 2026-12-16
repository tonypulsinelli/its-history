// Town builders (Build studio): townsfolk households fix up their own homes
// over the years, so a later life finds the street changed (a porch, a fence,
// a pool, a room built on, a new roof) and some of its own past work restored
// by someone else. It's History, a game by Apoth/TP.
//
// Sim/ can't depend on Libs/, so Build drives this, as it drives ageing:
// once per in-game year from HandleStepped, and once per gap year inside
// AgeThroughSkip (OnTimeSkipResolved, where the sim can be read). The choice
// is ihb::townProject(), seeded from the run seed, the year and the building.
// The rolls are the same in every session; what a household can afford is read
// from the sim when the year's pass runs (the first step after the year turns),
// so a project can differ slightly between sessions until the sim keeps
// NPC building itself.
//
// Money: the sim has no way to spend an NPC household's money yet. When it
// adds bool spendForHousehold(HouseholdId, double) (IHB_SIM_SPEND_HH, found by
// ItsHistoryBuild.Build.cs), each project is charged and skipped if the
// household can't pay; until then projects are free (the cap of
// town_project_max_cost_pct of wealth still limits what they choose).
#include "IHBuildSubsystem.h"

#include "IHSimSubsystem.h"
#include "ItsHistorySim.h"

THIRD_PARTY_INCLUDES_START
#include "ItsHistory/Simulation.h"
#include "ItsHistory/World.h"
#include "ItsHistoryBuild/History.h"
#include "ItsHistoryBuild/Town.h"
THIRD_PARTY_INCLUDES_END

#ifndef IHB_SIM_SPEND_HH
#define IHB_SIM_SPEND_HH 0
#endif

namespace
{
	// Years of town building one OnStepped batch catches up on (a long fast-forward).
	constexpr int32 MaxCatchUpYears = 200; // a long fast-forward still gets every year
	// Gap years one skip runs town builders for (a skip is a few decades at most).
	constexpr int32 MaxGapYears = 200;
}

int32 UIHBuildSubsystem::PlayerHousehold() const
{
	const ih::Simulation* S = Sim ? Sim->GetSimulation() : nullptr;
	if (!S) return ih::kNone;
	const int32 Pid = Sim->GetPlayerPerson();
	if (Pid < 0 || size_t(Pid) >= S->world().people.size()) return ih::kNone;
	return S->world().people[size_t(Pid)].household;
}

uint64 UIHBuildSubsystem::TownSeed(int32 BuildingId, int32 Year) const
{
	// Like GapSeed: the run's seed, the year and the building, salted apart from it.
	const int32 RunSeed = Sim ? Sim->GetSeed() : 0;
	return ihb::mix(0x70B5B11DE45ULL ^ (uint64(uint32(RunSeed)) << 40) ^ (uint64(uint32(Year)) << 20) ^
		uint64(uint32(BuildingId)));
}

bool UIHBuildSubsystem::TownOwner(int32 Household, double YearsBack, ihb::Builder& Out) const
{
	// Read-only, never held: GetSimulation() is null during the time-skip.
	const ih::Simulation* S = Sim ? Sim->GetSimulation() : nullptr;
	if (!S || Household == ih::kNone || Household == PlayerHousehold()) return false;
	const ih::World& W = S->world();
	if (Household < 0 || size_t(Household) >= W.households.size()) return false;
	const ih::Household& H = W.households[size_t(Household)];
	if (H.dissolved) return false;
	int32 Eldest = ih::kNone;
	double EldestAge = 0.0;
	for (const ih::PersonId Pid : H.members)
	{
		if (Pid < 0 || size_t(Pid) >= W.people.size()) continue;
		const ih::Person& P = W.people[size_t(Pid)];
		if (!P.alive()) continue;
		const double Age = P.ageYears(W.today) - YearsBack;
		if (Age >= BuildRules.adultAge && (Eldest == ih::kNone || Age > EldestAge))
		{
			Eldest = Pid;
			EldestAge = Age;
		}
	}
	if (Eldest == ih::kNone) return false;
	Out = ihb::Builder();
	Out.person = Eldest;
	Out.soul = ihb::kNobody; // a townsperson: no soul recognises their work
	Out.ageYears = EldestAge;
	Out.wealth = H.wealth;
	Out.owns = true; // the sim has no NPC lot ownership: the household living there owns it
	Out.today = int64(W.today) - int64(YearsBack * double(ih::kDaysPerYear) + 0.5);
	return true;
}

bool UIHBuildSubsystem::SpendForHousehold(int32 Household, double Amount)
{
	if (Amount == 0.0) return true;
#if IHB_SIM_SPEND_HH == 1
	ih::Simulation* Mutable = Sim ? Sim->GetSimulation() : nullptr;
	if (!Mutable) return false;
	ih::PlayerApi Api(*Mutable);
	return Api.spendForHousehold(Household, Amount);
#elif IHB_SIM_SPEND_HH == 2
	ih::Simulation* Mutable = Sim ? Sim->GetSimulation() : nullptr;
	return Mutable && Mutable->spendForHousehold(Household, Amount);
#else
	(void)Household;
	return true; // not charged until the sim can spend a household's money
#endif
}

bool UIHBuildSubsystem::TryTownProject(int32 BuildingId, ihb::Plan& Plan, const ihb::Builder& Owner, int32 Household, uint64 Seed,
	double* OutCost)
{
	if (OutCost) *OutCost = 0.0;
	const std::vector<ihb::Action> Project = ihb::townProject(Plan, BuildCatalog, BuildRules, Owner, Seed);
	if (Project.empty()) return false;
	ihb::Plan Work = Plan;
	const ihb::Verdict V = ihb::applyTownProject(Work, BuildCatalog, BuildRules, Owner, Project);
	if (!V.ok())
	{
		UE_LOG(LogItsHistory, Verbose, TEXT("Build: town project on building %d refused: %s"), BuildingId,
			UTF8_TO_TCHAR(ihb::refusalName(V.refusal)));
		return false;
	}
	if (!SpendForHousehold(Household, V.cost)) return false;
	Plan = Work;
	if (OutCost) *OutCost = V.cost;
	for (const ihb::Action& A : Project)
	{
		const bool bRestore = A.kind == ihb::Action::Kind::Restore;
		const int32 At = bRestore ? Plan.indexOf(A.uid) : -1;
		const std::string Def = bRestore ? (At >= 0 ? Plan.pieces[size_t(At)].def : std::string()) : A.def;
		UE_LOG(LogItsHistory, Log, TEXT("Build: household %d %s %s on building %d (%.0f)"), Household,
			bRestore ? TEXT("restored") : TEXT("built"), UTF8_TO_TCHAR(Def.c_str()), BuildingId, V.cost);
	}
	return true;
}

void UIHBuildSubsystem::RunTownYear(int32 Year, int32 NowYear)
{
	// Catch-up years (a fast-forward stepped several years at once) use the
	// owner's age as it was that year.
	const double YearsBack = double(FMath::Max(0, NowYear - Year));
	const ih::Simulation* S = Sim ? Sim->GetSimulation() : nullptr;
	if (!S) return;
	const int32 Player = PlayerHousehold();
	const double EmptyLotBelow = S->world().cfg.buildings.emptyLotBelow;
	const size_t Count = S->world().buildings.size();
	for (size_t i = 0; i < Count; ++i)
	{
		const int32 Id = int32(i);
		// Read before PlanFor (which may write plan text back to the sim); not used after it.
		const ih::Building& B = S->world().buildings[i];
		if (B.occupant == ih::kNone || B.occupant == Player || B.condition < EmptyLotBelow) continue;
		const uint64 Seed = TownSeed(Id, Year);
		// Most buildings do nothing in a year: roll before touching the plan.
		if (!ihb::townProjectRolls(BuildRules, Seed)) continue;
		ihb::Builder Owner;
		if (!TownOwner(B.occupant, YearsBack, Owner)) continue;
		Owner.buildingCondition = B.condition;
		const int32 Household = B.occupant;
		// The cached plan, else the sim's, else the town's starting house (PlanFor seeds and stores it).
		ihb::Plan& Plan = PlanFor(Id);
		if (Plan.pieces.empty() && Plan.removed.empty()) continue; // scratch, or nothing to work on
		if (!TryTownProject(Id, Plan, Owner, Household, Seed)) continue;
		PushPlanToSim(Id, Plan);
		OnPlanChanged.Broadcast(Id);
	}
}

void UIHBuildSubsystem::StepTownBuilders()
{
	const ih::Simulation* S = Sim ? Sim->GetSimulation() : nullptr;
	if (!S) return; // the time-skip: the gap's years run in AgeThroughSkip instead
	ResetIfNewRun();
	const int32 Year = S->world().year();
	if (LastTownYear == INDEX_NONE || Year < LastTownYear)
	{
		// First look at this run (or a load): start counting from here.
		LastTownYear = Year;
		return;
	}
	if (Year == LastTownYear) return;
	for (int32 Y = FMath::Max(LastTownYear + 1, Year - MaxCatchUpYears + 1); Y <= Year; ++Y) RunTownYear(Y, Year);
	LastTownYear = Year;
}

void UIHBuildSubsystem::TownProjectsThroughGap(int32 BuildingId, ihb::Plan& Plan, int32 FromYear, int32 ToYear)
{
	// OnTimeSkipResolved: the sim is readable again and shows the world at the
	// end of the gap. The household living here now stands in for the gap's
	// owners (the sim keeps no owner history yet): its eldest adult, as old as
	// they were that year, with today's wealth (less what it spent here in
	// earlier gap years, while the sim can't take the money itself).
	const ih::Simulation* S = Sim ? Sim->GetSimulation() : nullptr;
	if (!S || BuildingId < 0 || size_t(BuildingId) >= S->world().buildings.size()) return;
	const ih::Building& B = S->world().buildings[size_t(BuildingId)];
	if (B.occupant == ih::kNone || B.condition < S->world().cfg.buildings.emptyLotBelow) return;
	if (Plan.pieces.empty()) return;
	const int32 Household = B.occupant;
	const double Condition = B.condition;
	const int32 First = FMath::Max(FromYear + 1, ToYear - MaxGapYears + 1);
	double Spent = 0.0;
	for (int32 Y = First; Y <= ToYear; ++Y)
	{
		const uint64 Seed = TownSeed(BuildingId, Y);
		if (!ihb::townProjectRolls(BuildRules, Seed)) continue;
		ihb::Builder Owner;
		if (!TownOwner(Household, double(ToYear - Y), Owner)) continue; // nobody grown up there yet
		Owner.buildingCondition = Condition;
		Owner.wealth -= Spent;
		double Cost = 0.0;
		if (!TryTownProject(BuildingId, Plan, Owner, Household, Seed, &Cost)) continue;
#if !IHB_SIM_SPEND_HH
		Spent += Cost; // with the hook the sim's wealth already went down
#endif
	}
	// AgeThroughSkip writes the plan back to the sim once it has aged.
}
