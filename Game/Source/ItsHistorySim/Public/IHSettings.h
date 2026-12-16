// Project Settings > Game > It's History. The plug-in points for every studio:
// set your data asset here and the slice picks it up, no code changes.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "IHTypes.h"
#include "IHSettings.generated.h"

class UIHBuildingKit;
class UIHCharacterKit;
class UIHEraLook;
class UIHAudioSet;
class AIHAtmosphere;

UCLASS(config = Game, defaultconfig, meta = (DisplayName = "It's History"))
class ITSHISTORYSIM_API UIHSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UIHSettings();
	virtual FName GetCategoryName() const override { return TEXT("Game"); }
	static const UIHSettings* Get() { return GetDefault<UIHSettings>(); }

	// --- run -------------------------------------------------------------
	// World seed. 0 = a new random seed each run. -ihseed=N on the command line wins.
	UPROPERTY(config, EditAnywhere, Category = "Run")
	int32 Seed = 0;

	UPROPERTY(config, EditAnywhere, Category = "Run")
	EIHLifePreset LifePreset = EIHLifePreset::Standard;

	// Real seconds per sim week at Normal speed, per preset (Short, Standard, Long).
	// A 75-year life is ~3,900 weeks: 11 s = ~12 h, 16.6 s = ~18 h, 22 s = ~24 h.
	UPROPERTY(config, EditAnywhere, Category = "Run")
	TArray<float> SecondsPerWeek;

	// Multipliers for Normal, Fast, Faster, Ultra.
	UPROPERTY(config, EditAnywhere, Category = "Run")
	TArray<float> SpeedMultipliers;

	// Infancy plays at this speed automatically (a baby can't act). Paused still pauses.
	UPROPERTY(config, EditAnywhere, Category = "Run")
	EIHSpeed InfancySpeed = EIHSpeed::Faster;

	// Sim weeks per visual day/night cycle. A life is ~4,000 weeks and plays for
	// hours, so a day per week would flash by; 13 weeks (a season) gives a
	// ~3.6-minute day at Normal speed on the Standard preset.
	UPROPERTY(config, EditAnywhere, Category = "Run")
	int32 VisualDayWeeks = 13;

	// Most sim weeks stepped in one frame (bounds hitches at high speed).
	UPROPERTY(config, EditAnywhere, Category = "Run")
	int32 MaxWeeksPerFrame = 6;

	// Optional sim tuning overrides (JSON, same keys as Config/defaults.json),
	// relative to the project's Content folder.
	UPROPERTY(config, EditAnywhere, Category = "Run")
	FString SimTuningJson = TEXT("ItsHistory/Core/Data/SimTuning.json");

	// --- camera ----------------------------------------------------------
	// Target look is photoreal (Tony, 2026-12-16). The miniature tilt-shift
	// look from the first visual direction is kept as an option.
	UPROPERTY(config, EditAnywhere, Category = "Camera")
	bool bMiniatureTiltShift = false;

	UPROPERTY(config, EditAnywhere, Category = "Camera")
	float CameraFieldOfView = 40.f;

	// Photoreal mode: a gentle cinematic depth of field focused on the camera target.
	UPROPERTY(config, EditAnywhere, Category = "Camera")
	float CinematicFStop = 4.f;

	// --- beats -----------------------------------------------------------
	UPROPERTY(config, EditAnywhere, Category = "Beats")
	float DyingSeconds = 5.f;

	// Minimum length of the time-skip sequence (the sim itself takes well under a second).
	UPROPERTY(config, EditAnywhere, Category = "Beats")
	float TimeSkipSeconds = 10.f;

	UPROPERTY(config, EditAnywhere, Category = "Beats")
	float RebornSeconds = 3.f;

	// --- names shown -----------------------------------------------------
	UPROPERTY(config, EditAnywhere, Category = "Names")
	FString TownName = TEXT("Marrow Falls");

	UPROPERTY(config, EditAnywhere, Category = "Names")
	FString StreetName = TEXT("Wren Street");

	// Must read exactly "Apoth/TP" (creator decision).
	UPROPERTY(config, VisibleAnywhere, Category = "Names")
	FString CreatorCredit = TEXT("A game by Apoth/TP");

	// --- studio plug-in points -------------------------------------------
	// World art: building actor class per kind (falls back to the placeholder kit).
	UPROPERTY(config, EditAnywhere, Category = "Studios")
	TSoftObjectPtr<UIHBuildingKit> BuildingKit;

	// Characters: character class per life stage.
	UPROPERTY(config, EditAnywhere, Category = "Studios")
	TSoftObjectPtr<UIHCharacterKit> CharacterKit;

	// Lighting and grade: time of day, era grade, time-skip and death grades.
	UPROPERTY(config, EditAnywhere, Category = "Studios")
	TSoftObjectPtr<UIHEraLook> EraLook;

	// Audio: sounds and music per named event.
	UPROPERTY(config, EditAnywhere, Category = "Studios")
	TSoftObjectPtr<UIHAudioSet> AudioSet;

	// World art may subclass the atmosphere actor (sky, sun, fog, grade).
	UPROPERTY(config, EditAnywhere, Category = "Studios")
	TSoftClassPtr<AIHAtmosphere> AtmosphereClass;

	float GetSecondsPerWeek() const;
	float GetSpeedMultiplier(EIHSpeed Speed) const;
};
