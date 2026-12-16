// Data assets the studios fill in. Each is referenced from Project Settings >
// Game > It's History (UIHSettings). Leave one unset and the placeholder is used.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "UObject/SoftObjectPtr.h"
#include "IHTypes.h"
#include "IHDataAssets.generated.h"

class AIHBuildingActor;
class AIHCharacter;
class USoundBase;
class UTexture;

// --- World art -------------------------------------------------------------

UCLASS(BlueprintType)
class ITSHISTORYSIM_API UIHBuildingKit : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// Actor class per building kind. Must derive from AIHBuildingActor.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Buildings")
	TMap<EIHBuildingKind, TSoftClassPtr<AIHBuildingActor>> Classes;

	// Optional house variants; a house picks one by its AppearanceSeed, and
	// keeps it until its lot is rebuilt (Generation changes).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Buildings")
	TArray<TSoftClassPtr<AIHBuildingActor>> HouseVariants;

	// Optional workplace classes by the sim's workplace name ("Tavern", "Clinic", ...).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Buildings")
	TMap<FString, TSoftClassPtr<AIHBuildingActor>> WorkplacesByName;

	TSoftClassPtr<AIHBuildingActor> PickClass(const FIHBuildingView& View) const;
};

// --- Characters ------------------------------------------------------------

UCLASS(BlueprintType)
class ITSHISTORYSIM_API UIHCharacterKit : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// Character class per life stage. Must derive from AIHCharacter. A person
	// is respawned with the new class when their stage changes.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Characters")
	TMap<EIHLifeStage, TSoftClassPtr<AIHCharacter>> Classes;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Characters")
	float WalkSpeed = 180.f;
};

// --- Lighting and grade ----------------------------------------------------

USTRUCT(BlueprintType)
struct ITSHISTORYSIM_API FIHGrade
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade") float Saturation = 1.08f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade") float Contrast = 1.04f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade") FLinearColor Tint = FLinearColor::White;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade") float WhiteTemp = 6500.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade") float Vignette = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade") float FilmGrain = 0.05f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade") float Bloom = 0.6f;
	// Optional colour LUT (per-era film stock).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade") TSoftObjectPtr<UTexture> Lut;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade") float LutIntensity = 1.f;

	static FIHGrade Lerp(const FIHGrade& A, const FIHGrade& B, float Alpha);
};

USTRUCT(BlueprintType)
struct ITSHISTORYSIM_API FIHEraKey
{
	GENERATED_BODY()

	// Sim year at which this grade is fully in effect; grades blend between keys.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade") int32 Year = 1900;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade") FIHGrade Grade;
};

/** A life's grade, picked at rebirth by how many years passed since the last life (world art: grades.json "gap_years"). */
USTRUCT(BlueprintType)
struct ITSHISTORYSIM_API FIHGapGrade
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade") FName Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade") int32 MinGapYears = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade") int32 MaxGapYears = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade") FIHGrade Grade;
};

UCLASS(BlueprintType)
class ITSHISTORYSIM_API UIHEraLook : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UIHEraLook();

	// The grade by sim year. Empty = the built-in warm "model town" grade.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade")
	TArray<FIHEraKey> EraKeys;

	// Blended in while the years pass between lives.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade")
	FIHGrade TimeSkipGrade;

	// Blended in during the death beat.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade")
	FIHGrade DyingGrade;

	// Sun at noon (lux) and the sky light at noon / midnight.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light") float SunLux = 9.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light") float SkyIntensityDay = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light") float SkyIntensityNight = 0.25f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light") FLinearColor MoonColor = FLinearColor(0.55f, 0.65f, 1.f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light") float MoonLux = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light") float FogDensity = 0.012f;
	// Tilt-shift: lower = stronger miniature blur.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera") float TiltShiftFStop = 1.2f;

	// Per-life grades (the era is one blended look, no calendar): when set, these replace EraKeys.
	// The first life uses FirstLifeGrade; later lives the band containing the gap in years.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade")
	TArray<FIHGapGrade> GapGrades;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade")
	FIHGrade FirstLifeGrade;

	// A run-down town (upkeep 0) pulls saturation down by this much; a kept town (upkeep 1) not at all.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grade", meta = (ClampMin = "0", ClampMax = "1"))
	float UpkeepDesaturation = 0.25f;

	FIHGrade GradeForYear(int32 Year) const;

	/** The grade for a life: GapGrades by GapYears (LifeNumber 1 = FirstLifeGrade), else GradeForYear(Year). */
	FIHGrade GradeForLife(int32 LifeNumber, int32 GapYears, int32 Year) const;
};

// --- Audio -----------------------------------------------------------------

UCLASS(BlueprintType)
class ITSHISTORYSIM_API UIHAudioSet : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// One-shots by event name. Names the slice fires (see Docs/INTEGRATION.md):
	// Fact.<Kind> (Fact.Birth, Fact.Wedding, ...), Verb.<Verb> (Verb.Befriend, ...),
	// Verb.Failed, Phase.<Phase> (Phase.Dying, Phase.TimeSkip, Phase.Reborn, Phase.Ended),
	// Achievement, UI.Click, UI.Focus, Speed.<Speed>.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TMap<FName, TSoftObjectPtr<USoundBase>> Events;

	// Music bed per life stage of the player's character, cross-faded.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TMap<EIHLifeStage, TSoftObjectPtr<USoundBase>> StageMusic;

	// Music for the time-skip.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TSoftObjectPtr<USoundBase> TimeSkipMusic;

	// Street ambience by time of day (Day, Night).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TSoftObjectPtr<USoundBase> AmbienceDay;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TSoftObjectPtr<USoundBase> AmbienceNight;
};
