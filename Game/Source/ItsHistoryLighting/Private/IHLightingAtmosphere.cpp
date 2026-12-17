#include "IHLightingAtmosphere.h"

#include "ItsHistorySim.h"
#include "IHSimSubsystem.h"
#include "Components/DecalComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/VolumetricCloudComponent.h"
#include "Materials/MaterialParameterCollection.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "EngineUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "UObject/SoftObjectPath.h"

#include "IHLightingConfig.h"

IH_LGT_BEGIN
#include "ItsHistoryLighting/LifeGrades.h"
#include "ItsHistoryLighting/Water.h"
#include "ItsHistoryLighting/Interior.h"
#include "ItsHistoryLighting/NightLights.h"
IH_LGT_END

namespace
{
	ihl::Config& LightConfig()
	{
		static ihl::Config Config = ihl::defaultConfig();
		return Config;
	}
	bool bConfigLoaded = false;
	ihl::WaterConfig& WaterConfig()
	{
		static ihl::WaterConfig Config = ihl::defaultWaterConfig();
		return Config;
	}
	ihl::InteriorConfig& InteriorConfig()
	{
		static ihl::InteriorConfig Config = ihl::defaultInteriorConfig();
		return Config;
	}
	ihl::NightLightConfig& NightConfig()
	{
		static ihl::NightLightConfig Config = ihl::defaultNightLightConfig();
		return Config;
	}

	// Reads Data/Lighting/<File> (staged copy first, then the repo next to Game/) with Load; false = not found.
	template <typename TConfig, typename TLoad>
	void LoadLightingFile(const TCHAR* File, TConfig& Out, const TConfig& Defaults, TLoad Load)
	{
		Out = Defaults;
		const FString Candidates[] = {
			FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data/Lighting") / File,
			FPaths::ProjectDir() / TEXT("../Data/Lighting") / File,
		};
		for (const FString& Path : Candidates)
		{
			FString Text;
			if (!FFileHelper::LoadFileToString(Text, *Path)) continue;
			TConfig Loaded = Defaults;
			std::string Error;
			if (Load(std::string(TCHAR_TO_UTF8(*Text)), Loaded, Error))
			{
				Out = Loaded;
				UE_LOG(LogItsHistory, Log, TEXT("Lighting: read %s"), *Path);
			}
			else
			{
				UE_LOG(LogItsHistory, Error, TEXT("Lighting: %s rejected (%s); using the built-in values."), *Path, UTF8_TO_TCHAR(Error.c_str()));
			}
			return;
		}
		UE_LOG(LogItsHistory, Warning, TEXT("Lighting: %s not found; using the built-in values."), File);
	}

	FLinearColor ToLinear(const ihl::Rgb& C)
	{
		return FLinearColor::FromSRGBColor(FColor(
			uint8(FMath::Clamp(C.r * 255.0 + 0.5, 0.0, 255.0)),
			uint8(FMath::Clamp(C.g * 255.0 + 0.5, 0.0, 255.0)),
			uint8(FMath::Clamp(C.b * 255.0 + 0.5, 0.0, 255.0))));
	}

	FVector ToVector(const double D[3]) { return FVector(D[0], D[1], D[2]); }
}

const ihl::Config& IHLightingConfig()
{
	if (!bConfigLoaded) AIHLightingAtmosphere::ReloadConfig();
	return LightConfig();
}

