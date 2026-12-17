#include "IHBuildSubsystem.h"

#include "IHBuildPreview.h"
#include "IHBuildingActor.h"
#include "IHSimSubsystem.h"
#include "ItsHistorySim.h"

THIRD_PARTY_INCLUDES_START
#include "ItsHistory/Simulation.h"
#include "ItsHistory/World.h"
#include "ItsHistoryBuild/History.h"
THIRD_PARTY_INCLUDES_END

#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#ifndef IHB_SIM_PLAN_GET
#define IHB_SIM_PLAN_GET 0
#endif
#ifndef IHB_SIM_PLAN_SET
#define IHB_SIM_PLAN_SET 0
#endif
#ifndef IHB_SIM_SPEND
#define IHB_SIM_SPEND 0
#endif
#ifndef IHB_SIM_LOT_OWNER
#define IHB_SIM_LOT_OWNER 0
#endif
#ifndef IHB_SIM_BUY_LOT
#define IHB_SIM_BUY_LOT 0
#endif
#ifndef IHB_SIM_MOVE_HOME
#define IHB_SIM_MOVE_HOME 0
#endif
#ifndef IHB_SIM_MARK_BUILT
#define IHB_SIM_MARK_BUILT 0
#endif

namespace
{
	std::string ToStd(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
	FString ToF(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }

	// First of the packaged copy (Content/ItsHistory/Core/Data/...) or the repo's Data/.
	bool LoadDataFile(const FString& Relative, FString& Out, FString& FoundAt)
	{
		const FString Candidates[] = {
			FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data") / Relative,
			FPaths::ProjectDir() / TEXT("../Data") / Relative,
		};
		for (const FString& C : Candidates)
		{
			if (FPaths::FileExists(C) && FFileHelper::LoadFileToString(Out, *C))
			{
				FoundAt = FPaths::ConvertRelativePathToFull(C);
				return true;
			}
		}
		return false;
	}

	ihb::Side ToSide(EIHBuildSide S)
	{
		switch (S)
		{
		case EIHBuildSide::N: return ihb::Side::N;
		case EIHBuildSide::E: return ihb::Side::E;
		case EIHBuildSide::S: return ihb::Side::S;
		case EIHBuildSide::W: return ihb::Side::W;
		default: return ihb::Side::None;
		}
	}

	EIHBuildSide FromSide(ihb::Side S)
	{
		switch (S)
		{
		case ihb::Side::N: return EIHBuildSide::N;
		case ihb::Side::E: return EIHBuildSide::E;
		case ihb::Side::S: return EIHBuildSide::S;
		case ihb::Side::W: return EIHBuildSide::W;
		default: return EIHBuildSide::None;
		}
	}
}

void UIHBuildSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Sim = Collection.InitializeDependency<UIHSimSubsystem>();
	LoadData();
	LoadLots();
	if (Sim)
	{
		Sim->OnTimeSkipResolved.AddDynamic(this, &UIHBuildSubsystem::HandleTimeSkip);
		Sim->OnStepped.AddDynamic(this, &UIHBuildSubsystem::HandleStepped);
		Sim->OnPhaseChanged.AddDynamic(this, &UIHBuildSubsystem::HandlePhaseChanged);
	}
}

void UIHBuildSubsystem::Deinitialize()
{
	EndBuildMode();
	if (Sim)
	{
		Sim->OnTimeSkipResolved.RemoveDynamic(this, &UIHBuildSubsystem::HandleTimeSkip);
		Sim->OnStepped.RemoveDynamic(this, &UIHBuildSubsystem::HandleStepped);
		Sim->OnPhaseChanged.RemoveDynamic(this, &UIHBuildSubsystem::HandlePhaseChanged);
	}
	Super::Deinitialize();
}

void UIHBuildSubsystem::LoadData()
{
	FString Text, At;
	std::string Error;
	if (LoadDataFile(TEXT("Build/catalog.csv"), Text, At))
	{
		if (!BuildCatalog.parseCsv(ToStd(Text), Error))
		{
			UE_LOG(LogItsHistory, Error, TEXT("Build catalog %s: %s"), *At, *ToF(Error));
		}
		else
		{
			UE_LOG(LogItsHistory, Log, TEXT("Build catalog: %d pieces from %s"), int32(BuildCatalog.pieces.size()), *At);
		}
	}
	else
	{
		UE_LOG(LogItsHistory, Warning, TEXT("Build catalog.csv not found; build mode has nothing to offer."));
	}
	if (LoadDataFile(TEXT("Build/rules.csv"), Text, At) && !BuildRules.parseCsv(ToStd(Text), Error))
	{
		UE_LOG(LogItsHistory, Error, TEXT("Build rules %s: %s (using defaults)"), *At, *ToF(Error));
		BuildRules = ihb::Rules();
	}
}

void UIHBuildSubsystem::LoadLots()
{
	FString Text, At;
	if (!LoadDataFile(TEXT("Town/lots.json"), Text, At)) return;
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) return;
	const TArray<TSharedPtr<FJsonValue>>* Lots = nullptr;
	if (!Root->TryGetArrayField(TEXT("lots"), Lots)) return;
	for (const TSharedPtr<FJsonValue>& V : *Lots)
	{
		const TSharedPtr<FJsonObject>* Lot = nullptr;
		if (!V.IsValid() || !V->TryGetObject(Lot)) continue;
		FString Address, Zoning;
		(*Lot)->TryGetStringField(TEXT("address"), Address);
		(*Lot)->TryGetStringField(TEXT("zoning"), Zoning);
		const TSharedPtr<FJsonObject>* Parcel = nullptr;
		if (Address.IsEmpty() || !(*Lot)->TryGetObjectField(TEXT("parcel"), Parcel)) continue;
		const TArray<TSharedPtr<FJsonValue>>* Size = nullptr;
		double Slope = 0.0;
		(*Parcel)->TryGetNumberField(TEXT("slope"), Slope);
		if (!(*Parcel)->TryGetArrayField(TEXT("size"), Size) || Size->Num() < 2) continue;
		LotsByAddress.Add(Address, FVector((*Size)[0]->AsNumber(), (*Size)[1]->AsNumber(), Slope));
		ZoningByAddress.Add(Address, Zoning);
	}
	UE_LOG(LogItsHistory, Log, TEXT("Build: %d lot parcels from %s"), LotsByAddress.Num(), *At);
}

int64 UIHBuildSubsystem::GetToday() const
{
	const ih::Simulation* S = Sim ? Sim->GetSimulation() : nullptr;
	return S ? int64(S->world().today) : 0;
}

