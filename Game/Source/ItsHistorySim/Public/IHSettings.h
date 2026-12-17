// Project Settings > Game > It's History. The plug-in points for every studio:
// set your data asset here and the slice picks it up, no code changes.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "UObject/SoftObjectPtr.h"
#include "IHTypes.h"
#include "IHSettings.generated.h"

class UIHBuildingKit;
class UIHCharacterKit;
class UIHEraLook;
class UMaterialParameterCollection;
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

	/** Preset a packaged (non-editor) game starts with when -ihpreset= is not given (first playable: Demo, one life in about 38 min). */
	UPROPERTY(config, EditAnywhere, Category = "Run")
	EIHLifePreset PackagedLifePreset = EIHLifePreset::Demo;

	// Multipliers for Normal, Fast, Faster, Ultra.
	UPROPERTY(config, EditAnywhere, Category = "Run")
	TArray<float> SpeedMultipliers;

	/** Autopilot when play starts. Off (Tony, 17 Dec): the player drives their own character; P or the
	 *  day screen turns it on. Editor sessions, unattended/automation runs, proof runs (-ihshots,
	 *  -ihsmoke, -ih*proof, -ihautobirth) and -ihautopilot keep Gameplay's default (on). */
	UPROPERTY(config, EditAnywhere, Category = "Run")
	bool bAutopilotAtStart = false;

	// Infancy plays at this speed automatically (a baby can't act). Paused still pauses.
	UPROPERTY(config, EditAnywhere, Category = "Run")
	EIHSpeed InfancySpeed = EIHSpeed::Faster;

	// Sim days per visual day/night cycle. The sim clock is daily and a life plays
	// for hours, so one sim day per visual day would flash by. Tony (17 Dec): one
	// played day = one year of life, 15-20 real minutes; Gameplay #313 (GPL-14) sets
	// clock.simDaysPerPlayedDay = 364 and paces Normal to 15 / 17.5 / 20 min.
	// Keep this equal to Gameplay's simDaysPerPlayedDay (the glue warns if not).
	UPROPERTY(config, EditAnywhere, Category = "Run")
	int32 VisualDaySimDays = 364;

	// Most sim days stepped in one frame (bounds hitches at high speed).
	UPROPERTY(config, EditAnywhere, Category = "Run")
	int32 MaxDaysPerFrame = 40;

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

	/** World art's material parameter collection; the atmosphere writes Night, Snow, Wet, Season, Upkeep, EchoActive each frame. */
	UPROPERTY(config, EditAnywhere, Category = "Studios")
	TSoftObjectPtr<UMaterialParameterCollection> WorldParameters = TSoftObjectPtr<UMaterialParameterCollection>(FSoftObjectPath(TEXT("/Game/ItsHistory/World/Materials/MPC_ITH_World.MPC_ITH_World")));

	// Audio: sounds and music per named event.
	UPROPERTY(config, EditAnywhere, Category = "Studios")
	TSoftObjectPtr<UIHAudioSet> AudioSet;

	// World art may subclass the atmosphere actor (sky, sun, fog, grade).
	UPROPERTY(config, EditAnywhere, Category = "Studios")
	TSoftClassPtr<AIHAtmosphere> AtmosphereClass;

	// The sim's preset name ("Brisk", "Standard", "Unhurried").
	FString GetPresetName() const;
	static FString PresetName(EIHLifePreset Preset);
	float GetSpeedMultiplier(EIHSpeed Speed) const;
};
