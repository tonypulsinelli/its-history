// LGT-01 / LGT-02 proof run, launched with -ihlightproof (optionally
// -ihshotsdir=<dir>, -ihlightcam="X Y Z Yaw Pitch" in cm/degrees).
// Waits for the town and shaders, pauses the sim, hides the HUD, frames
// Wren Street from a fixed camera and shoots dawn, noon and dusk in every
// season (lgt01_*.png, 12 shots), then fog, rain, storm and snow
// (lgt02_*.png), logging "IH_SHOT <name> <path>" for each, and quits.
// Spawned by UIHLightingWorldSubsystem; needs nothing from the game module.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IHLightProof.generated.h"

class ACameraActor;

UCLASS(NotBlueprintable)
class ITSHISTORYLIGHTING_API AIHLightProof : public AActor
{
	GENERATED_BODY()

public:
	AIHLightProof();

	/** Seconds per shot for Lumen and exposure to settle after a change. */
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Lighting")
	float SettleSeconds = 4.f;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	struct FShot
	{
		FString Name;
		int32 Season = 0;
		float Hour = 12.f;
		int32 Weather = 0;
	};
	bool Setup();

	UPROPERTY(Transient) TObjectPtr<ACameraActor> Camera;
	TArray<FShot> Shots;
	FString Dir;
	int32 Index = -1;
	float Timer = 0.f;
	float Elapsed = 0.f;
	bool bShotRequested = false;
	bool bApplied = false;
	bool bDone = false;
};