void UIHBuildSubsystem::ResetIfNewRun() const
{
	if (!Sim || Sim->GetRunNumber() == LastRun) return;
	// A new run: every plan starts again from the town's houses.
	UIHBuildSubsystem* Self = const_cast<UIHBuildSubsystem*>(this);
	Self->Plans.clear();
	Self->SpentByHousehold.Reset();
	Self->PermitsReadyOn.Reset();
	Self->SignatureUsedBy.clear();
	Self->Generations.Reset();
	Self->LastRun = Sim->GetRunNumber();
	Self->LastSteppedDay = -1;
	Self->LastTownYear = INDEX_NONE;
}

ihb::Plan& UIHBuildSubsystem::PlanFor(int32 BuildingId) const
{
	ResetIfNewRun();
	auto It = Plans.find(BuildingId);
	if (It != Plans.end())
	{
		// The town rebuilt this lot since the plan was made (an empty lot gets
		// a new house at any time, not only during the skip): bring the plan up
		// to the new building, keeping remnants and history.
		FIHBuildingView Now;
		const int32* Made = Generations.Find(BuildingId);
		if (Made && Sim && Sim->GetSimulation() && Sim->GetBuilding(BuildingId, Now) && *Made != Now.Generation)
		{
			UIHBuildSubsystem* Self = const_cast<UIHBuildSubsystem*>(this);
			Self->FallAndRebuild(BuildingId, It->second, Now);
			if (BuildingId == UndoBuilding) Self->Undo.clear(); // undo would put back the fallen house
			Self->Generations.Add(BuildingId, Now.Generation);
			Self->PushPlanToSim(BuildingId, It->second);
		}
		return It->second;
	}

	// Never cache a plan made while the sim can't be read (before a run, or
	// during the time-skip) or for a building it doesn't know: it would be a
	// guess, and the next skip would treat it as the real plan.
	const ih::Simulation* S = Sim ? Sim->GetSimulation() : nullptr;
	FIHBuildingView View;
	if (!S || BuildingId < 0 || !Sim->GetBuilding(BuildingId, View))
	{
		Scratch = ihb::Plan();
		return Scratch;
	}
	{
		ihb::Plan Loaded;
		if (ReadSimPlan(BuildingId, Loaded))
		{
			// The sim's text is current (every change and every skip writes it back).
			const_cast<UIHBuildSubsystem*>(this)->Generations.Add(BuildingId, View.Generation);
			return Plans.emplace(BuildingId, Loaded).first->second;
		}
	}
	ihb::Lot Lot;
	if (const FVector* Parcel = LotsByAddress.Find(View.Name))
	{
		const FString* Zoning = ZoningByAddress.Find(View.Name);
		Lot = ihb::lotFromParcel(Parcel->X, Parcel->Y, Parcel->Z, Zoning ? ToStd(*Zoning) : std::string("house"));
	}
	else
	{
		// No parcel from Town yet: the building actor's own footprint.
		FVector2D Footprint(900.f, 900.f);
		if (AIHBuildingActor* Actor = FindBuildingActor(BuildingId)) Footprint = Actor->GetFootprint();
		const char* Kind = View.Kind == EIHBuildingKind::House ? "house" : (View.Kind == EIHBuildingKind::Workplace ? "shop" : "civic");
		Lot = ihb::lotFromParcel(Footprint.X, Footprint.Y, 0.0, Kind);
	}
	ihb::Plan Plan;
	if (View.Stage != EIHBuildingStage::EmptyLot)
	{
		const bool bHouse = Lot.kind == ihb::LotKind::House;
		const int32 Storeys = bHouse ? (View.AppearanceSeed > 0.5f ? 2 : 1) : 2;
		Plan = ihb::startingPlan(Lot, BuildCatalog, BuildRules, bHouse ? 2 : 3, 2, Storeys, 0);
	}
	else
	{
		Plan.lot = Lot;
	}
	UIHBuildSubsystem* Self = const_cast<UIHBuildSubsystem*>(this);
	Self->Generations.Add(BuildingId, View.Generation);
	ihb::Plan& Made = Plans.emplace(BuildingId, Plan).first->second;
	// Store it in the sim at once, so the skip ages it even if nobody builds here.
	Self->PushPlanToSim(BuildingId, Made);
	return Made;
}

uint64 UIHBuildSubsystem::GapSeed(int32 BuildingId, int32 Life) const
{
	// Stand-in for a World::rng draw: the run's seed, the life and the building,
	// so the same run ages the same way in any session.
	const int32 RunSeed = Sim ? Sim->GetSeed() : 0;
	return ihb::mix((uint64(uint32(RunSeed)) << 40) ^ (uint64(uint32(Life)) << 20) ^ uint64(uint32(BuildingId)));
}

void UIHBuildSubsystem::FallAndRebuild(int32 BuildingId, ihb::Plan& Plan, const FIHBuildingView& View)
{
	// The town rebuilt the lot during a life: the old building fell to an empty
	// lot first, so its survivors become remnants, then the new house goes up.
	const ih::Simulation* S = Sim ? Sim->GetSimulation() : nullptr;
	if (!S) return;
	const ih::BuildingConfig& BuildingCfg = S->world().cfg.buildings;
	ihb::GapInput Gap;
	Gap.seed = GapSeed(BuildingId, Sim->GetPlayerLife().LifeNumber);
	Gap.ruinBelow = BuildingCfg.ruinBelow;
	Gap.emptyLotBelow = BuildingCfg.emptyLotBelow;
	Gap.conditionAfter = FMath::Max(0.0, Gap.emptyLotBelow - 1.0);
	Gap.dayAfter = S->world().today;
	ihb::ageThroughGap(Plan, BuildCatalog, BuildRules, Gap);
	RebuildLot(Plan, View, Gap.dayAfter);
}

bool UIHBuildSubsystem::ReadSimPlan(int32 BuildingId, ihb::Plan& Out) const
{
#if IHB_SIM_PLAN_GET
	const ih::Simulation* S = Sim ? Sim->GetSimulation() : nullptr;
	if (!S) return false;
#if IHB_SIM_PLAN_GET == 1
	ih::PlayerApi Api(*const_cast<ih::Simulation*>(S));
	const std::string Saved = Api.buildingPlanText(BuildingId);
#else
	const std::string Saved = S->buildingPlanText(BuildingId);
#endif
	if (Saved.empty()) return false;
	std::string Error;
	if (ihb::load(Saved, Out, Error)) return true;
	UE_LOG(LogItsHistory, Warning, TEXT("Build: the sim's plan for building %d did not load: %s"), BuildingId, *ToF(Error));
	return false;
#else
	(void)BuildingId;
	(void)Out;
	return false;
#endif
}

