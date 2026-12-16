#include "IHAtmosphere.h"

#include "ItsHistorySim.h"
#include "IHSettings.h"
#include "IHSimSubsystem.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/Texture.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"

AIHAtmosphere::AIHAtmosphere()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(Root);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetAtmosphereSunLight(true);
	Sun->SetAtmosphereSunLightIndex(0);
	Sun->SetIntensity(9.f);
	Sun->SetLightColor(FLinearColor(1.f, 0.95f, 0.88f));
	Sun->bUseTemperature = false;
	Sun->SetDynamicShadowCascades(4);
	Sun->ForwardShadingPriority = 1;
	Sun->SetCastShadows(true);

	Moon = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Moon"));
	Moon->SetupAttachment(Root);
	Moon->SetMobility(EComponentMobility::Movable);
	Moon->SetAtmosphereSunLight(true);
	Moon->SetAtmosphereSunLightIndex(1);
	Moon->SetIntensity(0.f);
	Moon->SetCastShadows(true);
	// Only the sun may drive forward shading, translucency and volumetric fog (two directional lights otherwise compete).
	Moon->ForwardShadingPriority = 0;

	Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"));
	Atmosphere->SetupAttachment(Root);

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(Root);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;
	SkyLight->SourceType = ESkyLightSourceType::SLS_CapturedScene;

	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog"));
	Fog->SetupAttachment(Root);
	Fog->SetFogDensity(0.012f);
	Fog->SetFogHeightFalloff(0.2f);
	Fog->SetVolumetricFog(true);

	Clouds = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Clouds"));
	Clouds->SetupAttachment(Root);

	Grade = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Grade"));
	Grade->SetupAttachment(Root);
	Grade->bUnbound = true;
	Grade->Priority = 0.f;
}

void AIHAtmosphere::BeginPlay()
{
	Super::BeginPlay();
	const UIHSettings* S = UIHSettings::Get();
	Look = S->EraLook.IsNull() ? nullptr : S->EraLook.LoadSynchronous();
	if (!Look)
	{
		DefaultLook = NewObject<UIHEraLook>(this);
		Look = DefaultLook;
	}
}

void AIHAtmosphere::ApplyGrade(const FIHGrade& G)
{
	FPostProcessSettings& P = Grade->Settings;
	P.bOverride_ColorSaturation = true;
	P.ColorSaturation = FVector4(G.Saturation, G.Saturation, G.Saturation, 1.f);
	P.bOverride_ColorContrast = true;
	P.ColorContrast = FVector4(G.Contrast, G.Contrast, G.Contrast, 1.f);
	P.bOverride_SceneColorTint = true;
	P.SceneColorTint = G.Tint;
	P.bOverride_WhiteTemp = true;
	P.WhiteTemp = G.WhiteTemp;
	P.bOverride_VignetteIntensity = true;
	P.VignetteIntensity = G.Vignette;
	P.bOverride_FilmGrainIntensity = true;
	P.FilmGrainIntensity = G.FilmGrain;
	P.bOverride_BloomIntensity = true;
	P.BloomIntensity = G.Bloom;
	UTexture* Lut = G.Lut.IsNull() ? nullptr : G.Lut.LoadSynchronous();
	P.bOverride_ColorGradingLUT = Lut != nullptr;
	P.ColorGradingLUT = Lut;
	P.bOverride_ColorGradingIntensity = Lut != nullptr;
	P.ColorGradingIntensity = G.LutIntensity;
	// Auto exposure stays free; night is pulled down so it reads as night, not grey day.
	P.bOverride_AutoExposureBias = true;
	P.AutoExposureBias = -1.5f * NightAlpha;
}

