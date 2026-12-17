#include "IHVfxDirector.h"

#include "IHAtmosphere.h"
#include "IHBuildingActor.h"
#include "IHCharacter.h"
#include "IHCinematicsSubsystem.h"
#include "IHLightingAtmosphere.h"
#include "IHSimSubsystem.h"
#include "IHVfxSubsystem.h"
#include "IHWhereabouts.h"
#include "ItsHistorySim.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/MeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "Lib/IHVfxInclude.h"
IH_VFX_BEGIN
#include "ItsHistoryVFX/Effects.h"
IH_VFX_END

namespace
{
	// Weather and season stand-ins until Lighting's module lands (and for shots).
	// Negative = off (use the world's value).
	TAutoConsoleVariable<float> CVarRain(TEXT("ih.vfx.Rain"), -1.f, TEXT("VFX: falling rain 0..1 (negative = from Lighting)."));
	TAutoConsoleVariable<float> CVarSnow(TEXT("ih.vfx.Snow"), -1.f, TEXT("VFX: falling snow 0..1 (negative = from Lighting / AIHAtmosphere::Snow)."));
	TAutoConsoleVariable<float> CVarFog(TEXT("ih.vfx.Fog"), -1.f, TEXT("VFX: fog 0..1 (negative = from Lighting)."));
	TAutoConsoleVariable<float> CVarWind(TEXT("ih.vfx.Wind"), -1.f, TEXT("VFX: wind 0..1 (negative = from Lighting, else 0.3)."));
	TAutoConsoleVariable<float> CVarWindDir(TEXT("ih.vfx.WindDir"), -1.f, TEXT("VFX: wind direction in degrees, 0 = +X, counter-clockwise (negative = from Lighting)."));
	TAutoConsoleVariable<float> CVarSeason(TEXT("ih.vfx.Season"), -1.f, TEXT("VFX: season 0..4 (0 spring, 1 summer, 2 autumn, 3 winter; negative = from the sim)."));
	TAutoConsoleVariable<float> CVarSnowCover(TEXT("ih.vfx.SnowCover"), -1.f, TEXT("VFX: lying snow 0..1 for roof drift (negative = from Lighting)."));
	TAutoConsoleVariable<float> CVarFalls(TEXT("ih.vfx.Falls"), -1.f, TEXT("VFX: Falls spray, mist and foam 0..1 together (negative = from Lighting)."));
	TAutoConsoleVariable<float> CVarWet(TEXT("ih.vfx.Wet"), -1.f, TEXT("VFX: wet surfaces 0..1 for eave drips (negative = from Lighting)."));
	TAutoConsoleVariable<float> CVarPuddles(TEXT("ih.vfx.Puddles"), -1.f, TEXT("VFX: puddles 0..1 for rain ripples (negative = from Lighting)."));
	TAutoConsoleVariable<int32> CVarEnable(TEXT("ih.vfx.Enable"), 1, TEXT("VFX: 0 hides every VFX studio effect."));

	const TCHAR* LitPath = TEXT("/Game/ItsHistory/VFX/Materials/M_ITH_VfxLit.M_ITH_VfxLit");
	const TCHAR* SoftPath = TEXT("/Game/ItsHistory/VFX/Materials/M_ITH_VfxSoft.M_ITH_VfxSoft");
	const TCHAR* EchoPath = TEXT("/Game/ItsHistory/VFX/Materials/M_ITH_EchoOverlay.M_ITH_EchoOverlay");
	const TCHAR* RainbowPath = TEXT("/Game/ItsHistory/VFX/Materials/M_ITH_VfxRainbow.M_ITH_VfxRainbow");
	const TCHAR* RingPath = TEXT("/Game/ItsHistory/VFX/Materials/M_ITH_VfxRing.M_ITH_VfxRing");
	// Our own copy (ith_vfx_build) is always cooked; the engine plane is the editor fallback.
	const TCHAR* QuadPath = TEXT("/Game/ItsHistory/VFX/Meshes/SM_ITH_VfxQuad.SM_ITH_VfxQuad");
	const TCHAR* EnginePlanePath = TEXT("/Engine/BasicShapes/Plane.Plane");

	constexpr float ScanSeconds = 0.5f;

	// Strength for the sim's echo flags (the UE views carry flags, not strengths).
	constexpr int32 StrengthPastLifeHome = 80;
	constexpr int32 StrengthRemembers = 70;
	constexpr int32 StrengthDescendant = 55;

	bool UsesLit(ihv::Kind K) { return K == ihv::Kind::Leaves || K == ihv::Kind::Petals; }

	FLinearColor ToLinear(const ihv::Rgb& C, double Alpha)
	{
		// Authored as sRGB hex: convert like FLinearColor::FromSRGBColor.
		const FColor S(uint8(FMath::Clamp(C.r * 255.0 + 0.5, 0.0, 255.0)), uint8(FMath::Clamp(C.g * 255.0 + 0.5, 0.0, 255.0)), uint8(FMath::Clamp(C.b * 255.0 + 0.5, 0.0, 255.0)));
		FLinearColor L = FLinearColor::FromSRGBColor(S);
		L.A = float(Alpha);
		return L;
	}
}

AIHVfxDirector::AIHVfxDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork; // after the camera has moved
	SetCanBeDamaged(false);
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	LitMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(LitPath));
	SoftMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(SoftPath));
	EchoMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(EchoPath));
	RainbowMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(RainbowPath));
	RingMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(RingPath));
	QuadMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(QuadPath));
}

AIHVfxDirector* AIHVfxDirector::Get(const UObject* WorldContext)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UIHVfxSubsystem* Sub = World ? World->GetSubsystem<UIHVfxSubsystem>() : nullptr;
	return Sub ? Sub->GetDirector() : nullptr;
}

void AIHVfxDirector::SetSkipFrame(const FIHVfxSkipFrame& Frame)
{
	ExternalSkip = Frame;
	ExternalSkipAt = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
}

void AIHVfxDirector::BeginPlay()
{
	Super::BeginPlay();
	if (const UIHSimSubsystem* Sim = UIHSimSubsystem::Get(this))
	{
		Seed = uint64(uint32(Sim->GetSeed())) + 1;
	}
	ReadFallsLandmark();
	LoadAssets();
	if (UIHCinematicsSubsystem* Cine = GetWorld()->GetSubsystem<UIHCinematicsSubsystem>())
	{
		Cine->OnSkipFrame.AddDynamic(this, &AIHVfxDirector::HandleSkipFrame);
		Cine->OnDyingFrame.AddDynamic(this, &AIHVfxDirector::HandleDyingFrame);
	}
}

void AIHVfxDirector::HandleSkipFrame(const FIHSkipFrame& Frame)
{
	FIHVfxSkipFrame F;
	F.SequenceAlpha = Frame.SequenceAlpha;
	F.YearsProgress = Frame.YearsProgress;
	F.GapYears = Frame.GapYears;
	F.SeasonPhase = Frame.SeasonPhase;
	F.EchoWeight = Frame.EchoWeight;
	F.Fade = Frame.Fade;
	F.bLoop = Frame.Kind == EIHSkipKind::Loop;
	F.bRunEnd = Frame.Kind == EIHSkipKind::RunEnd;
	SetSkipFrame(F);
}

void AIHVfxDirector::HandleDyingFrame(float Alpha)
{
	DyingAlpha = Alpha;
	DyingAt = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
}

void AIHVfxDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UWorld* World = GetWorld())
	{
		if (UIHCinematicsSubsystem* Cine = World->GetSubsystem<UIHCinematicsSubsystem>())
		{
			Cine->OnSkipFrame.RemoveAll(this);
			Cine->OnDyingFrame.RemoveAll(this);
		}
	}
	for (TPair<TWeakObjectPtr<AActor>, FEchoState>& E : Echoes) ClearEcho(E.Value);
	Echoes.Reset();
	Super::EndPlay(Reason);
}

void AIHVfxDirector::LoadAssets()
{
	LitMat = LitMaterial.IsNull() ? nullptr : LitMaterial.LoadSynchronous();
	SoftMat = SoftMaterial.IsNull() ? nullptr : SoftMaterial.LoadSynchronous();
	EchoMat = EchoMaterial.IsNull() ? nullptr : EchoMaterial.LoadSynchronous();
	UStaticMesh* Quad = QuadMesh.IsNull() ? nullptr : QuadMesh.LoadSynchronous();
	if (!Quad)
	{
		Quad = LoadObject<UStaticMesh>(nullptr, EnginePlanePath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	if (!LitMat || !SoftMat || !EchoMat)
	{
		UE_LOG(LogItsHistory, Warning, TEXT("VFX: materials missing (run Game/Scripts/ith_vfx_build.py): lit=%d soft=%d echo=%d. Particles are hidden until they exist."),
			LitMat ? 1 : 0, SoftMat ? 1 : 0, EchoMat ? 1 : 0);
	}

	auto MakeField = [this, Quad](const TCHAR* Name, UMaterialInterface* Mat)
	{
		UInstancedStaticMeshComponent* Ism = NewObject<UInstancedStaticMeshComponent>(this, Name);
		Ism->SetupAttachment(RootComponent);
		Ism->SetMobility(EComponentMobility::Movable);
		Ism->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Ism->SetCanEverAffectNavigation(false);
		Ism->SetCastShadow(false);
		Ism->bReceivesDecals = false;
		Ism->SetNumCustomDataFloats(5);
		Ism->SetStaticMesh(Quad);
		if (Mat) Ism->SetMaterial(0, Mat);
		Ism->SetVisibility(Mat != nullptr && Quad != nullptr);
		// Particles fill a box around the camera: never cull the component by its bounds.
		Ism->SetBoundsScale(100.f);
		Ism->RegisterComponent();
		return Ism;
	};

	Fields.Reset();
	for (int32 K = 0; K < ihv::kKindCount; ++K)
	{
		const ihv::Kind Kind = ihv::Kind(K);
		const FString Name = FString(TEXT("Vfx_")) + ANSI_TO_TCHAR(ihv::kindName(Kind));
		Fields.Add(MakeField(*Name, UsesLit(Kind) ? LitMat.Get() : SoftMat.Get()));
	}
	SmokeField = MakeField(TEXT("Vfx_chimney_smoke"), SoftMat);
	BreathField = MakeField(TEXT("Vfx_breath"), SoftMat);
	MoteField = MakeField(TEXT("Vfx_echo_motes"), SoftMat);
	DustField = MakeField(TEXT("Vfx_foot_dust"), SoftMat);
	// Ripples need the ring material (older material builds: no ripples, the rest still works).
	UMaterialInterface* RingMat = RingMaterial.IsNull() ? nullptr : RingMaterial.LoadSynchronous();
	WetFields.Reset();
	WetFields.Add(MakeField(TEXT("Vfx_rain_splash"), SoftMat));
	WetFields.Add(MakeField(TEXT("Vfx_puddle_ripple"), RingMat));
	WetFields.Add(MakeField(TEXT("Vfx_snow_settle"), SoftMat));
	DripField = MakeField(TEXT("Vfx_eave_drips"), SoftMat);
	FallsFields.Reset();
	FallsFields.Add(MakeField(TEXT("Vfx_falls_spray"), SoftMat));
	FallsFields.Add(MakeField(TEXT("Vfx_falls_mist"), SoftMat));
	FallsFields.Add(MakeField(TEXT("Vfx_falls_foam"), SoftMat));

	// The rainbow: optional (older material builds lack it), hidden until it shows.
	UMaterialInterface* RainbowMat = RainbowMaterial.IsNull() ? nullptr : RainbowMaterial.LoadSynchronous();
	RainbowQuad = NewObject<UStaticMeshComponent>(this, TEXT("Vfx_falls_rainbow"));
	RainbowQuad->SetupAttachment(RootComponent);
	RainbowQuad->SetMobility(EComponentMobility::Movable);
	RainbowQuad->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RainbowQuad->SetCanEverAffectNavigation(false);
	RainbowQuad->SetCastShadow(false);
	RainbowQuad->bReceivesDecals = false;
	RainbowQuad->SetStaticMesh(Quad);
	RainbowMid = RainbowMat ? UMaterialInstanceDynamic::Create(RainbowMat, this) : nullptr;
	if (RainbowMid) RainbowQuad->SetMaterial(0, RainbowMid);
	RainbowQuad->SetVisibility(false);
	RainbowQuad->RegisterComponent();
}

AIHVfxDirector::FMoment AIHVfxDirector::ReadMoment() const
{
	FMoment M;
	UWorld* World = GetWorld();
	if (APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		M.Camera = Cam->GetCameraLocation();
	}
	M.Player = M.Camera;

	float AtmosphereSnow = 0.f;
	for (TActorIterator<AIHAtmosphere> It(World); It; ++It)
	{
		M.Hour = It->GetHour();
		M.Night = It->GetNightAlpha();
		AtmosphereSnow = It->Snow;
		break;
	}

	const UIHSimSubsystem* Sim = UIHSimSubsystem::Get(this);
	const bool bLive = Sim && Sim->HasRun() && Sim->GetPhase() != EIHPhase::TimeSkip;
	// Same season reading as AIHAtmosphere::WriteWorldParameters; held through
	// the skip (the sim runs on a worker then, so its date is not read).
	M.Season = bLive ? FMath::Fmod(float(Sim->GetDate().Week) / 13.f, 4.f) : LastLiveSeason;
	M.Upkeep = Sim ? Sim->GetTownUpkeep() : 1.0;

	M.Rain = 0.0;
	M.Snow = AtmosphereSnow;
	M.Fog = 0.0;
	M.Wind = 0.3;
	M.WindDirDeg = 30.0;
	if (const AIHLightingAtmosphere* Lgt = AIHLightingAtmosphere::Get(this))
	{
		const FIHLightState& L = Lgt->GetLightState();
		M.Rain = L.Rain;
		M.Snow = L.Snow;
		M.Fog = L.Fog;
		M.Wind = L.Wind;
		M.WindDirDeg = L.WindDirDeg;
		M.SnowCover = L.SnowCover;
		M.Wet = L.Wet;
		M.Puddles = L.Puddles;
		M.LightningFlash = L.LightningFlash;
		M.Hour = L.Hour;
		M.Night = L.NightAlpha;
		// Lighting's season is the one the foliage and ground show: match it.
		if (bLive) M.Season = L.Season;
#if IHV_LGT_AIRTEMP
		M.AirTempC = L.AirTempC;
		M.bHasAirTemp = true;
#endif
#if IHV_LGT_WATER
		const FIHWaterState& W = Lgt->GetWaterState();
		M.FallsSpray = W.Spray;
		M.FallsMist = W.Mist;
		M.FallsFoam = W.Foam;
		M.FallsFlow = W.FallsFlow;
		M.FallsIce = W.FallsIce;
		M.FallsRainbow = W.Rainbow;
		M.RainbowAzimuthDeg = W.RainbowAzimuthDeg;
		M.MistColor = W.MistColor;
#endif
	}
	{
		const float F = CVarFalls.GetValueOnGameThread();
		if (F >= 0.f)
		{
			M.FallsSpray = M.FallsMist = M.FallsFoam = F;
			M.FallsFlow = 1.0;
			M.FallsIce = 0.0;
		}
	}
	auto Over = [](const TAutoConsoleVariable<float>& V, double& Into) { const float F = V.GetValueOnGameThread(); if (F >= 0.f) Into = F; };
	Over(CVarRain, M.Rain);
	Over(CVarSnow, M.Snow);
	Over(CVarFog, M.Fog);
	Over(CVarWind, M.Wind);
	Over(CVarWindDir, M.WindDirDeg);
	Over(CVarSeason, M.Season);
	Over(CVarSnowCover, M.SnowCover);
	Over(CVarWet, M.Wet);
	Over(CVarPuddles, M.Puddles);
	return M;
}

bool AIHVfxDirector::CurrentSkipFrame(FIHVfxSkipFrame& Out) const
{
	const double Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
	if (Now - ExternalSkipAt < 0.25)
	{
		Out = ExternalSkip;
		return true;
	}
	const UIHSimSubsystem* Sim = UIHSimSubsystem::Get(this);
	if (!Sim || Sim->GetPhase() != EIHPhase::TimeSkip) return false;

	// Stand-in until Cinematics' OnSkipFrame lands: shape the same numbers from the phase clock.
	const float A = Sim->GetPhaseAlpha();
	const FIHTimeSkipView& Skip = Sim->GetLastTimeSkip();
	Out = FIHVfxSkipFrame();
	Out.SequenceAlpha = A;
	Out.GapYears = Skip.GapYears;
	Out.bLoop = !Skip.CausalRule.IsEmpty();
	Out.YearsProgress = Out.bLoop ? 0.f : FMath::SmoothStep(0.2f, 0.8f, A);
	const float Years = float(FMath::Min(Skip.GapYears, 12));
	Out.SeasonPhase = float(SkipStartSeason) + Out.YearsProgress * Years * 4.f;
	Out.EchoWeight = FMath::SmoothStep(0.f, 0.15f, A) * (1.f - FMath::SmoothStep(0.85f, 1.f, A));
	return true;
}

void AIHVfxDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const bool bEnabled = CVarEnable.GetValueOnGameThread() != 0;
	for (UInstancedStaticMeshComponent* F : Fields)
	{
		if (F) F->SetHiddenInGame(!bEnabled);
	}
	if (SmokeField) SmokeField->SetHiddenInGame(!bEnabled);
	if (BreathField) BreathField->SetHiddenInGame(!bEnabled);
	if (MoteField) MoteField->SetHiddenInGame(!bEnabled);
	if (DustField) DustField->SetHiddenInGame(!bEnabled);
	if (DripField) DripField->SetHiddenInGame(!bEnabled);
	for (UInstancedStaticMeshComponent* F : WetFields)
	{
		if (F) F->SetHiddenInGame(!bEnabled);
	}
	if (RainbowQuad) RainbowQuad->SetHiddenInGame(!bEnabled);
	for (UInstancedStaticMeshComponent* F : FallsFields)
	{
		if (F) F->SetHiddenInGame(!bEnabled);
	}
	if (!bEnabled)
	{
		if (!bEffectsHidden)
		{
			for (TPair<TWeakObjectPtr<AActor>, FEchoState>& E : Echoes) ClearEcho(E.Value);
			Echoes.Reset();
			EchoMids.Reset();
			bEffectsHidden = true;
		}
		return;
	}
	if (bEffectsHidden)
	{
		bEffectsHidden = false;
		ScanAt = -100.0; // rescan now: echoes come back
	}

	const double Time = GetWorld()->GetTimeSeconds();
	const FMoment M = ReadMoment();
	{
		const UIHSimSubsystem* Sim = UIHSimSubsystem::Get(this);
		if (Sim && Sim->HasRun() && Sim->GetPhase() != EIHPhase::TimeSkip) LastLiveSeason = M.Season;
	}

	FIHVfxSkipFrame Frame;
	const bool bSkipping = CurrentSkipFrame(Frame);
	if (bSkipping && !bWasSkipping) SkipStartSeason = M.Season;
	bWasSkipping = bSkipping;

	ihv::TimeSkipLayer L;
	// Hold the last dying layer for the whole Dying phase (and its frames), so the
	// world doesn't snap back between the last dying frame and the first skip frame.
	const UIHSimSubsystem* PhaseSim = UIHSimSubsystem::Get(this);
	const bool bDyingPhase = PhaseSim && PhaseSim->GetPhase() == EIHPhase::Dying;
	const bool bDying = !bSkipping && DyingAt > -50.0 && (bDyingPhase || GetWorld()->GetRealTimeSeconds() - DyingAt < 0.25);
	if (!bDying && !bDyingPhase && !bSkipping && GetWorld()->GetRealTimeSeconds() - DyingAt >= 0.25) DyingAt = -100.0;
	if (bSkipping)
	{
		ihv::SkipFrame F;
		F.sequenceAlpha = Frame.SequenceAlpha;
		F.yearsProgress = Frame.YearsProgress;
		F.gapYears = Frame.GapYears;
		F.seasonPhase = Frame.SeasonPhase;
		F.echoWeight = Frame.EchoWeight;
		F.fade = Frame.Fade;
		F.loop = Frame.bLoop;
		F.runEnd = Frame.bRunEnd;
		F.reduceMotion = bReduceMotion;
		L = ihv::evaluateTimeSkip(ihv::defaultConfig(), F);
	}
	else if (bDying)
	{
		L = ihv::evaluateDying(ihv::defaultConfig(), DyingAlpha, bReduceMotion);
	}

	if (Time - HomeScanAt >= 5.0)
	{
		HomeScanAt = Time;
		ScanWhoIsHome(M);
	}
	if (Time - ScanAt >= ScanSeconds)
	{
		ScanAt = Time;
		Scan(M);
	}

	double Breath = 0.0;
	int32 Count = UpdateFields(M, Time, Breath, bSkipping, L.season, L.seasonBlur, L.ambientScale, L.dust, L.emberCount, L.emberAlpha);
	Count += UpdateSmoke(M, Time, bSkipping);
	Count += UpdateBreath(M, Time, (bSkipping || bDying) ? 0.0 : Breath);
	Count += UpdateFalls(M, Time);
	Count += UpdateFootDust(M, Time, bSkipping || bDying);
	Count += UpdateWet(M, Time, bSkipping || bDying);
	Count += UpdateEchoes(M, Time);
	LastParticleCount = Count;
}

int32 AIHVfxDirector::UpdateFields(const FMoment& M, double Time, double& OutBreath, bool bLayerSeason, double LayerSeason, double LayerBlur, double LayerScale, double LayerDust, int32 EmberCount, double EmberAlpha)
{
	const ihv::Config& C = ihv::defaultConfig();
	ihv::Scene S;
	S.season = bLayerSeason ? LayerSeason : M.Season;
	S.hour = M.Hour;
	S.night = M.Night;
	S.upkeep = M.Upkeep;
	S.weather.rain = M.Rain;
	S.weather.snow = M.Snow;
	S.weather.fog = M.Fog;
	S.weather.wind = M.Wind;
	S.weather.windDirDeg = M.WindDirDeg;
	S.weather.snowCover = M.SnowCover;
	S.weather.hasAirTemp = M.bHasAirTemp;
	S.weather.airTempC = M.AirTempC;
	S.quality = Quality;
	S.seasonBlur = LayerBlur;
	S.ambientScale = LayerScale;
	const ihv::Ambient A = ihv::evaluateAmbient(C, S);
	OutBreath = A.breath;

	TArray<FTransform> Xf;
	TArray<FLinearColor> Col;
	TArray<float> Emi;
	std::vector<ihv::Particle> Ps;
	int32 Total = 0;
	for (int32 K = 0; K < ihv::kKindCount && K < Fields.Num(); ++K)
	{
		UInstancedStaticMeshComponent* Ism = Fields[K];
		if (!Ism) continue;
		const ihv::Kind Kind = ihv::Kind(K);
		int32 N = A.fields[K].count;
		double AlphaScale = 1.0;
		if (Kind == ihv::Kind::Dust && LayerDust > 0.0)
		{
			N += int32(LayerDust * C.fields[K].maxCount * C.quality.scale[FMath::Clamp(Quality, 0, 3)]);
		}
		if (Kind == ihv::Kind::Embers)
		{
			N = EmberCount;
			AlphaScale = EmberAlpha;
		}
		if (!Ism->IsVisible()) N = 0;
		ihv::evaluateField(C, Kind, N, Seed, Time, M.Camera.X, M.Camera.Y, M.Camera.Z, A.windX, A.windY, Ps);

		Xf.Reset(int32(Ps.size()));
		Col.Reset(int32(Ps.size()));
		Emi.Reset(int32(Ps.size()));
		// A lightning flash lights the rain for an instant.
		const double Flash = Kind == ihv::Kind::Rain ? 3.0 * M.LightningFlash : 0.0;
		for (const ihv::Particle& P : Ps)
		{
			FQuat Q = FRotator(P.pitch, P.yaw, P.billboard ? 0.0 : P.roll).Quaternion();
			if (P.billboard && P.roll != 0.0)
			{
				// Lean about the facing axis (toward the camera), after facing.
				const FVector Facing = FRotator(0.0, P.yaw, 0.0).Vector();
				Q = FQuat(Facing, FMath::DegreesToRadians(P.roll)) * Q;
			}
			Xf.Add(FTransform(Q, FVector(P.x, P.y, P.z), FVector(P.scaleX, P.scaleY, 1.0)));
			Col.Add(ToLinear(P.colour, P.alpha * AlphaScale));
			Emi.Add(float(P.emissive + Flash));
		}
		WriteInstances(Ism, Xf, Col, Emi);
		Total += Xf.Num();
	}
	return Total;
}

void AIHVfxDirector::Scan(const FMoment& M)
{
	UWorld* World = GetWorld();
	for (TPair<TWeakObjectPtr<AActor>, FEchoState>& E : Echoes) E.Value.bLive = false;
	EchoMids.Reset();

	auto Mark = [this](AActor* Actor, uint64 Id, int32 Strength, int32 Kind)
	{
		if (!EchoMat) return;
		FEchoState& S = Echoes.FindOrAdd(Actor);
		S.bLive = true;
		S.Id = Id;
		S.Strength = Strength;
		S.Kind = Kind;
		UMaterialInstanceDynamic* Mid = S.Mid.Get();
		if (!Mid)
		{
			Mid = UMaterialInstanceDynamic::Create(EchoMat, this);
			const ihv::Rgb C = ihv::hexToRgb(ihv::defaultConfig().echo.colour.c_str());
			Mid->SetVectorParameterValue(TEXT("EchoColour"), ToLinear(C, 1.0));
			Mid->SetScalarParameterValue(TEXT("EchoIntensity"), 0.f);
			S.Mid = Mid;
		}
		EchoMids.Add(Mid);
		// Re-collect every scan: actors rebuild their parts (wear stages, kits).
		TArray<UMeshComponent*> Meshes;
		Actor->GetComponents<UMeshComponent>(Meshes);
		S.Meshes.Reset();
		for (UMeshComponent* Mesh : Meshes)
		{
			// Skip flat parts (lot, paths, markers): the glow belongs on the thing itself.
			if (Mesh->IsA<UInstancedStaticMeshComponent>() || Mesh->Bounds.BoxExtent.Z < 25.f) continue;
			if (Mesh->GetOverlayMaterial() != Mid) Mesh->SetOverlayMaterial(Mid);
			S.Meshes.Add(Mesh);
		}
	};

	Chimneys.Reset();
	Eaves.Reset();
	const double EaveRange2 = FMath::Square(ihv::defaultConfig().wet.dripMaxDistanceCm + 1500.0);
	for (TActorIterator<AIHBuildingActor> It(World); It; ++It)
	{
		AIHBuildingActor* B = *It;
		const FIHBuildingView& V = B->GetView();
		if (V.bPastLifeHome) Mark(B, uint64(V.Id) + 1, StrengthPastLifeHome, int32(ihv::EchoKind::Building));

		FChimney Ch;
		Ch.Id = uint64(V.Id) + 1;
		Ch.bOccupied = V.Residents > 0 && V.Stage != EIHBuildingStage::Ruin && V.Stage != EIHBuildingStage::EmptyLot;
		Ch.bHasChimney = B->Kind == EIHBuildingKind::House;
		Ch.Condition = V.Condition;
		if (const float* Share = HomeShare.Find(V.Id)) Ch.HomeShare = *Share;
		// Art kits mark the flue with a component tagged "Chimney"; the placeholder uses the roof's top.
		bool bTagged = false;
		TArray<USceneComponent*> Scene;
		B->GetComponents<USceneComponent>(Scene);
		for (USceneComponent* SC : Scene)
		{
			if (SC->ComponentHasTag(TEXT("Chimney")))
			{
				Ch.Top = SC->GetComponentLocation();
				bTagged = true;
				break;
			}
		}
		if (!bTagged)
		{
			FVector Origin, Extent;
			B->GetActorBounds(true, Origin, Extent);
			Ch.Top = FVector(Origin.X + Extent.X * 0.3, Origin.Y + Extent.Y * 0.15, Origin.Z + Extent.Z);
		}
		if (Ch.bHasChimney) Chimneys.Add(Ch);

		// Eaves: where the roof meets the top of the walls, front and back (lots:
		// frontage along local X). Only houses with a body and a roof standing;
		// art kits without parts named Body/Roof get no drips.
		const bool bRoofed = V.Stage != EIHBuildingStage::EmptyLot && V.Stage != EIHBuildingStage::Ruin;
		if (bRoofed && FVector::DistSquared(B->GetActorLocation(), M.Camera) < EaveRange2)
		{
			UStaticMeshComponent* BodyPart = nullptr;
			UStaticMeshComponent* RoofPart = nullptr;
			TArray<UStaticMeshComponent*> Parts;
			B->GetComponents<UStaticMeshComponent>(Parts);
			for (UStaticMeshComponent* P : Parts)
			{
				if (!P->GetStaticMesh() || !P->IsVisible()) continue;
				if (P->GetFName() == TEXT("Body")) BodyPart = P;
				else if (P->GetFName() == TEXT("Roof")) RoofPart = P;
			}
			if (BodyPart && RoofPart)
			{
				// Parts hang off the actor root: their relative transforms are actor-local.
				const FBox BodyBox = BodyPart->GetStaticMesh()->GetBoundingBox().TransformBy(BodyPart->GetRelativeTransform());
				const FBox RoofBox = RoofPart->GetStaticMesh()->GetBoundingBox().TransformBy(RoofPart->GetRelativeTransform());
				const FTransform T = B->GetActorTransform();
				const double Z = BodyBox.Min.Z + (BodyBox.Max.Z - BodyBox.Min.Z) * ihv::defaultConfig().wet.eaveHeightShare;
				for (int32 Side = 0; Side < 2; ++Side)
				{
					// Drip line: the roof's overhang edge, at least a hand's width out from the wall.
					const double Y = Side == 0 ? FMath::Min(RoofBox.Min.Y, BodyBox.Min.Y - 8.0) : FMath::Max(RoofBox.Max.Y, BodyBox.Max.Y + 8.0);
					FEave E;
					E.Start = T.TransformPosition(FVector(BodyBox.Min.X, Y, Z));
					const FVector End = T.TransformPosition(FVector(BodyBox.Max.X, Y, Z));
					E.Length = float(FVector::Dist(E.Start, End));
					E.Dir = (End - E.Start).GetSafeNormal();
					E.Id = (uint64(V.Id) + 1) * 2 + uint64(Side);
					if (E.Length > 100.f) Eaves.Add(E);
				}
			}
		}
	}

	for (TActorIterator<AIHCharacter> It(World); It; ++It)
	{
		AIHCharacter* P = *It;
		const FIHPersonView& V = P->GetPersonView();
		if (V.bIsPlayer) continue;
		const int32 Strength = V.bRemembersPastSelf ? StrengthRemembers : (V.bDescendantOfPastSelf ? StrengthDescendant : 0);
		if (Strength > 0) Mark(P, uint64(V.Id) + 1000003, Strength, int32(ihv::EchoKind::Person));
	}

	for (auto It = Echoes.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || !It.Value().bLive)
		{
			ClearEcho(It.Value());
			It.RemoveCurrent();
		}
	}
}

