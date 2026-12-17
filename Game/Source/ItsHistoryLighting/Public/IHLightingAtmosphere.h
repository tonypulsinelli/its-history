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

namespace ihl { struct LightState; struct Input; }
class UPostProcessComponent;
class UDecalComponent;
class UMaterialInstanceDynamic;
class UMaterialParameterCollection;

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

	/**
	 * LGT-09: the sim's storm and flood right now (Slice feeds these from the sim
	 * once it records storms and floods; both false until then). A storm replaces
	 * the rolled weather for the day (a blizzard in winter); a flood soaks the
	 * ground and fills the river.
	 */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Lighting")
	void SetSimWeather(bool bStorm, bool bFlood);

	/** LGT-05: the Falls and the river now (cached, refreshed every WaterRefreshSeconds). */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Lighting")
	const FIHWaterState& GetWaterState() const { return Water; }

	/**
	 * LGT-08: light for one room through one window, now. RoomKind is Interiors'
	 * rooms.csv kind (kitchen, living, dining, bedroom, bath, hall/landing,
	 * basement, back_room, workplace, classroom); WindowAzimuthDeg is the way the
	 * glass faces out in the world (AIHInteriorActor::GetWindows() WorldAzimuth);
	 * WindowSize 0..1 (windows.csv size, 0 = no window); Upkeep 0..1.
	 */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Lighting")
	FIHRoomLight EvaluateRoomLight(FName RoomKind, bool bOccupied, bool bAsleep, float WindowAzimuthDeg,
		float WindowSize, float Upkeep, int32 HouseId) const;

	/**
	 * LGT-06: one street lamp now. LampId is stable per lamp (street dressing index);
	 * Upkeep 0..1 of its street (run-down streets have dead and cycling lamps).
	 */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Lighting")
	FIHStreetLamp EvaluateStreetLamp(int32 LampId, float Upkeep) const;

	/** LGT-06: many lamps at once (one outdoor evaluation). Out matches LampIds. */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Lighting")
	void EvaluateStreetLamps(const TArray<int32>& LampIds, float Upkeep, TArray<FIHStreetLamp>& Out) const;

	/**
	 * LGT-06: a house from the street at night: lit window share, colour, porch light.
	 * bOccupied / bAsleep from the sim (who's home); FrontAzimuthDeg = where the front
	 * windows face out, clockwise from north; Upkeep 0..1. Agrees with EvaluateRoomLight.
	 */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Lighting")
	FIHHouseWindows EvaluateHouseWindows(int32 HouseId, bool bOccupied, bool bAsleep, float FrontAzimuthDeg, float Upkeep) const;

	/** LGT-06: is window WindowIndex of this house lit tonight (stable per night; more as LitShare rises)? */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Lighting")
	bool IsHouseWindowLit(const FIHHouseWindows& Windows, int32 HouseId, int32 WindowIndex) const;

	/** LGT-13: Town's water collection (TWN-13); GetWaterState() is pushed into it on every water update. */
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Lighting")
	FString WaterMPCPath = TEXT("/Game/ItsHistory/Town/Materials/MPC_ITH_Water.MPC_ITH_Water");

	/** Real seconds between water updates (each costs ~48 light evaluations). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Lighting")
	float WaterRefreshSeconds = 1.f;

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

	/** Reads Data/Lighting/lighting.json, water.json and interior.json (staged copies first) over the C++ defaults. */
	static void ReloadConfig();

	/**
	 * LGT-16 proof: show the life grade a life born GapYears after the last one gets, whatever
	 * the current life is. GapYears < 0 restores the real per-life bands. Returns the band id
	 * shown (NAME_None if grades.json was not applied).
	 */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Lighting")
	FName PreviewLifeGrade(int32 GapYears);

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

	UPROPERTY(VisibleInstanceOnly, Category = "ItsHistory|Lighting")
	FIHWaterState Water;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollection> WaterMPC;
	TArray<FName> WaterMPCNames; // parameters WaterMPC actually has (checked at BeginPlay)

	void PushWaterToMPC();

	/** LGT-16: per-life grades from World art's grades.json into this atmosphere's own copy of the look. */
	void ApplyLifeGrades();
	TArray<FIHGapGrade> LifeBands;     // as applied from grades.json (PreviewLifeGrade restores these)
	FIHGrade LifeFirstGrade;

	uint64 LastSeed = 1;
	TSharedPtr<ihl::LightState> LastOutdoor; // this tick's outdoor light (EvaluateRoomLight reuses it)
	/** This tick's outdoor light (LastOutdoor), or evaluated now before the first tick. */
	ihl::LightState OutdoorNow() const;
	bool bSimStorm = false;
	bool bSimFlood = false;
	float WaterAge = 1e9f;
	int32 OverrideSeason = -1;
	int32 OverrideWeather = -1;
	int64 LastPlayedDay = 0;
	double LastSeasonPos = -1.0; // LGT-18: seasons since founding, (SimDay + SimDayAlpha) / 91; < 0 before the first life
	/** The light Input for now: seed, day, clock, overrides, sim weather and (LGT-18) the season position. */
	ihl::Input MakeInput() const;
	float Flash = 0.f;
	bool bHaveWeather = false;
};
