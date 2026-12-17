// Puts the simulation on the street: lays out lots, spawns a building actor per
// sim building and a character per person who is out and about, runs the daily
// routine (one visual day per sim week), walks the player's character to the
// things the player clicks, and plays the time-skip on the buildings.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IHTypes.h"
#include "IHWhereabouts.h"
#include "IHTownDirector.generated.h"

class AIHBuildingActor;
class AIHCharacter;
class UIHSimSubsystem;
class UIHBuildingKit;
class UIHCharacterKit;
class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;
class UInstancedStaticMeshComponent;
class UPointLightComponent;

UCLASS()
class ITSHISTORY_API AIHTownDirector : public AActor
{
	GENERATED_BODY()

public:
	AIHTownDirector();

	static AIHTownDirector* Get(const UObject* WorldContext);

	AIHCharacter* GetPlayerCharacter() const { return PlayerCharacter; }
	AIHCharacter* FindCharacter(int32 PersonId) const;
	AIHBuildingActor* FindBuilding(int32 BuildingId) const;

	// Click on the ground: walk there (cancels a pending verb).
	void MovePlayerTo(const FVector& Location);

	// Walk to the verb's target, then do it.
	void RequestVerb(const FIHVerbOption& Verb);

	// Where the camera should frame the whole street.
	FVector GetTownCentre() const { return TownCentre; }
	float GetTownExtent() const { return TownExtent; }

	// The whole-town camera: Town's district camera for Wren Street's district when the
	// layout has one (true), else a framing of the placed lots (false).
	bool GetOverviewView(FVector& OutFocus, float& OutPitch, float& OutDistance) const;

	// Shots and debug: freeze the visual hour (negative releases).
	void SetHourOverride(float Hour);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION() void HandleStepped();
	UFUNCTION() void HandlePhaseChanged(EIHPhase NewPhase, EIHPhase OldPhase);
	UFUNCTION() void HandleTimeSkip(const FIHTimeSkipView& Skip);
	UFUNCTION() void HandleVerbDone(const FIHVerbOption& Verb, const FIHVerbResult& Result);
	UFUNCTION() void HandleFocusChanged(const FIHFocus& Focus);

	void BuildGround();
	template <typename FAddFn, typename FTreeFn>
	void BuildLayoutRoads(const class UIHTownLayout& Layout, FAddFn& Add, FTreeFn& AddTree, const FLinearColor& Asphalt, const FLinearColor& Kerb, const FLinearColor& Paint);
	// Streams the Town studio's valley Landscape (TWN-05) if it exists; true when it does.
	bool StreamTerrain();
	FTransform LotTransform(int32 BuildingId, const FString& Address, EIHBuildingKind Kind, const FVector2D& Footprint);
	void SyncBuildings(bool bForce);
	AIHBuildingActor* SpawnBuilding(const FIHBuildingView& View);
	void UpdatePeople(float DeltaSeconds);
	AIHCharacter* SpawnPerson(const FIHPersonView& View, const FVector& At);
	void DespawnPerson(int32 PersonId);
	void SyncPlayer();
	void ClearPeople();
	void UpdateLamps();
	void UpdatePendingVerb();
	FVector DoorOf(int32 BuildingId) const;
	FVector StreetPointNear(const FVector& Location, float Jitter, uint32 Seed) const;
	float CurrentHour() const;

	UPROPERTY(Transient) TObjectPtr<UIHSimSubsystem> Sim;
	UPROPERTY(Transient) TObjectPtr<UIHBuildingKit> BuildingKit;
	UPROPERTY(Transient) TObjectPtr<UIHCharacterKit> CharacterKit;
	UPROPERTY(Transient) TMap<int32, TObjectPtr<AIHBuildingActor>> Buildings;
	UPROPERTY(Transient) TMap<int32, TObjectPtr<AIHCharacter>> People;
	UPROPERTY(Transient) TObjectPtr<AIHCharacter> PlayerCharacter;

	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<USceneComponent> Root;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CylinderMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> SphereMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> BaseMaterial;
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> Lamps;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> LampGlobes;
	TArray<int32> LampGlobeIndex;      // per Lamps entry: its globe (= Lighting LampId)
	TArray<int32> LampIds;             // 0..LampGlobes.Num()-1, for EvaluateStreetLamps

	// Lots: assigned once per building id, so a house never moves between lives.
	struct FRowCursor { float North = 0.f; float South = 0.f; };
	TArray<FRowCursor> Rows;
	TMap<int32, FTransform> Lots;
	FVector TownCentre = FVector::ZeroVector;
	float TownExtent = 8000.f;
	// The director whose lambdas sit in FIHWhereaboutsHooks (EndPlay clears only its own).
	static const AIHTownDirector* HooksOwner;
	// Overview frames the lots within this distance (cm) of Wren Street's centre.
	UPROPERTY(EditAnywhere, Category = "ItsHistory") float NeighbourhoodRadius = 12000.f;
	// Multiplies Town's district camera distance (their framing assumes a wider lens than our 40 degrees).
	UPROPERTY(EditAnywhere, Category = "ItsHistory") float OverviewLensScale = 2.4f;

	// Per person: what they're doing outdoors now.
	struct FAgenda
	{
		int32 Day = -1;       // sim day the agenda is for
		float LeaveHome = 8.f;
		float LeaveWork = 16.5f;
		float EveningOut = -1.f; // hour they step out in the evening, or -1
		float EveningBack = -1.f;
		int32 EveningPlace = -1; // building they visit
	};
	TMap<int32, FAgenda> Agendas;
	TMap<int32, float> EngagedUntil; // people stopped by the player, by world time
	TSet<int32> ReactedTo; // NPCs that already reacted to the player on this approach
	TMap<int32, float> WalkSpeedMul; // from the whereabouts provider
	TMap<int32, FIHWhereabouts> Whereabouts; // this update's answers from the provider
	// Walk-in grace: the plan clock can send someone indoors while their actor is still on the pavement.
	// Keep walking them to the door they were heading for, for at most WalkInGraceSeconds of real time.
	struct FGoingIn { FVector Door = FVector::ZeroVector; float Until = 0.f; };
	TMap<int32, FVector> IndoorDoor; // last indoor goal (door) of each on-screen walker
	TMap<int32, FGoingIn> GoingIn;   // walkers whose plan already has them inside
	UPROPERTY(EditAnywhere, Category = "ItsHistory") float WalkInGraceSeconds = 4.f;
	FVector PlaceSpot(int32 Place, int32 Home, const FIHWhereabouts& W, uint32 Seed) const;
	void UpdateReactions();

	// The verb the player's character is walking toward.
	bool bHasPendingVerb = false;
	FIHVerbOption PendingVerb;
	FVector PendingVerbSpot = FVector::ZeroVector;
	// The pair in the last two-person verb (AIHCharacter::SetInteractionPartner), cleared at this world time.
	TWeakObjectPtr<AIHCharacter> PairA, PairB;
	float PairClearAt = -1.f;
	void ClearInteractionPair();

	// Time-skip animation.
	bool bAnimatingSkip = false;
	bool bSkipStagesApplied = false;
	FIHTimeSkipView Skip;
	TMap<int32, float> WearAfter;

	float BuildingRefreshTimer = 0.f;
	float PeopleTimer = 0.f;
	int32 MaxVisiblePeople = 70;
	float HourOverride = -1.f;
	int32 HoverPerson = -1;
};