void AIHVfxDirector::ClearEcho(FEchoState& State)
{
	for (const TWeakObjectPtr<UMeshComponent>& Mesh : State.Meshes)
	{
		if (Mesh.IsValid() && Mesh->GetOverlayMaterial() == State.Mid.Get()) Mesh->SetOverlayMaterial(nullptr);
	}
	State.Meshes.Reset();
	State.Mid.Reset();
}

int32 AIHVfxDirector::UpdateEchoes(const FMoment& M, double Time)
{
	const ihv::Config& C = ihv::defaultConfig();
	TArray<FTransform> Xf;
	TArray<FLinearColor> Col;
	TArray<float> Emi;
	std::vector<ihv::Puff> Motes;
	const ihv::Rgb Amber = ihv::hexToRgb(C.echo.colour.c_str());
	const bool bMotes = MoteField && MoteField->IsVisible();
	FVector From = M.Camera;
	for (TActorIterator<AIHCharacter> It(GetWorld()); It; ++It)
	{
		if (It->GetPersonView().bIsPlayer) { From = It->GetActorLocation(); break; }
	}
	for (TPair<TWeakObjectPtr<AActor>, FEchoState>& E : Echoes)
	{
		AActor* Actor = E.Key.Get();
		UMaterialInstanceDynamic* Mid = E.Value.Mid.Get();
		if (!Actor || !Mid) continue;
		ihv::EchoInput In;
		In.strength = E.Value.Strength;
		In.kind = ihv::EchoKind(E.Value.Kind);
		In.objectId = E.Value.Id;
		In.distanceCm = FVector::Dist(From, Actor->GetActorLocation());
		In.timeSec = Time;
		if (E.Value.FirstSeen < 0.0 && In.distanceCm < C.echo.farCm) E.Value.FirstSeen = Time;
		In.secondsSinceSeen = E.Value.FirstSeen < 0.0 ? -1.0 : Time - E.Value.FirstSeen;
		In.reduceMotion = bReduceMotion;
		const ihv::EchoGlow G = ihv::evaluateEcho(C, In);
		Mid->SetScalarParameterValue(TEXT("EchoIntensity"), G.visible ? float(G.intensity) : 0.f);
		Mid->SetScalarParameterValue(TEXT("EchoRim"), float(G.rimWidth));
		if (bMotes && G.visible && G.motesPerSec > 0.0)
		{
			FVector Origin, Extent;
			Actor->GetActorBounds(true, Origin, Extent);
			ihv::echoMotes(C, G, E.Value.Id, Extent.X, Extent.Y, Extent.Z, Time, Motes);
			for (const ihv::Puff& P : Motes)
			{
				const FVector At = Origin + FVector(P.x, P.y, P.z);
				const FRotator Face = FRotator(-90.0, (M.Camera - At).Rotation().Yaw, 0.0);
				Xf.Add(FTransform(Face, At, FVector(P.scale)));
				Col.Add(ToLinear(Amber, P.alpha));
				Emi.Add(float(C.echo.moteEmissive));
			}
		}
	}
	if (MoteField) WriteInstances(MoteField, Xf, Col, Emi);
	return Xf.Num();
}