void UIHBuildSubsystem::RebuildLot(ihb::Plan& Plan, const FIHBuildingView& View, int64 Day) const
{
	// The town's new house on the lot. Remnants stay; every other old piece
	// is remembered as replaced, so "there was a pool here" still works.
	const ihb::Plan Old = Plan;
	ihb::Plan Fresh = ihb::startingPlan(Old.lot, BuildCatalog, BuildRules, Old.lot.kind == ihb::LotKind::House ? 2 : 3, 2,
		View.AppearanceSeed > 0.5f ? 2 : 1, Day);
	uint32 Next = Old.nextUid;
	for (ihb::Piece& P : Fresh.pieces) P.uid = Next++;
	Fresh.removed = Old.removed;
	for (const ihb::Piece& P : Old.pieces)
	{
		if (P.remnant)
		{
			Fresh.pieces.push_back(P);
			continue;
		}
		ihb::Removed Gone;
		Gone.uid = P.uid;
		Gone.def = P.def;
		Gone.builder = P.builder;
		Gone.soul = P.soul;
		Gone.on = Day;
		Gone.how = ihb::Gone::Replaced;
		Gone.mark = P.mark;
		Fresh.removed.push_back(Gone);
	}
	Fresh.nextUid = Next;
	Plan = Fresh;
}

const ihb::Plan* UIHBuildSubsystem::FindPlan(int32 BuildingId) const
{
	return BuildingId >= 0 ? &PlanFor(BuildingId) : nullptr;
}

AIHBuildingActor* UIHBuildSubsystem::FindBuildingActor(int32 BuildingId) const
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!World) return nullptr;
	for (TActorIterator<AIHBuildingActor> It(World); It; ++It)
	{
		if (It->GetSimId() == BuildingId) return *It;
	}
	return nullptr;
}

bool UIHBuildSubsystem::MakeBuilder(int32 BuildingId, ihb::Builder& Out) const
{
	// Read-only, never held: GetSimulation() is null during the time-skip.
	const ih::Simulation* S = Sim ? Sim->GetSimulation() : nullptr;
	if (!S) return false;
	const ih::World& W = S->world();
	const int32 Pid = Sim->GetPlayerPerson();
	if (Pid < 0 || size_t(Pid) >= W.people.size()) return false;
	if (BuildingId < 0 || size_t(BuildingId) >= W.buildings.size()) return false;
	const ih::Person& P = W.people[size_t(Pid)];
	const ih::Building& B = W.buildings[size_t(BuildingId)];
	Out = ihb::Builder();
	Out.person = Pid;
	Out.soul = P.soul;
	Out.ageYears = P.ageYears(W.today);
	Out.today = W.today;
	Out.buildingCondition = B.condition;
	// An empty lot has nothing to repair: building a new house on it is allowed.
	// Only while the plan has no standing room, so a decayed house still needs repair first.
	if (B.condition < W.cfg.buildings.emptyLotBelow)
	{
		bool bStanding = false;
		const ihb::Plan& Plan = PlanFor(BuildingId);
		for (const ihb::Piece& Piece : Plan.pieces)
		{
			const int32 Di = BuildCatalog.find(Piece.def);
			bStanding |= !Piece.remnant && Di >= 0 && BuildCatalog.pieces[size_t(Di)].category == ihb::Category::Room;
		}
		if (!bStanding) Out.buildingCondition = 100.0;
	}
	Out.owns = P.household != ih::kNone && (B.occupant == P.household || OwnsLot(P.household, BuildingId));
	double Wealth = 0.0;
	if (P.household != ih::kNone && size_t(P.household) < W.households.size())
	{
		Wealth = W.households[size_t(P.household)].wealth;
#if !IHB_SIM_SPEND
		if (const double* Spent = SpentByHousehold.Find(P.household)) Wealth -= *Spent;
#endif
	}
	Out.wealth = Wealth;
	const std::string Key = std::to_string(P.soul) + ":" + std::to_string(Sim->GetPlayerLife().LifeNumber);
	Out.signatureUsed = SignatureUsedBy.count(Key) > 0;
	return true;
}

bool UIHBuildSubsystem::ToAction(const FIHBuildAction& In, ihb::Action& Out) const
{
	if (In.bDemolish)
	{
		Out = ihb::Action::demolish(uint32(FMath::Max(0, In.PieceUid)));
		return true;
	}
	if (In.bMove)
	{
		Out = ihb::Action::move(uint32(FMath::Max(0, In.PieceUid)), In.X, In.Y, In.Floor, ToSide(In.Side), In.Rotation);
		return true;
	}
	Out = ihb::Action::place(ToStd(In.Piece), In.X, In.Y, In.Floor, ToSide(In.Side), In.Rotation);
	Out.mark = ToStd(In.Mark);
	return true;
}

FIHBuildVerdict UIHBuildSubsystem::ToVerdict(const ihb::Verdict& V, bool bPermitPending) const
{
	FIHBuildVerdict R;
	R.bOk = V.ok();
	R.Refusal = FName(ihb::refusalName(V.refusal));
	R.Reason = ToF(ihb::refusalText(V.refusal));
	if (bPermitPending && V.refusal == ihb::Refusal::NeedsPermit)
		R.Reason = TEXT("Your permit is with the town hall.");
	R.Cost = float(V.cost);
	R.BuildDays = V.buildDays;
	R.bNeedsPermit = V.permit;
	R.PermitFee = V.permitFee;
	R.PermitDays = V.permitDays;
	R.bPermitPending = bPermitPending;
	R.Blocker = int32(V.blocker);
	for (uint32 U : V.alsoRemoved) R.AlsoRemoved.Add(int32(U));
	return R;
}

FString UIHBuildSubsystem::PermitKey(int32 BuildingId, const FIHBuildAction& A) const
{
	if (A.bDemolish) return FString::Printf(TEXT("%d/demolish/%d"), BuildingId, A.PieceUid);
	return FString::Printf(TEXT("%d/%s/%d/%d/%d/%d/%d"), BuildingId, *A.Piece, A.X, A.Y, A.Floor, int32(A.Side), A.Rotation & 3);
}

bool UIHBuildSubsystem::PermitGranted(const FString& Key) const
{
	const int64* Ready = PermitsReadyOn.Find(Key);
	return Ready && GetToday() >= *Ready;
}

bool UIHBuildSubsystem::PermitPending(const FString& Key) const
{
	const int64* Ready = PermitsReadyOn.Find(Key);
	return Ready && GetToday() < *Ready;
}

TArray<FIHBuildCatalogItem> UIHBuildSubsystem::GetCatalog() const
{
	TArray<FIHBuildCatalogItem> Out;
	const int32 Building = ActiveBuilding >= 0 ? ActiveBuilding : (Sim ? Sim->GetPlayerLife().Home : -1);
	ihb::Builder Who;
	const bool bWho = Building >= 0 && MakeBuilder(Building, Who);
	std::vector<ihb::Refusal> Avail;
	if (bWho) Avail = ihb::availability(PlanFor(Building), BuildCatalog, BuildRules, Who);
	for (size_t i = 0; i < BuildCatalog.pieces.size(); ++i)
	{
		const ihb::PieceDef& D = BuildCatalog.pieces[i];
		FIHBuildCatalogItem E;
		E.Id = ToF(D.id);
		E.Label = ToF(D.label);
		E.Category = EIHBuildCategory(uint8(D.category));
		E.Cost = D.cost;
		E.BuildDays = D.buildDays;
		E.bPermit = D.permit;
		E.bSignature = D.signature;
		E.bOutdoor = D.outdoor;
		E.Size = FIntPoint(D.w, D.d);
		E.KitModule = ToF(D.kitModule);
		const ihb::Refusal R = bWho ? Avail[i] : ihb::Refusal::NotOwner;
		E.bAvailable = R == ihb::Refusal::Ok;
		E.Refusal = FName(ihb::refusalName(R));
		E.Reason = ToF(ihb::refusalText(R));
		Out.Add(E);
	}
	return Out;
}

