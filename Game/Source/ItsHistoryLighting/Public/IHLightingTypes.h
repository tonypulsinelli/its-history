// What the Lighting studio publishes each frame: the light and the weather.
// Mirrors ihl::LightState (Libs/Lighting). Readers: VFX (rain/snow particles),
// Audio (rain, wind, thunder), NPC life (umbrellas, indoors in storms), World art
// (surfaces read Wet/Snow through MPC_ITH_World).
#pragma once

#include "CoreMinimal.h"
#include "IHLightingTypes.generated.h"

UENUM(BlueprintType)
enum class EIHLgtSeason : uint8
{
	Spring, Summer, Autumn, Winter
};

UENUM(BlueprintType)
enum class EIHLgtWeather : uint8
{
	Clear, Hazy, Cloudy, Overcast, Fog, Rain, Storm, Snow
};

USTRUCT(BlueprintType)
struct ITSHISTORYLIGHTING_API FIHLightState
{
	GENERATED_BODY()

	// Time
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") int32 PlayedDay = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Hour = 12.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") EIHLgtSeason SeasonIndex = EIHLgtSeason::Spring;
	/** 0..4: whole part = season, fraction = blend into the next season in the small hours. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Season = 0.f;

	// Sun and moon
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float SunElevationDeg = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float SunAzimuthDeg = 0.f;
	/** Unit vector toward the sun, +X east, +Y north, +Z up. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") FVector SunDirection = FVector::UpVector;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float MoonPhase = 1.f;

	// Night
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float NightAlpha = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float StreetLights = 0.f;
	/** Street lamp colour (sodium) and candela per lamp right now: Slice's lamps read these. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") FLinearColor StreetLightColor = FLinearColor(1.f, 0.45f, 0.1f);
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float StreetLightCandela = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float WindowLights = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float CloudCover = 0.f;

	// Weather
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") EIHLgtWeather Weather = EIHLgtWeather::Clear;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Rain = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Snow = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Fog = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Wind = 0.f;
	/** Direction the wind blows TOWARD, degrees: 0 = +X east, 90 = +Y north. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float WindDirDeg = 0.f;
	/** Storm activity 0..1. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Lightning = 0.f;
	/** The flash happening right now, 0..1 (visual only, not deterministic). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float LightningFlash = 0.f;

	// Surfaces
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Wet = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Puddles = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float SnowCover = 0.f;
	/** Air temperature, degrees C (breath fog below ~7, frost, coats). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float AirTempC = 10.f;
};
