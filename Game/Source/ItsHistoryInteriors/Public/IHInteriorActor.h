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
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IHInteriorsTypes.h"
#include "IHInteriorActor.generated.h"

class UInstancedStaticMeshComponent;
class UPointLightComponent;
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
	UInstancedStaticMeshComponent* GroupFor(FName Key, UStaticMesh* Mesh);

	UPROPERTY(VisibleAnywhere, Category = "ItsHistory|Interiors") TObjectPtr<USceneComponent> Root;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>> Groups;
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> LampLights;

	void UpdateLampVisibility();

	int32 BuildingId = -1;
	bool bLampsOn = true;
	bool bWorkplace = false;
	bool bVacant = false;      // dressed with nobody there (a shut business, an empty home)
	bool bInHours = true;      // inside the opening hours (always, without hours)
	bool bHasHours = false;    // recipes.csv opens/closes
	float OpensHour = 0.f;
	float ClosesHour = 0.f;
	TArray<bool> LampOnWorkFloor; // per LampLights entry: the opening hours switch it
	TArray<float> FloorZs;        // per floor of the recipe (storeys.csv)
	TArray<float> CeilingHeights;
	TArray<FIHInteriorWindow> Windows; // local values; world ones filled on read

	struct FRecordSpot
	{
		FIHInteriorRecord View; // WorldLocation filled on read
		FVector Local = FVector::ZeroVector;
	};
	TArray<FRecordSpot> RecordSpots;
};