int32 AIHVfxDirector::UpdateSmoke(const FMoment& M, double Time, bool bSkipping)
{
	if (!SmokeField) return 0;
	const ihv::Config& C = ihv::defaultConfig();
	TArray<FTransform> Xf;
	TArray<FLinearColor> Col;
	TArray<float> Emi;
	std::vector<ihv::Puff> Puffs;
	const double Q = C.quality.scale[FMath::Clamp(Quality, 0, 3)];
	const FVector Cam = M.Camera;
	// Ease each building's who's-home share (it steps when someone leaves or comes
	// home): the fire dies down or catches up over about 20 s, so puffs never snap.
	const double Dt = FMath::Clamp(Time - LastSmokeTime, 0.0, 0.5);
	LastSmokeTime = Time;
	for (FChimney& Ch : Chimneys)
	{
		if (Ch.HomeShare < 0.f)
		{
			HomeEased.Remove(Ch.Id);
			continue;
		}
		float& E = HomeEased.FindOrAdd(Ch.Id, 1.f);
		const float Step = float(Dt / 20.0);
		E = Ch.HomeShare > E ? FMath::Min(Ch.HomeShare, E + Step) : FMath::Max(Ch.HomeShare, E - Step);
	}
	if (!bSkipping && SmokeField->IsVisible())
	{
		for (const FChimney& Ch : Chimneys)
		{
			// Far chimneys are not worth the quads.
			if (FVector::DistSquared(Cam, Ch.Top) > FMath::Square(9000.0)) continue;
			ihv::SmokeInput In;
			In.buildingId = Ch.Id;
			In.occupied = Ch.bOccupied;
			const float* Eased = HomeEased.Find(Ch.Id);
			In.homeShare = Eased ? *Eased : -1.0;
			In.hasChimney = Ch.bHasChimney;
			In.condition = Ch.Condition;
			In.season = M.Season;
			In.hour = M.Hour;
			In.weather.rain = M.Rain;
			In.weather.snow = M.Snow;
			In.weather.fog = M.Fog;
			In.weather.wind = M.Wind;
			In.weather.windDirDeg = M.WindDirDeg;
			const ihv::Smoke S = ihv::evaluateSmoke(C, In);
			if (!S.active) continue;
			// Quality thins the burn rate (whole puffs), never the list: the list is newest first.
			ihv::Smoke Thinned = S;
			Thinned.puffsPerSec *= Q;
			ihv::smokePuffs(C, Thinned, Ch.Id, Time, Puffs);
			for (int32 i = 0; i < int32(Puffs.size()); ++i)
			{
				const ihv::Puff& P = Puffs[size_t(i)];
				const FVector At = Ch.Top + FVector(P.x, P.y, P.z);
				// Billboard: quad normal (+Z) turned to face the camera.
				const FRotator Face = FRotator(-90.0, (Cam - At).Rotation().Yaw, 0.0);
				Xf.Add(FTransform(Face, At, FVector(P.scale)));
				Col.Add(ToLinear(S.colour, P.alpha));
				Emi.Add(0.f);
			}
		}
	}
	WriteInstances(SmokeField, Xf, Col, Emi);
	return Xf.Num();
}