FIHBuildVerdict UIHBuildSubsystem::CheckAction(const FIHBuildAction& Action) const
{
	FIHBuildVerdict R;
	ihb::Builder Who;
	ihb::Action A;
	if (ActiveBuilding < 0 || !MakeBuilder(ActiveBuilding, Who) || !ToAction(Action, A))
	{
		R.Refusal = TEXT("NotInBuildMode");
		R.Reason = TEXT("You're not building right now.");
		return R;
	}
	const FString Key = PermitKey(ActiveBuilding, Action);
	Who.permitGranted = PermitGranted(Key);
	return ToVerdict(ihb::checkAction(PlanFor(ActiveBuilding), BuildCatalog, BuildRules, Who, A), PermitPending(Key));
}

FIHBuildVerdict UIHBuildSubsystem::DoAction(const FIHBuildAction& Action)
{
	FIHBuildVerdict R;
	ihb::Builder Who;
	ihb::Action A;
	if (ActiveBuilding < 0 || !MakeBuilder(ActiveBuilding, Who) || !ToAction(Action, A))
	{
		R.Refusal = TEXT("NotInBuildMode");
		R.Reason = TEXT("You're not building right now.");
		return R;
	}
	const ih::Simulation* S = Sim->GetSimulation();
	const int32 Household = S ? S->world().people[size_t(Who.person)].household : ih::kNone;
	// Pays (or, negative, refunds) the household. False, and nothing paid, if it can't.
	auto Spend = [this, Household](double Amount) -> bool { return PayFromHousehold(Household, Amount); };
	auto CantPay = [this](ihb::Verdict V)
	{
		V.refusal = ihb::Refusal::CantAfford;
		return ToVerdict(V, false);
	};

	const FString Key = PermitKey(ActiveBuilding, Action);
	Who.permitGranted = PermitGranted(Key);
	ihb::Plan& Plan = PlanFor(ActiveBuilding);
	const ihb::Verdict Check = ihb::checkAction(Plan, BuildCatalog, BuildRules, Who, A);
	if (Check.refusal == ihb::Refusal::NeedsPermit)
	{
		if (PermitPending(Key)) return ToVerdict(Check, true);
		// File the permit: the fee now, granted after PermitDays sim days.
		// (BLD-05: the sim records it as a town hall record.)
		if (!Spend(double(Check.permitFee))) return CantPay(Check);
		PermitsReadyOn.Add(Key, Who.today + Check.permitDays);
		OnPlanChanged.Broadcast(ActiveBuilding);
		return ToVerdict(Check, true);
	}
	if (!Check.ok()) return ToVerdict(Check, false);

	// Pay first (the net amount: a demolish refund is negative), then build.
	if (!Spend(Check.cost)) return CantPay(Check);
	uint32 NewUid = 0;
	const ihb::Plan Before = Plan; // for undo (same played day, full refund)
	const ihb::Verdict Done = ihb::apply(Plan, BuildCatalog, BuildRules, Who, A, &NewUid);
	if (!Done.ok())
	{
		Spend(-Check.cost); // give it back; apply agreed with checkAction a moment ago, so this shouldn't happen
		return ToVerdict(Done, false);
	}
	double Charged = Check.cost; // what the household actually paid, for undo
	if (Done.cost != Check.cost)
	{
		if (Spend(Done.cost - Check.cost)) Charged = Done.cost;
		else UE_LOG(LogItsHistory, Warning, TEXT("Build: price changed between check and build on building %d; difference not paid."), ActiveBuilding);
	}
	PermitsReadyOn.Remove(Key);
	{
		// The undo label: the piece id for a place (UndoLastEdit uses it to
		// give back an undone signature piece), else "demolish <id>" / "move <id>".
		const int32 Pi = Before.indexOf(A.uid);
		const std::string Def = A.kind == ihb::Action::Kind::Place ? A.def : (Pi >= 0 ? Before.pieces[size_t(Pi)].def : std::string());
		const char* Verb = A.kind == ihb::Action::Kind::Demolish ? "demolish " : A.kind == ihb::Action::Kind::Move ? "move " : A.kind == ihb::Action::Kind::Restore ? "restore " : "";
		ihb::record(Undo, Before, Charged, Who.today, std::string(Verb) + Def);
		UndoBuilding = ActiveBuilding;
	}
	const int32 PlacedDef = NewUid ? BuildCatalog.find(A.def) : -1;
	if (PlacedDef >= 0 && BuildCatalog.pieces[size_t(PlacedDef)].signature)
	{
		SignatureUsedBy.insert(std::to_string(Who.soul) + ":" + std::to_string(Sim->GetPlayerLife().LifeNumber));
	}
	PushPlanToSim(ActiveBuilding, Plan);
	R = ToVerdict(Done, false);
	R.PlacedUid = int32(NewUid);
	OnPlanChanged.Broadcast(ActiveBuilding);
	return R;
}

void UIHBuildSubsystem::PushPlanToSim(int32 BuildingId, const ihb::Plan& Plan)
{
#if IHB_SIM_PLAN_SET
	if (ih::Simulation* S = Sim ? Sim->GetSimulation() : nullptr)
	{
		const std::string Text = ihb::save(Plan);
#if IHB_SIM_PLAN_SET == 1
		ih::PlayerApi Api(*S);
		Api.setBuildingPlanText(BuildingId, Text);
#else
		S->setBuildingPlanText(BuildingId, Text);
#endif
	}
#else
	(void)BuildingId;
	(void)Plan;
#endif
}

