// One dressed house interior (Interiors studio, INT-03). It's History, a game by Apoth/TP.
//
// Spawned by UIHInteriorsSubsystem per house, attached to that house's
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

	/** Rebuilds every mesh instance and lamp from a dress() result. Never called per frame. */
	void ApplyDress(int32 InBuildingId, const FString& InRecipe, const ihi::Result& Result, const ihi::Data& Data,
		uint64 Hash, UIHInteriorsSubsystem& Meshes, const FIHInteriorLampSettings& Lamps);

	/** Removes every instance and lamp. */
	void ClearDress();

	/** Turns the working lamps on or off (night / day; Lighting decides when). */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Interiors")
	void SetLampsOn(bool bOn);

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	int32 GetBuildingId() const { return BuildingId; }

	/** Every record placed here, world locations as of now. */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	TArray<FIHInteriorRecord> GetRecords() const;

	/** A params.csv value (Dust, Fade, Grime, Scuff, Peel, Damp, Lights), or Default. */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Interiors")
	float GetParam(FName Name, float Default = 0.f) const;

	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FString Recipe;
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

	int32 BuildingId = -1;
	bool bLampsOn = true;

	struct FRecordSpot
	{
		FIHInteriorRecord View; // WorldLocation filled on read
		FVector Local = FVector::ZeroVector;
	};
	TArray<FRecordSpot> RecordSpots;
};
