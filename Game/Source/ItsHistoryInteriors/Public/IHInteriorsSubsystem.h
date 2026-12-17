// Interiors in the live game (Interiors studio, INT-03; workplaces INT-06). It's History, a game by Apoth/TP.
//
// Loads Data/Interiors (*.csv) once, then for every sim building whose kind and name
// have a recipe in Data/Interiors/recipes.csv (houses: house_a; the Corner Store, Clinic and
// Newspaper: storefront; the Diner: diner; the Schoolhouse: school), fills an ihi::House
// from the sim (IHInteriorsSimBridge.cpp; a workplace's household is its staff, the
// school's its pupils), dresses it with the engine-free dresser (Libs/Interiors) and
// shows the result as an AIHInteriorActor attached to that building's AIHBuildingActor.
//
// A UWorldSubsystem, not a GameInstance one: what it makes are actors in one
// level, so it lives and dies with that world (a map change or PIE stop takes
// the interiors with it, and they are rebuilt from the sim in the next world).
// The sim itself is the GameInstance's (UIHSimSubsystem), so nothing is lost.
// Only game and PIE worlds get one (no editor preview worlds).
//
// When it re-dresses (never per frame; the dresser is deterministic, so the
// same sim state always gives the same rooms):
//  - a building's stage, generation, household or staff, living members, open or shut,
//    the player's incarnation, past selves or records changed (checked on
//    UIHSimSubsystem::OnStepped, which fires once per batch of sim days, not per frame);
//  - a time-skip resolved (OnTimeSkipResolved): every building, as Wear jumped;
//  - a new run started, or a building's actor was (re)spawned;
//  - build mode changed the lot's plan (the player's furniture wins its slot);
//  - ReDressAll / ReDressBuilding.
// Slow daily Wear on its own doesn't re-dress: the look catches up at the next of those.
// On every OnStepped it also passes the clock's hour to each interior, so a workplace's
// work floors go dark outside its recipes.csv opening hours (no re-dress), and (INT-07) who is in
// and the building's upkeep, then has every interior re-ask Lighting for its room light
// (AIHInteriorActor::UpdateRoomLight; skipped until Lighting's clock moved RoomLightHourStep).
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
struct FIHInteriorLampSettings;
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

	/** Re-dresses every interior now (debug, shots, after a data reload). */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Interiors")
	void ReDressAll();

	/** Re-dresses one building now. False if it isn't a dressed building (or the sim can't be read). */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Interiors")
	bool ReDressBuilding(int32 BuildingId);

	/** Every readable record placed in this building (house or workplace): visible ones and hidden ones (bHidden). */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	TArray<FIHInteriorRecord> GetReadableRecordsInHouse(int32 BuildingId) const;

	/** Only the records tucked away in this house (not drawn; Gameplay decides how they are found). */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	TArray<FIHInteriorRecord> GetHiddenRecordsInHouse(int32 BuildingId) const;

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	AIHInteriorActor* GetInterior(int32 BuildingId) const;

	/** Working lamps in every interior on or off (Lighting: night and day). Workplaces also keep their opening hours. */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Interiors")
	void SetLampsOn(bool bOn);

	/** INT-07: every interior re-asks Lighting for its room light now (shots, after SetLightOverride). */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Interiors")
	void RefreshRoomLights();

	/** Reloads Data/Interiors and re-dresses every interior. */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Interiors")
	bool ReloadData();

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	bool IsDataLoaded() const { return bDataLoaded; }

	/** After a building was dressed (or re-dressed). */
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Interiors")
	FIHOnInteriorDressed OnInteriorDressed;

	// --- config ([/Script/ItsHistoryInteriors.IHInteriorsSubsystem] in DefaultGame.ini) ---

	/** Off: no interiors are made. */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") bool bEnabled = true;
	/** Overrides recipes.csv's recipe for sim houses (empty: recipes.csv, which says house_a). */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") FString HouseRecipe;
	/** Off: only houses are dressed (INT-03 behaviour). */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") bool bDressWorkplaces = true;
	/** Off: workplace lamps ignore recipes.csv opening hours (only SetLampsOn switches them). */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") bool bOpeningHours = true;
	/** Point lights per interior at most (lit lamps in placement order). */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") int32 MaxLampsPerHouse = 8;
	/** Candela, as the blockout script (ith_int_blockout.py) lights them. */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") float CeilingLightCandela = 6.f;
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") float LampCandela = 3.f;
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") float LampRadius = 450.f;
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") bool bLampShadows = false;
	// INT-07: room light from Lighting (only when the module was built with ItsHistoryLighting and the
	// world's atmosphere is an AIHLightingAtmosphere; Interiors.md "Room light from Lighting").
	/** Off: INT-03's fixed lamps, no window or TV lights. */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") bool bRoomLightFromLighting = true;
	/** Table and floor lamps shine at this share of Lighting's LampCandela (ceiling lights at all of it). */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") float SmallLampShare = 0.5f;
	/** One rect light per window, facing into the room. */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") bool bWindowLights = true;
	/** A window's rect light: candela at Lighting's Daylight 1 (x noon), x (1 + SunPatchBoost x SunPatch). */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") float WindowLightCandela = 20000.f;
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") float SunPatchBoost = 1.f;
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") float WindowLightRadius = 600.f;
	/** Window lights beyond this (cm from the camera) aren't drawn; 0 = always. */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") float WindowLightDrawDistance = 4000.f;
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") bool bWindowLightShadows = false;
	/** A glow light in front of each room's TV prop: candela at Lighting's Tv 1. */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") bool bTvLights = true;
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") float TvCandela = 60.f;
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") float TvRadius = 350.f;
	/** Seconds between flicker steps (run-down lamps, TVs); one timer per interior, only while needed. */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") float FlickerInterval = 0.08f;
	/** On a sim step, an interior re-asks Lighting once its clock moved this many hours (or who is in changed). */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") float RoomLightHourStep = 0.05f;
	// INT-08: the house from the street (Interiors.md "INT-08 Window glow and porches"). With room light
	// from Lighting only; each part also needs its API in the build (IHI_WINDOW_GLOW, IHI_HOUSE_WINDOWS).
	/** Write each window's GlassEmissive/GlassColor onto World's glass (AIHBuildingActor::SetWindowGlow). */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") bool bWindowGlow = true;
	/** A window is rewritten only once its glow or a colour channel moved more than this. */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") float GlassGlowEpsilon = 0.01f;
	/** SetWindowGlow's MaxDistCm: how far from the window's centre World's glass instance may be. */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") float GlassMatchDistCm = 100.f;
	/** A point light outside each front door (doors.csv), from Lighting's EvaluateHouseWindows porch. */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") bool bPorchLights = true;
	/** The porch light: cm out from the doorway's centre, cm above its threshold, reach and shadows. */
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") float PorchOutCm = 40.f;
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") float PorchUpCm = 230.f;
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") float PorchRadius = 700.f;
	UPROPERTY(Config, EditAnywhere, Category = "ItsHistory|Interiors") bool bPorchShadows = false;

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
	float CurrentHour() const;
	void UpdateOpeningHours();
	FIHInteriorLampSettings MakeLampSettings() const;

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
	TMap<int32, uint64> Signatures; // IHInteriorsSimBridge signature (and recipe) each building was dressed for
	bool bDataLoaded = false;
	bool bPendingAll = false;       // a full re-dress waits for the sim to be readable
	bool bLampsOn = true;
	int32 LastRun = -1;
};
