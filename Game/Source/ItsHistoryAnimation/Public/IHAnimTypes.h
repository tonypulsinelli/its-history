// Blueprint-facing animation types. It's History, a game by Apoth/TP.
// Mirrors Libs/Animation (ihanim) enums so anim blueprints can read them.
#pragma once

#include "CoreMinimal.h"
#include "IHAnimTypes.generated.h"

class UAnimSequenceBase;

UENUM(BlueprintType)
enum class EIHAnimStage : uint8 { Baby, Toddler, Child, Teen, YoungAdult, Adult, Elder };

UENUM(BlueprintType)
enum class EIHAnimLayer : uint8 { FullBody, UpperBody, Additive, Face };

UENUM(BlueprintType)
enum class EIHAnimSync : uint8 { Solo, Paired, Group };

// Side of a paired/group row: Initiator plays AS_IH_<row>, Partner plays AS_IH_<row>__b.
UENUM(BlueprintType)
enum class EIHAnimRole : uint8 { Initiator, Partner };

UENUM(BlueprintType)
enum class EIHAnimGait : uint8 { Crawl, Toddle, Walk, Jog, Run };

UENUM(BlueprintType)
enum class EIHAnimHeightBand : uint8 { Same, AdultChild, AdultToddler, AdultElder };

// Crowd tier (ANIMATION.md section 10): how much animation a person gets.
UENUM(BlueprintType)
enum class EIHAnimTier : uint8 { Hero, Near, Mid, Far, OffLot };

// Death cutaway grammar (ANIMATION.md section 12.2).
UENUM(BlueprintType)
enum class EIHAnimCut : uint8 { None, Fade, DoorCloseFade, SkyCut, DriftAway, DoorsHold, SoulLift };

// What the anim blueprint plays this frame.
USTRUCT(BlueprintType)
struct ITSHISTORYANIMATION_API FIHAnimState
{
	GENERATED_BODY()

	// false: nothing fits (or a content rule refused the only fit); hold the stage idle.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") bool bValid = false;
	// Row id in Data/Characters/animations.csv.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") FName RowId;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") EIHAnimStage Stage = EIHAnimStage::Adult;
	// Stage whose clip variant plays (differs from Stage on a coverage gap).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") EIHAnimStage ClipStage = EIHAnimStage::Adult;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") bool bExactStage = true;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") EIHAnimLayer Layer = EIHAnimLayer::FullBody;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") EIHAnimSync Sync = EIHAnimSync::Solo;
	// Partner only on a paired/group row this person joins as the second side (role b clip).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") EIHAnimRole Role = EIHAnimRole::Initiator;
	// Locomotion: true when the row came from speed (no activity set).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") bool bLocomotion = true;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") bool bIdle = true;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") EIHAnimGait Gait = EIHAnimGait::Walk;
	// For tiers without Motion Matching: playback rate that keeps feet planted.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") float PlayRate = 1.f;
	// Motion Matching mood tag (neutral, happy, sad, angry, tired, tense).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") FName MoodTag;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") FName BodyAdditiveRow;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") float BodyAdditiveWeight = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") FName FaceRow;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") EIHAnimHeightBand HeightBand = EIHAnimHeightBand::Same;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") bool bExactBand = true;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") EIHAnimTier Tier = EIHAnimTier::Near;
	// Seconds after which the sim should give up waiting for Anim.Complete.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") float TimeoutSeconds = 0.f;
};

USTRUCT(BlueprintType)
struct ITSHISTORYANIMATION_API FIHAnimDeathStep
{
	GENERATED_BODY()

	// Row to play ("None" when the step is only a cut).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") FName RowId;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") EIHAnimCut Cut = EIHAnimCut::None;
	// Hide the body during this step's fade (always true before the ghost rises).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") bool bHideBody = true;
	// The clip for RowId at this person's stage, if one has been imported yet.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") TObjectPtr<UAnimSequenceBase> Clip = nullptr;
};

USTRUCT(BlueprintType)
struct ITSHISTORYANIMATION_API FIHAnimDeathPlan
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") TArray<FIHAnimDeathStep> Steps;
	// A player-chosen end: the UI shows the support-resources card.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Animation") bool bShowSupportCard = false;
};
