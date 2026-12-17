// Base class for every person on the street. The town director spawns one per
// visible sim person, calls ApplyPersonView when they change, and moves them
// with MoveTo. People have no AI controller: movement runs without one.
//
// Characters studio: subclass in Blueprint, turn off bUsePlaceholder, add your
// skeletal mesh and anim blueprint (drive it from GetVelocity()), and implement
// OnPersonViewChanged for age, outfit and appearance (use AppearanceSeed for
// stable variation). Register one class per life stage in a UIHCharacterKit.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "IHTypes.h"
#include "IHWhereabouts.h"
#include "IHCharacter.generated.h"

class UStaticMeshComponent;
class UMaterialInterface;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnArrived, AIHCharacter*, Character);
// The other person in a two-person verb changed (null = the verb ended). bInitiator: this one started it.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FIHOnInteractionPartner, AIHCharacter*, Partner, bool, bInitiator);

UCLASS(Blueprintable)
class ITSHISTORYSIM_API AIHCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AIHCharacter();

	void ApplyPersonView(const FIHPersonView& View);

	UFUNCTION(BlueprintPure, Category = "ItsHistory")
	const FIHPersonView& GetPersonView() const { return Person; }

	UFUNCTION(BlueprintPure, Category = "ItsHistory")
	int32 GetSimId() const { return Person.Id; }

	// Walks in a straight line on the ground plane (the slice street has no obstacles
	// on the walking lanes). Acceptance radius in cm.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory")
	void MoveTo(const FVector& Target, float AcceptRadius = 40.f);

	// Walks through each point in turn; OnArrived fires at the last.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory")
	void MoveAlong(const TArray<FVector>& Points, float AcceptRadius = 40.f);

	// The final destination of the current walk.
	UFUNCTION(BlueprintPure, Category = "ItsHistory")
	FVector GetMoveGoal() const { return Path.Num() > 0 ? Path.Last() : MoveTarget; }

	// Walk speed multiplier (the director speeds walkers up with the clock).
	void SetPace(float Multiplier);

	UFUNCTION(BlueprintCallable, Category = "ItsHistory")
	void StopMoving();

	UFUNCTION(BlueprintPure, Category = "ItsHistory")
	bool IsMoving() const { return bMoving; }

	UFUNCTION(BlueprintCallable, Category = "ItsHistory")
	void FaceTowards(const FVector& Point);

	// Inside a building: hidden and not clickable.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory")
	void SetIndoors(bool bInside);

	UFUNCTION(BlueprintPure, Category = "ItsHistory")
	bool IsIndoors() const { return bIndoors; }

	UFUNCTION(BlueprintCallable, Category = "ItsHistory")
	void SetHighlighted(bool bOn);

	// A short speech/emote beat (the director plays one when a verb lands).
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "ItsHistory")
	void PlayReaction(EIHVerb Verb, bool bSuccess);

	UFUNCTION(BlueprintImplementableEvent, Category = "ItsHistory")
	void OnPersonViewChanged(const FIHPersonView& View, bool bStageChanged);

	// What they're doing (NPC life's planner): animation and face ids from the
	// Characters studio's list. The anim BP reads these; NAME_None = default locomotion.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory")
	void SetActivity(FName InAnimId, FName InFaceAnimId);

	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FName ActivityAnim;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FName ActivityFace;

	// Two-person verbs (hug, flirt, befriend, proposal, ...): the town director sets the pair when the
	// verb starts and clears it (null) when it ends. Animation's router binds OnInteractionPartnerChanged
	// and calls SetPartner (initiator = side a, partner = side b). Broadcasts only on a change.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory")
	void SetInteractionPartner(AIHCharacter* InPartner, bool bInitiator);

	UFUNCTION(BlueprintPure, Category = "ItsHistory")
	AIHCharacter* GetInteractionPartner() const { return InteractionPartner.Get(); }

	UFUNCTION(BlueprintPure, Category = "ItsHistory")
	bool IsInteractionInitiator() const { return bInteractionInitiator; }

	UPROPERTY(BlueprintAssignable, Category = "ItsHistory")
	FIHOnInteractionPartner OnInteractionPartnerChanged;

	// The player came near and this NPC reacts (from FIHWhereaboutsHooks::ReactionProvider).
	// The default turns to look at the player for LookSeconds.
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "ItsHistory")
	void ReactToPlayer(const FIHReaction& Reaction, const FVector& PlayerLocation);

	UPROPERTY(BlueprintAssignable, Category = "ItsHistory")
	FIHOnArrived OnArrived;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ItsHistory")
	bool bUsePlaceholder = true;

	// Uniform scale per life stage (placeholder and the capsule), used when no look is resolved.
	static float StageScale(EIHLifeStage Stage);

	// The person's genetic look at their current age (body band, height, colours).
	// Filled by LookProvider; bValid is false when no provider is registered.
	UFUNCTION(BlueprintPure, Category = "ItsHistory")
	const FIHCharacterLook& GetLook() const { return Look; }

	// Set by the ItsHistoryCharacters module at startup: resolves a person's look
	// from their genes. ItsHistorySim can't depend on that module, so it calls in here.
	using FLookProvider = TFunction<bool(const AIHCharacter& Character, const FIHPersonView& View, FIHCharacterLook& Out)>;
	static FLookProvider LookProvider;

	// Placeholder figure height in cm at scale 1 (adult proportions).
	static constexpr float PlaceholderHeightCm = 172.f;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	void UpdatePlaceholderLook();
	void SetMeshColor(UStaticMeshComponent* Part, const FLinearColor& Color);

	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<UStaticMeshComponent> BodyMesh;
	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<UStaticMeshComponent> HeadMesh;
	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<UStaticMeshComponent> HairMesh;
	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<UStaticMeshComponent> Ring;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> BaseMaterial;

	FIHPersonView Person;
	FIHCharacterLook Look;
	TOptional<EIHBodyBand> AppliedBand; // unset while no genetic look is applied
	float AppliedScale = -1.f;
	bool bHasView = false;
	bool bStageApplied = false;
	FVector MoveTarget = FVector::ZeroVector;
	TArray<FVector> Path; // remaining points after MoveTarget
	float BaseWalkSpeed = 180.f;
	float Pace = 1.f;
	float AcceptRadius = 40.f;
	bool bMoving = false;
	bool bIndoors = false;
	bool bHighlighted = false;
	float ReactionTime = -1.f;
	bool bReactionGood = true;
private:
	void RescueIfUnderGround(float DeltaSeconds);
	float FallingFor = 0.f;
	TWeakObjectPtr<AIHCharacter> InteractionPartner;
	bool bInteractionInitiator = false;
};