void AIHLightingAtmosphere::ReloadConfig()
{
	bConfigLoaded = true;
	LoadLightingFile(TEXT("water.json"), WaterConfig(), ihl::defaultWaterConfig(),
		[](const std::string& T, ihl::WaterConfig& C, std::string& E) { return ihl::loadWaterConfig(T, C, E); });
	LoadLightingFile(TEXT("interior.json"), InteriorConfig(), ihl::defaultInteriorConfig(),
		[](const std::string& T, ihl::InteriorConfig& C, std::string& E) { return ihl::loadInteriorConfig(T, C, E); });
	LoadLightingFile(TEXT("nightlights.json"), NightConfig(), ihl::defaultNightLightConfig(),
		[](const std::string& T, ihl::NightLightConfig& C, std::string& E) { return ihl::loadNightLightConfig(T, C, E); });
	LightConfig() = ihl::defaultConfig();
	// Staged copy first (packaged builds), then the repo's Data/ next to Game/.
	const FString Candidates[] = {
		FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data/Lighting/lighting.json"),
		FPaths::ProjectDir() / TEXT("../Data/Lighting/lighting.json"),
	};
	for (const FString& Path : Candidates)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path)) continue;
		ihl::Config Loaded = ihl::defaultConfig();
		std::string Error;
		if (ihl::loadConfig(std::string(TCHAR_TO_UTF8(*Text)), Loaded, Error))
		{
			LightConfig() = Loaded;
			UE_LOG(LogItsHistory, Log, TEXT("Lighting: read %s"), *Path);
		}
		else
		{
			UE_LOG(LogItsHistory, Error, TEXT("Lighting: %s rejected (%s); using the built-in light script."), *Path, UTF8_TO_TCHAR(Error.c_str()));
		}
		return;
	}
	UE_LOG(LogItsHistory, Warning, TEXT("Lighting: lighting.json not found; using the built-in light script."));
}

AIHLightingAtmosphere::AIHLightingAtmosphere()
{
	LightPost = CreateDefaultSubobject<UPostProcessComponent>(TEXT("LightPost"));
	LightPost->SetupAttachment(RootComponent);
	LightPost->bUnbound = true;
	LightPost->Priority = 1.f; // above AIHAtmosphere's Grade (0): only the fields set here win

	// Surface decals project down (-Z): decal X axis points along the projection.
	auto MakeDecal = [this](const TCHAR* Name, int32 Order)
	{
		UDecalComponent* D = CreateDefaultSubobject<UDecalComponent>(Name);
		D->SetupAttachment(RootComponent);
		D->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
		D->SortOrder = Order;
		D->SetFadeScreenSize(0.f);
		D->SetVisibility(false);
		return D;
	};
	WetDecal = MakeDecal(TEXT("WetDecal"), 10);
	SnowDecal = MakeDecal(TEXT("SnowDecal"), 11); // snow over wet

	// Sun colour comes from the light script; the sky atmosphere adds its own reddening on top.
	if (Sun) Sun->bUseTemperature = false;
}

AIHLightingAtmosphere* AIHLightingAtmosphere::Get(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return nullptr;
	for (TActorIterator<AIHLightingAtmosphere> It(World); It; ++It) return *It;
	return nullptr;
}

