#include "IHShotDirector.h"

#include "ItsHistory.h"
#include "IHBuildingActor.h"
#include "IHCameraPawn.h"
#include "IHCharacter.h"
#include "IHDebugHUD.h"
#include "IHPlayerController.h"
#include "IHSimSubsystem.h"
#include "IHTownDirector.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "ShaderCompiler.h"

AIHShotDirector::AIHShotDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void AIHShotDirector::BeginPlay()
{
	Super::BeginPlay();
	if (!FParse::Value(FCommandLine::Get(), TEXT("-ihshotsdir="), Dir))
	{
		Dir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("IHShots"));
	}
	Dir = FPaths::ConvertRelativePathToFull(Dir);
	IFileManager::Get().MakeDirectory(*Dir, true);
	UE_LOG(LogItsHistory, Display, TEXT("IH_SHOTS begin dir=%s"), *Dir);
	BuildScript();
}

void AIHShotDirector::Add(float Wait, const FString& Label, TFunction<void()> Do, TFunction<bool()> Until)
{
	Steps.Add({ Wait, MoveTemp(Until), MoveTemp(Do), Label });
}

void AIHShotDirector::Shot(const FString& Name)
{
	const FString Path = FPaths::Combine(Dir, Name + TEXT(".png"));
	FScreenshotRequest::RequestScreenshot(Path, true, false);
	++ShotsTaken;
	UE_LOG(LogItsHistory, Display, TEXT("IH_SHOT %s %s"), *Name, *Path);
}

