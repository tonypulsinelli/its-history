// Scripted proof run: launched with -ihshots (optionally -ihshotsdir=<dir>,
// -ihseed=N). Walks the slice through its key moments, takes a screenshot of
// each (with HUD), logs "IH_SHOT <name> <path>" and the determinism hash,
// then quits. Used by the build runner on Tony's PC.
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

	TArray<FStep> Steps;
	int32 Index = 0;
	float Timer = 0.f;
	float Waited = 0.f;
	FString Dir;
	int32 ShotsTaken = 0;
};