TArray<FIHBuildPieceView> UIHBuildSubsystem::GetPieces(int32 BuildingId) const
{
	TArray<FIHBuildPieceView> Out;
	if (BuildingId < 0) return Out;
	const ihb::Plan& Plan = PlanFor(BuildingId);
	const int64 Today = GetToday();
	const int32 Player = Sim ? Sim->GetPlayerPerson() : -1;
	int64 PlayerSoul = ihb::kNobody;
	if (const ih::Simulation* S = Sim ? Sim->GetSimulation() : nullptr)
	{
		if (Player >= 0 && size_t(Player) < S->world().people.size()) PlayerSoul = S->world().people[size_t(Player)].soul;
	}
	for (const ihb::Piece& P : Plan.pieces)
	{
		const int32 Di = BuildCatalog.find(P.def);
		FIHBuildPieceView V;
		V.Uid = int32(P.uid);
		V.Piece = ToF(P.def);
		V.X = P.x;
		V.Y = P.y;
		V.Floor = P.floor;
		V.Side = FromSide(P.side);
		V.Rotation = P.rot;
		if (Di >= 0)
		{
			const ihb::PieceDef& D = BuildCatalog.pieces[size_t(Di)];
			V.Category = EIHBuildCategory(uint8(D.category));
			V.Size = FIntPoint(D.w, D.d);
			V.KitModule = ToF(D.kitModule);
		}
		V.Wear = 1.f - float(P.condition10) / 1000.f;
		V.WearStage = FName(ihb::wearStage(P.condition10));
		V.bUnderConstruction = P.readyOn > Today;
		V.bRemnant = P.remnant;
		V.bBuiltByPlayer = Player >= 0 && P.builder == Player;
		V.bBuiltByPastSelf = !V.bBuiltByPlayer && PlayerSoul != ihb::kNobody && P.soul == PlayerSoul;
		V.Mark = ToF(P.mark);
		Out.Add(V);
	}
	return Out;
}

FIntPoint UIHBuildSubsystem::GetLotCells(int32 BuildingId) const
{
	if (BuildingId < 0) return FIntPoint::ZeroValue;
	const ihb::Plan& Plan = PlanFor(BuildingId);
	return FIntPoint(Plan.lot.width, Plan.lot.depth);
}

TArray<FIHBuildEcho> UIHBuildSubsystem::GetEchoes(int32 BuildingId) const
{
	TArray<FIHBuildEcho> Out;
	const ih::Simulation* S = Sim ? Sim->GetSimulation() : nullptr;
	const int32 Player = Sim ? Sim->GetPlayerPerson() : -1;
	if (!S || BuildingId < 0 || Player < 0 || size_t(Player) >= S->world().people.size()) return Out;
	const int64 Soul = S->world().people[size_t(Player)].soul;
	const ihb::Plan& Plan = PlanFor(BuildingId);
	for (const ihb::Echo& E : ihb::recognise(Plan, BuildCatalog, Soul))
	{
		// Work from this same life isn't an echo, standing or since removed.
		const int Index = Plan.indexOf(E.uid);
		if (Index >= 0 && Plan.pieces[size_t(Index)].builder == Player) continue;
		if (Index < 0)
		{
			bool bOwnThisLife = false;
			for (const ihb::Removed& Gone : Plan.removed) bOwnThisLife |= Gone.uid == E.uid && Gone.builder == Player;
			if (bOwnThisLife) continue;
		}
		FIHBuildEcho V;
		V.Uid = int32(E.uid);
		V.Piece = ToF(E.def);
		const int32 Di = BuildCatalog.find(E.def);
		V.Label = Di >= 0 ? ToF(BuildCatalog.pieces[size_t(Di)].label) : V.Piece;
		V.Strength = E.strength;
		V.bMissing = E.missing;
		V.bRestoredByOther = E.restoredByOther;
		V.Mark = ToF(E.mark);
		Out.Add(V);
	}
	return Out;
}

float UIHBuildSubsystem::GetSpendableWealth() const
{
	const int32 Home = Sim ? Sim->GetPlayerLife().Home : -1;
	ihb::Builder Who;
	return MakeBuilder(ActiveBuilding >= 0 ? ActiveBuilding : FMath::Max(0, Home), Who) ? float(Who.wealth) : 0.f;
}

FString UIHBuildSubsystem::GetPlanText(int32 BuildingId) const
{
	return BuildingId >= 0 ? ToF(ihb::save(PlanFor(BuildingId))) : FString();
}

bool UIHBuildSubsystem::SetPlanText(int32 BuildingId, const FString& Text)
{
	ihb::Plan Loaded;
	std::string Error;
	if (BuildingId < 0 || !ihb::load(ToStd(Text), Loaded, Error))
	{
		UE_LOG(LogItsHistory, Warning, TEXT("Build: plan for building %d did not load: %s"), BuildingId, *ToF(Error));
		return false;
	}
	FIHBuildingView View;
	if (!Sim || !Sim->GetSimulation() || !Sim->GetBuilding(BuildingId, View))
	{
		UE_LOG(LogItsHistory, Warning, TEXT("Build: building %d isn't in the sim right now."), BuildingId);
		return false;
	}
	ihb::Plan& Plan = PlanFor(BuildingId);
	Plan = Loaded;
	if (BuildingId == UndoBuilding) Undo.clear(); // undo would put back a stale plan
	PushPlanToSim(BuildingId, Plan);
	OnPlanChanged.Broadcast(BuildingId);
	return true;
}

bool UIHBuildSubsystem::GetBuildContext(int32 BuildingId, ihb::Plan& OutPlan, ihb::Builder& OutWho) const
{
	ihb::Builder Who;
	if (BuildingId < 0 || !MakeBuilder(BuildingId, Who)) return false;
	OutPlan = PlanFor(BuildingId);
	OutWho = Who;
	return true;
}

void UIHBuildSubsystem::SetToolFromUI(const FString& PieceId)
{
	if (!IsValid(Preview)) return;
	if (PieceId.IsEmpty())
	{
		Preview->SetTool(FString()); // no tool: the ghost and the tag go away
		return;
	}
	if (BuildCatalog.find(ToStd(PieceId)) < 0)
	{
		UE_LOG(LogItsHistory, Warning, TEXT("Build: no catalog piece \"%s\"."), *PieceId);
		return;
	}
	Preview->SetTool(PieceId);
}

void UIHBuildSubsystem::SetBuildCameraZoom(float Alpha01)
{
	if (IsValid(Preview)) Preview->SetBuildCameraZoom(Alpha01);
}

void UIHBuildSubsystem::RotateBuildCamera(int32 Steps)
{
	if (IsValid(Preview)) Preview->RotateBuildCamera(Steps);
}

void UIHBuildSubsystem::RecentreBuildCamera()
{
	if (IsValid(Preview)) Preview->RecentreBuildCamera();
}

FString UIHBuildSubsystem::GetBuildModeRefusal(int32 BuildingId) const
{
	if (!Sim || !Sim->GetSimulation()) return TEXT("The sim isn't running (or the time-skip is under way).");
	if (Sim->GetPhase() != EIHPhase::Living) return TEXT("Only a living player can build.");
	FIHBuildingView View;
	if (BuildingId < 0 || !Sim->GetBuilding(BuildingId, View)) return FString::Printf(TEXT("There is no building %d."), BuildingId);
	return FString();
}

