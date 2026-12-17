// INT-07 proof run, launched with -ihintproof (optionally -ihshotsdir=<dir>; default
// Saved/IntProof). The Interiors twin of Lighting's AIHLightProof (-ihlightproof): waits until
// the sim's phase is Living, the interiors are dressed and shaders are done, pauses the sim,
// hides the HUD, and shoots House A (the player's home if it is a house_a, else the first
// house_a) and the storefront: a street view of the front and a view inside the living room
// (house_a "living", storefront "up_living"), at the hours ihi::proofHours() (12, 19.5, 21.5,
// 23.5) with Lighting's season 1 and clear weather, each once occupied and once vacant
// (AIHInteriorActor::ForceOccupied). Only the room light changes between shots, never the dress.
// Logs "IH_INTPROOF ..." per shot (street views also glassMatched=<n>/<windows> and porch=<candela>,
// INT-08) and "IH_INTPROOF_DONE <count>", then quits.
// Without Lighting (IHI_LIGHTING=0, or no AIHLightingAtmosphere in the world) it says so and takes
// one shot per view at the current hour (occupancy "cur"). Spawned by UIHInteriorsSubsystem.
// Interiors.md "Room light from Lighting (INT-07)", "Proof run".
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IHInteriorProof.generated.h"

class ACameraActor;
class AIHInteriorActor;

UCLASS(NotBlueprintable, NotPlaceable)
class ITSHISTORYINTERIORS_API AIHInteriorProof : public AActor
{
	GENERATED_BODY()

public:
	AIHInteriorProof();

	/** Seconds per shot for Lumen and exposure to settle after a change (as Lighting's proof). */
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Interiors")
	float SettleSeconds = 4.f;

	/** Seconds after the light override before the interiors re-ask Lighting (its clock moves on its next tick). */
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Interiors")
	float RefreshDelaySeconds = 0.5f;

	/** Seconds to wait for a dressed House A or storefront before shooting what there is. */
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Interiors")
	float InteriorWaitSeconds = 40.f;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	struct FShot
	{
		FString Name;      // file stem, ihi::proofShotName
		FString Building;  // recipe: house_a, storefront
		FString View;      // street, living
		FName Room;        // the living room logged (house_a living, storefront up_living)
		TWeakObjectPtr<AIHInteriorActor> Interior;
		FVector Location = FVector::ZeroVector;
		FRotator Rotation = FRotator::ZeroRotator;
		float FieldOfView = 60.f;
		float Hour = 12.f;
		int32 Occupancy = -1; // 1 occupied, 0 vacant, -1 no override (no Lighting)
	};
	bool Setup();
	void AddViews(AIHInteriorActor& Interior, const FString& Building, const FString& LivingRoom, const TArray<float>& Hours, bool bOverride);
	void ClearOverrides();

	UPROPERTY(Transient) TObjectPtr<ACameraActor> Camera;
	TArray<FShot> Shots;
	TArray<TWeakObjectPtr<AIHInteriorActor>> Touched; // ForceOccupied set: reset at the end
	FString Dir;
	int32 Index = -1;
	int32 Taken = 0;
	float Timer = 0.f;
	float Elapsed = 0.f;
	bool bLighting = false; // a live AIHLightingAtmosphere drives the shots' hours
	bool bShotRequested = false;
	bool bApplied = false;
	bool bRefreshed = false;
	bool bDone = false;
};
