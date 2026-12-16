// House interiors in the live game (Interiors studio, INT-03). It's History, a game by Apoth/TP.
//
// Loads Data/Interiors (*.csv) once, then for every house the sim has, fills an
// ihi::House from the sim (IHInteriorsSimBridge.cpp), dresses it with the
// engine-free dresser (Libs/Interiors) and shows the result as an
// AIHInteriorActor attached to that house's AIHBuildingActor.
//
// A UWorldSubsystem, not a GameInstance one: what it makes are actors in one
// level, so it lives and dies with that world (a map change or PIE stop takes
// the interiors with it, and they are rebuilt from the sim in the next world).
// The sim itself is the GameInstance's (UIHSimSubsystem), so nothing is lost.
// Only game and PIE worlds get one (no editor preview worlds).
//
// When it re-dresses (never per frame; the dresser is deterministic, so the
// same sim state always gives the same rooms):
//  - a house's stage, generation, household, living members, the player's
//    incarnation, past selves or records changed (checked on UIHSimSubsystem::OnStepped,
//    which fires once per batch of sim days, not per frame);
//  - a time-skip resolved (OnTimeSkipResolved): every house, as Wear jumped;
//  - a new run started, or a house's building actor was (re)spawned;
//  - build mode changed the house's plan (the player's furniture wins its slot);
//  - ReDressAll / ReDressBuilding.
// Slow daily Wear on its own doesn't re-dress: the look catches up at the next of those.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "IHInteriorsTypes.h"
#include "IHTypes.h"
THIRD_PARTY_INCLUDES_START
#include "ItsHistoryInteriors/Interiors.h"
THIRD_PARTY_INCLUDES_END
#include "IHInteriorsSubsystem.generated.h"

class AIHInteriorActor;
class AIHBuildingActor;
class UIHSimSubsystem;
class UStaticMesh;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnInteriorDressed, int32, BuildingId);

UCLASS(Config = Game)
class ITSHISTORYINTERIORS_API UIHInteriorsSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	// USubsystem / UWorldSubsystem
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	/** Re-dresses every house now (debug, shots, after a data reload). */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Interiors")
	void ReDressAll();

	/** Re-dresses one house now. False if it isn't a dressed house (or the sim can't be read). */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Interiors")
	bool ReDressBuilding(int32 BuildingId);

	/** Every readable record placed in this house: visible ones and hidden ones (bHidden). */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	TArray<FIHInteriorRecord> GetReadableRecordsInHouse(int32 BuildingId) const;

	/** Only the records tucked away in this house (not drawn; Gameplay decides how they are found). */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	TArray<FIHInteriorRecord> GetHiddenRecordsInHouse(int32 BuildingId) const;

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	AIHInteriorActor* GetInterior(int32 BuildingId) const;

	/** Working lamps in every house on or off (Lighting: night and day). */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Interiors")
	void SetLampsOn(bool bOn);

	/** Reloads Data/Interiors and re-dresses every house. */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Interiors")
	bool ReloadData();

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	bool IsDataLoaded() const { return bDataLoaded; }

	/** After a house was dressed (or re-dressed). */
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Interiors")
	FIHOnInteriorDressed OnInteriorDressed;

	// --- config ([/Script/ItsHistoryInteriors.IHInteriorsSubsystem] in DefaultGame.ini) ---

	/** Off: no interiors are made. */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") bool bEnabled = true;
	/** rooms.csv recipe for sim houses (one house type until World art has more; INT-04 adds shops). */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") FString HouseRecipe = TEXT("house_a");
	/** Point lights per house at most (lit lamps in placement order). */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") int32 MaxLampsPerHouse = 8;
	/** Candela, as the blockout script (ith_int_blockout.py) lights them. */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") float CeilingLightCandela = 6.f;
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") float LampCandela = 3.f;
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") float LampRadius = 450.f;
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") bool bLampShadows = false;
	/** Where INT-02's meshes live: <PropMeshFolder>/SM_INT_<propId>. */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") FString PropMeshFolder = TEXT("/Game/ItsHistory/Interiors/Props");

	// --- native ---

	/** INT-02's mesh for a prop, or null (draw the cube). Looked up once per prop. */
	UStaticMesh* FindPropMesh(FName PropId);
	UStaticMesh* GetCubeMesh();
	const ihi::Data& GetData() const { return Data; }

private:
	void Bind();
	void Unbind();
	void Refresh(bool bForce, int32 OnlyBuilding = -1);
	bool LoadData();
	void DestroyAll();
	void AddPlayerFurniture(int32 BuildingId, ihi::House& House) const;

	UFUNCTION() void HandleStepped();
	UFUNCTION() void HandleTimeSkip(const FIHTimeSkipView& Skip);
	UFUNCTION() void HandlePhaseChanged(EIHPhase NewPhase, EIHPhase OldPhase);
	// Build mode changed a plan (bound only when IHI_BUILD_PIECES: placed furniture empties slots).
	UFUNCTION() void HandlePlanChanged(int32 BuildingId);

	UPROPERTY(Transient) TObjectPtr<UIHSimSubsystem> Sim;
	UPROPERTY(Transient) TMap<int32, TObjectPtr<AIHInteriorActor>> Interiors;
	UPROPERTY(Transient) TMap<int32, TWeakObjectPtr<AIHBuildingActor>> DressedOn;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UStaticMesh>> PropMeshes; // null = not there, use the cube
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CubeMesh;

	ihi::Data Data;
	TMap<int32, uint64> Signatures; // IHInteriorsSimBridge signature each house was dressed for
	bool bDataLoaded = false;
	bool bPendingAll = false;       // a full re-dress waits for the sim to be readable
	bool bLampsOn = true;
	int32 LastRun = -1;
};
