// It's History, a game by Apoth/TP. Vehicles and traffic studio (VEH-03: cars on Wren Street).
//
// Runs by itself in every game world once the module is loaded:
// - on world begin play reads Data/Vehicles/vehicles.json (C++ defaults when
//   missing) and Data/Town/roads.json + lots.json, and builds ihveh::Roads;
// - when the played day (FIHDate::DayIndex) or the run changes, and after the
//   time-skip, builds ihveh::Town from the sim (Libs/Vehicles/Adapters/FromSim.h),
//   the year's fleet, and the day's trips;
// - every tick steps ihveh::Traffic with the real frame time and the sim clock hour;
// - draws every vehicle, parked or moving, with one instanced mesh component per
//   model (Model::mesh, or /Engine/BasicShapes/Cube scaled to the model's size).
// No Town data = a warning in the log and no vehicles. Visual only: nothing here
// changes a life (STUDIOS.md).
//
// Per-instance custom data (World art's vehicle material reads these with
// PerInstanceCustomData, slot index in brackets):
//   [0] Wear    vehicle Wear / 100, 0 new .. 1 ruin (same slot and stages as
//               every World master: W = saturate(Wear + PerInstanceCustomData[0]))
//   [1] PaintR  [2] PaintG  [3] PaintB   paint colour, LINEAR (data is sRGB, converted on the CPU)
//   [4] Dirt    0..1 extra grime
//   [5] Headlights  0/1
//   [6] Braking     0/1 (brake lights)
//   [7] OnBlocks    0/1 (abandoned: hide wheels, drop the body)
//
// Console: ih.veh.debug 0/1 (lanes, parking), ih.veh.stats, ih.veh.freeze, ih.veh.reload.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tickable.h"
#include "IHVehiclesTypes.h"
#include "IHVehiclesSubsystem.generated.h"

class AActor;
class UHierarchicalInstancedStaticMeshComponent;
class UIHSimSubsystem;
struct FIHDate;
struct FIHVehState;

ITSHISTORYVEHICLES_API DECLARE_LOG_CATEGORY_EXTERN(LogIHVehicles, Log, All);

UCLASS()
class ITSHISTORYVEHICLES_API UIHVehiclesSubsystem : public UWorldSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	/** Custom data slots, see the header comment. */
	static constexpr int32 NumCustomData = 8;

	static UIHVehiclesSubsystem* Get(const UObject* WorldContext);

	// UWorldSubsystem
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	// FTickableGameObject
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }
	virtual bool IsTickableWhenPaused() const override { return false; }
	virtual UWorld* GetTickableGameObjectWorld() const override;

	/** Rereads Data/Vehicles and Data/Town and rebuilds everything (console: ih.veh.reload). */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Vehicles")
	void Reload();

	/** Stops (or restarts) traffic where it is (console: ih.veh.freeze). */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Vehicles")
	void SetFrozen(bool bInFrozen) { bFrozen = bInFrozen; }

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Vehicles")
	bool IsFrozen() const { return bFrozen; }

	/**
	 * Hook: pins the weather and light traffic reacts to (shots, or a future weather
	 * owner). Until called, conditions come from the level's atmosphere every tick.
	 * TODO(VEH): Lighting may push its state here instead of being read by reflection.
	 */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Vehicles")
	void SetConditions(const FIHVehConditions& InConditions);

	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Vehicles")
	void ClearConditions() { bConditionsOverride = false; }

	/**
	 * Hook: things cars brake for this frame (the player, pedestrians crossing), world
	 * cm. Kept until the next call; pass an empty array to clear.
	 * TODO(VEH): Gameplay / NPC life should call this each frame with the player and crossing walkers.
	 */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Vehicles")
	void SetObstacles(const TArray<FVector>& PositionsCm, float RadiusCm = 60.f);

	/**
	 * Hook: NPC life's drives and bike rides for played day DayIndex. Normally not
	 * needed: the subsystem pulls UIHNpcLife::GetJourneys itself on every new day;
	 * a push for a day overrides the pull. Homes it names drive
	 * exactly these instead of the guessed trips (ihveh::mergeNpcDrives). Kept until the
	 * day changes. Call it at the start of the played day: a call for the current day
	 * re-plans the rest of it, and cars already on the road restart where their next trip leaves.
	 */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Vehicles")
	void SetNpcDrives(int32 DayIndex, const TArray<FIHVehNpcDrive>& Drives);

	/**
	 * Vehicles Audio should voice: every vehicle within RadiusCm of ListenerCm that is
	 * not parked with its engine off (Parked ones are left out), nearest first.
	 */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Vehicles")
	void GetAudibleVehicles(const FVector& ListenerCm, float RadiusCm, TArray<FIHAudibleVehicle>& Out) const;

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Vehicles")
	FIHVehicleStats GetStats() const;

	/** Counts by role, wear stage and driving mode to the log (console: ih.veh.stats). */
	void LogStats() const;

private:
	void LoadData();
	/** Takes today's Drive/Bike journeys from UIHNpcLife (GetJourneys) unless someone pushed them. */
	void PullNpcDrives(int32 DayIndex);
	bool Rebuild(const FIHDate& Date, UIHSimSubsystem& Sim);
	void ReadConditions(int32 Week);
	float ClockHour(const UIHSimSubsystem& Sim) const;
	void BuildMeshes();
	void BuildInstances();
	void UpdateInstances(bool bForce);
	void DrawDebug() const;
	void SetVisible(bool bVisible);

	TSharedPtr<FIHVehState> State;

	UPROPERTY(Transient) TObjectPtr<AActor> Holder;
	/** One per ihveh::Model, same index. */
	UPROPERTY(Transient) TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> Meshes;

	TArray<FIHVehNpcDrive> NpcDrives;
	int32 NpcDrivesDay = -1;
	bool bNpcDrivesPushed = false;

	int32 BuiltDay = -1;
	int32 BuiltRun = -1;
	bool bDataOk = false;
	bool bBegun = false;
	bool bFrozen = false;
	bool bVisible = true;
	bool bConditionsOverride = false;
	bool bWarnedNoSim = false;
};
