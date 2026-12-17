// Per-person animation router. Reads its AIHCharacter (activity, speed, age,
// look) and fills FIHAnimState for the anim blueprint. It's History, a game by Apoth/TP.
//
// *** UNTESTED IN UE until the PC builds it.
//
// The sim owns *what* a person does; this owns *how it looks* (ANIMATION.md 11).
// Content rules live in Libs/Animation and are tested there: a minor never gets
// an adult-only or romance clip, deaths always open on a cut that hides the body.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "IHAnimTypes.h"
#include "IHTypes.h"
#include "IHAnimRouterComponent.generated.h"

class AIHCharacter;
class UAnimSequenceBase;
class USkeleton;
class UIHAnimCatalogSubsystem;

UCLASS(ClassGroup = (ItsHistory), meta = (BlueprintSpawnableComponent))
class ITSHISTORYANIMATION_API UIHAnimRouterComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UIHAnimRouterComponent();

	// Adds a router to a character if it has none. UIHAnimAttachSubsystem calls it
	// for every AIHCharacter in a game world, so no other module has to.
	static UIHAnimRouterComponent* EnsureOn(AIHCharacter* Character);

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Animation")
	const FIHAnimState& GetAnimState() const { return State; }

	// The clip for the current row and stage, or null until clips are imported.
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Animation")
	UAnimSequenceBase* GetCurrentClip() const { return CurrentClip; }

	// ANM-04: the current activity row's clip on a given skeleton (the ANM-10 body's
	// mannequin), or null when the row is locomotion, invalid, or has no clip on that rig.
	UAnimSequenceBase* GetActivityClipFor(const USkeleton* Skeleton) const;

	// Mood from gameplay (neutral, happy, sad, angry, tired, tense, flirty, grief) and 0..1 intensity.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Animation")
	void SetMood(FName InMood, float InIntensity);

	// The other person in a paired or group row (picks the height band). Null clears it.
	// Call it on both people: the one who starts the row as Initiator (side a), the
	// other as Partner (side b), which plays the initiator's row with the __b clip.
	// Bound automatically to AIHCharacter::OnInteractionPartnerChanged, so verbs the
	// town director runs on a target need no extra call.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Animation")
	void SetPartner(AIHCharacter* InPartner, EIHAnimRole InRole = EIHAnimRole::Initiator);

	// NPC-15/ANM-13: a prop this person carries ("umbrella", or None to put it away). The
	// ANM-10 body shows a simple umbrella in the right hand and raises that arm over any
	// walk, idle or activity. NPC-15 (pending) will call it from UIHNpcLife::GetPropOf.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Animation")
	void SetHeldProp(FName InProp);

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Animation")
	FName GetHeldProp() const { return HeldProp; }

	// Elders with a cane walk and stand with it. Defaults to the look's posture (>= 0.7).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Animation")
	void SetCaneOverride(bool bUseOverride, bool bHasCane);

	// ANM-05 age motion (Characters studio, ihc::Motion, plus the look's Posture). Stored in
	// GetAnimState(); drives DesiredSpeedCmS through ihanim::desiredGait.
	// ANM-12: without a caller the router fills it itself from the person's age and body
	// mass (UIHCharacterLooks::AgeMotionFor); the first call here takes over for good.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Animation")
	void SetAgeMotionFull(const FIHAgeMotion& Motion);

	// ANM-03 short form, kept for old callers: forwards to SetAgeMotionFull with the other
	// fields at adult defaults. WalkSpeedScale is kept >= 0.1 here (never crawls).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Animation")
	void SetAgeMotion(float WalkSpeedScale, float Stoop, float ArmSwing);

	// Walk speed (cm/s) asked of this person before the gait cap; <0 = read the
	// character movement's MaxWalkSpeed. UIHLocomotionComponent sets it while it caps movement.
	void SetRequestedSpeedCmS(float InSpeed) { RequestedSpeedCmS = InSpeed; }
	void SetMotionMatchingActive(bool bActive) { bMotionMatchingActive = bActive; State.bMotionMatching = bActive; }

	// Re-resolve now (otherwise it runs at the crowd tier's rate).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Animation")
	void Refresh();

	// The cutaway plan for this person's death. Every plan opens on a cut that hides
	// the body; children get the cut alone. bShowSupportCard is set for a chosen end.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Animation")
	FIHAnimDeathPlan MakeDeathPlan(EIHDeathKind Kind, bool bInBed) const;

	// Distance (cm) the player camera is treated as from this person; <0 = measure it.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Animation")
	float DistanceOverrideCm = -1.f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void Resolve();
	// Stores Motion and its body values (no Resolve).
	void ApplyAgeMotion(const FIHAgeMotion& Motion);
	// ANM-12: age motion from the person's age (or ih.anim.age.override) unless a caller set it.
	void UpdateAutoAgeMotion(const AIHCharacter& Owner);
	// AIHCharacter::OnInteractionPartnerChanged (two-person verbs, Slice): initiator plays side a,
	// the other person side b; null clears the pair.
	UFUNCTION() void HandleInteractionPartner(AIHCharacter* InPartner, bool bInitiator);
	float CameraDistanceCm() const;
	UIHAnimCatalogSubsystem* Catalog() const;

	UPROPERTY(Transient) FIHAnimState State;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> CurrentClip;
	UPROPERTY(Transient) TWeakObjectPtr<AIHCharacter> Partner;
	EIHAnimRole PartnerRole = EIHAnimRole::Initiator;
	FName HeldProp;
	FName Mood = TEXT("neutral");
	float MoodIntensity = 0.5f;
	bool bCaneOverride = false;
	bool bCaneValue = false;
	float SinceResolve = 0.f; // carries the remainder so 60/30 Hz tiers keep their rate
	bool bWarnedRefused = false;
	FIHAgeMotion AgeMotion;
	// SetAgeMotionFull's clamped body values (StrideScale .. PlayRateScale only), copied each Resolve.
	FIHAnimState AgeBody;
	// True once age motion is filled (by a caller or, since ANM-12, automatically): the look's posture feeds Stoop.
	bool bAgeMotionSet = false;
	// True once a caller used SetAgeMotion/SetAgeMotionFull: the automatic fill stops.
	bool bAgeMotionExternal = false;
	float AutoAgeYears = -1000.f;
	float AutoBodyMass = -1.f;
	float RequestedSpeedCmS = -1.f;
	bool bMotionMatchingActive = false;
};
