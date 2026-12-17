#include "IHLightProof.h"

#include "IHLightingAtmosphere.h"
#include "ItsHistorySim.h"
#include "IHSimSubsystem.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"

#include "IHLightingConfig.h"

AIHLightProof::AIHLightProof()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void AIHLightProof::BeginPlay()
{
	Super::BeginPlay();
	if (!FParse::Value(FCommandLine::Get(), TEXT("-ihshotsdir="), Dir))
	{
		Dir = FPaths::ProjectSavedDir() / TEXT("LightProof");
	}
	UE_LOG(LogItsHistory, Display, TEXT("IH_LIGHTPROOF start dir=%s"), *Dir);
}

bool AIHLightProof::Setup()
{
	UWorld* World = GetWorld();
	UIHSimSubsystem* Sim = UIHSimSubsystem::Get(this);
	// Wait for a living player: during the rebirth beat the life grade is still black and white.
	if (!Sim || !Sim->HasRun() || Sim->GetPhase() != EIHPhase::Living) return false;

	// Our sky, even if DefaultGame.ini doesn't name it yet.
	AIHLightingAtmosphere* Sky = AIHLightingAtmosphere::Get(this);
	if (!Sky)
	{
		for (TActorIterator<AIHAtmosphere> It(World); It; ++It) It->Destroy();
		Sky = World->SpawnActor<AIHLightingAtmosphere>(AIHLightingAtmosphere::StaticClass(), FTransform::Identity);
		UE_LOG(LogItsHistory, Warning, TEXT("IH_LIGHTPROOF spawned AIHLightingAtmosphere (AtmosphereClass not set in DefaultGame.ini)"));
	}
	Sim->SetSpeed(EIHSpeed::Paused);

	APlayerController* PC = World->GetFirstPlayerController();
	if (PC && PC->GetHUD()) PC->GetHUD()->bShowHUD = false;

	// Wren Street (Town/Slice contract: centre line on X at Y=0, X -85..85 m, civic side north).
	// Default: standing at the west end on the south pavement, eye a little above a person, looking east along the street.
	FVector Loc(-7800.f, -900.f, 420.f);
	FRotator Rot(-4.f, 8.f, 0.f);
	FString CamText;
	if (FParse::Value(FCommandLine::Get(), TEXT("-ihlightcam="), CamText))
	{
		TArray<FString> Parts;
		CamText.ParseIntoArray(Parts, TEXT(" "));
		if (Parts.Num() == 5)
		{
			Loc = FVector(FCString::Atof(*Parts[0]), FCString::Atof(*Parts[1]), FCString::Atof(*Parts[2]));
			Rot = FRotator(FCString::Atof(*Parts[4]), FCString::Atof(*Parts[3]), 0.f);
		}
	}
	Camera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Loc, Rot);
	if (Camera)
	{
		Camera->GetCameraComponent()->SetFieldOfView(62.f);
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		if (PC) PC->SetViewTarget(Camera);
	}

	const ihl::Config& C = IHLightingConfig(); // the same lighting.json the sky reads
	if (FParse::Param(FCommandLine::Get(), TEXT("ihgapproof")))
	{
		// LGT-16: one summer-noon clear shot per life grade band (years between lives).
		for (const int32 Gap : {10, 30, 50, 70})
		{
			FShot S;
			S.Name = FString::Printf(TEXT("lgt16_gap%02d"), Gap);
			S.Season = int32(ihl::Season::Summer);
			S.Hour = 12.5f;
			S.Weather = int32(ihl::Weather::Clear);
			S.GapYears = Gap;
			Shots.Add(S);
		}
		UE_LOG(LogItsHistory, Display, TEXT("IH_LIGHTPROOF gap proof, %d shots"), Shots.Num());
		return true;
	}
	for (const ihl::ProofShot& P : ihl::proofShots(C))
	{
		Shots.Add({UTF8_TO_TCHAR(P.name.c_str()), int32(P.season), float(P.clockHour), int32(P.weather)});
	}
	const int64 Day = Sim->GetDate().DayIndex;
	for (const ihl::ProofShot& P : ihl::weatherShots(C, uint64(uint32(Sim->GetSeed())), Day))
	{
		Shots.Add({UTF8_TO_TCHAR(P.name.c_str()), int32(P.season), float(P.clockHour), int32(P.weather)});
	}
	UE_LOG(LogItsHistory, Display, TEXT("IH_LIGHTPROOF %d shots, seed %d, played day %lld, camera %s %s"),
		Shots.Num(), Sim->GetSeed(), Day, *Loc.ToString(), *Rot.ToString());
	return true;
}

void AIHLightProof::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Elapsed += DeltaSeconds;
	Timer += DeltaSeconds;

	if (Index < 0)
	{
		// Let the town spawn and shaders finish before the first shot.
		const bool bShadersDone = !GShaderCompilingManager || GShaderCompilingManager->GetNumRemainingJobs() == 0;
		if (Elapsed < 6.f || !bShadersDone || !Setup()) return;
		Index = 0;
		Timer = 0.f;
		bShotRequested = false;
		bApplied = false;
	}

	if (Index >= Shots.Num())
	{
		if (Timer > 2.f)
		{
			bDone = true;
			UE_LOG(LogItsHistory, Display, TEXT("IH_LIGHTPROOF done %d shots"), Shots.Num());
			FPlatformMisc::RequestExit(false);
		}
		return;
	}

	const FShot& S = Shots[Index];
	// A cinematic that ends mid-proof hands the view back to the overview pawn: take it back every shot.
	auto HoldCamera = [this]()
	{
		APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		if (PC && Camera && PC->GetViewTarget() != Camera) PC->SetViewTarget(Camera);
	};
	if (!bApplied)
	{
		bApplied = true;
		HoldCamera();
		if (AIHLightingAtmosphere* Sky = AIHLightingAtmosphere::Get(this))
		{
			Sky->SetLightOverride(S.Season, S.Hour, S.Weather);
			if (S.GapYears >= 0)
			{
				const FName Band = Sky->PreviewLifeGrade(S.GapYears);
				UE_LOG(LogItsHistory, Display, TEXT("IH_LIGHTPROOF %s gap=%d grade=%s"), *S.Name, S.GapYears, *Band.ToString());
			}
		}
	}
	if (!bShotRequested && Timer >= SettleSeconds)
	{
		HoldCamera();
		const FString Path = FPaths::Combine(Dir, S.Name + TEXT(".png"));
		FScreenshotRequest::RequestScreenshot(Path, false, false);
		bShotRequested = true;
		const AIHLightingAtmosphere* Sky = AIHLightingAtmosphere::Get(this);
		const FIHLightState L = Sky ? Sky->GetLightState() : FIHLightState();
		UE_LOG(LogItsHistory, Display, TEXT("IH_SHOT %s %s"), *S.Name, *Path);
		UE_LOG(LogItsHistory, Display, TEXT("IH_LIGHTPROOF %s hour=%.2f sunElev=%.1f az=%.0f night=%.2f lamps=%.2f weather=%d rain=%.2f snow=%.2f wet=%.2f snowCover=%.2f"),
			*S.Name, S.Hour, L.SunElevationDeg, L.SunAzimuthDeg, L.NightAlpha, L.StreetLights, int32(L.Weather), L.Rain, L.Snow, L.Wet, L.SnowCover);
	}
	if (bShotRequested && Timer >= SettleSeconds + 0.75f)
	{
		++Index;
		Timer = 0.f;
		bShotRequested = false;
		bApplied = false;
	}
}
