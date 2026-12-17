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
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "IHTypes.h"
#include "IHWhereabouts.h"
#include "IHNpcLife.generated.h"

class UIHSimSubsystem;
struct FIHNpcState;

// What a townsperson is saying right now. Narrative writes every line; NPC life
// picks it (Data/Narrative/interactions.json talk lines by band, gossip and
// memories of the dead through the sim's gossip bank).
USTRUCT(BlueprintType)
struct ITSHISTORYNPC_API FIHNpcSpeech
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") FString Line;
	// SmallTalk, Gossip, Remember, Greet, Condole, Congratulate.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") FName Topic;
	// Who they're talking to (the player's person id when it's a greeting).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") int32 ToPerson = INDEX_NONE;
	// World time the line started, and when it ends (0 = while their turn lasts).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") double StartedAt = 0.0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") double Until = 0.0;
	// Which conversation turn (gathering << 16 | turn) or greeting (< 0) this line belongs to.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") int64 Key = -1;
	int32 Gathering = INDEX_NONE; // a conversation turn's words are made when first needed
	int32 Turn = INDEX_NONE;
};

// One trip of today's plan and how it's made (Libs/NPC Journeys.h). For the
// Vehicles studio: a Drive journey is a car trip with this person at the wheel.
USTRUCT(BlueprintType)
struct ITSHISTORYNPC_API FIHNpcJourney
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") int32 PersonId = INDEX_NONE;
	// Place ids (building ids; landmarks 100000+; INDEX_NONE = the street near home).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") int32 From = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") int32 To = INDEX_NONE;
	// Place names: the sim's Building::name, which is the lots.json address.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") FString FromName;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") FString ToName;
	// Clock hours (0..24) the walk would start and end.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") float DepartHour = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") float ArriveHour = 0.f;
	// Drive: when the driver gets in (the car leaves). Later than DepartHour when they set off from outdoors.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") float BoardHour = 0.f;
	// Drive: where the car waits and pulls out from (building or landmark id, and its address).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") int32 CarAt = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") FString CarAtName;
	// Drive: when the car stops by the kerb near To and the driver gets out to walk the last
	// bit (they'll be outdoors there). Equal to ArriveHour when they drive right up and go in.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") float AlightHour = 0.f;
	// Walk, Bike or Drive.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") FName Mode;
	// What they do on arrival (Work, School, AtHome, Socialise...).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") FName Purpose;
};

// Someone out walking or cycling right now, on or off screen (Libs/NPC Walkers.h),
// for the Vehicles studio: cars yield to these. Drivers are in their cars, never here.
USTRUCT(BlueprintType)
struct ITSHISTORYNPC_API FIHNpcWalker
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") int32 PersonId = INDEX_NONE;
	// World position (cm) along the walk the director gives them (RouteProvider's route, TravelAlpha of the way).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") FVector Location = FVector::ZeroVector;
	// Unit vector the way they're going (flat, Z = 0).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") FVector Heading = FVector::ForwardVector;
	// Walk or Bike.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") FName Mode;
	// Off the pavement, crossing a carriageway (Data/Town/roads.json width).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") bool bOnRoad = false;
};

// One home's state now, for lit windows (Lighting's EvaluateHouseWindows(HouseId, bOccupied, bAsleep, ...)).
USTRUCT(BlueprintType)
struct ITSHISTORYNPC_API FIHNpcHouseState
{
	GENERATED_BODY()
	// Sim building id of the home (the same id as FIHWhereabouts.Place and Lighting's HouseId).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") int32 HouseId = INDEX_NONE;
	// Townsfolk in now (the player left out: OR in the player's own home yourself).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") int32 Occupants = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") bool bOccupied = false;
	// Everyone in is asleep (false when empty).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|NPC") bool bAsleep = false;
};

// A townsperson started saying something (for speech bubbles and voices).
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FIHOnNpcSpeech, int32, PersonId, const FIHNpcSpeech&, Speech);