void AIHLightingAtmosphere::BeginPlay()
{
	Super::BeginPlay();
	if (!bConfigLoaded) ReloadConfig();
	ApplyLifeGrades();

	// LGT-04 materials (built by Game/Scripts/ith_lgt_surfaces.py); without them the town just stays dry.
	const FVector Extent(SurfaceDecalHalfSize, SurfaceDecalHalfSize, SurfaceDecalHalfSize); // X = projection depth (down)
	struct FDecalSlot { UDecalComponent* Decal; const TCHAR* Path; };
	for (const FDecalSlot& Slot : { FDecalSlot{ SnowDecal, TEXT("/Game/ItsHistory/Lighting/Materials/M_ITH_LGT_SnowDecal.M_ITH_LGT_SnowDecal") },
	                                FDecalSlot{ WetDecal, TEXT("/Game/ItsHistory/Lighting/Materials/M_ITH_LGT_WetDecal.M_ITH_LGT_WetDecal") } })
	{
		UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, Slot.Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Mat)
		{
			UE_LOG(LogItsHistory, Log, TEXT("Lighting: %s not built yet; no snow/wet surfaces."), Slot.Path);
			continue;
		}
		Slot.Decal->SetDecalMaterial(Mat);
		Slot.Decal->DecalSize = Extent;
		Slot.Decal->SetWorldLocation(FVector(0.f, 0.f, 0.f));
	}

	// LGT-14: a dynamic instance of the cloud material so coverage, density and storms follow the weather.
	if (Clouds)
	{
		if (UMaterialInterface* CloudMat = Clouds->Material.Get())
		{
			CloudMID = UMaterialInstanceDynamic::Create(CloudMat, this);
			Clouds->SetMaterial(CloudMID);
		}
		else
		{
			UE_LOG(LogItsHistory, Log, TEXT("Lighting: the cloud component has no material; clouds won't follow the weather."));
		}
	}

	// LGT-13: Town's water materials (TWN-13) read MPC_ITH_Water; absent until Town's script has run.
	WaterMPC = LoadObject<UMaterialParameterCollection>(nullptr, *WaterMPCPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!WaterMPC) UE_LOG(LogItsHistory, Log, TEXT("Lighting: %s not built yet; river and Falls keep their defaults."), *WaterMPCPath);
	WaterMPCNames.Reset();
	if (WaterMPC)
	{
		// Only push parameters the collection has (a missing one would warn on every refresh).
		for (const TCHAR* Name : { TEXT("RiverLevel"), TEXT("RiverSpeed"), TEXT("Turbidity"), TEXT("Ripple"), TEXT("RiverIce"),
		                           TEXT("FallsFlow"), TEXT("FallsIce"), TEXT("Icicles") })
		{
			if (WaterMPC->GetScalarParameterByName(FName(Name))) WaterMPCNames.Add(FName(Name));
			else UE_LOG(LogItsHistory, Warning, TEXT("Lighting: %s has no scalar %s; skipping it."), *WaterMPCPath, Name);
		}
		if (WaterMPC->GetVectorParameterByName(FName(TEXT("Tint")))) WaterMPCNames.Add(FName(TEXT("Tint")));
		else UE_LOG(LogItsHistory, Warning, TEXT("Lighting: %s has no vector Tint; skipping it."), *WaterMPCPath);
	}

	FPostProcessSettings& P = LightPost->Settings;
	// Lumen: the look depends on bounce light off wet asphalt and painted siding.
	P.bOverride_DynamicGlobalIlluminationMethod = true;
	P.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::Lumen;
	P.bOverride_ReflectionMethod = true;
	P.ReflectionMethod = EReflectionMethod::Lumen;
	P.bOverride_LumenFinalGatherQuality = true;
	P.LumenFinalGatherQuality = 1.5f;
	P.bOverride_LumenSceneLightingQuality = true;
	P.LumenSceneLightingQuality = 1.25f;
	P.bOverride_LumenReflectionQuality = true;
	P.LumenReflectionQuality = 1.25f;
	// Exposure: eyes adjust, but not so far that night looks like grey day.
	P.bOverride_AutoExposureBias = true;
	P.bOverride_AutoExposureSpeedUp = true;
	P.AutoExposureSpeedUp = 1.5f;
	P.bOverride_AutoExposureSpeedDown = true;
	P.AutoExposureSpeedDown = 1.0f;
	// LGT-12 season/night grade: only the shadows/midtones/highlights wheels, so the
	// per-life grade (saturation, contrast, tint, white balance, LUT) stays AIHAtmosphere's.
	P.bOverride_ColorGainShadows = true;
	P.bOverride_ColorSaturationShadows = true;
	P.bOverride_ColorSaturationMidtones = true;
	P.bOverride_ColorGainHighlights = true;
}

void AIHLightingAtmosphere::SetLightOverride(int32 InSeason, float InHour, int32 InWeather)
{
	OverrideSeason = InSeason >= 0 && InSeason < 4 ? InSeason : -1;
	OverrideWeather = InWeather >= 0 && InWeather < int32(ihl::Weather::Count) ? InWeather : -1;
	SetHourOverride(InHour);
	WaterAge = 1e9f; // the look changed: refresh the water next tick
	LastOutdoor.Reset();
}

void AIHLightingAtmosphere::SetSimWeather(bool bStorm, bool bFlood)
{
	if (bStorm != bSimStorm || bFlood != bSimFlood) { WaterAge = 1e9f; LastOutdoor.Reset(); }
	bSimStorm = bStorm;
	bSimFlood = bFlood;
}