bool UIHBuildSubsystem::CanUndo() const
{
	return ActiveBuilding >= 0 && UndoBuilding == ActiveBuilding && ihb::canUndo(Undo, ihb::Day(GetToday()));
}

FString UIHBuildSubsystem::GetUndoLabel() const
{
	if (!CanUndo()) return FString();
	const std::string L = ihb::undoLabel(Undo, ihb::Day(GetToday()));
	// "move sofa" -> "Move Sofa"-style text is UI's; give the catalog label for the piece.
	const size_t Space = L.find(' ');
	const std::string Id = Space == std::string::npos ? L : L.substr(Space + 1);
	const int32 Di = BuildCatalog.find(Id);
	const FString Label = Di >= 0 ? FString(UTF8_TO_TCHAR(BuildCatalog.pieces[size_t(Di)].label.c_str())) : FString(UTF8_TO_TCHAR(Id.c_str()));
	if (Space == std::string::npos) return FString::Printf(TEXT("Undo: build %s"), *Label);
	return FString::Printf(TEXT("Undo: %s %s"), *FString(UTF8_TO_TCHAR(L.substr(0, Space).c_str())), *Label);
}

bool UIHBuildSubsystem::UndoLastEdit()
{
	if (!CanUndo()) return false;
	ihb::Builder Who;
	if (!MakeBuilder(ActiveBuilding, Who)) return false;
	const ih::Simulation* S = Sim ? Sim->GetSimulation() : nullptr;
	const int32 Household = S ? S->world().people[size_t(Who.person)].household : ih::kNone;
	// Give back what the edit cost (a negative amount takes a sale's refund
	// back). Pay first, so an undo the household can't cover changes nothing.
	const double Paid = Undo.entries.back().paid;
	const std::string Label = Undo.entries.back().label;
	if (Paid != 0.0 && !PayFromHousehold(Household, -Paid)) return false;
	ihb::Plan& Plan = PlanFor(ActiveBuilding);
	double Refund = 0.0;
	if (!ihb::undo(Undo, Plan, ihb::Day(GetToday()), &Refund))
	{
		if (Paid != 0.0) PayFromHousehold(Household, Paid); // shouldn't happen: CanUndo said yes
		return false;
	}
	const int32 Di = BuildCatalog.find(Label);
	if (Di >= 0 && BuildCatalog.pieces[size_t(Di)].signature)
	{
		SignatureUsedBy.erase(std::to_string(Who.soul) + ":" + std::to_string(Sim->GetPlayerLife().LifeNumber));
	}
	PushPlanToSim(ActiveBuilding, Plan);
	OnPlanChanged.Broadcast(ActiveBuilding);
	return true;
}

bool UIHBuildSubsystem::BeginBuildMode(int32 BuildingId)
{
	if (!GetBuildModeRefusal(BuildingId).IsEmpty()) return false;
	EndBuildMode();
	ActiveBuilding = BuildingId;
	Undo.clear();
	UndoBuilding = BuildingId;
	PlanFor(BuildingId);
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	AIHBuildingActor* Actor = FindBuildingActor(BuildingId);
	if (World && Actor)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Preview = World->SpawnActor<AIHBuildPreview>(AIHBuildPreview::StaticClass(), Actor->GetActorTransform(), Params);
		if (Preview) Preview->Setup(this, BuildingId);
	}
	OnBuildModeChanged.Broadcast(BuildingId);
	return true;
}

void UIHBuildSubsystem::EndBuildMode()
{
	if (IsValid(Preview))
	{
		Preview->Destroy();
	}
	Preview = nullptr;
	Undo.clear(); // leaving build mode makes the work real
	UndoBuilding = -1;
	if (ActiveBuilding >= 0)
	{
		ActiveBuilding = -1;
		OnBuildModeChanged.Broadcast(-1);
	}
}

void UIHBuildSubsystem::HandlePhaseChanged(EIHPhase NewPhase, EIHPhase OldPhase)
{
	// Build mode belongs to a living player: it closes at death, at the end of
	// the run and when a new run starts.
	if (NewPhase != EIHPhase::Living) EndBuildMode();
	if (NewPhase == EIHPhase::Dying)
	{
		// Each lot's generation before the gap, to spot the ones the town rebuilds.
		GenerationsBeforeSkip.Reset();
		if (const ih::Simulation* S = Sim ? Sim->GetSimulation() : nullptr)
		{
			for (const ih::Building& B : S->world().buildings) GenerationsBeforeSkip.Add(int32(B.id), B.generation);
		}
	}
	if (Sim && Sim->GetRunNumber() != LastRun)
	{
		EndBuildMode();
		ResetIfNewRun();
	}
}

void UIHBuildSubsystem::HandleStepped()
{
	// OnStepped fires once per batch of days, so look at every day since the last call.
	StepTownBuilders(); // townsfolk fix up their homes once a year (IHBuildTownBuilders.cpp)
	const int64 Today = GetToday();
	const int64 Since = LastSteppedDay;
	LastSteppedDay = Today;
	if (Since < 0 || Today <= Since) return;
	Undo.clear(); // a new day: today's edits are real now (town builders may also have changed plans)
	MarkFinishedHouses();
	if (ActiveBuilding < 0) return;
	// A piece finishing or a permit coming through redraws the lot.
	bool bChanged = false;
	for (const ihb::Piece& P : PlanFor(ActiveBuilding).pieces) bChanged |= P.readyOn > Since && P.readyOn <= Today;
	for (const TPair<FString, int64>& Permit : PermitsReadyOn) bChanged |= Permit.Value > Since && Permit.Value <= Today;
	if (bChanged) OnPlanChanged.Broadcast(ActiveBuilding);
}

