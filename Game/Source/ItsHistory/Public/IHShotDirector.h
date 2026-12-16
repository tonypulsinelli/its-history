// Scripted proof run: launched with -ihshots (optionally -ihshotsdir=<dir>,
// -ihseed=N). Walks the slice through its key moments, takes a screenshot of
// each (with HUD), logs "IH_SHOT <name> <path>" and the determinism hash,
// then quits. Used by the build runner on Tony's PC.
//
// -ihwearproof [-ihwearclass=/Game/.../BP_X.BP_X_C] [-ihwearkind=House|Workplace|School|TownHall|Cemetery]:
// spawns that building (default: the building kit's pick, else the placeholder) at the seven wear
// stages new / kept / worn / shabby / derelict / ruin / empty lot in a row, shoots the row by day,
// at dusk and at night, then each stage close up (wear_*.png), and quits.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IHShotDirector.generated.h"

UCLASS()
class ITSHISTORY_API AIHShotDirector : public AActor
{
	GENERATED_BODY()

public:
	AIHShotDirector();

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	struct FStep
	{
		float Wait = 0.f;                 // seconds before running
		TFunction<bool()> Until;          // optional: also wait for this
		TFunction<void()> Do;
		FString Label;
	};
	void Add(float Wait, const FString& Label, TFunction<void()> Do, TFunction<bool()> Until = nullptr);
	void Shot(const FString& Name);
	void BuildScript();
	/** -ihwearproof: one building through all seven wear stages side by side (world art's style proof). */
	void BuildWearProof();
	TArray<TObjectPtr<AActor>> ProofActors;

	TArray<FStep> Steps;
	int32 Index = 0;
	float Timer = 0.f;
	float Waited = 0.f;
	FString Dir;
	int32 ShotsTaken = 0;
};