ihl::Input AIHLightingAtmosphere::MakeInput() const
{
	ihl::Input In;
	In.worldSeed = LastSeed;
	In.playedDay = LastPlayedDay;
	In.clockHour = GetHour();
	In.forceSeason = OverrideSeason;
	In.forceWeather = OverrideWeather;
	In.simStorm = bSimStorm;
	In.simFlood = bSimFlood;
	// LGT-18: season and weather follow the sim's calendar (a played day may hold a whole year).
	// Pinned shots keep the old keying; the death/skip beats and hour overrides hold the season
	// segment and take the clock as the hours through it.
	if (OverrideSeason < 0 && LastSeasonPos >= 0.0)
	{
		const UIHSimSubsystem* Sim = UIHSimSubsystem::Get(this);
		const bool bLive = Sim && Sim->GetPhase() == EIHPhase::Living && HourOverride < 0.f;
		if (bLive)
		{
			In.seasonPos = LastSeasonPos;
		}
		else
		{
			const double SinceDawn = FMath::Fmod(double(GetHour()) - IHLightingConfig().dawnClockHour + 48.0, 24.0);
			In.seasonPos = FMath::FloorToDouble(LastSeasonPos) + FMath::Clamp(SinceDawn / 24.0, 0.0, 0.999999);
		}
	}
	return In;
}

ihl::LightState AIHLightingAtmosphere::OutdoorNow() const
{
	if (LastOutdoor.IsValid()) return *LastOutdoor;
	const ihl::Input In = MakeInput();
	return ihl::evaluate(IHLightingConfig(), In);
}

FIHRoomLight AIHLightingAtmosphere::EvaluateRoomLight(FName RoomKind, bool bOccupied, bool bAsleep, float WindowAzimuthDeg,
	float WindowSize, float Upkeep, int32 HouseId) const
{
	const ihl::Input In = MakeInput();
	// The outdoor state this tick is cached by Tick (rooms are evaluated many times per tick).
	const ihl::LightState Outdoor = LastOutdoor.IsValid() ? *LastOutdoor : ihl::evaluate(IHLightingConfig(), In);

	ihl::InteriorInput R;
	if (!ihl::roomKindFromString(std::string(TCHAR_TO_UTF8(*RoomKind.ToString().ToLower())), R.room))
	{
		UE_LOG(LogItsHistory, Warning, TEXT("Lighting: unknown room kind '%s', lighting it as a living room."), *RoomKind.ToString());
	}
	R.occupied = bOccupied;
	R.asleep = bAsleep;
	R.windowAzimuthDeg = WindowAzimuthDeg;
	R.windowSize = FMath::Clamp(WindowSize, 0.f, 1.f);
	R.upkeep = FMath::Clamp(Upkeep, 0.f, 1.f);
	R.worldSeed = LastSeed;
	R.playedDay = LastPlayedDay;
	R.houseId = HouseId;
	const ihl::InteriorLight L = ihl::evaluateInterior(InteriorConfig(), Outdoor, R);

	FIHRoomLight Out;
	Out.Daylight = float(L.daylight);
	Out.DaylightColor = ToLinear(L.daylightColor);
	Out.SunPatch = float(L.sunPatch);
	Out.Ambient = float(L.ambient);
	Out.AmbientColor = ToLinear(L.ambientColor);
	Out.Lamps = float(L.lamps);
	Out.LampColor = ToLinear(L.lampColor);
	Out.bFluorescent = L.fluorescent;
	Out.LampCandela = float(L.lampCandela);
	Out.LampFlicker = float(L.lampFlicker);
	Out.Tv = float(L.tv);
	Out.TvColor = ToLinear(L.tvColor);
	Out.WindowEmissive = float(L.windowEmissive);
	Out.WindowColor = ToLinear(L.windowColor);
	Out.ExposureBias = float(L.exposureBias);
	return Out;
}

