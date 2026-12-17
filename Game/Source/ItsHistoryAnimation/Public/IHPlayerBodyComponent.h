// First-playable body (ANM-10): puts GASP's UEFN mannequin on an AIHCharacter's
// ACharacter mesh, hides the wooden pegs, and animates it with UIHLocoAnimInstance
// (idle, walk, run from GASP's own loops). Console variable `ih.anim.body`:
// 0 off, 1 the player only (default), 2 everyone. Stands down while Motion Matching
// (ih.anim.mm, UIHLocomotionComponent) drives the character. Missing assets: logs
// once and leaves the pegs. Clip overrides: ih.anim.body.idle / .walk / .run (object paths).
// It's History, a game by Apoth/TP. *** UNTESTED IN UE until the PC builds it.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "IHPlayerBodyComponent.generated.h"

class AIHCharacter;
class UAnimSequenceBase;
class USkeletalMesh;
class USceneComponent;
class UStaticMeshComponent;

UCLASS(ClassGroup = (ItsHistory), meta = (BlueprintSpawnableComponent))
class ITSHISTORYANIMATION_API UIHPlayerBodyComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UIHPlayerBodyComponent();

	// Adds one to a character if it has none (the router does this on BeginPlay).
	static UIHPlayerBodyComponent* EnsureOn(AIHCharacter* Character);

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Animation")
	bool IsShowing() const { return bShowing; }

	// The clips in use (null until shown), for logs and tests.
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Animation")
	FString DescribeClips() const;

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	bool Wanted() const;
	bool Show();
	void Hide();
	// ANM-13: show or remove the umbrella in hand_r to match the router's HeldProp.
	void UpdateProp();
	void RemoveProp();

	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> IdleClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> WalkClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> RunClip;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> HiddenPegs;
	bool bShowing = false;
	bool bFailed = false;
	bool bAssignedMesh = false;
	// Umbrella: a root at hand_r kept upright (absolute rotation), shaft and canopy under it.
	UPROPERTY(Transient) TObjectPtr<USceneComponent> PropRoot;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> PropParts;
};