int32 AIHVfxDirector::UpdateBreath(const FMoment& M, double Time, double Breath)
{
	if (!BreathField) return 0;
	const ihv::Config& C = ihv::defaultConfig();
	TArray<FTransform> Xf;
	TArray<FLinearColor> Col;
	TArray<float> Emi;
	if (Breath > 0.01 && BreathField->IsVisible())
	{
		const ihv::Rgb Colour = ihv::hexToRgb(C.breath.colour.c_str());
		const double Rad = FMath::DegreesToRadians(M.WindDirDeg);
		const double Wx = FMath::Cos(Rad) * M.Wind, Wy = FMath::Sin(Rad) * M.Wind;
		const double MaxD2 = FMath::Square(C.breath.maxDistanceCm);
		std::vector<ihv::Puff> Puffs;
		int32 People = 0;
		for (TActorIterator<AIHCharacter> It(GetWorld()); It && People < 40; ++It)
		{
			const AIHCharacter* P = *It;
			if (P->IsHidden() || P->IsIndoors()) continue;
			const FVector Loc = P->GetActorLocation();
			if (FVector::DistSquared(Loc, M.Camera) > MaxD2) continue;
			++People;
			FVector Origin, Extent;
			P->GetActorBounds(true, Origin, Extent);
			const FVector Fwd = P->GetActorForwardVector();
			const FVector Mouth = FVector(Loc.X, Loc.Y, Origin.Z + Extent.Z - 14.0) + Fwd * 12.0;
			ihv::breathPuffs(C, Breath, uint64(P->GetSimId()) + 77, Time, Puffs);
			for (const ihv::Puff& B : Puffs)
			{
				// x is "out of the mouth" along the character's forward; wind drift is world-space.
				const FVector Drift = FVector(Wx, Wy, 0.0) * (C.breath.windCarryCmPerSec * B.age);
				const FVector At = Mouth + Fwd * B.x + FVector(0.0, 0.0, B.z) + Drift;
				const FRotator Face = FRotator(-90.0, (M.Camera - At).Rotation().Yaw, 0.0);
				Xf.Add(FTransform(Face, At, FVector(B.scale)));
				Col.Add(ToLinear(Colour, B.alpha));
				Emi.Add(0.f);
			}
		}
	}
	WriteInstances(BreathField, Xf, Col, Emi);
	return Xf.Num();
}