void UIHBuildSubsystem::AgeThroughSkip(int32 Id, ihb::Plan& Plan, int32 Life, int32 FromYear, int32 ToYear)
{
	const ih::Simulation* S = Sim ? Sim->GetSimulation() : nullptr;
	FIHBuildingView View;
	if (!S || !Sim->GetBuilding(Id, View)) return;
	const ih::BuildingConfig& BuildingCfg = S->world().cfg.buildings;
	// Build ages plans (Sim/ can't depend on Libs/). Until the sim passes a
	// World::rng draw and the real owners through the gap, the seed is a hash
	// of the run, the life and the building, and each lived-in building counts
	// one owner: the household living there now (its eldest adult and wealth),
	// or a stranger when that can't be told, so replays still match.
	ihb::GapInput Gap;
	Gap.seed = GapSeed(Id, Life);
	Gap.conditionAfter = View.Condition;
	Gap.ruinBelow = BuildingCfg.ruinBelow;
	Gap.emptyLotBelow = BuildingCfg.emptyLotBelow;
	Gap.dayAfter = S->world().today;
	const int32 Occupant = size_t(Id) < S->world().buildings.size() ? S->world().buildings[size_t(Id)].occupant : ih::kNone;
	ihb::Builder Head;
	const bool bHead = TownOwner(Occupant, 0.0, Head);
	if (View.Residents > 0)
	{
		ihb::OwnerSpan Owner;
		Owner.owner = bHead ? Head.person : -2; // -2: someone the plan never recorded
		Owner.wealth = bHead ? Head.wealth : 1500.0; // a modest household at GPL-07 prices
		Gap.owners.push_back(Owner);
	}
	// A new generation means the old building fell to an empty lot before the
	// town rebuilt it: age the plan through that fall, so its survivors
	// (pool outline, basement, trees) become remnants before the rebuild.
	// The generation the plan was made for comes first: a lot rebuilt during
	// the life and never looked at again must still count as rebuilt.
	const int32* Before = Generations.Find(Id);
	if (!Before) Before = GenerationsBeforeSkip.Find(Id);
	const bool bRebuilt = Before && *Before != View.Generation;
	if (bRebuilt) Gap.conditionAfter = FMath::Min(Gap.conditionAfter, FMath::Max(0.0, Gap.emptyLotBelow - 1.0));
	// The household living here fixed it up year by year first (not on a lot
	// that fell and was rebuilt: that house is gone). Ageing then wears it all.
	if (!bRebuilt) TownProjectsThroughGap(Id, Plan, FromYear, ToYear);
	ihb::ageThroughGap(Plan, BuildCatalog, BuildRules, Gap);
	if (bRebuilt) RebuildLot(Plan, View, Gap.dayAfter);
	Generations.Add(Id, View.Generation);
	PushPlanToSim(Id, Plan);
}

void UIHBuildSubsystem::HandleTimeSkip(const FIHTimeSkipView& Skip)
{
	EndBuildMode();
	ResetIfNewRun(); // before the loops: nothing below may clear Plans
	const ih::Simulation* S = Sim ? Sim->GetSimulation() : nullptr;
	LastSteppedDay = S ? int64(S->world().today) : -1;
	PermitsReadyOn.Reset(); // permits lapse with the life that filed them
	// A causal loop or the end of the run: no years passed, nothing ages.
	if (S && Skip.GapYears > 0)
	{
		const int32 Life = Sim->GetLastLife().LifeNumber;
		if constexpr (IHB_SIM_PLAN_GET != 0)
		{
			// The sim's save holds every plan: age each one it has, write it back.
			std::map<int32, ihb::Plan> Cache;
			Cache.swap(Plans);
			const size_t Count = S->world().buildings.size();
			for (size_t i = 0; i < Count; ++i)
			{
				const int32 Id = int32(i);
				ihb::Plan Plan;
				if (!ReadSimPlan(Id, Plan))
				{
					// Not in the sim (no SET hook): age the cached copy instead.
					auto Cached = Cache.find(Id);
					if (Cached == Cache.end()) continue;
					Plan = Cached->second;
				}
				AgeThroughSkip(Id, Plan, Life, Skip.FromYear, Skip.ToYear);
				Plans.emplace(Id, Plan);
			}
		}
		else
		{
			for (auto& Entry : Plans) AgeThroughSkip(Entry.first, Entry.second, Life, Skip.FromYear, Skip.ToYear);
		}
	}
	GenerationsBeforeSkip.Reset();
	// The gap's years are done (TownProjectsThroughGap); the next life's years count from now.
	LastTownYear = S ? S->world().year() : INDEX_NONE;
}

// --- money and lots ------------------------------------------------------------

bool UIHBuildSubsystem::PayFromHousehold(int32 Household, double Amount)
{
	if (Amount == 0.0) return true;
#if IHB_SIM_SPEND == 1
	ih::Simulation* Mutable = Sim ? Sim->GetSimulation() : nullptr;
	if (!Mutable) return false;
	ih::PlayerApi Api(*Mutable);
	(void)Household;
	return Api.spendOnBuilding(Amount);
#elif IHB_SIM_SPEND == 2
	ih::Simulation* Mutable = Sim ? Sim->GetSimulation() : nullptr;
	(void)Household;
	return Mutable && Mutable->spendOnBuilding(Amount);
#else
	if (Household == ih::kNone) return false;
	SpentByHousehold.FindOrAdd(Household) += Amount;
	return true;
#endif
}

bool UIHBuildSubsystem::OwnsLot(int32 Household, int32 BuildingId) const
{
#if IHB_SIM_LOT_OWNER
	const ih::Simulation* S = Sim ? Sim->GetSimulation() : nullptr;
	if (!S || Household == ih::kNone) return false;
#if IHB_SIM_LOT_OWNER == 1
	ih::PlayerApi Api(*const_cast<ih::Simulation*>(S));
	return Api.lotOwner(BuildingId) == Household;
#else
	return S->lotOwner(BuildingId) == Household;
#endif
#else
	(void)Household;
	(void)BuildingId;
	return false;
#endif
}

int32 UIHBuildSubsystem::GetLotPrice(int32 BuildingId) const
{
	if (BuildingId < 0) return 0;
	return int32(ihb::lotPrice(PlanFor(BuildingId).lot, BuildRules));
}

bool UIHBuildSubsystem::BuyLot(int32 BuildingId, FString& OutReason)
{
	OutReason.Reset();
	FIHBuildingView View;
	if (!Sim || !Sim->GetSimulation() || !Sim->GetBuilding(BuildingId, View))
	{
		OutReason = TEXT("That lot isn't on the town map right now.");
		return false;
	}
	if (View.Stage != EIHBuildingStage::EmptyLot)
	{
		OutReason = TEXT("Only an empty lot can be bought.");
		return false;
	}
#if IHB_SIM_BUY_LOT
	ih::Simulation* S = Sim->GetSimulation();
#if IHB_SIM_BUY_LOT == 1
	ih::PlayerApi Api(*S);
	const bool bBought = Api.buyLot(BuildingId, double(GetLotPrice(BuildingId))); // the price the panel shows
#else
	const bool bBought = S->buyLot(BuildingId, double(GetLotPrice(BuildingId)));
#endif
	if (!bBought)
	{
		OutReason = TEXT("The lot can't be bought: not enough money, or it isn't for sale.");
		return false;
	}
	OnPlanChanged.Broadcast(BuildingId);
	return true;
#else
	OutReason = TEXT("Lots aren't for sale yet.");
	return false;
#endif
}

FString UIHBuildSubsystem::KitPermitKey(int32 BuildingId, int32 Rooms, int32 Storeys) const
{
	return FString::Printf(TEXT("%d/kit/%d/%d"), BuildingId, Rooms, Storeys);
}

