// One dressed interior (Interiors studio, INT-03; workplaces INT-06). It's History, a game by Apoth/TP.
//
// Spawned by UIHInteriorsSubsystem per dressed building (house, storefront, diner, school;
// Data/Interiors/recipes.csv), attached to that building's
// AIHBuildingActor at its pivot: the lot's ground centre, front door facing -Y.
// Every placement from ihi::dress() is in this actor's space, in cm.
//
// Meshes: one UInstancedStaticMeshComponent per prop mesh,
// /Game/ItsHistory/Interiors/Props/SM_INT_<propId> (INT-02: pivot at the footprint
// centre, base at z 0, front +X, width along Y, depth along X, height up). A prop
// without its mesh yet is drawn as /Engine/BasicShapes/Cube scaled to its
// props.csv box (one shared "Cube" component). Knocked-over props lie on their
// front (pitch -90), as in SourceArt/Interiors/Editor/ith_int_blockout.py.
//
// Per-instance custom data, for the interior materials (PerInstanceCustomData node):
//   0  Dust   0..1, how much dust lies on it (the dresser's Placement::dust)
//   1  Echo   1 = one of the player's past lives kept it (the Echo amber glint)
//   2  Sheet  1 = under a dust sheet in an empty house
// The house's params.csv values (Dust, Fade, Grime, Scuff, Peel, Damp, Lights) are
// set as scalar parameters of the same names on every component's materials.
//
// Hidden records aren't drawn; every record is listed in GetRecords() for Gameplay/UI.
// Lamps that still work (the "Lights" param, the same stable pick as the blockout
// script's lamp_on) get a point light each, up to the subsystem's cap.
//
// Workplaces (INT-06): a recipes.csv row's opening hours turn the lamps of its work floors
// off outside them (the diner is dark at night; the grocer's flat over the shop is not).
// A business the sim has shut is dressed vacant, so its Lights param is 0 and no lamp works.
// Floors: GetFloorZ / GetCeilingHeight come from storeys.csv for this recipe, never House A's.
//
// Room light from Lighting (INT-07, when the module builds with IHI_LIGHTING and the world has an
// AIHLightingAtmosphere): every room is evaluated by AIHLightingAtmosphere::EvaluateRoomLight,
// once per window (its world azimuth and windows.csv size; a room with none: size 0), lit from
// the brighter. Its lamps then shine at Lighting's LampCandela in LampColor (table and floor
// lamps at SmallLampShare of it) and only while Lighting has them on; a run-down room's
// LampFlicker is animated by one timer, running only while a flickering lamp or a TV is lit.
// Each window gets a rect light facing into the room (its own Daylight, brighter with SunPatch),
// a room with a TV prop a glow light in TvColor, and each window's GlassEmissive/GlassColor
// (GetWindows) say how its glass reads from the street. Re-evaluated on the sim step path
// (UIHInteriorsSubsystem: SetPresence, UpdateRoomLight), never per frame. Without Lighting
// everything stays as INT-03/06 had it.
//
// From the street (INT-08): after every room-light evaluation each window's GlassEmissive/GlassColor
// is written onto World art's glass of the building we are attached to
// (AIHBuildingActor::SetWindowGlow, IHI_WINDOW_GLOW), only when it changed by GlassGlowEpsilon. Each
// front door (doors.csv, GetDoors) gets a porch light outside it, driven by Lighting's
// AIHLightingAtmosphere::EvaluateHouseWindows (IHI_HOUSE_WINDOWS; without it there is none). While we
// dress a house we tell Lighting's UIHNightLightsSubsystem to leave its windows and porch to us
// (SetHouseLitByInteriors, IHI_NIGHT_LIGHTS); when we stop (EndPlay) we set its glass to glow 0 and
// hand it back. Interiors.md "INT-08 Window glow and porches".
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IHInteriorsTypes.h"
#include "IHInteriorActor.generated.h"

class UInstancedStaticMeshComponent;
class UPointLightComponent;
class URectLightComponent;
class UStaticMesh;
class UIHInteriorsSubsystem;

namespace ihi
{
	struct Data;
	struct Result;
	struct RecipeRow;
}

/** Lamp settings, from the subsystem's config. */
struct FIHInteriorLampSettings
{
	int32 MaxLamps = 8;
	float CeilingCandela = 6.f;
	float LampCandela = 3.f;
	float Radius = 450.f;
	FLinearColor Color = FLinearColor(FColor(0xFF, 0xC9, 0x8A));
	bool bCastShadows = false;
	bool bOn = true;

