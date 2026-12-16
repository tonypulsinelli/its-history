// It's History, a game by Apoth/TP.
// Where townspeople are during the day: a hook the NPC life studio's module
// (ItsHistoryNPC) fills, so it plans every person's day without depending on the
// game module. The town director (Slice) asks the provider once per person per
// update and falls back to its own simple agenda when no provider is set or the
// provider returns false. See Docs/INTEGRATION.md, "People in the street".
#pragma once

#include "CoreMinimal.h"
#include "IHTypes.h"
#include "IHWhereabouts.generated.h"

USTRUCT(BlueprintType)
struct ITSHISTORYSIM_API FIHWhereabouts
{
	GENERATED_BODY()

	// Landmark ids (church, park, tavern: level actors, not sim buildings) start here.
	static constexpr int32 LandmarkIdBase = 100000;

	// False: indoors / not in the street right now (the director despawns them).
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") bool bOutdoors = false;
	// Where they are or are heading: a sim building id, INDEX_NONE for the street
	// near home, or LandmarkIdBase + n for a landmark (then LandmarkLocation is used).
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") int32 Place = INDEX_NONE;
	// Walking from FromPlace (same encoding) to Place. When false they stand at Place.
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") bool bTravelling = false;
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") int32 FromPlace = INDEX_NONE;
	// True when they go inside Place on arrival (the director despawns them at the door).
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") bool bEntersPlace = false;
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") float WalkSpeedMul = 1.f;
	// A gathering (funeral, wedding, chat): slot i of n stands on a ring around the spot.
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") int32 GatheringSlot = 0;
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") int32 GatheringSize = 0;
	// Which circle they belong to (-1 = none); everyone with the same id shares the ring.
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") int32 GatheringId = -1;
	// Characters studio animation id for what they're doing (idle, mourn, chat...).
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") FName AnimId;
	// Face pose id (grief, smitten, uncanny...).
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") FName FaceAnimId;
	// 0..1 along the walk FromPlace -> Place, so someone spawned mid-walk appears at the right spot.
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") float TravelAlpha = 0.f;
	// Only for landmark places: world location of the landmark's spot.
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") FVector LandmarkLocation = FVector::ZeroVector;
	// Where a walk starts when FromPlace is a landmark (LandmarkIdBase + n).
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") FVector FromLandmarkLocation = FVector::ZeroVector;
	// Higher = kept when more people want to be outside than the director shows.
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") int32 Priority = 0;
};

// How an NPC reacts when the player comes near.
USTRUCT(BlueprintType)
struct ITSHISTORYSIM_API FIHReaction
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") FName AnimId;
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") FName FaceAnimId;
	// Seconds they turn their head to look at the player (0 = don't look).
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") float LookSeconds = 0.f;
	// Walk up to the player.
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") bool bApproach = false;
	// Step away to keep at least this distance (0 = no).
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") float KeepAwayCm = 0.f;
};

struct ITSHISTORYSIM_API FIHWhereaboutsHooks
{
	// Set by ItsHistoryNPC at startup (clear it at shutdown). Hour is 0..24 local time.
	using FProvider = TFunction<bool(const FIHPersonView& Person, const FIHDate& Date, float Hour, FIHWhereabouts& Out)>;
	static FProvider Provider;

	// Called when the player comes within ReactionRadiusCm of a visible NPC (once per
	// approach). False = no reaction.
	using FReactionProvider = TFunction<bool(const FIHPersonView& Npc, float DistanceToPlayerCm, FIHReaction& Out)>;
	static FReactionProvider ReactionProvider;
	static constexpr float ReactionRadiusCm = 600.f;

	// Set by the town director while it runs: where a building's front door is and
	// its lot transform (false if the building isn't placed). For planners that need
	// distances between places.
	using FDoorOf = TFunction<bool(int32 BuildingId, FVector& OutDoor)>;
	static FDoorOf DoorOf;
	using FLotOf = TFunction<bool(int32 BuildingId, FTransform& OutLot)>;
	static FLotOf LotOf;

	// Set by ItsHistoryNPC when Data/Town/roads.json loaded: a walk on the real
	// streets (pavement, corners, crossings; never through a house) from From to To,
	// starting and ending exactly there; and a pavement spot near a point, moved
	// ShiftCm along the street. False = use the director's own.
	using FRouteProvider = TFunction<bool(const FVector& From, const FVector& To, TArray<FVector>& Out)>;
	static FRouteProvider RouteProvider;
	using FPavementNear = TFunction<bool(const FVector& Near, float ShiftCm, FVector& Out)>;
	static FPavementNear PavementNear;
};