void AIHLightingAtmosphere::Tick(float DeltaSeconds)
{
	// AIHAtmosphere: clock (and hour override), life grade, death and time-skip beats, MPC.
	Super::Tick(DeltaSeconds);

	UIHSimSubsystem* Sim = UIHSimSubsystem::Get(this);
	const EIHPhase Phase = Sim ? Sim->GetPhase() : EIHPhase::Boot;
	if (Sim && Phase == EIHPhase::Living && Sim->HasRun())
	{
		const FIHDate D = Sim->GetDate();
		LastPlayedDay = D.DayIndex;
		// 364-day year, four 91-day seasons; sim day 0 is the first day of spring (FIHDate::Week / 13).
		LastSeasonPos = (double(D.SimDay) + double(D.SimDayAlpha)) / 91.0;
	}
	LastSeed = Sim ? uint64(uint32(Sim->GetSeed())) : 1;
	const ihl::Input In = MakeInput();
	const ihl::Config& C = IHLightingConfig();
	const ihl::LightState L = ihl::evaluate(C, In);
	if (!LastOutdoor.IsValid()) LastOutdoor = MakeShared<ihl::LightState>();
	*LastOutdoor = L;

	// Sun: shines along -SunDirection.
	const FVector ToSun = ToVector(L.sunDir);
	const FVector ToMoon = ToVector(L.moonDir);
	Sun->SetWorldRotation((-ToSun).Rotation());
	Sun->SetIntensity(Look->SunLux * float(L.sunIntensity));
	Sun->SetLightColor(ToLinear(L.sunColor));
	Moon->SetWorldRotation((-ToMoon).Rotation());
	Moon->SetIntensity(Look->SunLux * float(L.moonIntensity));
	Moon->SetLightColor(Look->MoonColor);

	// Lightning: real-time flashes from the storm activity (visual only).
	const float Activity = float(L.lightning);
	Flash = FMath::Max(0.f, Flash - DeltaSeconds * 5.f);
	if (Activity > 0.f && FMath::FRand() < Activity * LightningRate * DeltaSeconds)
	{
		Flash = FMath::FRandRange(0.6f, 1.f);
		OnLightningStrike.Broadcast(Flash);
	}

	SkyLight->SetIntensity(Look->SkyIntensityDay * float(L.skyIntensity) * (1.f + 4.f * Flash));
	Atmosphere->SetMieScatteringScale(0.003996f * float(L.mieScale)); // engine default x the season's haze
	const float FogScale = Look->FogDensity / 0.010f;                  // the script's noon fog = the look's fog
	Fog->SetFogDensity(float(L.fogDensity) * FogScale);
	Fog->SetFogInscatteringColor(ToLinear(L.fogColor));

	NightAlpha = float(L.nightAlpha);
	LightPost->Settings.AutoExposureBias = float(L.exposureBias) + 1.5f * Flash;
	if (CloudMID)
	{
		// Names from the engine's m_SimpleVolumetricCloud (LGT-14 probe); unknown names are ignored by the MID.
		CloudMID->SetScalarParameterValue(TEXT("Cloud_GlobalCoverage"), float(L.cloudCoverageParam));
		CloudMID->SetScalarParameterValue(TEXT("Cloud_GlobalDensity"), float(L.cloudDensityParam));
		CloudMID->SetScalarParameterValue(TEXT("StormClouds"), float(L.cloudStorm));
		const float A = float(L.cloudAlbedo);
		CloudMID->SetVectorParameterValue(TEXT("Cloud_AlbedoColor"), FLinearColor(A, A, A, 0.5f));
	}
	{
		FPostProcessSettings& P = LightPost->Settings;
		P.ColorGainShadows = FVector4(L.gradeShadowGain.r, L.gradeShadowGain.g, L.gradeShadowGain.b, 1.0);
		P.ColorSaturationShadows = FVector4(L.gradeShadowSat, L.gradeShadowSat, L.gradeShadowSat, 1.0);
		P.ColorSaturationMidtones = FVector4(L.gradeMidSat, L.gradeMidSat, L.gradeMidSat, 1.0);
		P.ColorGainHighlights = FVector4(L.gradeHighlightGain.r, L.gradeHighlightGain.g, L.gradeHighlightGain.b, 1.0);
	}
	Snow = float(L.snowCover);
	Wet = float(L.wet);
	// Only draw the full-screen surface decals when there's something on the ground.
	if (SnowDecal->GetDecalMaterial()) SnowDecal->SetVisibility(Snow > 0.01f);
	if (WetDecal->GetDecalMaterial()) WetDecal->SetVisibility(Wet > 0.01f);
	// AIHAtmosphere wrote MPC_ITH_World with its own Night/Wet/Snow; write ours over it.
	const float Upkeep = Sim ? Sim->GetTownUpkeep() : 1.f;
	WriteWorldParameters(float(L.season), Upkeep, Sim && Sim->HasEchoes());

	const EIHLgtWeather NewWeather = EIHLgtWeather(uint8(L.weather));
	const bool bWeatherChanged = !bHaveWeather || NewWeather != State.Weather;
	State.PlayedDay = int32(L.playedDay);
	State.Hour = GetHour();
	State.SeasonIndex = EIHLgtSeason(uint8(L.seasonIndex));
	State.Season = float(L.season);
	State.SunElevationDeg = float(L.sunElevDeg);
	State.SunAzimuthDeg = float(L.sunAzimuthDeg);
	State.SunDirection = ToSun;
	State.MoonPhase = float(L.moonPhase);
	State.NightAlpha = NightAlpha;
	State.StreetLights = float(L.streetLights);
	State.StreetLightColor = ToLinear(L.streetLightColor);
	State.StreetLightCandela = float(L.streetLightCandela);
	State.WindowLights = float(L.windowLights);
	State.CloudCover = float(L.cloudCover);
	State.Weather = NewWeather;
	State.Rain = float(L.rain);
	State.Snow = float(L.snow);
	State.Fog = float(L.fog);
	State.Wind = float(L.wind);
	State.WindDirDeg = float(L.windDirDeg);
	State.Lightning = Activity;
	State.LightningFlash = Flash;
	State.Wet = float(L.wet);
	State.Puddles = float(L.puddles);
	State.SnowCover = float(L.snowCover);
	State.AirTempC = float(L.airTempC);

	// LGT-05: the water rebuilds the day so far (~48 light evaluations), so refresh it on a timer.
	WaterAge += DeltaSeconds;
	if (WaterAge >= WaterRefreshSeconds)
	{
		WaterAge = 0.f;
		const ihl::WaterState W = ihl::evaluateWater(WaterConfig(), L, ihl::waterInputFor(In, &C));
		Water.FallsFlow = float(W.fallsFlow);
		Water.RiverLevel = float(W.riverLevel);
		Water.RiverSpeed = float(W.riverSpeed);
		Water.Turbidity = float(W.turbidity);
		Water.Runoff = float(W.runoff);
		Water.RiverIce = float(W.riverIce);
		Water.FallsIce = float(W.fallsIce);
		Water.Icicles = float(W.icicles);
		Water.Spray = float(W.spray);
		Water.Mist = float(W.mist);
		Water.MistColor = ToLinear(W.mistColor);
		Water.Rainbow = float(W.rainbow);
		Water.RainbowAzimuthDeg = float(W.rainbowAzimuthDeg);
		Water.Foam = float(W.foam);
		Water.Tint = ToLinear(W.tint);
		Water.Ripple = float(W.ripple);
		Water.Roar = float(W.roar);
		Water.bFlood = bSimFlood;
		PushWaterToMPC();
	}
	if (bWeatherChanged)
	{
		bHaveWeather = true;
		OnWeatherChanged.Broadcast(NewWeather);
	}
}

