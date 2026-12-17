// The Lighting studio's sky: AIHAtmosphere driven by Libs/Lighting.
//
// Set UIHSettings::AtmosphereClass to /Script/ItsHistoryLighting.IHLightingAtmosphere
// (DefaultGame.ini) and the game mode spawns this instead of the plain sky.
// It keeps everything AIHAtmosphere does (the clock, life grades, the death and
// time-skip beats, MPC_ITH_World) and replaces the light: a real sun path for
// the season (one played day = one season), the light script by sun height,
// the day's weather (deterministic from the run seed and the played day),
// wet and snowy ground, night lights, and lightning.
#pragma once

#include "CoreMinimal.h"
#include "IHAtmosphere.h"
#include "IHLightingTypes.h"
#include "IHLightingAtmosphere.generated.h"

class UPostProcessComponent;
class UDecalComponent;
class UMaterialInstanceDynamic;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnLightningStrike, float, Strength);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnWeatherChanged, EIHLgtWeather, Weather);

UCLASS(Blueprintable)
class ITSHISTORYLIGHTING_API AIHLightingAtmosphere : public AIHAtmosphere
{
	GENERATED_BODY()

public:
	AIHLightingAtmosphere();

	/** The first lighting atmosphere in the world, or null. */
	static AIHLightingAtmosphere* Get(const UObject* WorldContext);

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Lighting")
	const FIHLightState& GetLightState() const { return State; }

	/**
	 * Pins the look for shots and look-dev: Season 0..3 (or -1 = from the day),
	 * Hour 0..24 clock face (or -1 = the sim clock), Weather (or -1 = rolled).
	 */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Lighting")
	void SetLightOverride(int32 InSeason, float InHour, int32 InWeather);

	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Lighting")
	void ClearLightOverride() { SetLightOverride(-1, -1.f, -1); }

	/** Audio plays thunder from this (a delay by distance is Audio's call). */
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Lighting")
	FIHOnLightningStrike OnLightningStrike;

	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Lighting")
	FIHOnWeatherChanged OnWeatherChanged;

	// Noon sun, sky and fog come from the UIHEraLook AIHAtmosphere already uses
	// (SunLux, SkyIntensityDay, FogDensity); the light script multiplies them.

	/** Strikes per second at full storm activity. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Lighting")
	float LightningRate = 0.18f;

	/** Reads Data/Lighting/lighting.json (staged copy first) over the C++ defaults. */
	static void ReloadConfig();

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Exposure and Lumen settings on top of the grade (higher priority than AIHAtmosphere's Grade). */
	UPROPERTY(VisibleAnywhere, Category = "ItsHistory|Lighting")
	TObjectPtr<UPostProcessComponent> LightPost;

	UPROPERTY(VisibleInstanceOnly, Category = "ItsHistory|Lighting")
	FIHLightState State;

	/** LGT-04: snow and wet projected straight down over the valley (materials read MPC_ITH_World Snow/Wet). */
	UPROPERTY(VisibleAnywhere, Category = "ItsHistory|Lighting") TObjectPtr<UDecalComponent> SnowDecal;
	UPROPERTY(VisibleAnywhere, Category = "ItsHistory|Lighting") TObjectPtr<UDecalComponent> WetDecal;
	/** Half-extent of the surface decals, cm (the valley is about 2 km across). */
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Lighting") float SurfaceDecalHalfSize = 150000.f;

	/** LGT-14: the sky's cloud material, driven by the weather. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CloudMID;

	int32 OverrideSeason = -1;
	int32 OverrideWeather = -1;
	int64 LastPlayedDay = 0;
	float Flash = 0.f;
	bool bHaveWeather = false;
};
