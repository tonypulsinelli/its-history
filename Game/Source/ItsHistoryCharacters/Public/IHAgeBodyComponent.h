// Child proportions on a person's skeletal body (CHR-05): bigger head, shorter
// legs and arms for babies and children, by continuous age, from
// Libs/Characters (ihc::bodyProportionsFor = Data/Characters/body_bands.json).
// It's History, a game by Apoth/TP. Characters studio.
// *** UNTESTED IN UE until the PC builds and shoots it.
//
// How: when the person's body (ACharacter::GetMesh) has a skeletal mesh (the
// Motion Matching body from ItsHistoryAnimation, or any body a Blueprint sets),
// a visible UPoseableMeshComponent copies the body's animated pose every frame
// after animation, scales the joints, and the original body is hidden (it keeps
// animating). The body is lowered by the leg length it lost, so feet stay on
// the ground. Adults (18+) use the body as is. A body that follows a leader
// pose (no pose of its own to copy) is left alone. With no skeletal mesh, no look,
// or cvar ih.chr.agebody 0, it does nothing and gives the body back.
// Cook-safe: no asset references at all.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "IHAgeBodyComponent.generated.h"

class AIHCharacter;
class USkeletalMeshComponent;
class UPoseableMeshComponent;
class USkinnedAsset;

UCLASS(ClassGroup = (ItsHistory), meta = (BlueprintSpawnableComponent))
class ITSHISTORYCHARACTERS_API UIHAgeBodyComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UIHAgeBodyComponent();

	// Adds the component to a character once (called for every AIHCharacter in game worlds).
	static UIHAgeBodyComponent* EnsureOn(AIHCharacter* Character);
	static bool IsEnabledByCVar();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	// True while the poseable copy is the visible body.
	UFUNCTION(BlueprintPure, Category = "ItsHistory")
	bool IsShaping() const { return Shaped != nullptr; }

private:
	bool Build(USkeletalMeshComponent* Body);
	void Teardown();
	void Shape(float AgeYears);
	void ApplyTint();

	UPROPERTY(Transient) TObjectPtr<UPoseableMeshComponent> Shaped;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Source;
	TWeakObjectPtr<USkinnedAsset> SourceAsset;
	bool bSourceWasVisible = true;
	uint8 OldTickOption = 0;
	FLinearColor AppliedSkin = FLinearColor(-1.f, -1.f, -1.f, -1.f);

	struct FJoint { int32 Index; float* Factor; bool bScale; };
	TArray<FJoint> Joints;
	float Trunk = 1.f, Leg = 1.f, Arm = 1.f, Shoulder = 1.f, Head = 1.f, Hand = 1.f;
	// Reference length of the shortened leg segments (calf_l + foot_l local
	// translations): shorter legs lower the body by (1 - Leg) * this, so feet stay down.
	float RefLegCm = 0.f;
	// After a failed Build or an unsafe copy, wait before trying again (no per-frame churn).
	double RetryAfter = 0.0;
	bool bWarnedMismatch = false;
};