FIHBuildVerdict UIHBuildSubsystem::CheckHouseKit(int32 Rooms, int32 Storeys) const
{
	FIHBuildVerdict R;
	ihb::Builder Who;
	if (ActiveBuilding < 0 || !MakeBuilder(ActiveBuilding, Who))
	{
		R.Refusal = TEXT("NotInBuildMode");
		R.Reason = TEXT("You're not building right now.");
		return R;
	}
	Rooms = FMath::Max(1, Rooms);
	Storeys = FMath::Max(1, Storeys);
	const ihb::Plan& Plan = PlanFor(ActiveBuilding);
	const std::vector<ihb::Action> Kit = ihb::houseKit(Plan, BuildCatalog, BuildRules, Rooms, Storeys);
	if (Kit.empty())
	{
		R.Refusal = TEXT("NoRoom");
		R.Reason = TEXT("A house won't fit on this lot.");
		return R;
	}
	const FString Key = KitPermitKey(ActiveBuilding, Rooms, Storeys);
	Who.permitGranted = PermitGranted(Key);
	ihb::Verdict V = ihb::priceKit(Plan, BuildCatalog, BuildRules, Who, Kit);
	// Same tag as a single piece: building waits for the permit.
	if (V.ok() && V.permit && !Who.permitGranted) V.refusal = ihb::Refusal::NeedsPermit;
	return ToVerdict(V, PermitPending(Key));
}

FIHBuildVerdict UIHBuildSubsystem::BuildHouseKit(int32 Rooms, int32 Storeys)
{
	FIHBuildVerdict R;
	ihb::Builder Who;
	if (ActiveBuilding < 0 || !MakeBuilder(ActiveBuilding, Who))
	{
		R.Refusal = TEXT("NotInBuildMode");
		R.Reason = TEXT("You're not building right now.");
		return R;
	}
	Rooms = FMath::Max(1, Rooms);
	Storeys = FMath::Max(1, Storeys);
	ihb::Plan& Plan = PlanFor(ActiveBuilding);
	const std::vector<ihb::Action> Kit = ihb::houseKit(Plan, BuildCatalog, BuildRules, Rooms, Storeys);
	if (Kit.empty())
	{
		R.Refusal = TEXT("NoRoom");
		R.Reason = TEXT("A house won't fit on this lot.");
		return R;
	}
	const ih::Simulation* S = Sim->GetSimulation();
	const int32 Household = S ? S->world().people[size_t(Who.person)].household : ih::kNone;
	const FString Key = KitPermitKey(ActiveBuilding, Rooms, Storeys);
	Who.permitGranted = PermitGranted(Key);
	ihb::Verdict Check = ihb::priceKit(Plan, BuildCatalog, BuildRules, Who, Kit);
	if (Check.refusal == ihb::Refusal::NeedsPermit || (Check.ok() && Check.permit && !Who.permitGranted))
	{
		// One filing covers the whole house: the fee now, built once it's granted.
		Check.refusal = ihb::Refusal::NeedsPermit;
		if (PermitPending(Key)) return ToVerdict(Check, true);
		if (!PayFromHousehold(Household, double(Check.permitFee)))
		{
			Check.refusal = ihb::Refusal::CantAfford;
			return ToVerdict(Check, false);
		}
		PermitsReadyOn.Add(Key, Who.today + Check.permitDays);
		OnPlanChanged.Broadcast(ActiveBuilding);
		Check.refusal = ihb::Refusal::NeedsPermit;
		return ToVerdict(Check, true);
	}
	if (!Check.ok()) return ToVerdict(Check, false);
	if (!PayFromHousehold(Household, Check.cost))
	{
		Check.refusal = ihb::Refusal::CantAfford;
		return ToVerdict(Check, false);
	}
	const ihb::Plan Before = Plan; // for undo, like DoAction
	const ihb::Verdict Done = ihb::applyKit(Plan, BuildCatalog, BuildRules, Who, Kit);
	if (!Done.ok())
	{
		PayFromHousehold(Household, -Check.cost); // give it back
		return ToVerdict(Done, false);
	}
	ihb::record(Undo, Before, Check.cost, Who.today, "house");
	UndoBuilding = ActiveBuilding;
	PermitsReadyOn.Remove(Key);
	PushPlanToSim(ActiveBuilding, Plan);
	OnPlanChanged.Broadcast(ActiveBuilding);
	return ToVerdict(Done, false);
}

bool UIHBuildSubsystem::IsHabitable(int32 BuildingId, FString& OutWhyNot) const
{
	OutWhyNot.Reset();
	if (BuildingId < 0 || !Sim || !Sim->GetSimulation())
	{
		OutWhyNot = TEXT("That building isn't on the town map right now.");
		return false;
	}
	std::string Why;
	const bool bOk = ihb::habitable(PlanFor(BuildingId), BuildCatalog, ihb::Day(GetToday()), &Why);
	if (!bOk) OutWhyNot = ToF(Why);
	return bOk;
}

bool UIHBuildSubsystem::MoveIn(int32 BuildingId, FString& OutReason)
{
	if (!IsHabitable(BuildingId, OutReason)) return false;
	ihb::Builder Who;
	if (!MakeBuilder(BuildingId, Who) || !Who.owns)
	{
		OutReason = TEXT("Your household doesn't own this house.");
		return false;
	}
#if IHB_SIM_MOVE_HOME
	ih::Simulation* S = Sim->GetSimulation();
#if IHB_SIM_MOVE_HOME == 1
	ih::PlayerApi Api(*S);
	const bool bMoved = Api.moveHome(BuildingId);
#else
	const bool bMoved = S->moveHome(BuildingId);
#endif
	if (!bMoved)
	{
		OutReason = TEXT("The move didn't go through.");
		return false;
	}
	if (BuildingId == UndoBuilding) Undo.clear(); // moved in: the house is real now
	OnPlanChanged.Broadcast(BuildingId);
	return true;
#else
	OutReason = TEXT("Moving house isn't in the game yet.");
	return false;
#endif
}

void UIHBuildSubsystem::MarkFinishedHouses()
{
	// A house built on an empty or ruined lot counts as standing once it's
	// habitable: the sim resets its condition (same generation, so the plan stays).
#if IHB_SIM_MARK_BUILT
	ih::Simulation* S = Sim ? Sim->GetSimulation() : nullptr;
	if (!S) return;
	const int64 Today = GetToday();
	TArray<int32> Marked; // broadcast after the loop: listeners may read plans
	for (auto& Entry : Plans)
	{
		FIHBuildingView View;
		if (!Sim->GetBuilding(Entry.first, View)) continue;
		if (View.Stage != EIHBuildingStage::EmptyLot && View.Stage != EIHBuildingStage::Ruin) continue;
		if (!ihb::habitable(Entry.second, BuildCatalog, ihb::Day(Today))) continue;
#if IHB_SIM_MARK_BUILT == 1
		ih::PlayerApi Api(*S);
		Api.markBuilt(Entry.first);
#else
		S->markBuilt(Entry.first);
#endif
		Marked.Add(Entry.first);
	}
	for (int32 Id : Marked) OnPlanChanged.Broadcast(Id);
#endif
}