bool AIHVfxDirector::GroundZ(double X, double Y, double CamZ, double& OutZ)
{
	const FIntPoint Cell(FMath::FloorToInt32(X / 200.0), FMath::FloorToInt32(Y / 200.0));
	if (const float* Z = GroundCache.Find(Cell))
	{
		OutZ = *Z;
		return true;
	}
	if (GroundTracesThisFrame >= 48) return false; // fill the cache over a few frames
	++GroundTracesThisFrame;
	const FVector C((double(Cell.X) + 0.5) * 200.0, (double(Cell.Y) + 0.5) * 200.0, 0.0);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(IHVfxGround), false, this);
	// World geometry only: a person standing in the cell must never become the ground.
	const FCollisionObjectQueryParams Objects(ECC_TO_BITFIELD(ECC_WorldStatic));
	float Z = float(CamZ) - 100000.f; // miss: never drawn (cached so it isn't re-traced every frame)
	if (GetWorld()->LineTraceSingleByObjectType(Hit, FVector(C.X, C.Y, CamZ + 3000.0), FVector(C.X, C.Y, CamZ - 5000.0), Objects, Params))
	{
		Z = float(Hit.ImpactPoint.Z);
	}
	if (GroundCache.Num() > 6000) GroundCache.Reset();
	GroundCache.Add(Cell, Z);
	OutZ = Z;
	return Z > float(CamZ) - 50000.f;
}

int32 AIHVfxDirector::UpdateWet(const FMoment& M, double Time, bool bHide)
{
	GroundTracesThisFrame = 0;
	// Re-trace now and then: buildings go up and come down between visits.
	if (Time - GroundCacheAt > 30.0)
	{
		GroundCacheAt = Time;
		GroundCache.Reset();
	}
	if (WetFields.Num() != 3 || !DripField) return 0;
	const ihv::Config& C = ihv::defaultConfig();
	ihv::Weather W;
	W.rain = M.Rain;
	W.snow = M.Snow;
	W.snowCover = M.SnowCover;
	ihv::WetLevels Lv = ihv::evaluateWet(C, W, M.Wet, M.Puddles);
	if (bHide) Lv = ihv::WetLevels();
	const double Q = C.quality.scale[FMath::Clamp(Quality, 0, 3)];
	const ihv::Rgb Water = ihv::hexToRgb(C.wet.colourWater.c_str());
	const ihv::Rgb SnowC = ihv::hexToRgb(C.wet.colourSnow.c_str());
	int32 Count = 0;
	std::vector<ihv::Puff> Puffs;
	for (int32 K = 0; K < 3; ++K)
	{
		UInstancedStaticMeshComponent* Ism = WetFields[K];
		if (!Ism) continue;
		TArray<FTransform> Xf;
		TArray<FLinearColor> Col;
		TArray<float> Emi;
		if (Ism->IsVisible() && Lv.impact[K] > 0.0)
		{
			ihv::wetImpacts(C, ihv::Impact(K), Lv.impact[K], Q, M.Camera.X, M.Camera.Y, Time, Puffs);
			for (const ihv::Puff& P : Puffs)
			{
				double Z = 0.0;
				if (!GroundZ(P.x, P.y, M.Camera.Z, Z)) continue;
				// +6 cm: roads and pavements have no collision and sit a few cm above the traced ground.
				const FVector At(P.x, P.y, Z + 6.0 + P.z);
				// Ripples lie flat on the water; splashes and snow puffs face the camera.
				const FRotator Face = K == int32(ihv::Impact::Ripple)
					? FRotator::ZeroRotator
					: FRotator(-90.0, (M.Camera - At).Rotation().Yaw, 0.0);
				Xf.Add(FTransform(Face, At, FVector(P.scale)));
				Col.Add(ToLinear(K == int32(ihv::Impact::SnowSettle) ? SnowC : Water, P.alpha));
				Emi.Add(0.f);
			}
		}
		WriteInstances(Ism, Xf, Col, Emi);
		Count += Xf.Num();
	}

	TArray<FTransform> Xf;
	TArray<FLinearColor> Col;
	TArray<float> Emi;
	if (DripField->IsVisible() && Lv.drip > 0.0)
	{
		const double MaxD2 = FMath::Square(C.wet.dripMaxDistanceCm);
		for (const FEave& E : Eaves)
		{
			const FVector Mid = E.Start + E.Dir * (E.Length * 0.5);
			if (FVector::DistSquared(Mid, M.Camera) > MaxD2) continue;
			ihv::eaveDrips(C, Lv.drip * Q, E.Length, E.Id, Time, Puffs);
			for (const ihv::Puff& P : Puffs)
			{
				const FVector At = Mid + E.Dir * P.x + FVector(0.0, 0.0, P.z);
				const FRotator Face = FRotator(-90.0, (M.Camera - At).Rotation().Yaw, 0.0);
				// After the -90 pitch the quad's local X is vertical (as for rain streaks):
				// round while it hangs, stretched while it falls.
				const double Tall = P.age > 0.0 ? C.wet.dripStretch : 1.0;
				Xf.Add(FTransform(Face, At, FVector(P.scale * Tall, P.scale, P.scale)));
				Col.Add(ToLinear(Water, P.alpha));
				Emi.Add(0.3f);
			}
		}
	}
	WriteInstances(DripField, Xf, Col, Emi);
	return Count + Xf.Num();
}