void AIHLightingAtmosphere::PushWaterToMPC()
{
	if (!WaterMPC) return;
	const TPair<const TCHAR*, float> Scalars[] = {
		{ TEXT("RiverLevel"), Water.RiverLevel }, { TEXT("RiverSpeed"), Water.RiverSpeed },
		{ TEXT("Turbidity"), Water.Turbidity },   { TEXT("Ripple"), Water.Ripple },
		{ TEXT("RiverIce"), Water.RiverIce },     { TEXT("FallsFlow"), Water.FallsFlow },
		{ TEXT("FallsIce"), Water.FallsIce },     { TEXT("Icicles"), Water.Icicles },
	};
	for (const TPair<const TCHAR*, float>& S : Scalars)
	{
		const FName Name(S.Key);
		if (WaterMPCNames.Contains(Name)) UKismetMaterialLibrary::SetScalarParameterValue(this, WaterMPC, Name, S.Value);
	}
	const FName TintName(TEXT("Tint"));
	if (WaterMPCNames.Contains(TintName)) UKismetMaterialLibrary::SetVectorParameterValue(this, WaterMPC, TintName, Water.Tint);
}

// --- LGT-06 night lights ------------------------------------------------------

namespace
{
	FIHStreetLamp ToStreetLamp(const ihl::StreetLamp& L)
	{
		FIHStreetLamp Out;
		Out.Level = float(L.level);
		Out.Color = ToLinear(L.color);
		Out.Candela = float(L.candela);
		Out.Globe = float(L.globe);
		Out.bDead = L.dead;
		Out.bCycling = L.cycling;
		Out.CyclePeriodSec = float(L.cyclePeriodSec);
		return Out;
	}
}

