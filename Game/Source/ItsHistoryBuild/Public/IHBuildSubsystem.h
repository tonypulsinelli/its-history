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
// UI owns every widget and binds only this subsystem: OnBuildModeChanged
// (open / close the build-buy screen), OnPlanChanged -> GetBuildContext ->
// the screen's SetBuildContext, the screen's OnPieceChosen -> SetToolFromUI,
// and OnBuildCursorChanged -> SetHoveredPlacement / SetHoveredDemolish.
// AIHBuildPreview drives the cursor from the local player's mouse and keys
// by itself (bDriveFromLocalPlayer); console: ih.build.begin / end / tool /
// demolish / plan (IHBuildConsole.cpp).
#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "IHBuildTypes.h"
#include "IHTypes.h"
THIRD_PARTY_INCLUDES_START
#include "ItsHistoryBuild/Catalog.h"
#include "ItsHistoryBuild/Edit.h"
#include "ItsHistoryBuild/Plan.h"
#include "ItsHistoryBuild/Undo.h"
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
	// Why BeginBuildMode would refuse this building, in plain words; empty if it wouldn't.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	FString GetBuildModeRefusal(int32 BuildingId) const;

	// UI's catalog picked a piece (UIhBuildBuyScreen::OnPieceChosen): the
	// preview's tool. An empty id puts the tool away. Ignored outside build mode.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	void SetToolFromUI(const FString& PieceId);
	// The build camera, for on-screen buttons (forwarded to the preview; no-ops
	// outside build mode or with ih.build.camera 0). Zoom: 0 nearest .. 1 farthest;
	// Steps: 45-degree turns, positive clockwise seen from above.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	void SetBuildCameraZoom(float Alpha01);
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	void RotateBuildCamera(int32 Steps = 1);
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	void RecentreBuildCamera();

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

	// --- empty lots (BLD-06) ------------------------------------------------
	// Price of a lot (ihb::lotPrice), whether or not it's for sale.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	int32 GetLotPrice(int32 BuildingId) const;
	// Buys an empty lot for the player's household. False with a reason in
	// plain words (lots aren't for sale until the sim adds buyLot).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	bool BuyLot(int32 BuildingId, FString& OutReason);
	// Prices a starter house (ihb::houseKit: Rooms on the ground floor, Storeys
	// high, kit discount applied) on the building in build mode.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	FIHBuildVerdict CheckHouseKit(int32 Rooms, int32 Storeys) const;
	// Builds it, all or nothing: pays, or files the permits first like DoAction.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	FIHBuildVerdict BuildHouseKit(int32 Rooms, int32 Storeys);
	// A home someone can move into: finished room, front door and roof.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	bool IsHabitable(int32 BuildingId, FString& OutWhyNot) const;
	// Moves the player's household into a habitable house it owns (sim's moveHome).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	bool MoveIn(int32 BuildingId, FString& OutReason);

	// Undo (BLD-11): edits made today in this build session can be undone for
	// a full refund (a sale's refund is taken back). Leaving build mode or the
	// day ending makes the work real. Permits filed stay filed.
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Build")
	bool CanUndo() const;
	// "Undo: build Sofa", "Undo: move Sofa", "Undo: demolish Room"; empty when nothing to undo.
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Build")
	FString GetUndoLabel() const;
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	bool UndoLastEdit();

	// Save text for one plan (stand-in for the sim's save until BLD-05).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	FString GetPlanText(int32 BuildingId) const;
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	bool SetPlanText(int32 BuildingId, const FString& Text);

	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Build") FIHOnBuildPlanChanged OnPlanChanged;
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Build") FIHOnBuildModeChanged OnBuildModeChanged;
	// The preview's OnCursorChanged, re-broadcast so UI binds only the subsystem.
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Build") FIHOnBuildCursorChanged OnBuildCursorChanged;

	// For UI's build-buy screen (SetBuildContext): copies the building's plan
	// and who is building (the player, as the sim knows them now). False, and
	// nothing written, while the sim can't be read (the time-skip) or for an
	// unknown building or player.
	bool GetBuildContext(int32 BuildingId, ihb::Plan& OutPlan, ihb::Builder& OutWho) const;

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
	// FromYear..ToYear: the gap's calendar years (FIHTimeSkipView); town builders run once per year in it.
	void AgeThroughSkip(int32 BuildingId, ihb::Plan& Plan, int32 Life, int32 FromYear, int32 ToYear);
	void FallAndRebuild(int32 BuildingId, ihb::Plan& Plan, const FIHBuildingView& View);
	uint64 GapSeed(int32 BuildingId, int32 Life) const;
	bool MakeBuilder(int32 BuildingId, ihb::Builder& Out) const;
	bool ToAction(const FIHBuildAction& In, ihb::Action& Out) const;
	FIHBuildVerdict ToVerdict(const ihb::Verdict& V, bool bPermitPending) const;
	FString PermitKey(int32 BuildingId, const FIHBuildAction& Action) const;
	bool PermitGranted(const FString& Key) const;
	bool PermitPending(const FString& Key) const;
	bool PayFromHousehold(int32 Household, double Amount); // false, nothing paid, if it can't
	bool OwnsLot(int32 Household, int32 BuildingId) const;
	void MarkFinishedHouses(); // sim's markBuilt for habitable plans on empty or ruined lots
	FString KitPermitKey(int32 BuildingId, int32 Rooms, int32 Storeys) const;
	void LoadData();
	void LoadLots();
	void PushPlanToSim(int32 BuildingId, const ihb::Plan& Plan);

	// --- town builders (IHBuildTownBuilders.cpp) ----------------------------
	// Townsfolk households fix up their own homes (ihb::townProject), once per
	// in-game year from HandleStepped and once per gap year in AgeThroughSkip.
	void StepTownBuilders();                         // from HandleStepped: runs each new year since the last
	void RunTownYear(int32 Year, int32 NowYear);                    // every lived-in, non-player building, in id order
	// Ages every gap year's projects onto one plan before ageThroughGap (sim readable; OnTimeSkipResolved).
	void TownProjectsThroughGap(int32 BuildingId, ihb::Plan& Plan, int32 FromYear, int32 ToYear);
	// The household's eldest adult as an ihb::Builder (owns = true, soul = nobody),
	// YearsBack years before today. False for no household, no adult or the player's household.
	bool TownOwner(int32 Household, double YearsBack, ihb::Builder& Out) const;
	// Rolls and applies one year's project; charges the household (spendForHousehold) when the sim can.
	bool TryTownProject(int32 BuildingId, ihb::Plan& Plan, const ihb::Builder& Owner, int32 Household, uint64 Seed,
		double* OutCost = nullptr);
	uint64 TownSeed(int32 BuildingId, int32 Year) const;
	int32 PlayerHousehold() const;
	bool SpendForHousehold(int32 Household, double Amount); // true without the sim hook: not charged yet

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
	ihb::UndoLog Undo;       // this build session's edits (BLD-11)
	int32 UndoBuilding = -1; // the building Undo belongs to
	int32 LastRun = -1;
	int64 LastSteppedDay = -1;                         // OnStepped batches days; check the whole span
	int32 LastTownYear = INDEX_NONE;                   // last in-game year the town builders ran (or first saw)
};