void AIHShotDirector::BuildScript()
{
	UWorld* World = GetWorld();
	auto Sim = [World]() { return UIHSimSubsystem::Get(World); };
	auto Town = [World]() { return AIHTownDirector::Get(World); };
	auto PC = [World]() { return Cast<AIHPlayerController>(World->GetFirstPlayerController()); };
	auto Cam = [PC]() { return PC() ? PC()->GetCameraPawn() : nullptr; };
	auto Hud = [PC]() { return PC() ? Cast<AIHDebugHUD>(PC()->GetHUD()) : nullptr; };
	auto Hour = [Town](float H) { if (Town()) Town()->SetHourOverride(H); };
	auto Nearest = [Town]() -> AIHCharacter*
	{
		AIHTownDirector* T = Town();
		AIHCharacter* Me = T ? T->GetPlayerCharacter() : nullptr;
		AIHCharacter* Best = nullptr;
		float BestD = TNumericLimits<float>::Max();
		for (TActorIterator<AIHCharacter> It(T ? T->GetWorld() : nullptr); It; ++It)
		{
			if (*It == Me || It->IsHidden()) continue;
			const float D = Me ? FVector::Dist2D(It->GetActorLocation(), Me->GetActorLocation()) : 0.f;
			if (D < BestD) { BestD = D; Best = *It; }
		}
		return Best;
	};
	auto Phase = [Sim](EIHPhase P) { return [Sim, P]() { return Sim() && Sim()->GetPhase() == P; }; };

	Add(1.5f, TEXT("setup"), [=, this]()
	{
		if (Hud()) Hud()->SkipTitle();
		Sim()->SetSpeed(EIHSpeed::Paused);
		Sim()->AdvanceToAge(26.f);
		Hour(10.5f);
	}, []() { return !GShaderCompilingManager || GShaderCompilingManager->GetNumRemainingJobs() == 0; });
	Add(1.0f, TEXT("overview"), [=, this]()
	{
		if (Cam() && Town()) Cam()->SetView(Town()->GetTownCentre(), -28.f, -36.f, Town()->GetTownExtent() * 1.15f, true);
	});
	Add(4.0f, TEXT("01"), [=, this]() { Shot(TEXT("01_town_day")); });
	Add(0.5f, TEXT("close"), [=, this]() { if (PC()) PC()->FollowPlayer(); if (Cam()) Cam()->SetView(Town()->GetPlayerCharacter() ? Town()->GetPlayerCharacter()->GetActorLocation() : FVector::ZeroVector, -40.f, -24.f, 1000.f, true); if (PC()) PC()->FollowPlayer(); });
	Add(3.0f, TEXT("02"), [=, this]() { Shot(TEXT("02_player_close")); });
	Add(0.5f, TEXT("evening"), [=, this]() { Hour(17.2f); });
	Add(3.0f, TEXT("focus person"), [=, this]()
	{
		if (AIHCharacter* C = Nearest())
		{
			FIHFocus F; F.Kind = EIHFocusKind::Person; F.Id = C->GetSimId();
			Sim()->SetFocus(F);
			if (Cam()) Cam()->SetView(C->GetActorLocation(), -40.f, -30.f, 1500.f, true);
		}
	});
	Add(2.5f, TEXT("03"), [=, this]() { Shot(TEXT("03_talk_menu")); });
	Add(0.5f, TEXT("focus home"), [=, this]()
	{
		const int32 Home = Sim()->GetPlayerLife().Home;
		if (AIHBuildingActor* B = Town() ? Town()->FindBuilding(Home) : nullptr)
		{
			FIHFocus F; F.Kind = EIHFocusKind::Building; F.Id = Home;
			Sim()->SetFocus(F);
			if (Cam()) Cam()->SetView(B->GetActorLocation(), -20.f, -30.f, 2200.f, true);
		}
	});
	Add(2.5f, TEXT("04"), [=, this]() { Shot(TEXT("04_home_menu")); });
	Add(0.5f, TEXT("notebook"), [=, this]() { Sim()->SetFocus(FIHFocus()); if (Hud()) Hud()->SetNotebookOpen(true); });
	Add(1.5f, TEXT("05"), [=, this]() { Shot(TEXT("05_notebook")); });
	Add(0.5f, TEXT("dusk"), [=, this]()
	{
		if (Hud()) Hud()->SetNotebookOpen(false);
		Hour(19.6f);
		if (Cam() && Town()) Cam()->SetView(Town()->GetTownCentre(), 20.f, -22.f, 3200.f, true);
	});
	Add(4.0f, TEXT("06"), [=, this]() { Shot(TEXT("06_street_dusk")); });
	Add(0.5f, TEXT("night"), [=, this]() { Hour(23.f); });
	Add(4.0f, TEXT("07"), [=, this]() { Shot(TEXT("07_street_night")); });
	Add(0.5f, TEXT("die"), [=, this]()
	{
		Hour(-1.f);
		Sim()->SetSpeed(EIHSpeed::Normal);
		if (PC()) PC()->FollowPlayer();
		Sim()->DebugDie(TEXT("Heart failure"));
	});
	Add(3.0f, TEXT("08"), [=, this]() { Shot(TEXT("08_death_card")); });
	Add(5.0f, TEXT("09"), [=, this]() { Shot(TEXT("09_time_skip")); }, Phase(EIHPhase::TimeSkip));
	Add(1.0f, TEXT("10"), [=, this]() { Shot(TEXT("10_reborn")); }, [Sim]() { return Sim() && (Sim()->GetPhase() == EIHPhase::Reborn || Sim()->GetPhase() == EIHPhase::Ended); });
	Add(0.5f, TEXT("grow up"), [=, this]()
	{
		if (Sim()->GetPhase() != EIHPhase::Living) return;
		Sim()->SetSpeed(EIHSpeed::Paused);
		Sim()->AdvanceToAge(14.f);
		Hour(11.f);
		if (Cam() && Town()) Cam()->SetView(Town()->GetTownCentre(), -28.f, -36.f, Town()->GetTownExtent() * 1.15f, true);
	}, [Sim]() { return Sim() && (Sim()->GetPhase() == EIHPhase::Living || Sim()->GetPhase() == EIHPhase::Ended); });
	Add(4.0f, TEXT("11"), [=, this]() { Shot(TEXT("11_next_life_town")); });
	Add(0.5f, TEXT("past home"), [=, this]()
	{
		for (const FIHBuildingView& B : Sim()->GetBuildings())
		{
			if (!B.bPastLifeHome) continue;
			FIHFocus F; F.Kind = EIHFocusKind::Building; F.Id = B.Id;
			Sim()->SetFocus(F);
			if (AIHBuildingActor* A = Town()->FindBuilding(B.Id)) if (Cam()) Cam()->SetView(A->GetActorLocation(), -20.f, -30.f, 2400.f, true);
			break;
		}
	});
	Add(3.0f, TEXT("12"), [=, this]() { Shot(TEXT("12_past_life_home")); });
	Add(1.0f, TEXT("hash"), [=, this]()
	{
		UE_LOG(LogItsHistory, Display, TEXT("IH_HASHCHECK seed=1 years=100 hash=%s"), *UIHSimSubsystem::RunHashCheck(1, 100));
		UE_LOG(LogItsHistory, Display, TEXT("IH_SHOTS done count=%d"), ShotsTaken);
	});
	Add(2.0f, TEXT("quit"), []() { FPlatformMisc::RequestExit(false); });
}

void AIHShotDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Steps.IsValidIndex(Index)) return;
	FStep& Step = Steps[Index];
	Waited += DeltaSeconds;
	if (Step.Until && !Step.Until())
	{
		if (Waited > 120.f)
		{
			UE_LOG(LogItsHistory, Warning, TEXT("IH_SHOTS step '%s' timed out waiting; continuing."), *Step.Label);
		}
		else
		{
			Timer = 0.f;
			return;
		}
	}
	Timer += DeltaSeconds;
	if (Timer < Step.Wait) return;
	UE_LOG(LogItsHistory, Log, TEXT("IH_SHOTS step %s"), *Step.Label);
	if (Step.Do) Step.Do();
	++Index;
	Timer = 0.f;
	Waited = 0.f;
}