FIHStreetLamp AIHLightingAtmosphere::EvaluateStreetLamp(int32 LampId, float Upkeep) const
{
	TArray<FIHStreetLamp> Out;
	EvaluateStreetLamps({ LampId }, Upkeep, Out);
	return Out[0];
}

void AIHLightingAtmosphere::EvaluateStreetLamps(const TArray<int32>& LampIds, float Upkeep, TArray<FIHStreetLamp>& Out) const
{
	const ihl::LightState Outdoor = OutdoorNow(); // the tick's cached outdoor light (a street calls this per frame)
	Out.Reset(LampIds.Num());
	for (const int32 Id : LampIds)
	{
		ihl::StreetLampInput L;
		L.lampId = Id;
		L.upkeep = FMath::Clamp(Upkeep, 0.f, 1.f);
		L.worldSeed = LastSeed;
		L.playedDay = LastPlayedDay;
		Out.Add(ToStreetLamp(ihl::evaluateStreetLamp(NightConfig(), IHLightingConfig(), Outdoor, L)));
	}
}

FIHHouseWindows AIHLightingAtmosphere::EvaluateHouseWindows(int32 HouseId, bool bOccupied, bool bAsleep, float FrontAzimuthDeg, float Upkeep) const
{
	const ihl::LightState Outdoor = OutdoorNow(); // the tick's cached outdoor light (a street calls this per frame)

	ihl::HouseWindowsInput H;
	H.houseId = HouseId;
	H.occupied = bOccupied;
	H.asleep = bAsleep;
	H.frontAzimuthDeg = FrontAzimuthDeg;
	H.upkeep = FMath::Clamp(Upkeep, 0.f, 1.f);
	H.worldSeed = LastSeed;
	H.playedDay = LastPlayedDay;
	const ihl::HouseWindows W = ihl::evaluateHouseWindows(NightConfig(), InteriorConfig(), Outdoor, H);

	FIHHouseWindows Out;
	Out.LitShare = float(W.litShare);
	Out.Emissive = float(W.emissive);
	Out.Color = ToLinear(W.color);
	Out.Flicker = float(W.flicker);
	Out.Tv = float(W.tv);
	Out.Porch = float(W.porch);
	Out.PorchColor = ToLinear(W.porchColor);
	Out.PorchCandela = float(W.porchCandela);
	return Out;
}

bool AIHLightingAtmosphere::IsHouseWindowLit(const FIHHouseWindows& Windows, int32 HouseId, int32 WindowIndex) const
{
	ihl::HouseWindows W;
	W.litShare = Windows.LitShare;
	W.emissive = Windows.Emissive;
	return ihl::windowLit(W, LastSeed, HouseId, LastPlayedDay, WindowIndex);
}