	// INT-07: room light from Lighting (UIHInteriorsSubsystem config; Interiors.md).
	bool bRoomLight = true;          // off: INT-03's fixed lamps, no window or TV lights
	float SmallLampShare = 0.5f;     // table and floor lamps: this share of Lighting's LampCandela (ceiling lights: all)
	bool bWindowLights = true;       // one rect light per window
	float WindowCandela = 20000.f;   // rect light candela at Daylight 1
	float SunPatchBoost = 1.f;       // x (1 + SunPatchBoost * SunPatch)
	float WindowRadius = 600.f;
	float WindowDrawDistance = 4000.f; // cm; 0 = always drawn
	bool bWindowShadows = false;
	bool bTvLights = true;           // one glow light per room with a TV prop
	float TvCandela = 60.f;          // at Tv 1
	float TvRadius = 350.f;
	float FlickerInterval = 0.08f;   // s between flicker steps (one timer per interior, only while needed)
	float HourStep = 0.05f;          // re-evaluate once Lighting's clock moved this many hours (or anything else changed)

	// INT-08: the house from the street (UIHInteriorsSubsystem config; Interiors.md).
	bool bWindowGlow = true;         // write GlassEmissive/GlassColor onto World's window glass
	float GlassGlowEpsilon = 0.01f;  // rewrite a window only once its glow or a colour channel moved this much
	float GlassMatchDistCm = 100.f;  // AIHBuildingActor::SetWindowGlow MaxDistCm
	bool bPorchLights = true;        // a point light outside each front door (Lighting's porch)
	float PorchOutCm = 40.f;         // out from the doorway's centre
	float PorchUpCm = 230.f;         // above the threshold
	float PorchRadius = 700.f;
	bool bPorchShadows = false;
};

UCLASS(NotPlaceable)
class ITSHISTORYINTERIORS_API AIHInteriorActor : public AActor
{
	GENERATED_BODY()

public:
	AIHInteriorActor();

	/**
	 * Rebuilds every mesh instance and lamp from a dress() result. Never called per frame.
	 * Row: the building's recipes.csv row (opening hours, work floors); null = a home, no hours.
	 */
	void ApplyDress(int32 InBuildingId, const FString& InRecipe, const ihi::Result& Result, const ihi::Data& Data,
		uint64 Hash, UIHInteriorsSubsystem& Meshes, const FIHInteriorLampSettings& Lamps, const ihi::RecipeRow* Row = nullptr);

	/** Removes every instance and lamp. */
	void ClearDress();

	/** Turns the working lamps on or off (night / day; Lighting decides when). */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Interiors")
	void SetLampsOn(bool bOn);

	/**
	 * The time of day, 0..24 (the subsystem passes UIHSimSubsystem::GetDate().Hour on every sim
	 * step). Outside the recipes.csv opening hours the work floors' lamps go off.
	 */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Interiors")
	void SetClockHour(float Hour);

	/**
	 * INT-07: who is in now, from the sim bridge on every step (no re-dress): anyone at all (a home's
	 * living household, a workplace's staff, the school's pupils; nobody while the sim has it shut),
	 * their life stages (ihi::SleepStage, for bedtimes) and the building's upkeep 0..1.
	 */
	void SetPresence(bool bInPeople, const TArray<uint8>& InSleepStages, float InUpkeep);

	/**
	 * INT-07: asks Lighting for every room's light and applies it. Without bForce it skips the work
	 * while Lighting's clock moved less than HourStep and nothing else changed. No-op without Lighting.
	 */
	void UpdateRoomLight(bool bForce);

	/** Re-evaluates the room light now (shots: after AIHLightingAtmosphere::SetLightOverride). */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Interiors")
	void RefreshRoomLight() { UpdateRoomLight(true); }

	/**
	 * Test override of who is in, for the room light only (the -ihintproof run, look-dev): -1 none
	 * (the sim's people), 0 vacant, 1 occupied (asleep stays computed: ihi::forcePresence). Never
	 * re-dresses. Call RefreshRoomLight after changing it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Transient, Category = "ItsHistory|Interiors", meta = (ClampMin = "-1", ClampMax = "1"))
	int32 ForceOccupied = -1;

	/** Lamp point lights drawn now (proof logs). */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	int32 GetVisibleLampLightCount() const;

