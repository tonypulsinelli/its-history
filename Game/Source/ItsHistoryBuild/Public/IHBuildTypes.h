// Build and buy mode views for Blueprint and UI (It's History, a game by Apoth/TP).
// Mirrors Libs/Build (ihb::) one to one; UIHBuildSubsystem fills these.
#pragma once
#include "CoreMinimal.h"
#include "IHBuildTypes.generated.h"

// ihb::Category
UENUM(BlueprintType)
enum class EIHBuildCategory : uint8
{
	Room, UpperRoom, Basement, Wall, Door, Window, Stairs, Roof, Porch, Pool, Paving, Fence, Garden, Tree, Furniture, Surface
};

// ihb::Side: N is toward the back of the lot, S toward the street.
UENUM(BlueprintType)
enum class EIHBuildSide : uint8 { N, E, S, W, None };

// One place, demolish or move action. Cells are 3 m; furniture X/Y are 50 cm units
// (cell * 6 + offset). Floor -1 is the basement.
USTRUCT(BlueprintType)
struct ITSHISTORYBUILD_API FIHBuildAction
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Build") FString Piece;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Build") int32 X = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Build") int32 Y = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Build") int32 Floor = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Build") EIHBuildSide Side = EIHBuildSide::None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Build") int32 Rotation = 0; // quarter turns
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Build") FString Mark;    // signature pieces
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Build") bool bDemolish = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Build") int32 PieceUid = 0; // demolish, move
	// Move PieceUid to X/Y/Floor/Rotation (furniture and garden beds; free and
	// instant; keeps who built it). Piece names the moved piece, for the ghost.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Build") bool bMove = false;
};

// ihb::Verdict. Cost, days and permit are filled even when refused.
USTRUCT(BlueprintType)
struct ITSHISTORYBUILD_API FIHBuildVerdict
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") bool bOk = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") FName Refusal;      // ihb::refusalName, "Ok" when allowed
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") FString Reason;     // plain-English fallback; UI owns real copy
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") float Cost = 0.f;   // negative = refund
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") int32 BuildDays = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") bool bNeedsPermit = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") int32 PermitFee = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") int32 PermitDays = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") bool bPermitPending = false; // filed, not yet granted
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") int32 Blocker = 0;      // piece in the way
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") int32 PlacedUid = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") TArray<int32> AlsoRemoved;
};

// One catalog entry and whether the player could use it at all right now.
USTRUCT(BlueprintType)
struct ITSHISTORYBUILD_API FIHBuildCatalogItem
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") FString Id;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") FString Label;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") EIHBuildCategory Category = EIHBuildCategory::Furniture;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") int32 Cost = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") int32 BuildDays = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") bool bPermit = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") bool bSignature = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") bool bOutdoor = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") FIntPoint Size = FIntPoint(1, 1); // cells, or 50 cm units for furniture
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") FString KitModule;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") bool bAvailable = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") FName Refusal;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") FString Reason;
};

// One piece on a lot, for drawing and for the UI.
USTRUCT(BlueprintType)
struct ITSHISTORYBUILD_API FIHBuildPieceView
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") int32 Uid = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") FString Piece;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") EIHBuildCategory Category = EIHBuildCategory::Room;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") int32 X = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") int32 Y = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") int32 Floor = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") EIHBuildSide Side = EIHBuildSide::None;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") int32 Rotation = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") FIntPoint Size = FIntPoint(1, 1);
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") float Wear = 0.f;        // 0 new .. 1 ruin, the "Wear" material parameter
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") FName WearStage;          // Data/World/wear_stages.json id
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") bool bUnderConstruction = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") bool bRemnant = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") bool bBuiltByPlayer = false;   // this life
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") bool bBuiltByPastSelf = false; // an earlier life of the player's soul
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") FString Mark;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") FString KitModule;
};

// A trace of the player's past-life work on a lot (ihb::Echo). Echo amber in UI.
USTRUCT(BlueprintType)
struct ITSHISTORYBUILD_API FIHBuildEcho
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") int32 Uid = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") FString Piece;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") FString Label;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") int32 Strength = 0; // 0..100
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") bool bMissing = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") bool bRestoredByOther = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Build") FString Mark;
};

// The build cursor changed: the action under the mouse or its verdict. An
// action with an empty Piece and bDemolish false means nothing is under the
// cursor (no tool, off the lot, or nothing to demolish there): clear the tag.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FIHOnBuildCursorChanged, const FIHBuildAction&, Action, const FIHBuildVerdict&, Verdict);
