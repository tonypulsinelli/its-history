// ANM-03 Motion Matching locomotion for an AIHCharacter, the way Epic's Game
// Animation Sample (GASP) drives MetaHumans: a hidden "driver" UEFN mannequin runs
// GASP's Motion Matching AnimBP, and the visible MetaHuman body (ACharacter::GetMesh)
// copies its pose through a retarget AnimBP ("Retarget Pose From Mesh", Use Attached
// Parent). The body is re-attached under the driver for that, and restored on teardown.
// It's History, a game by Apoth/TP. *** UNTESTED IN UE until the PC builds it.
//
// Off by default: console variable `ih.anim.mm 1` (or bForceEnable on a character
// Blueprint). Missing assets: logs once and does nothing. While the owner has an
// ActivityAnim or a montage plays, MM is torn down (body gets its own AnimBP back)
// and rebuilt afterwards. When the body has no skeletal mesh (AIHCharacter's pegs),
// SKM_Body goes on at the capsule bottom, yaw -90, and the pegs are hidden meanwhile. Assets come from
// SourceArt/Animation/Editor/ith_anim_mm_setup.py (report mm_setup.json).
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Components/SkeletalMeshComponent.h"  // EAnimationMode
#include "IHAnimTypes.h"
#include "IHLocomotionComponent.generated.h"

class AIHCharacter;
class UAnimInstance;
class USceneComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UIHAnimRouterComponent;

UCLASS(ClassGroup = (ItsHistory), meta = (BlueprintSpawnableComponent))
class ITSHISTORYANIMATION_API UIHLocomotionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UIHLocomotionComponent();

	// Adds one to a character if it has none (the router does this while ih.anim.mm is 1).
	static UIHLocomotionComponent* EnsureOn(AIHCharacter* Character);

	// ih.anim.mm != 0.
	static bool IsEnabledByCVar();

	// Forward to the router: age motion from the Characters studio (ihc::Motion).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Animation")
	void SetAgeMotionFull(const FIHAgeMotion& Motion);
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Animation")
	void SetAgeMotion(float WalkSpeedScale, float Stoop, float ArmSwing);

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Animation")
	bool IsDriving() const { return Driver != nullptr; }

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Animation")
	USkeletalMeshComponent* GetDriver() const { return Driver; }

	// Run even when ih.anim.mm is 0 (for a test Blueprint).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Animation")
	bool bForceEnable = false;

	// Hidden driver: GASP's UEFN mannequin and its Motion Matching AnimBP.
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Animation")
	TSoftObjectPtr<USkeletalMesh> DriverMesh;
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Animation")
	TSoftClassPtr<UAnimInstance> DriverAnimClass;

	// Visible body: the retarget AnimBP made by ith_anim_mm_setup.py.
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Animation")
	TSoftClassPtr<UAnimInstance> BodyAnimClass;
	// Put on the body only when it has no skeletal mesh yet.
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Animation")
	TSoftObjectPtr<USkeletalMesh> BodyMesh;

	// No retarget AnimBP: copy the driver's bones by name (leader pose) instead.
	// Proportions will be off; for a quick look only.
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Animation")
	bool bLeaderPoseFallback = false;

	// Cap CharacterMovement's MaxWalkSpeed at the router's DesiredSpeedCmS (gait x age).
	// Off: it changes how fast people cross town, so only with the sim's agreement.
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Animation")
	bool bApplySpeedToMovement = false;

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	bool Build();
	void Teardown();
	void FeedSpeed();
	UIHAnimRouterComponent* Router() const;

	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Driver;
	UPROPERTY(Transient) TWeakObjectPtr<USceneComponent> OldBodyParent;
	UPROPERTY(Transient) TSubclassOf<UAnimInstance> OldBodyAnimClass;
	FName OldBodySocket;
	TEnumAsByte<EAnimationMode::Type> OldBodyAnimMode = EAnimationMode::AnimationBlueprint;
	bool bAssignedBodyMesh = false;  // the body had no mesh; Teardown clears it again
	TArray<TWeakObjectPtr<UStaticMeshComponent>> HiddenPlaceholders;  // AIHCharacter's pegs we hid
	FTransform OldBodyRelative;
	float BaseMaxWalkSpeed = -1.f;  // the director's speed, before our cap
	float LastWrittenSpeed = -1.f;
	bool bFailed = false;           // assets missing: stay off until the cvar is toggled
};