	/** INT-07 window rect lights drawn now (0 without Lighting). */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	int32 GetLitWindowLightCount() const;

	/** INT-07: every room's light as of the last evaluation (empty until Lighting answered). */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	TArray<FIHInteriorRoomLight> GetRoomLights() const { return bRoomLightLive ? RoomLights : TArray<FIHInteriorRoomLight>(); }

	/** Lighting drives this interior's lamps and windows now (built with it, enabled, and an AIHLightingAtmosphere is in the world). */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	bool IsRoomLightFromLighting() const { return bRoomLightLive; }

	/** After each room-light evaluation (art hook: push GetWindows' GlassEmissive/GlassColor to the window glass). */
	UFUNCTION(BlueprintImplementableEvent, Category = "ItsHistory|Interiors")
	void OnRoomLightChanged();

	/** A workplace or the school (recipes.csv kind other than House). */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	bool IsWorkplace() const { return bWorkplace; }

	/** Open for business now: the sim has it open and the clock is inside its opening hours. Homes: always true. */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	bool IsOpenNow() const { return !bWorkplace || (bInHours && !bVacant); }

	/** Top of a floor of this recipe, actor cm (storeys.csv). Floors outside the recipe: 0. */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	float GetFloorZ(int32 Floor) const;

	/** Floor-to-ceiling height of a floor of this recipe, cm (storeys.csv). Floors outside the recipe: 0. */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	float GetCeilingHeight(int32 Floor) const;

	/** Floors this recipe has rooms on (1 = ground floor only). */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	int32 GetNumFloors() const { return FloorZs.Num(); }

	/** Every window of this recipe (windows.csv), world values as of now. For Lighting. */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Interiors")
	TArray<FIHInteriorWindow> GetWindows() const;

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	int32 GetBuildingId() const { return BuildingId; }

	/**
	 * INT-08: every outside door of this recipe (doors.csv), world values as of now, with its porch
	 * light's place and Lighting's porch as of the last evaluation.
	 */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Interiors")
	TArray<FIHInteriorDoor> GetDoors() const;

	/** INT-08: windows whose glow found World's glass (SetWindowGlow returned true) at their last write. */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	int32 GetGlassMatchedCount() const;

	/** INT-08: candela of the porch lights shining now, summed (0 when off or without Lighting's EvaluateHouseWindows). */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	float GetPorchCandela() const;

	/** Every record placed here, world locations as of now. */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	TArray<FIHInteriorRecord> GetRecords() const;

	/** A params.csv value (Dust, Fade, Grime, Scuff, Peel, Damp, Lights), or Default. */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	float GetParam(FName Name, float Default = 0.f) const;

	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FString Recipe;
	/** The sim building's kind (House, School, Workplace) and name ("Diner"), as recipes.csv matched them. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FString SimKind;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FString SimName;
	/** World art's building stage (new, kept, worn, shabby, derelict, ruin, empty_lot) and the interior look. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FString Stage;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FString Look;
	/** The story tags the dresser tested (family, mourning, echo, job_diner, ...). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") TArray<FString> StoryTags;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") TArray<FIHInteriorParam> Params;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") int32 Placements = 0;
	/** Pieces the heirs carried off (empty homes). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") int32 Taken = 0;
	/** Placements drawn as a fallback cube because their SM_INT_ mesh isn't there yet. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") int32 FallbackCubes = 0;
	/** The dresser's resultHash: same house and family, same number on every PC. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") int64 InteriorHash = 0;

	/** After every ApplyDress (art hooks: extra decals, sounds). */
	UFUNCTION(BlueprintImplementableEvent, Category = "ItsHistory|Interiors")
	void OnDressed();

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UInstancedStaticMeshComponent* GroupFor(FName Key, UStaticMesh* Mesh);

	UPROPERTY(VisibleAnywhere, Category = "ItsHistory|Interiors") TObjectPtr<USceneComponent> Root;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>> Groups;
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> LampLights;