void AIHLightingAtmosphere::ApplyLifeGrades()
{
	// A hand-made EraLook asset with its own GapGrades wins; otherwise grades.json fills a copy.
	if (!Look || Look->GapGrades.Num() > 0) return;
	const FString Candidates[] = {
		FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data/World/grades.json"),
		FPaths::ProjectDir() / TEXT("../Data/World/grades.json"),
	};
	FString Text, Path;
	for (const FString& P : Candidates)
	{
		if (FFileHelper::LoadFileToString(Text, *P)) { Path = P; break; }
	}
	if (Path.IsEmpty())
	{
		UE_LOG(LogItsHistory, Warning, TEXT("Lighting: grades.json not found; lives keep the built-in grade."));
		return;
	}
	ihl::LifeGrades G;
	std::string Error;
	if (!ihl::loadLifeGrades(std::string(TCHAR_TO_UTF8(*Text)), G, Error))
	{
		UE_LOG(LogItsHistory, Error, TEXT("Lighting: %s rejected (%s); lives keep the built-in grade."), *Path, UTF8_TO_TCHAR(Error.c_str()));
		return;
	}

	UIHEraLook* Copy = DuplicateObject<UIHEraLook>(Look, this);
	auto MakeGrade = [](const ihl::LifeGradeBand& B)
	{
		// The colour is baked into World art's LUT; the rest stays neutral (grades.json _doc).
		FIHGrade Out;
		Out.Saturation = 1.f;
		Out.Contrast = 1.f;
		Out.Tint = FLinearColor::White;
		Out.WhiteTemp = 6500.f;
		Out.Vignette = float(B.vignette);
		Out.FilmGrain = float(B.grain);
		const FString Id = UTF8_TO_TCHAR(B.id.c_str());
		const FString Asset = FString::Printf(TEXT("/Game/ItsHistory/World/LUTs/T_LUT_ITH_%s.T_LUT_ITH_%s"), *Id, *Id);
		if (FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Asset)))
		{
			Out.Lut = TSoftObjectPtr<UTexture>(FSoftObjectPath(Asset));
			Out.LutIntensity = 1.f;
		}
		else
		{
			UE_LOG(LogItsHistory, Warning, TEXT("Lighting: %s not imported (run World art's ith_import_luts); grade '%s' has no colour."), *Asset, *Id);
		}
		return Out;
	};
	Copy->GapGrades.Reset();
	bool bFirstFound = false;
	for (const ihl::LifeGradeBand& B : G.bands)
	{
		FIHGapGrade Band;
		Band.Id = FName(UTF8_TO_TCHAR(B.id.c_str()));
		Band.MinGapYears = B.minGapYears;
		Band.MaxGapYears = B.maxGapYears;
		Band.Grade = MakeGrade(B);
		Copy->GapGrades.Add(Band);
		if (B.id == G.firstLife)
		{
			Copy->FirstLifeGrade = Band.Grade;
			bFirstFound = true;
		}
	}
	if (!bFirstFound)
	{
		UE_LOG(LogItsHistory, Warning, TEXT("Lighting: first_life '%s' names no grade; life 1 keeps the look's FirstLifeGrade."), UTF8_TO_TCHAR(G.firstLife.c_str()));
	}
	Copy->UpkeepDesaturation = float(G.upkeepDesaturation);
	// The years between lives blend through the Echo memory grade.
	Copy->TimeSkipGrade.Saturation = float(G.echo.saturation);
	Copy->TimeSkipGrade.Contrast = float(G.echo.contrast);
	Copy->TimeSkipGrade.Vignette = float(G.echo.vignette);
	const FLinearColor Amber = ToLinear(G.echo.highlightTint);
	Copy->TimeSkipGrade.Tint = FMath::Lerp(FLinearColor::White, Amber, float(G.echo.highlightTintStrength));
	Look = Copy;
	LifeBands = Copy->GapGrades;
	LifeFirstGrade = Copy->FirstLifeGrade;
	UE_LOG(LogItsHistory, Log, TEXT("Lighting: %d life grades from %s (first life '%s')."), Copy->GapGrades.Num(), *Path, UTF8_TO_TCHAR(G.firstLife.c_str()));
}

FName AIHLightingAtmosphere::PreviewLifeGrade(int32 GapYears)
{
	if (!Look || LifeBands.Num() == 0) return NAME_None;
	if (GapYears < 0)
	{
		Look->GapGrades = LifeBands;
		Look->FirstLifeGrade = LifeFirstGrade;
		return NAME_None;
	}
	// The same pick as UIHEraLook::GradeForLife for a second-or-later life (nearest band outside them all).
	int32 Best = 0;
	int32 BestDist = MAX_int32;
	for (int32 i = 0; i < LifeBands.Num(); ++i)
	{
		const FIHGapGrade& B = LifeBands[i];
		const int32 D = GapYears < B.MinGapYears ? B.MinGapYears - GapYears : (GapYears > B.MaxGapYears ? GapYears - B.MaxGapYears : 0);
		if (D < BestDist) { BestDist = D; Best = i; }
	}
	// One band over every gap, and as the first-life grade, so any current life shows it.
	FIHGapGrade All = LifeBands[Best];
	All.MinGapYears = MIN_int32;
	All.MaxGapYears = MAX_int32;
	Look->GapGrades = { All };
	Look->FirstLifeGrade = All.Grade;
	UE_LOG(LogItsHistory, Display, TEXT("Lighting: previewing life grade '%s' for a %d-year gap."), *All.Id.ToString(), GapYears);
	return All.Id;
}
