// It's History, a game by Apoth/TP. NPC life studio.
// Plans every townsperson's played day with Libs/NPC and answers the town
// director's hooks (FIHWhereaboutsHooks, IHWhereabouts.h): where each person is
// and what they're doing right now, and how they react when the player's
// character comes near. The director keeps spawning, walking and the 70-person
// cap; when this has no answer (no plan yet, a baby born today, the time-skip)
// the director's own simple agenda runs.
//
// One plan per played day (FIHDate::DayIndex), made from the sim's world when
// the day starts: people, households, ties, grief, and the funerals, weddings
// and births of the season just lived. Positions come from the director's lots
// (FIHWhereaboutsHooks::DoorOf) with Data/Town as the fallback.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "IHTypes.h"
#include "IHWhereabouts.h"
#include "IHNpcLife.generated.h"

class UIHSimSubsystem;
struct FIHNpcState;

ITSHISTORYNPC_API DECLARE_LOG_CATEGORY_EXTERN(LogItsHistoryNPC, Log, All);

UCLASS()
class ITSHISTORYNPC_API UIHNpcLife : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// The provider behind FIHWhereaboutsHooks::Provider. False = no plan for this person.
	bool GetWhereabouts(const FIHPersonView& Person, const FIHDate& Date, float Hour, FIHWhereabouts& Out);

	// The provider behind FIHWhereaboutsHooks::ReactionProvider. False = no reaction.
	bool GetReaction(const FIHPersonView& Npc, float DistanceToPlayerCm, FIHReaction& Out);

	// What a person is doing now, for debug overlays ("Funeral at Cemetery, Grieving").
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|NPC")
	FString DescribePerson(int32 PersonId);

	// Today's plan exists (false before the first played day and during the time-skip).
	UFUNCTION(BlueprintPure, Category = "ItsHistory|NPC")
	bool HasPlan() const { return PlannedDay >= 0; }

	// Drop the plan and reload Data/NPC and Data/Town (console: ih.npc.reload).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|NPC")
	void Reload();

private:
	bool EnsurePlan(const FIHDate& Date);
	void LoadData();
	float CurrentHour() const;

	UPROPERTY(Transient) TObjectPtr<UIHSimSubsystem> Sim;
	TSharedPtr<FIHNpcState> State;
	int32 PlannedDay = -1;
	int32 PlannedRun = -1;
	float LastHour = -1.f; // last hour the director asked about
	// The instance whose lambdas sit in FIHWhereaboutsHooks (Deinitialize clears only its own).
	static const UIHNpcLife* HooksOwner;
};