	/** INT-07: per window (index = Windows) and per room with a TV. */
	UPROPERTY(Transient) TArray<TObjectPtr<URectLightComponent>> WindowLights;
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> TvLights;
	/** INT-08: per Doors entry with bPorchLight (index = PorchDoor). */
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> PorchLights;
	/** INT-07: one per rooms.csv room of the recipe, in file order. */
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "ItsHistory|Interiors") TArray<FIHInteriorRoomLight> RoomLights;

	void UpdateLampVisibility();
	/** Lamp and TV intensities: steady, or one flicker step (bAnimate). */
	void ApplyLightIntensities(bool bAnimate);
	void UpdateFlickerTimer();
	void TickFlicker();
	void StopRoomLight();
	float WorldAzimuthOf(const FIHInteriorWindow& Local, FVector* OutWorldFacing = nullptr) const;
	float WorldAzimuthOfLocal(float LocalAzimuth, FVector* OutWorldFacing = nullptr) const;
	/** INT-08: GlassEmissive/GlassColor onto the building's glass (changed windows only). */
	void PushWindowGlow();
	/** INT-08: Lighting's porch for this house (bLive: Lighting answered; else every porch off). */
	void UpdatePorchLights(bool bLive);
	/** INT-08: tell Lighting's night lights we light this house (true) or hand it back (false). */
	void SetLitByInteriors(bool bOn);
	/** INT-08: glass back to glow 0 and the house back to Lighting (we stop dressing it). */
	void HandBackHouse();
	/** INT-08: every window written since we took the house back to glow 0 on that building; forgets the writes. */
	void ReleaseGlass();
	float FlickerRand();

	int32 BuildingId = -1;
	bool bLampsOn = true;
	bool bWorkplace = false;
	bool bVacant = false;      // dressed with nobody there (a shut business, an empty home)
	bool bInHours = true;      // inside the opening hours (always, without hours)
	bool bHasHours = false;    // recipes.csv opens/closes
	float OpensHour = 0.f;
	float ClosesHour = 0.f;
	TArray<bool> LampOnWorkFloor; // per LampLights entry: the opening hours switch it
	TArray<int32> LampRoom;       // per LampLights entry: index into RoomLights, -1 = none (not driven)
	TArray<bool> LampCeiling;     // per LampLights entry: a ceiling light (full LampCandela)
	TArray<int32> TvRoom;         // per TvLights entry: index into RoomLights

	// INT-07 inputs and state.
	struct FRoomSetup
	{
		TArray<int32> Windows;    // indices into Windows
		bool bWorkRoom = false;   // on a work floor of a building with opening hours
	};
	TArray<FRoomSetup> RoomSetups; // parallel to RoomLights
	FIHInteriorLampSettings LampSettings;
	bool bPeople = false;
	TArray<uint8> SleepStages;
	float Upkeep = 1.f;
	bool bRoomLightLive = false;  // Lighting answered the last evaluation
	float LastLightHour = -100.f;
	uint32 LastLightKey = 0;
	FTimerHandle FlickerTimer;
	uint32 FlickerState = 1;
	TWeakObjectPtr<AActor> LightingAtmosphere; // AIHLightingAtmosphere (not named here: the module may build without Lighting)
	TArray<float> FloorZs;        // per floor of the recipe (storeys.csv)
	TArray<float> CeilingHeights;
	TArray<FIHInteriorWindow> Windows; // local values; world ones filled on read

	// INT-08.
	TArray<FIHInteriorDoor> Doors;     // local values; world ones filled on read
	TArray<int32> PorchDoor;           // per PorchLights entry: index into Doors
	TArray<bool> DoorOnWorkFloor;      // per Doors entry: on a work floor of a building with opening hours
	float FrontAzimuth = 180.f;        // actor frame (ihi::frontAzimuth)
	struct FGlassWrite
	{
		float Glow = 0.f;
		FLinearColor Color = FLinearColor::Black;
		bool bWritten = false;         // written since we took the house
		bool bMatched = false;         // SetWindowGlow found a glass instance then
	};
	TArray<FGlassWrite> GlassWrites;   // per Windows entry
	TWeakObjectPtr<AActor> GlassBuilding; // the AIHBuildingActor written to (not named here, as LightingAtmosphere)
	bool bGlassLogged = false;         // the matched/missed count was logged for this house
	bool bLitByInteriors = false;      // we told Lighting's night lights we light this house

	struct FRecordSpot
	{
		FIHInteriorRecord View; // WorldLocation filled on read
		FVector Local = FVector::ZeroVector;
	};
	TArray<FRecordSpot> RecordSpots;
};
