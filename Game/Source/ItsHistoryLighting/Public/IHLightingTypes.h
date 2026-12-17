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

/**
 * LGT-05: the Falls and the river now (Libs/Lighting Water.h, from water.json).
 * Town's water material, VFX's Falls Niagara and Audio's Falls loop read this
 * via AIHLightingAtmosphere::GetWaterState(). Refreshed every WaterRefreshSeconds.
 */
USTRUCT(BlueprintType)
struct FIHWaterState
{
	GENERATED_BODY()

	/** How hard the Falls pour 0..1 (curtain thickness and speed). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float FallsFlow = 0.f;
	/** 0 low water .. 1 bank-full (water plane height). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float RiverLevel = 0.f;
	/** Flow speed (flowmap panning). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float RiverSpeed = 0.f;
	/** 0 clear .. 1 brown (depth fade, scattering). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Turbidity = 0.f;
	/** Lagged rain + melt reaching the river, hours of full rain (unbounded). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Runoff = 0.f;
	/** Ice on slack river edges and the plunge-pool rim 0..1. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float RiverIce = 0.f;
	/** Ice on the Falls' face and rocks 0..1. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float FallsIce = 0.f;
	/** Icicle curtain on the lip 0..1. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Icicles = 0.f;
	/** Spray amount (VFX spawn rate) 0..1. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Spray = 0.f;
	/** Mist opacity 0..1. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Mist = 0.f;
	/** Mist colour (linear), lit by sun or fog. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") FLinearColor MistColor = FLinearColor::White;
	/** Spray rainbow strength 0..1. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Rainbow = 0.f;
	/** Where the rainbow shows: opposite the sun, degrees clockwise from north. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float RainbowAzimuthDeg = 0.f;
	/** White water at the foot of the Falls and the riffles 0..1. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Foam = 0.f;
	/** Water colour (linear). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") FLinearColor Tint = FLinearColor::White;
	/** Surface ripple from rain and wind 0..1. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Ripple = 0.f;
	/** Loudness hint for Audio's Falls loop 0..1. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Roar = 0.f;
	/** The sim's flood was in force when this was computed. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") bool bFlood = false;
};

/** LGT-08: light for one room through one window (Libs/Lighting Interior.h, from interior.json). */
USTRUCT(BlueprintType)
struct FIHRoomLight
{
	GENERATED_BODY()

	/** Daylight inside, x noon. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Daylight = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") FLinearColor DaylightColor = FLinearColor::White;
	/** The sun's square on the floor 0..1. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float SunPatch = 0.f;
	/** Bounce light, x noon. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Ambient = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") FLinearColor AmbientColor = FLinearColor::White;
	/** Practical lamps 0..1. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Lamps = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") FLinearColor LampColor = FLinearColor::White;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") bool bFluorescent = false;
	/** Per lamp, now: already includes Lamps (don't multiply by Lamps again). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float LampCandela = 0.f;
	/** 0 steady .. 1 badly flickering (animate it). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float LampFlicker = 0.f;
	/** TV glow 0..1 (flicker around TvColor). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Tv = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") FLinearColor TvColor = FLinearColor::White;
	/** The window seen from the street 0..1. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float WindowEmissive = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") FLinearColor WindowColor = FLinearColor::White;
	/** EV hint for an indoor camera. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float ExposureBias = 0.f;
};

/** LGT-06: one street lamp now (Libs/Lighting NightLights.h, from nightlights.json). */
USTRUCT(BlueprintType)
struct FIHStreetLamp
{
	GENERATED_BODY()

	/** Output 0..1 (photocell stagger, strike and warm-up in the evening). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Level = 0.f;
	/** Strike pink warming to sodium orange. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") FLinearColor Color = FLinearColor::White;
	/** Point light intensity, candela. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Candela = 0.f;
	/** Globe emissive 0..1. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Globe = 0.f;
	/** Burnt out (run-down streets). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") bool bDead = false;
	/** End-of-life cycling: fade off and back on every CyclePeriodSec (animate it). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") bool bCycling = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float CyclePeriodSec = 0.f;
};

/** LGT-06: a house seen from the street at night (Libs/Lighting NightLights.h). */
USTRUCT(BlueprintType)
struct FIHHouseWindows
{
	GENERATED_BODY()

	/** Share of the house's windows lit 0..1; AIHLightingAtmosphere::IsHouseWindowLit picks which. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float LitShare = 0.f;
	/** Brightness of a lit window 0..1. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Emissive = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") FLinearColor Color = FLinearColor::White;
	/** Run-down lamp flicker 0..1 (animate it). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Flicker = 0.f;
	/** TV share of the glow 0..1 (flicker it blue). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Tv = 0.f;
	/** Porch light 0..1. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float Porch = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") FLinearColor PorchColor = FLinearColor::White;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Lighting") float PorchCandela = 0.f;
};