void AIHAtmosphere::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UIHSimSubsystem* Sim = UIHSimSubsystem::Get(this);
	const EIHPhase Phase = Sim ? Sim->GetPhase() : EIHPhase::Boot;

	// The visual day (UIHSettings::VisualDaySimDays sim days), from 5 AM. The clock holds still in
	// the death and time-skip beats (golden hour for the death, dusk for the skip).
	if (HourOverride >= 0.f)
	{
		Hour = HourOverride;
	}
	else if (Phase == EIHPhase::Living && Sim)
	{
		Hour = Sim->GetDate().Hour;
	}
	else if (Phase == EIHPhase::Dying || Phase == EIHPhase::TimeSkip)
	{
		Hour = FMath::FInterpTo(Hour, Phase == EIHPhase::Dying ? 18.2f : 19.2f, DeltaSeconds, 0.8f);
	}

	// Sun arc: up at 6, peak at noon, down at 18.
	const float DayT = (Hour - 6.f) / 12.f;
	const float Elevation = FMath::Sin(DayT * UE_PI) * 58.f; // degrees; negative at night
	const float Azimuth = -90.f + DayT * 180.f;
	Sun->SetWorldRotation(FRotator(-FMath::Max(Elevation, -8.f), Azimuth, 0.f));
	NightAlpha = FMath::Clamp((-Elevation + 4.f) / 14.f, 0.f, 1.f);
	const float SunUp = 1.f - NightAlpha;

	Sun->SetIntensity(Look->SunLux * SunUp);
	// Warm low sun, white high sun.
	const float Low = 1.f - FMath::Clamp(Elevation / 30.f, 0.f, 1.f);
	Sun->SetLightColor(FMath::Lerp(FLinearColor(1.f, 0.97f, 0.92f), FLinearColor(1.f, 0.62f, 0.36f), Low));
	Moon->SetWorldRotation(FRotator(-35.f, Azimuth + 180.f, 0.f));
	Moon->SetIntensity(Look->MoonLux * NightAlpha);
	Moon->SetLightColor(Look->MoonColor);
	SkyLight->SetIntensity(FMath::Lerp(Look->SkyIntensityDay, Look->SkyIntensityNight, NightAlpha));
	Fog->SetFogDensity(Look->FogDensity * (1.f + NightAlpha * 0.6f));

	// Grade: this life's grade (by the gap since the last life; world art's GapGrades), or the era by year,
	// pulled toward grey when the town is run down; then the death and time-skip beats on top.
	const bool bLive = Sim && Sim->HasRun() && Phase != EIHPhase::TimeSkip;
	const int32 Year = bLive ? Sim->GetDate().Year : 0;
	const int32 Life = bLive ? Sim->GetPlayerLife().LifeNumber : (Sim ? Sim->GetLastLife().LifeNumber : 1);
	const int32 Gap = Sim ? Sim->GetCurrentLifeGapYears() : 0;
	const float Upkeep = Sim ? Sim->GetTownUpkeep() : 1.f;
	FIHGrade G = Look->GradeForLife(FMath::Max(1, Life), Gap, Year);
	G.Saturation *= 1.f - Look->UpkeepDesaturation * (1.f - Upkeep);
	const float SkipTarget = Phase == EIHPhase::TimeSkip ? 1.f : 0.f;
	const float DyingTarget = Phase == EIHPhase::Dying ? 1.f : 0.f;
	SmoothedSkip = FMath::FInterpTo(SmoothedSkip, SkipTarget, DeltaSeconds, 1.2f);
	SmoothedDying = FMath::FInterpTo(SmoothedDying, DyingTarget, DeltaSeconds, 0.7f);
	G = FIHGrade::Lerp(G, Look->TimeSkipGrade, SmoothedSkip);
	G = FIHGrade::Lerp(G, Look->DyingGrade, SmoothedDying);
	ApplyGrade(G);

	const float Season = bLive ? FMath::Fmod(float(Sim->GetDate().Week) / 13.f, 4.f) : 0.f;
	WriteWorldParameters(Season, Upkeep, Sim && Sim->HasEchoes());

	OnAtmosphereUpdated(Hour, NightAlpha);
}

void AIHAtmosphere::WriteWorldParameters(float Season, float Upkeep, bool bEcho)
{
	if (!WorldParams)
	{
		if (bTriedWorldParams) return;
		bTriedWorldParams = true;
		const UIHSettings* S = UIHSettings::Get();
		WorldParams = S->WorldParameters.IsNull() ? nullptr : S->WorldParameters.LoadSynchronous();
		if (!WorldParams)
		{
			UE_LOG(LogItsHistory, Log, TEXT("No %s yet; world materials get no Night/Upkeep."), *S->WorldParameters.ToString());
			return;
		}
	}
	UObject* Ctx = this;
	UKismetMaterialLibrary::SetScalarParameterValue(Ctx, WorldParams, TEXT("Night"), NightAlpha);
	UKismetMaterialLibrary::SetScalarParameterValue(Ctx, WorldParams, TEXT("Snow"), Snow);
	UKismetMaterialLibrary::SetScalarParameterValue(Ctx, WorldParams, TEXT("Wet"), Wet);
	UKismetMaterialLibrary::SetScalarParameterValue(Ctx, WorldParams, TEXT("Season"), Season);
	UKismetMaterialLibrary::SetScalarParameterValue(Ctx, WorldParams, TEXT("Upkeep"), Upkeep);
	UKismetMaterialLibrary::SetScalarParameterValue(Ctx, WorldParams, TEXT("EchoActive"), bEcho ? 1.f : 0.f);
}