// A new day's plan is ready (DayIndex, RunNumber): GetJourneys/GetWalkers now give that day.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FIHOnNpcDayPlanned, int32, DayIndex, int32, RunNumber);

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

	// The providers behind FIHWhereaboutsHooks::RouteProvider / PavementNear: walks on
	// the Town studio's streets (Data/Town/roads.json), never through a house. False =
	// no street graph loaded (the director keeps its own route).
	bool GetRoute(const FVector& From, const FVector& To, TArray<FVector>& Out) const;
	bool GetPavementNear(const FVector& Near, float ShiftCm, FVector& Out) const;

	// What a person is doing now, for debug overlays ("Funeral at Cemetery, Grieving").
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|NPC")
	FString DescribePerson(int32 PersonId);

	// Today's plan exists (false before the first played day and during the time-skip).
	UFUNCTION(BlueprintPure, Category = "ItsHistory|NPC")
	bool HasPlan() const { return PlannedDay >= 0; }

	// Drop the plan and reload Data/NPC and Data/Town (console: ih.npc.reload).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|NPC")
	void Reload();

	// What this person is saying now; false when they're quiet.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|NPC")
	bool GetSpeech(int32 PersonId, FIHNpcSpeech& Out);

	// Today's journeys (players and babies left out), by departure. Empty without a plan.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|NPC")
	void GetJourneys(TArray<FIHNpcJourney>& Out);

	// Everyone walking or cycling at Hour (clock 0..24) today, by person id, on or off
	// screen. Empty without a plan or in the small hours.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|NPC")
	void GetWalkers(float Hour, TArray<FIHNpcWalker>& Out);

	// Who is in building (or landmark) BuildingId right now by the plan (the director's clock), indoors or out,
	// actor spawned or not: sim person ids, sorted; infants included, the player left out.
	// Empty without a plan, during a time skip, or for INDEX_NONE.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|NPC")
	void GetPeopleAt(int32 BuildingId, TArray<int32>& Out);

	// The building (or landmark) PersonId is in right now by the plan, or INDEX_NONE while
	// they travel, for the player, or for anyone not in today's plan.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|NPC")
	int32 GetPlaceOf(int32 PersonId);

	// Every home's occupied/asleep state now by the plan (director's clock), sorted by
	// HouseId; empty homes included. For Lighting's lit windows. One pass over the town.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|NPC")
	void GetHouseStates(TArray<FIHNpcHouseState>& Out);

	// One home's state now (false if HouseId isn't a home in today's plan). Builds the whole
	// list each call: for many houses per tick call GetHouseStates once instead.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|NPC")
	bool GetHouseState(int32 HouseId, bool& bOccupied, bool& bAsleep);

	// What PersonId holds right now: "umbrella" outdoors in the rain, else None.
	// Characters/Animation attach the prop; the walk anim (FIHWhereabouts.AnimId) already
	// switches to a hurry when it pours and they have none.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|NPC")
	FName GetPropOf(int32 PersonId);

	// Fires when someone starts a line. UI binds speech bubbles here; Audio may voice it.
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|NPC")
	FIHOnNpcSpeech OnSpeech;

	// Fires when a day's plan is made (the first time anyone asks about that day). It
	// fires again for the same day after a time skip or ih.npc.reload (same DayIndex):
	// treat it as "refresh", not "a new day".
	// Vehicles can bind here, or simply call GetJourneys: it plans the day if needed.
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|NPC")
	FIHOnNpcDayPlanned OnDayPlanned;

private:
	bool EnsurePlan(const FIHDate& Date);
	void Say(int32 PersonId, FIHNpcSpeech& Speech);
	void MakeWords(FIHNpcSpeech& Speech);
	double WorldTime() const;
	bool DrawSpeech(float DeltaSeconds);
	FTSTicker::FDelegateHandle SpeechTicker;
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
