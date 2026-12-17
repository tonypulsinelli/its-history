// Scripted proof run: launched with -ihshots (optionally -ihshotsdir=<dir>,
// -ihseed=N). Walks the slice through its key moments, takes a screenshot of
// each (with HUD), logs "IH_SHOT <name> <path>" and the determinism hash,
// then quits. Used by the build runner on Tony's PC.
//
// -ihwearproof [-ihwearclass=/Game/.../BP_X.BP_X_C] [-ihwearkind=House|Workplace|School|TownHall|Cemetery]:
// spawns that building (default: the building kit's pick, else the placeholder) at the seven wear
// stages new / kept / worn / shabby / derelict / ruin / empty lot in a row, shoots the row by day,
// at dusk and at night, then each stage close up (wear_*.png), and quits.
//
// -ihsmoke: QA's smoke run for the first playable (title, Wren Street, camera, a needs action, a dare,
// fast speed, age 30, death, time skip, rebirth, 60 s of the next life), IH_SMOKE lines, NN_*.png.
//
// -ihcastproof: lives the player to 26, then lines up (cast_*.png) the player at
// ages 0.5 / 2.5 / 8 / 15 / 26 / 50 / 78 (Baby, Toddler, Child, Teen, Adult, Adult, elder Adult),
// and a family from the sim: grandparents, a parent and their partner, and their children,
// each at their real age, so inherited looks can be compared.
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
	/** Runs one of UI's ih.ui.* console commands; false when the UI module didn't register it. */
	bool UIConsole(const TCHAR* Command);
	void BuildScript();
	/** -ihwearproof: one building through all seven wear stages side by side (world art's style proof). */
	void BuildWearProof();
	/** -ihcastproof: the player at seven ages (the five body bands) and a real three-generation family (characters proof). */
	void BuildCastProof();
	/** -ihsmoke: QA's first-playable smoke (Tools/QA/Unreal/SmokePlan.md): plays one life the way a player would, in real time, shots\smoke-style NN_*.png, then quits. */
	void BuildSmoke();
	TArray<TObjectPtr<AActor>> ProofActors;

	TArray<FStep> Steps;
	int32 Index = 0;
	float Timer = 0.f;
	float Waited = 0.f;
	FString Dir;
	int32 ShotsTaken = 0;
};
