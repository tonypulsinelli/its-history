// Build and buy mode in Unreal (Build studio, BLD-03). It's History, a game by Apoth/TP.
//
// Holds one ihb::Plan per sim building, answers "can I put this here, and
// what does it cost" with ihb::checkAction, applies actions, ages plans
// through the time-skip, and lists what the player's soul built in past lives.
//
// Until the sim stores plans and spends money (BLD-05), this subsystem keeps
// the plans itself and keeps a per-household spending ledger that is
// subtracted from the sim's wealth. Those stand-ins switch off by themselves
// when the sim hooks appear (see ItsHistoryBuild.Build.cs).
//
// UI owns every widget: bind OnPlanChanged / OnBuildModeChanged and read
// GetCatalog, CheckAction and GetPieces. Slice's controller (or UI) feeds the
// cursor into AIHBuildPreview.
#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "IHBuildTypes.h"
#include "IHTypes.h"
THIRD_PARTY_INCLUDES_START
#include "ItsHistoryBuild/Catalog.h"
#include "ItsHistoryBuild/Edit.h"
#include "ItsHistoryBuild/Plan.h"
THIRD_PARTY_INCLUDES_END
#include <map>
#include <set>
#include <string>
#include "IHBuildSubsystem.generated.h"

class UIHSimSubsystem;
class AIHBuildPreview;
class AIHBuildingActor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnBuildPlanChanged, int32, BuildingId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnBuildModeChanged, int32, BuildingId); // -1 = left build mode

UCLASS()
class ITSHISTORYBUILD_API UIHBuildSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// --- build mode ---------------------------------------------------------
	// Enters build mode on a building (normally the player's home) and spawns
	// the preview. False if there is no such building or the sim is in the time-skip.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	bool BeginBuildMode(int32 BuildingId);
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	void EndBuildMode();
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Build")
	int32 GetBuildModeBuilding() const { return ActiveBuilding; }
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Build")
	AIHBuildPreview* GetPreview() const { return Preview; }

	// --- catalog and actions ------------------------------------------------
	// Every catalog piece, with whether the player could use it at all now.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	TArray<FIHBuildCatalogItem> GetCatalog() const;
	// Prices an action on the active building and says why not.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	FIHBuildVerdict CheckAction(const FIHBuildAction& Action) const;
	// Does it: spends, places or demolishes. A piece that needs a permit files
	// one first (fee now, granted after PermitDays sim days); act again then.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	FIHBuildVerdict DoAction(const FIHBuildAction& Action);

	// --- reading plans ------------------------------------------------------
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	TArray<FIHBuildPieceView> GetPieces(int32 BuildingId) const;
	// Lot size in 3 m cells (Town's parcel when known).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	FIntPoint GetLotCells(int32 BuildingId) const;
	// What the player's soul built here in past lives, strongest first.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	TArray<FIHBuildEcho> GetEchoes(int32 BuildingId) const;
	// Wealth the player's household can spend, after this module's stand-in ledger.
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Build")
	float GetSpendableWealth() const;

	// Save text for one plan (stand-in for the sim's save until BLD-05).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	FString GetPlanText(int32 BuildingId) const;
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	bool SetPlanText(int32 BuildingId, const FString& Text);

	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Build") FIHOnBuildPlanChanged OnPlanChanged;
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Build") FIHOnBuildModeChanged OnBuildModeChanged;

	// Native access for the preview actor.
	const ihb::Catalog& GetCatalogData() const { return BuildCatalog; }
	const ihb::Plan* FindPlan(int32 BuildingId) const;
	AIHBuildingActor* FindBuildingActor(int32 BuildingId) const;
	int64 GetToday() const;

private:
	// Created on first use. While the sim can't be read, or for an unknown
	// building, an empty scratch plan that is never kept.
	ihb::Plan& PlanFor(int32 BuildingId) const;
	void ResetIfNewRun() const;
	bool ReadSimPlan(int32 BuildingId, ihb::Plan& Out) const; // false if the sim has none (or no hook yet)
	void RebuildLot(ihb::Plan& Plan, const FIHBuildingView& View, int64 Day) const;
	void AgeThroughSkip(int32 BuildingId, ihb::Plan& Plan, int32 Life);
	void FallAndRebuild(int32 BuildingId, ihb::Plan& Plan, const FIHBuildingView& View);
	uint64 GapSeed(int32 BuildingId, int32 Life) const;
	bool MakeBuilder(int32 BuildingId, ihb::Builder& Out) const;
	bool ToAction(const FIHBuildAction& In, ihb::Action& Out) const;
	FIHBuildVerdict ToVerdict(const ihb::Verdict& V, bool bPermitPending) const;
	FString PermitKey(int32 BuildingId, const FIHBuildAction& Action) const;
	bool PermitGranted(const FString& Key) const;
	bool PermitPending(const FString& Key) const;
	void LoadData();
	void LoadLots();
	void PushPlanToSim(int32 BuildingId, const ihb::Plan& Plan);

	UFUNCTION() void HandleTimeSkip(const FIHTimeSkipView& Skip);
	UFUNCTION() void HandleStepped();
	UFUNCTION() void HandlePhaseChanged(EIHPhase NewPhase, EIHPhase OldPhase);

	UPROPERTY(Transient) TObjectPtr<UIHSimSubsystem> Sim;
	UPROPERTY(Transient) TObjectPtr<AIHBuildPreview> Preview;

	ihb::Catalog BuildCatalog;
	ihb::Rules BuildRules;
	mutable std::map<int32, ihb::Plan> Plans;          // stand-in for the sim's storage (BLD-05)
	mutable ihb::Plan Scratch;                         // returned when no real plan can be made
	TMap<int32, double> SpentByHousehold;              // stand-in ledger until spendOnBuilding lands
	TMap<FString, int64> PermitsReadyOn;               // filed permits: key -> sim day granted
	std::set<std::string> SignatureUsedBy;             // "soul:life" that already left their mark
	TMap<FString, FVector> LotsByAddress;              // Town's parcel: size X, size Y, slope (cm)
	TMap<FString, FString> ZoningByAddress;
	TMap<int32, int32> Generations;                    // building generation each plan was made for
	TMap<int32, int32> GenerationsBeforeSkip;          // every building's generation at the player's death
	int32 ActiveBuilding = -1;
	int32 LastRun = -1;
	int64 LastSteppedDay = -1;                         // OnStepped batches days; check the whole span
};