void AIHVfxDirector::ScanWhoIsHome(const FMoment& M)
{
	// Ask NPC life's planner where each resident is right now. Without a planner
	// (or when it has no answer for someone) the building stays "unknown" and
	// smoke follows the season and the hour alone.
	HomeShare.Reset();
	const UIHSimSubsystem* Sim = UIHSimSubsystem::Get(this);
	if (!Sim || !Sim->HasRun() || Sim->GetPhase() == EIHPhase::TimeSkip || !FIHWhereaboutsHooks::Provider) return;
	const FIHDate Date = Sim->GetDate();
	TMap<int32, FIntPoint> Counts; // building id -> (home, asked)
	TSet<int32> Unknown;
	for (const int32 Id : Sim->GetLivingPeople())
	{
		FIHPersonView P;
		// Same filter and clock as the town director (the planner keeps its own hour).
		if (!Sim->GetPerson(Id, P) || P.Home < 0 || P.bIsPlayer || P.Stage == EIHLifeStage::Infant) continue;
		FIHWhereabouts W;
		if (!FIHWhereaboutsHooks::Provider(P, Date, Date.Hour, W))
		{
			Unknown.Add(P.Home);
			continue;
		}
		FIntPoint& C = Counts.FindOrAdd(P.Home);
		C.Y += 1;
		if (!W.bOutdoors && W.Place == P.Home) C.X += 1;
	}
	for (const TPair<int32, FIntPoint>& C : Counts)
	{
		if (C.Value.Y > 0 && !Unknown.Contains(C.Key)) HomeShare.Add(C.Key, float(C.Value.X) / float(C.Value.Y));
	}
}

int32 AIHVfxDirector::UpdateFootDust(const FMoment& M, double Time, bool bHide)
{
	if (!DustField) return 0;
	const ihv::Config& C = ihv::defaultConfig();
	TArray<FTransform> Xf;
	TArray<FLinearColor> Col;
	TArray<float> Emi;
	ihv::Weather W;
	W.rain = M.Rain;
	W.snow = M.Snow;
	W.snowCover = M.SnowCover;
	const double Dry = bHide ? 0.0 : ihv::groundDryness(C, M.Season, W);
	const double DustDt = FMath::Clamp(Time - LastDustTime, 0.0, 0.5);
	LastDustTime = Time;
	if (Dry > 0.01 && DustField->IsVisible())
	{
		const ihv::Rgb Colour = ihv::hexToRgb(C.footDust.colour.c_str());
		const double Rad = FMath::DegreesToRadians(M.WindDirDeg);
		const FVector Wind = FVector(FMath::Cos(Rad), FMath::Sin(Rad), 0.0) * M.Wind;
		const double MaxD2 = FMath::Square(C.footDust.maxDistanceCm);
		std::vector<ihv::Puff> Puffs;
		int32 People = 0;
		for (TActorIterator<AIHCharacter> It(GetWorld()); It && People < 40; ++It)
		{
			const AIHCharacter* P = *It;
			if (P->IsHidden() || P->IsIndoors()) continue;
			const FVector Loc = P->GetActorLocation();
			if (FVector::DistSquared(Loc, M.Camera) > MaxD2) continue;
			const FVector Vel = P->GetVelocity();
			const double RawSpeed = FVector(Vel.X, Vel.Y, 0.0).Size();
			// Ease speed (~0.3 s) so a walker who stops lets the trail fade instead of vanishing.
			float& Smoothed = DustSpeed.FindOrAdd(P->GetSimId(), float(RawSpeed));
			Smoothed = float(FMath::Lerp(double(Smoothed), RawSpeed, FMath::Clamp(DustDt / 0.3, 0.0, 1.0)));
			const double Speed = Smoothed;
			if (Speed < 1.0) continue;
			if (RawSpeed > 1.0) LastFwd.Add(P->GetSimId(), FVector(Vel.X, Vel.Y, 0.0) / RawSpeed);
			++People;
			FVector Origin, Extent;
			P->GetActorBounds(true, Origin, Extent);
			const FVector Feet = FVector(Loc.X, Loc.Y, Origin.Z - Extent.Z);
			const FVector* KeptFwd = LastFwd.Find(P->GetSimId());
			const FVector Fwd = KeptFwd ? *KeptFwd : P->GetActorForwardVector();
			const FVector Left = FVector(-Fwd.Y, Fwd.X, 0.0);
			ihv::footDust(C, Dry, Speed, uint64(P->GetSimId()) + 991, Time, Puffs);
			for (const ihv::Puff& D : Puffs)
			{
				const FVector Drift = Wind * (C.footDust.windCarryCmPerSec * D.age);
				const FVector At = Feet + Fwd * D.x + Left * D.y + FVector(0.0, 0.0, D.z) + Drift;
				const FRotator Face = FRotator(-90.0, (M.Camera - At).Rotation().Yaw, 0.0);
				Xf.Add(FTransform(Face, At, FVector(D.scale)));
				Col.Add(ToLinear(Colour, D.alpha));
				Emi.Add(0.f);
			}
		}
	}
	WriteInstances(DustField, Xf, Col, Emi);
	return Xf.Num();
}

