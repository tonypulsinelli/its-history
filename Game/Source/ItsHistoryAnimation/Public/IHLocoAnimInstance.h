// Native idle/walk/run blend for a skeletal body: no AnimGraph asset, so nothing new
// to author or cook. A custom proxy samples GASP's own loops (same skeleton as the
// UEFN mannequin, so no retarget) and blends them by the owner's ground speed,
// walk and run kept in phase, root bone pinned (the capsule moves the actor).
// It's History, a game by Apoth/TP. Animation studio (ANM-10, first playable).
// *** UNTESTED IN UE until the PC builds it.
#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "IHLocoAnimInstance.generated.h"

class UAnimSequenceBase;

UCLASS(Transient, NotBlueprintable)
class ITSHISTORYANIMATION_API UIHLocoAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	// Any may be null: a missing run holds walk, a missing walk holds idle.
	void SetClips(UAnimSequenceBase* InIdle, UAnimSequenceBase* InWalk, UAnimSequenceBase* InRun);

	// Ground speed (cm/s at adult size) at which the walk and run loops play at rate 1.
	float WalkRefSpeed = 160.f;
	float RunRefSpeed = 450.f;

	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> Idle;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> Walk;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> Run;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;
};