void AIHVfxDirector::ReadFallsLandmark()
{
	// Same lookup as UIHTownLayout: staged Core/Data in a package, the repo's Data/Town otherwise.
	const FString Candidates[] = {
		FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data/Town/landmarks.json"),
		FPaths::ProjectDir() / TEXT("../Data/Town/landmarks.json"),
	};
	for (const FString& Path : Candidates)
	{
		FString Text;
		if (!FPaths::FileExists(Path) || !FFileHelper::LoadFileToString(Text, *Path)) continue;
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) continue;
		const TSharedPtr<FJsonObject>* Marks = nullptr;
		const TSharedPtr<FJsonObject>* Falls = nullptr;
		if (!Root->TryGetObjectField(TEXT("landmarks"), Marks) || !(*Marks)->TryGetObjectField(TEXT("the_falls"), Falls)) continue;
		const TSharedPtr<FJsonObject>* Anchors = nullptr;
		const TSharedPtr<FJsonObject>* Spray = nullptr;
		if ((*Falls)->TryGetObjectField(TEXT("anchors"), Anchors) && (*Anchors)->TryGetObjectField(TEXT("spray"), Spray))
		{
			const TArray<TSharedPtr<FJsonValue>>* Loc = nullptr;
			if ((*Spray)->TryGetArrayField(TEXT("location"), Loc) && Loc->Num() == 3)
			{
				FallsAnchor = FVector((*Loc)[0]->AsNumber(), (*Loc)[1]->AsNumber(), (*Loc)[2]->AsNumber());
			}
			double Yaw = 0.0;
			if ((*Spray)->TryGetNumberField(TEXT("yaw"), Yaw)) FallsYawDeg = float(Yaw);
		}
		const TSharedPtr<FJsonObject>* Curtain = nullptr;
		double Width = 0.0;
		if ((*Falls)->TryGetObjectField(TEXT("curtain"), Curtain) && (*Curtain)->TryGetNumberField(TEXT("width"), Width) && Width > 0.0)
		{
			FallsWidthCm = float(Width);
		}
		return;
	}
}

int32 AIHVfxDirector::UpdateFalls(const FMoment& M, double Time)
{
	if (FallsFields.Num() != 3) return 0;
	const ihv::Config& C = ihv::defaultConfig();
	const double Dist = FVector::Dist(M.Camera, FallsAnchor);
	ihv::FallsInput In;
	// Fade out over the last 20% of each range (levels thin slots smoothly, no pop).
	const double Near = 1.0 - FMath::SmoothStep(0.8 * double(FallsNearCm), double(FallsNearCm), Dist);
	const double Far = 1.0 - FMath::SmoothStep(0.8 * double(FallsFarCm), double(FallsFarCm), Dist);
	In.spray = M.FallsSpray * Near;
	In.foam = M.FallsFoam * Near;
	In.mist = M.FallsMist * Far;
	In.rainbow = M.FallsRainbow;
	In.flow = M.FallsFlow;
	In.ice = M.FallsIce;
	In.widthCm = FallsWidthCm;
	In.quality = C.quality.scale[FMath::Clamp(Quality, 0, 3)];
	// Wind into the Falls' frame: x along the lip, y downstream.
	const FVector Out = FRotator(0.0, FallsYawDeg, 0.0).Vector();
	const FVector Along = FVector(-Out.Y, Out.X, 0.0);
	const double Rad = FMath::DegreesToRadians(M.WindDirDeg);
	const FVector Wind = FVector(FMath::Cos(Rad), FMath::Sin(Rad), 0.0) * M.Wind;
	In.windX = FVector::DotProduct(Wind, Along);
	In.windY = FVector::DotProduct(Wind, Out);
	const ihv::FallsLevels Lv = ihv::evaluateFalls(C, In);
	const ihv::Rgb Pale = ihv::hexToRgb(C.falls.colour.c_str());
	const FLinearColor Tint = M.MistColor;

	// The rainbow hangs in the mist downstream and faces the camera; it shows only
	// with the sun behind the viewer (Town axes: +X east, +Y north).
	if (RainbowQuad && RainbowMid)
	{
		const FVector Bow = FallsAnchor + Out * C.falls.rainbowOutCm + FVector(0.0, 0.0, C.falls.rainbowUpCm);
		const double Az = FMath::DegreesToRadians(M.RainbowAzimuthDeg);
		const FVector Anti = FVector(FMath::Sin(Az), FMath::Cos(Az), 0.0);
		const FVector Sight = FVector(Bow.X - M.Camera.X, Bow.Y - M.Camera.Y, 0.0).GetSafeNormal();
		const double A = Dist < FallsFarCm ? ihv::rainbowOpacity(C, Lv, FVector::DotProduct(Sight, Anti)) : 0.0;
		RainbowMid->SetScalarParameterValue(TEXT("RainbowAlpha"), float(A));
		RainbowQuad->SetVisibility(A > 0.002);
		if (A > 0.002)
		{
			// Plane faces +Z: pitch it upright, then turn it to the camera.
			const FRotator Face = FRotator(-90.0, (M.Camera - Bow).Rotation().Yaw, 0.0);
			RainbowQuad->SetWorldTransform(FTransform(Face, Bow, FVector(C.falls.rainbowScale)));
		}
	}

	int32 Count = 0;
	std::vector<ihv::Puff> Puffs;
	for (int32 Part = 0; Part < 3; ++Part)
	{
		UInstancedStaticMeshComponent* Ism = FallsFields[Part];
		if (!Ism) continue;
		TArray<FTransform> Xf;
		TArray<FLinearColor> Col;
		TArray<float> Emi;
		if (Ism->IsVisible() && Lv.part[Part] > 0.0)
		{
			ihv::fallsPuffs(C, In, Lv, ihv::FallsPart(Part), Time, Puffs);
			for (const ihv::Puff& P : Puffs)
			{
				const FVector At = FallsAnchor + Along * P.x + Out * P.y + FVector(0.0, 0.0, P.z);
				// Spray and mist face the camera; foam lies flat on the pool.
				const FRotator Face = Part == int32(ihv::FallsPart::Foam)
					? FRotator(0.0, FallsYawDeg + FMath::Fmod(FMath::Abs(P.x) * 1.7, 360.0), 0.0) // stable per patch
					: FRotator(-90.0, (M.Camera - At).Rotation().Yaw, 0.0);
				Xf.Add(FTransform(Face, At, FVector(P.scale)));
				FLinearColor L = Part == int32(ihv::FallsPart::Mist) ? Tint : ToLinear(Pale, 1.0);
				L.A = float(P.alpha);
				Col.Add(L);
				Emi.Add(0.f);
			}
		}
		WriteInstances(Ism, Xf, Col, Emi);
		Count += Xf.Num();
	}
	return Count;
}

void AIHVfxDirector::WriteInstances(UInstancedStaticMeshComponent* Ism, const TArray<FTransform>& Xf, const TArray<FLinearColor>& Colour, const TArray<float>& Emissive)
{
	const int32 N = Xf.Num();
	const int32 Have = Ism->GetInstanceCount();
	if (Have > N)
	{
		TArray<int32> Remove;
		for (int32 i = Have - 1; i >= N; --i) Remove.Add(i);
		Ism->RemoveInstances(Remove);
	}
	else if (Have < N)
	{
		TArray<FTransform> Add;
		for (int32 i = Have; i < N; ++i) Add.Add(Xf[i]);
		Ism->AddInstances(Add, false, true);
	}
	if (N == 0) return;
	Ism->BatchUpdateInstancesTransforms(0, Xf, true, false, true);
	for (int32 i = 0; i < N; ++i)
	{
		const FLinearColor& C = Colour[i];
		const float Data[5] = { C.R, C.G, C.B, C.A, Emissive[i] };
		Ism->SetCustomData(i, TArrayView<const float>(Data, 5), false);
	}
	Ism->MarkRenderStateDirty();
}
