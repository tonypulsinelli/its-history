#include "IHShotDirector.h"

#include "ItsHistory.h"
#include "IHBuildingActor.h"
#include "IHCameraPawn.h"
#include "IHCharacter.h"
#include "IHDebugHUD.h"
#include "IHGameplaySubsystem.h"
#include "IHPlayerController.h"
#include "IHSimSubsystem.h"
#include "IHTownDirector.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "ShaderCompiler.h"
#include "IHDataAssets.h"
#include "IHSettings.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/HUD.h"
#include "Materials/MaterialInstanceDynamic.h"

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
	if (FParse::Param(FCommandLine::Get(), TEXT("ihwearproof"))) BuildWearProof();
	else if (FParse::Param(FCommandLine::Get(), TEXT("ihcastproof"))) BuildCastProof();
	else if (FParse::Param(FCommandLine::Get(), TEXT("ihsmoke"))) BuildSmoke();
	else BuildScript();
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
	// Where the shot looks from, what it looks at and where the player stands, so a shot of
	// plain sky or ground can be diagnosed from the log alone (02/11 came out empty in b24c).
	const APlayerController* PCtrl = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (PCtrl && PCtrl->PlayerCameraManager)
	{
		const AActor* VT = PCtrl->GetViewTarget();
		const AIHTownDirector* T = AIHTownDirector::Get(GetWorld());
		const AIHCharacter* Me = T ? T->GetPlayerCharacter() : nullptr;
		FHitResult Hit;
		const FVector CamLoc = PCtrl->PlayerCameraManager->GetCameraLocation();
		const FRotator CamRot = PCtrl->PlayerCameraManager->GetCameraRotation();
		const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, CamLoc, CamLoc + CamRot.Vector() * 50000.f, ECC_Visibility);
		UE_LOG(LogItsHistory, Display, TEXT("IH_SHOT_CAM %s view=%s cam=%s rot=%s looksAt=%s player=%s"), *Name,
			VT ? *VT->GetName() : TEXT("none"), *CamLoc.ToCompactString(), *CamRot.ToCompactString(),
			bHit && Hit.GetActor() ? *FString::Printf(TEXT("%s@%.0fcm"), *Hit.GetActor()->GetName(), Hit.Distance) : TEXT("nothing"),
			Me ? *Me->GetActorLocation().ToCompactString() : TEXT("none"));
	}
}

bool AIHShotDirector::UIConsole(const TCHAR* Command)
{
	FString Name = Command, Args;
	FString(Command).Split(TEXT(" "), &Name, &Args);
	if (!GEngine || !IConsoleManager::Get().FindConsoleObject(*Name)) return false;
	GEngine->Exec(GetWorld(), Command);
	UE_LOG(LogItsHistory, Display, TEXT("IH_SHOTS ui %s"), Command);
	return true;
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
		UIConsole(TEXT("ih.npc.speech 1")); // NPC's talk lines in the street shots (skipped without the NPC module)
		UIConsole(TEXT("ih.ui.moments hold")); // keep Gameplay's cards and toasts off the town shots (UI-16)
		Sim()->SetSpeed(EIHSpeed::Paused);
		Sim()->AdvanceToAge(26.f);
		if (Sim()->GetPhase() != EIHPhase::Living) Sim()->SetSpeed(EIHSpeed::Normal); // let the time skip and rebirth play out
		Hour(10.5f);
	}, []() { return !GShaderCompilingManager || GShaderCompilingManager->GetNumRemainingJobs() == 0; });
	Add(3.0f, TEXT("overview"), [=, this]()
	{
		// If the first life ended inside AdvanceToAge (the sim may kill it young), the tour
		// waited here for the next life: grow that one up too, then clear UI's
		// "The years between" card so shot 01 is the town.
		if (Sim()->GetPhase() == EIHPhase::Living && Sim()->GetPlayerLife().AgeYears < 20.f)
		{
			Sim()->SetSpeed(EIHSpeed::Paused);
			Sim()->AdvanceToAge(26.f);
			Hour(10.5f);
		}
		UIConsole(TEXT("ih.ui.close all"));
		if (Cam() && Town())
		{
			FVector Focus; float Pitch, Dist;
			const bool bDistrict = Town()->GetOverviewView(Focus, Pitch, Dist);
			Cam()->SetView(Focus, -28.f, Pitch, Dist, true);
			UE_LOG(LogItsHistory, Display, TEXT("IH_OVERVIEW %s focus=%s pitch=%.0f distance=%.0f"), bDistrict ? TEXT("district") : TEXT("lots"), *Focus.ToString(), Pitch, Dist);
		}
	}, [Sim]() { return Sim() && (Sim()->GetPhase() == EIHPhase::Living || Sim()->GetPhase() == EIHPhase::Ended); });
	Add(4.0f, TEXT("01"), [=, this]() { Shot(TEXT("01_town_day")); });
	Add(0.5f, TEXT("close"), [=, this]() { if (PC()) PC()->FollowPlayer(); if (Cam()) { const FVector F = Town()->GetPlayerCharacter() ? Town()->GetPlayerCharacter()->GetActorLocation() : FVector::ZeroVector; Cam()->SetView(F, Cam()->ClearYaw(F, -40.f, -24.f, 1000.f), -24.f, 1000.f, true); } if (PC()) PC()->FollowPlayer(); });
	Add(3.0f, TEXT("02"), [=, this]() { Shot(TEXT("02_player_close")); });
	Add(0.5f, TEXT("evening"), [=, this]() { Hour(17.2f); });
	Add(3.0f, TEXT("focus person"), [=, this]()
	{
		if (AIHCharacter* C = Nearest())
		{
			FIHFocus F; F.Kind = EIHFocusKind::Person; F.Id = C->GetSimId();
			Sim()->SetFocus(F);
			if (Cam()) Cam()->SetView(C->GetActorLocation(), Cam()->ClearYaw(C->GetActorLocation(), -40.f, -30.f, 1500.f), -30.f, 1500.f, true);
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
			if (Cam()) Cam()->SetView(B->GetActorLocation(), Cam()->ClearYaw(B->GetActorLocation(), -20.f, -30.f, 2200.f), -30.f, 2200.f, true);
		}
	});
	Add(2.5f, TEXT("04"), [=, this]() { Shot(TEXT("04_home_menu")); });
	// The notebook is UI's screen (ih.ui.open); the debug HUD's notebook is only the fallback.
	Add(0.5f, TEXT("notebook"), [=, this]()
	{
		Sim()->SetFocus(FIHFocus());
		if (!UIConsole(TEXT("ih.ui.open notebook")) && Hud()) Hud()->SetNotebookOpen(true);
	});
	Add(1.5f, TEXT("05"), [=, this]() { Shot(TEXT("05_notebook")); });
	Add(0.5f, TEXT("dusk"), [=, this]()
	{
		if (!UIConsole(TEXT("ih.ui.close all")) && Hud()) Hud()->SetNotebookOpen(false);
		Hour(19.6f);
		// Look down the overview focus (Wren Street's district road when Town's district
		// camera exists, else the town centre), from a yaw with a clear line to it.
		if (Cam() && Town())
		{
			FVector Focus; float Pitch, Dist;
			Town()->GetOverviewView(Focus, Pitch, Dist);
			Cam()->SetView(Focus, Cam()->ClearYaw(Focus, 20.f, -16.f, 2600.f), -16.f, 2600.f, true);
		}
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
		UIConsole(TEXT("ih.ui.close all"));
		Hour(11.f);
		if (Cam() && Town()) { FVector Focus; float Pitch, Dist; Town()->GetOverviewView(Focus, Pitch, Dist); Cam()->SetView(Focus, -28.f, Pitch, Dist, true); }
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
	// UI's screens over the live game (UI-03 title, UI-09 "Your day"); skipped when the
	// UI module isn't loaded (no ih.ui.open command).
	Add(0.5f, TEXT("ui title"), [=, this]() { UIConsole(TEXT("ih.ui.close all")); UIConsole(TEXT("ih.ui.open title")); });
	Add(1.5f, TEXT("13"), [=, this]() { if (IConsoleManager::Get().FindConsoleObject(TEXT("ih.ui.open"))) Shot(TEXT("13_ui03_title")); });
	Add(0.5f, TEXT("ui day"), [=, this]() { UIConsole(TEXT("ih.ui.close all")); UIConsole(TEXT("ih.ui.open day")); });
	Add(1.5f, TEXT("14"), [=, this]()
	{
		if (IConsoleManager::Get().FindConsoleObject(TEXT("ih.ui.open"))) Shot(TEXT("14_ui09_day"));
		UIConsole(TEXT("ih.ui.close all"));
	});
	// 15: two townsfolk close together at midday, framed near enough to read UI's speech
	// bubbles (UI-15, ih.npc.speech 1). Best effort: the pair nearest each other in view.
	Add(0.5f, TEXT("talk"), [=, this]()
	{
		Hour(12.5f);
		AIHTownDirector* T = Town();
		AIHCharacter* Me = T ? T->GetPlayerCharacter() : nullptr;
		TArray<AIHCharacter*> People;
		// Street level only: townsfolk far below the player (the Falls basin, under the
		// water plane) frame as a grey void.
		const float GroundZ = Me ? Me->GetActorLocation().Z : 0.f;
		for (TActorIterator<AIHCharacter> It(GetWorld()); It; ++It)
			if (*It != Me && !It->IsHidden() && !It->IsIndoors() && FMath::Abs(It->GetActorLocation().Z - GroundZ) < 300.f) People.Add(*It);
		float BestD = TNumericLimits<float>::Max();
		FVector Mid = FVector::ZeroVector;
		for (int32 A = 0; A < People.Num(); ++A)
			for (int32 B = A + 1; B < People.Num(); ++B)
			{
				const float D = FVector::Dist2D(People[A]->GetActorLocation(), People[B]->GetActorLocation());
				if (D > 30.f && D < BestD) { BestD = D; Mid = (People[A]->GetActorLocation() + People[B]->GetActorLocation()) * 0.5f; }
			}
		if (Cam() && BestD < 2000.f)
		{
			Cam()->SetView(Mid, Cam()->ClearYaw(Mid, -35.f, -20.f, 900.f), -20.f, 900.f, true);
			UE_LOG(LogItsHistory, Display, TEXT("IH_SHOTS talk pair %.0f cm apart at %s"), BestD, *Mid.ToString());
		}
		else UE_LOG(LogItsHistory, Display, TEXT("IH_SHOTS talk: no pair of townsfolk within 20 m"));
	});
	Add(3.0f, TEXT("15"), [=, this]() { Shot(TEXT("15_npc_talk")); });
	// 16-18: UI's time-skip card over Cinematics' preview (UI-10). Skipped when either
	// console command is missing.
	auto HasCine = []() { return IConsoleManager::Get().FindConsoleObject(TEXT("ih.cine.preview")) && IConsoleManager::Get().FindConsoleObject(TEXT("ih.ui.open")); };
	Add(0.5f, TEXT("cine"), [=, this]()
	{
		if (!HasCine()) return;
		UIConsole(TEXT("ih.ui.close all"));
		UIConsole(TEXT("ih.ui.open timeskip"));
		UIConsole(TEXT("ih.cine.preview 34"));
	});
	Add(6.0f, TEXT("16"), [=, this]() { if (HasCine()) Shot(TEXT("16_timeskip_6s")); });
	Add(9.0f, TEXT("17"), [=, this]() { if (HasCine()) Shot(TEXT("17_timeskip_15s")); });
	Add(0.5f, TEXT("cine loop"), [=, this]() { if (HasCine()) UIConsole(TEXT("ih.cine.preview 0 loop")); });
	Add(4.0f, TEXT("18"), [=, this]()
	{
		if (!HasCine()) return;
		Shot(TEXT("18_timeskip_loop"));
		UIConsole(TEXT("ih.ui.close all"));
	});
	Add(1.0f, TEXT("hash"), [=, this]()
	{
		UIConsole(TEXT("ih.ui.moments release"));
		UE_LOG(LogItsHistory, Display, TEXT("IH_HASHCHECK seed=1 years=100 hash=%s"), *UIHSimSubsystem::RunHashCheck(1, 100));
		UE_LOG(LogItsHistory, Display, TEXT("IH_SHOTS done count=%d"), ShotsTaken);
	});
	Add(2.0f, TEXT("quit"), []() { FPlatformMisc::RequestExit(false); });
}

void AIHShotDirector::BuildSmoke()
{
	UWorld* World = GetWorld();
	auto Sim = [World]() { return UIHSimSubsystem::Get(World); };
	auto PC = [World]() { return Cast<AIHPlayerController>(World->GetFirstPlayerController()); };
	auto Cam = [PC]() { return PC() ? PC()->GetCameraPawn() : nullptr; };
	auto Hud = [PC]() { return PC() ? Cast<AIHDebugHUD>(PC()->GetHUD()) : nullptr; };
	auto Gpl = [World]() -> UIHGameplaySubsystem* { UGameInstance* GI = World ? World->GetGameInstance() : nullptr; return GI ? GI->GetSubsystem<UIHGameplaySubsystem>() : nullptr; };
	// Each smoke step first answers whatever card is up (Gameplay's dawn/milestone cards pause the clock until
	// the player continues), as a player pressing Continue would, then un-pauses. Batch 18b sat on "Start the day".
	auto Unblock = [=, this]()
	{
		UIConsole(TEXT("ih.ui.close all"));
		if (Sim() && Sim()->GetPhase() == EIHPhase::Living && Sim()->GetSpeed() == EIHSpeed::Paused) Sim()->SetSpeed(EIHSpeed::Normal);
	};
	auto Say = [=](const FString& What)
	{
		Unblock();
		UE_LOG(LogItsHistory, Display, TEXT("IH_SMOKE %s speed=%d"), *What, Sim() ? (int32)Sim()->GetSpeed() : -1);
	};
	auto Living = [Sim]() { return Sim() && Sim()->GetPhase() == EIHPhase::Living; };
	// Camera input is fed every tick by the "camera" step's Until (pan, rotate, zoom for 15 s).
	TSharedRef<float> CamClock = MakeShared<float>(0.f);

	Add(5.0f, TEXT("title"), [=, this]() { UE_LOG(LogItsHistory, Display, TEXT("IH_SMOKE step title")); Shot(TEXT("01_title")); },
		[]() { return !GShaderCompilingManager || GShaderCompilingManager->GetNumRemainingJobs() == 0; });
	Add(0.5f, TEXT("new game"), [=, this]()
	{
		if (Hud()) Hud()->SkipTitle();
		UIConsole(TEXT("ih.ui.close all"));
		if (Sim()) Sim()->SetSpeed(EIHSpeed::Normal);
		Say(FString::Printf(TEXT("step new game preset=%s"), Sim() ? *UIHSettings::PresetName(Sim()->GetLifePreset()) : TEXT("?")));
	});
	Add(20.0f, TEXT("street"), [=, this]() { Say(TEXT("step wren street")); Unblock(); Shot(TEXT("02_wren_street")); }, Living);
	Add(0.5f, TEXT("camera start"), [=, this]() { Say(TEXT("step camera")); *CamClock = 0.f; });
	Add(0.0f, TEXT("camera"), [=, this]() { Shot(TEXT("03_camera")); }, [=, this]()
	{
		const float Dt = World ? World->GetDeltaSeconds() : 0.016f;
		*CamClock += Dt;
		const float T = *CamClock;
		if (AIHCameraPawn* C = Cam())
		{
			if (T < 4.f) C->Pan(FVector2D(T < 2.f ? 1.f : -1.f, 0.f), Dt);        // D then A
			else if (T < 8.f) C->Pan(FVector2D(0.f, T < 6.f ? 1.f : -1.f), Dt);   // W then S
			else if (T < 11.f) C->Orbit((T < 9.5f ? 60.f : -60.f) * Dt, 0.f);    // E then Q
			else if (T < 15.f) C->Zoom(T < 13.f ? 2.f * Dt : -2.f * Dt);         // in then out
		}
		return T >= 15.f;
	});
	// QA-27: street pictures at 08:30, 12:30 and 17:30 game time (school/work runs, walks home). Ultra speed until
	// the hour, answering cards on the way; gives up after 90 s so a stuck clock still finishes the walk.
	struct FAt { float Hour; const TCHAR* Name; };
	for (const FAt& At : { FAt{ 8.5f, TEXT("03b_street_0830") }, FAt{ 12.5f, TEXT("03c_street_1230") }, FAt{ 17.5f, TEXT("03d_street_1730") } })
	{
		TSharedRef<float> Clock = MakeShared<float>(0.f);
		const float Hour = At.Hour;
		const FString Name = At.Name;
		Add(0.5f, Name + TEXT(" go"), [=, this]() { *Clock = 0.f; Say(FString::Printf(TEXT("step street %s"), *Name)); if (Sim()) Sim()->SetSpeed(EIHSpeed::Ultra); });
		Add(0.5f, Name, [=, this]()
		{
			if (Sim()) Sim()->SetSpeed(EIHSpeed::Normal);
			Unblock();
			UE_LOG(LogItsHistory, Display, TEXT("IH_SMOKE step %s hour=%.2f after %.0f s"), *Name, Sim() ? Sim()->GetDate().Hour : -1.f, *Clock);
			Shot(*Name);
		}, [=, this]()
		{
			*Clock += World ? World->GetDeltaSeconds() : 0.016f;
			const float H = Sim() ? Sim()->GetDate().Hour : 0.f;
			if ((H >= Hour && H < Hour + 3.f) || *Clock > 90.f) return true;
			// Ultra skips a 3 h window between checks: drop to Normal for the last 3 game hours.
			const float Ahead = FMath::Fmod(Hour - H + 24.f, 24.f);
			const EIHSpeed Want = Ahead < 3.f ? EIHSpeed::Normal : EIHSpeed::Ultra;
			if (Sim() && Sim()->GetSpeed() != Want) { if (Sim()->GetSpeed() == EIHSpeed::Paused) Unblock(); Sim()->SetSpeed(Want); }
			return false;
		});
	}
	Add(0.5f, TEXT("needs action"), [=, this]()
	{
		if (Sim()) Sim()->SetSpeed(EIHSpeed::Normal);
		UIHGameplaySubsystem* G = Gpl();
		FName Picked;
		bool bQueued = false;
		if (G)
		{
			for (const FIHActivityView& A : G->GetActivities()) { if (G->QueueActivity(A.Id)) { Picked = A.Id; bQueued = true; break; } }
		}
		Say(FString::Printf(TEXT("step needs action %s queued=%d"), *Picked.ToString(), bQueued ? 1 : 0));
	});
	Add(30.0f, TEXT("needs shot"), [=, this]() { Unblock(); Shot(TEXT("04_needs_action")); });
	// The safest available dare, as a player confirming the wheel would. Tried as a child and again at 30,
	// since most dares only open up later in life.
	auto TryDare = [=, this](const TCHAR* When)
	{
		UIHGameplaySubsystem* G = Gpl();
		FName Picked;
		bool bOk = false;
		if (G)
		{
			const FIHDareView* Best = nullptr;
			const TArray<FIHDareView> Dares = G->GetDares();
			for (const FIHDareView& D : Dares) { if (D.bAvailable && (!Best || D.DeathChance < Best->DeathChance)) Best = &D; }
			if (Best) { Picked = Best->Id; bOk = G->TryDare(Best->Id); }
		}
		Say(FString::Printf(TEXT("step dare %s %s ok=%d"), When, *Picked.ToString(), bOk ? 1 : 0));
	};
	Add(0.5f, TEXT("dare"), [=]() { TryDare(TEXT("child")); });
	Add(3.0f, TEXT("dare shot"), [=, this]() { Unblock(); Shot(TEXT("05_dare")); });
	Add(0.5f, TEXT("fast"), [=, this]() { Say(TEXT("step speed 3")); if (GEngine) GEngine->Exec(World, TEXT("ih.speed 3")); });
	Add(20.0f, TEXT("fast shot"), [=, this]() { Unblock(); Shot(TEXT("06_fast")); });
	Add(0.5f, TEXT("age 30"), [=, this]()
	{
		Say(TEXT("step age 30"));
		if (Sim() && Living()) { Sim()->SetSpeed(EIHSpeed::Paused); Sim()->AdvanceToAge(30.f); Sim()->SetSpeed(EIHSpeed::Normal); }
	});
	Add(3.0f, TEXT("age shot"), [=, this]() { Unblock(); Shot(TEXT("07_age30")); });
	// SLC-17: save at 30, live two more weeks, load the save back. IH_SAVE and IH_LOAD log the state hash: they must match,
	// the run number must go up, and the game must still be Living afterwards.
	Add(0.5f, TEXT("save"), [=, this]()
	{
		FText Error;
		const bool bSaved = Sim() && Living() && Sim()->SaveToSlot(TEXT("smoke"), Error);
		Say(FString::Printf(TEXT("step save ok=%d %s"), bSaved ? 1 : 0, *Error.ToString()));
		if (bSaved) { Sim()->SetSpeed(EIHSpeed::Paused); Sim()->AdvanceWeeks(2); Sim()->SetSpeed(EIHSpeed::Normal); }
	});
	Add(1.0f, TEXT("load"), [=, this]()
	{
		FText Error;
		const int32 RunBefore = Sim() ? Sim()->GetRunNumber() : -1;
		const bool bLoaded = Sim() && Sim()->HasSaveInSlot(TEXT("smoke")) && Sim()->LoadFromSlot(TEXT("smoke"), Error);
		Say(FString::Printf(TEXT("step load ok=%d run %d->%d living=%d %s"), bLoaded ? 1 : 0, RunBefore,
			Sim() ? Sim()->GetRunNumber() : -1, Living() ? 1 : 0, *Error.ToString()));
	});
	Add(3.0f, TEXT("load shot"), [=, this]() { Unblock(); Shot(TEXT("07a_loaded")); });
	Add(0.5f, TEXT("dare adult"), [=]() { TryDare(TEXT("adult")); });
	Add(3.0f, TEXT("dare adult shot"), [=, this]() { Unblock(); Shot(TEXT("07b_dare_adult")); });
	Add(0.5f, TEXT("die"), [=, this]() { Say(TEXT("step die")); if (Sim() && Living()) Sim()->DebugDie(TEXT("Heart failure")); });
	Add(3.0f, TEXT("death shot"), [=, this]() { Shot(TEXT("08_death")); });
	Add(2.0f, TEXT("skip shot"), [=, this]() { Shot(TEXT("09_time_skip")); }, [Sim]() { return Sim() && Sim()->GetPhase() != EIHPhase::Dying; });
	Add(4.0f, TEXT("skip shot 2"), [=, this]() { Shot(TEXT("09b_time_skip_4s")); }); // UI: the year counter is drawn ~4 s into the gap
	// Death, time skip and rebirth play out on their own (the agent auto-picks a choice); up to 120 s.
	TSharedRef<float> Waiting = MakeShared<float>(0.f);
	Add(1.0f, TEXT("reborn"), [=, this]()
	{
		Say(FString::Printf(TEXT("step next life living=%d after %.0f s"), Living() ? 1 : 0, *Waiting));
		Shot(TEXT("10_next_life"));
	}, [=]() { *Waiting += World ? World->GetDeltaSeconds() : 0.016f; return (Living() && *Waiting > 3.f) || *Waiting > 120.f || (Sim() && Sim()->GetPhase() == EIHPhase::Ended); });
	Add(60.0f, TEXT("next life shot"), [=, this]() { Say(TEXT("step next life 60 s")); Unblock(); Shot(TEXT("11_next_life_60s")); });
	Add(1.0f, TEXT("done"), [=, this]() { Say(FString::Printf(TEXT("done shots=%d"), ShotsTaken)); UE_LOG(LogItsHistory, Display, TEXT("IH_SHOTS done count=%d"), ShotsTaken); });
	Add(2.0f, TEXT("quit"), []() { FPlatformMisc::RequestExit(false); });
}

void AIHShotDirector::BuildWearProof()
{
	UWorld* World = GetWorld();
	auto Sim = [World]() { return UIHSimSubsystem::Get(World); };
	auto Town = [World]() { return AIHTownDirector::Get(World); };
	auto PC = [World]() { return Cast<AIHPlayerController>(World->GetFirstPlayerController()); };
	auto Cam = [PC]() { return PC() ? PC()->GetCameraPawn() : nullptr; };
	auto Hour = [Town](float H) { if (Town()) Town()->SetHourOverride(H); };

	struct FStage { const TCHAR* Name; float Condition; EIHBuildingStage Stage; };
	static const FStage Stages[] = {
		{ TEXT("new"), 100.f, EIHBuildingStage::Pristine }, { TEXT("kept"), 88.f, EIHBuildingStage::Pristine },
		{ TEXT("worn"), 70.f, EIHBuildingStage::Worn }, { TEXT("shabby"), 50.f, EIHBuildingStage::Shabby },
		{ TEXT("derelict"), 30.f, EIHBuildingStage::Derelict }, { TEXT("ruin"), 12.f, EIHBuildingStage::Ruin },
		{ TEXT("empty"), 2.f, EIHBuildingStage::EmptyLot },
	};
	constexpr int32 NumStages = UE_ARRAY_COUNT(Stages);
	TSharedRef<FVector> Origin = MakeShared<FVector>(FVector::ZeroVector);
	TSharedRef<float> Spacing = MakeShared<float>(1400.f);
	// Spawned houses by stage, so each close-up can frame the real bounds (roofs differ per kit).
	TSharedRef<TArray<TWeakObjectPtr<AActor>>> Houses = MakeShared<TArray<TWeakObjectPtr<AActor>>>();

	Add(1.5f, TEXT("setup"), [=, this]()
	{
		if (Sim()) Sim()->SetSpeed(EIHSpeed::Paused);
		if (PC() && PC()->GetHUD()) PC()->GetHUD()->bShowHUD = false;
		UIConsole(TEXT("ih.ui.moments hold")); // no Gameplay cards over the proof (UI-16)
		UIConsole(TEXT("ih.ui.close all"));
		UIConsole(TEXT("ih.ui.hud hide"));      // UI's HUD layer off for proofs (skipped until UI adds it)
		Hour(10.5f);

		FString KindName = TEXT("House");
		FParse::Value(FCommandLine::Get(), TEXT("-ihwearkind="), KindName);
		const UEnum* KindEnum = StaticEnum<EIHBuildingKind>();
		const int64 KindValue = KindEnum ? KindEnum->GetValueByNameString(KindName) : INDEX_NONE;
		const EIHBuildingKind Kind = KindValue == INDEX_NONE ? EIHBuildingKind::House : EIHBuildingKind(KindValue);

		FIHBuildingView Base;
		Base.Id = 900000;
		Base.Kind = Kind;
		Base.Name = TEXT("Wear proof");
		Base.bOpen = true;

		UClass* Class = AIHBuildingActor::StaticClass();
		FString ClassPath;
		if (FParse::Value(FCommandLine::Get(), TEXT("-ihwearclass="), ClassPath) && !ClassPath.IsEmpty())
		{
			if (UClass* C = TSoftClassPtr<AIHBuildingActor>(FSoftObjectPath(ClassPath)).LoadSynchronous()) Class = C;
			else UE_LOG(LogItsHistory, Warning, TEXT("IH_WEARPROOF class %s did not load; using the placeholder."), *ClassPath);
		}
		else if (const UIHSettings* S = UIHSettings::Get(); !S->BuildingKit.IsNull())
		{
			if (UIHBuildingKit* Kit = S->BuildingKit.LoadSynchronous())
			{
				const TSoftClassPtr<AIHBuildingActor> Soft = Kit->PickClass(Base);
				if (UClass* C = Soft.IsNull() ? nullptr : Soft.LoadSynchronous()) Class = C;
			}
		}
		UE_LOG(LogItsHistory, Display, TEXT("IH_WEARPROOF class=%s kind=%s"), *Class->GetPathName(), *KindName);

		AIHBuildingActor* Probe = Class->GetDefaultObject<AIHBuildingActor>();
		const EIHBuildingKind Saved = Probe->Kind;
		Probe->Kind = Kind;
		const FVector2D Footprint = Probe->GetFootprint();
		Probe->Kind = Saved;
		*Spacing = Footprint.X + 500.f;

		// Away from the town, on its own ground.
		const FVector Centre = Town() ? Town()->GetTownCentre() : FVector::ZeroVector;
		const float Extent = Town() ? Town()->GetTownExtent() : 8000.f;
		*Origin = Centre + FVector(0.f, -(Extent + 6000.f + Footprint.Y), 0.f);

		if (UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")))
		{
			const float Len = *Spacing * NumStages + 4000.f;
			AStaticMeshActor* Ground = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(),
				FTransform(FRotator::ZeroRotator, *Origin - FVector(*Spacing * (NumStages - 1) * 0.5f, 0.f, 0.f), FVector(Len / 100.f, (Footprint.Y + 2.f * *Spacing * NumStages * 1.5f + 8000.f) / 100.f, 1.f)));
			if (Ground)
			{
				Ground->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
				Ground->GetStaticMeshComponent()->SetStaticMesh(Plane);
				if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
				{
					UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(M, Ground);
					Mid->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.16f, 0.22f, 0.1f));
					Ground->GetStaticMeshComponent()->SetMaterial(0, Mid);
				}
				ProofActors.Add(Ground);
			}
		}

		for (int32 i = 0; i < NumStages; ++i)
		{
			FIHBuildingView V = Base;
			V.Id = Base.Id + i;
			V.Wear = 1.f - Stages[i].Condition / 100.f;
			V.Stage = Stages[i].Stage;
			// Seen from the street side (-Y), +X runs right to left, so stages go toward -X to read new..empty left to right.
			const FTransform T(FRotator::ZeroRotator, *Origin - FVector(*Spacing * i, 0.f, 0.f));
			AIHBuildingActor* B = World->SpawnActorDeferred<AIHBuildingActor>(Class, T, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			Houses->SetNum(NumStages);
			if (!B) continue;
			(*Houses)[i] = B;
			B->Kind = Kind;
			B->ApplyView(V);
			B->FinishSpawning(T);
			B->ApplyWear(V.Wear);
			ProofActors.Add(B);
			UE_LOG(LogItsHistory, Display, TEXT("IH_WEARPROOF stage=%s wear=%.2f"), Stages[i].Name, V.Wear);
		}
	}, []() { return !GShaderCompilingManager || GShaderCompilingManager->GetNumRemainingJobs() == 0; });

	auto RowCentre = [Origin, Spacing]() { return *Origin - FVector(*Spacing * (NumStages - 1) * 0.5f, 0.f, 0.f); };
	auto RowDist = [Spacing]() { return *Spacing * NumStages * 1.45f; };
	Add(0.5f, TEXT("row"), [=, this]() { if (Cam()) Cam()->SetView(RowCentre(), 90.f, -16.f, RowDist(), true); },
		[]() { return !GShaderCompilingManager || GShaderCompilingManager->GetNumRemainingJobs() == 0; });
	Add(4.0f, TEXT("wear_row_day"), [=, this]() { Shot(TEXT("wear_row_day")); });
	Add(0.5f, TEXT("dusk"), [=, this]() { Hour(19.4f); });
	Add(4.0f, TEXT("wear_row_dusk"), [=, this]() { Shot(TEXT("wear_row_dusk")); });
	Add(0.5f, TEXT("night"), [=, this]() { Hour(23.f); });
	Add(4.0f, TEXT("wear_row_night"), [=, this]() { Shot(TEXT("wear_row_night")); });
	Add(0.5f, TEXT("day"), [=, this]() { Hour(10.5f); });
	for (int32 i = 0; i < NumStages; ++i)
	{
		const FString Name = FString::Printf(TEXT("wear_%d_%s"), i + 1, Stages[i].Name);
		Add(0.5f, TEXT("frame ") + Name, [=, this]()
		{
			FVector Focus = *Origin - FVector(*Spacing * i, 0.f, -150.f);
			float Dist = *Spacing * 1.25f;
			if (AActor* H = Houses->IsValidIndex(i) ? (*Houses)[i].Get() : nullptr)
			{
				FVector BoxOrigin, BoxExtent;
				H->GetActorBounds(true, BoxOrigin, BoxExtent);
				if (!BoxExtent.IsNearlyZero())
				{
					// Fit the whole house (roof and chimney included) with a margin, whatever its height.
					const float Fov = PC() && PC()->PlayerCameraManager ? PC()->PlayerCameraManager->GetFOVAngle() : 40.f;
					const float HalfFov = FMath::DegreesToRadians(FMath::Clamp(Fov, 15.f, 120.f) * 0.5f);
					Focus = BoxOrigin;
					Dist = FMath::Max(BoxExtent.Size() * 1.15f / FMath::Tan(HalfFov), 800.f);
				}
			}
			if (Cam()) Cam()->SetView(Focus, 65.f, -14.f, Dist, true);
		});
		Add(3.0f, Name, [=, this]() { Shot(Name); });
	}
	Add(1.0f, TEXT("done"), [=, this]() { UE_LOG(LogItsHistory, Display, TEXT("IH_SHOTS done count=%d"), ShotsTaken); });
	Add(2.0f, TEXT("quit"), []() { FPlatformMisc::RequestExit(false); });
}

// Proof only: the seven age copies all carry the player's person id, so each spawn
// overwrites that id's entry in UIHCharacterLooks' cache. Don't reuse this as gameplay code.
void AIHShotDirector::BuildCastProof()
{
	UWorld* World = GetWorld();
	auto Sim = [World]() { return UIHSimSubsystem::Get(World); };
	auto Town = [World]() { return AIHTownDirector::Get(World); };
	auto PC = [World]() { return Cast<AIHPlayerController>(World->GetFirstPlayerController()); };
	auto Cam = [PC]() { return PC() ? PC()->GetCameraPawn() : nullptr; };
	auto Hour = [Town](float H) { if (Town()) Town()->SetHourOverride(H); };

	static const float Ages[] = { 0.5f, 2.5f, 8.f, 15.f, 26.f, 50.f, 78.f };
	constexpr int32 NumAges = UE_ARRAY_COUNT(Ages);
	constexpr float Spacing = 160.f;
	TSharedRef<FVector> AgesOrigin = MakeShared<FVector>(FVector::ZeroVector);
	TSharedRef<FVector> FamilyOrigin = MakeShared<FVector>(FVector::ZeroVector);
	TSharedRef<int32> FamilyCount = MakeShared<int32>(0);

	auto StageFor = [](float Age)
	{
		return Age < 3.f ? EIHLifeStage::Infant : Age < 13.f ? EIHLifeStage::Child : Age < 18.f ? EIHLifeStage::Adolescent
			: Age < 65.f ? EIHLifeStage::Adult : EIHLifeStage::Elder;
	};

	Add(1.0f, TEXT("live"), [=]()
	{
		if (!Sim()) return;
		Sim()->SetSpeed(EIHSpeed::Paused);
		Sim()->AdvanceToAge(26.f);
	});
	Add(1.5f, TEXT("setup"), [=, this]()
	{
		if (!Sim()) return;
		Sim()->SetSpeed(EIHSpeed::Paused);
		if (PC() && PC()->GetHUD()) PC()->GetHUD()->bShowHUD = false;
		UIConsole(TEXT("ih.ui.moments hold")); // no Gameplay cards over the proof (UI-16)
		UIConsole(TEXT("ih.ui.close all"));
		UIConsole(TEXT("ih.ui.hud hide"));      // UI's HUD layer off for proofs (skipped until UI adds it)
		Hour(10.5f);

		const FVector Centre = Town() ? Town()->GetTownCentre() : FVector::ZeroVector;
		const float Extent = Town() ? Town()->GetTownExtent() : 8000.f;
		*AgesOrigin = Centre + FVector(0.f, -(Extent + 5000.f), 0.f);
		// Rows run toward -X so they read left to right from the camera; the family stands apart.
		*FamilyOrigin = *AgesOrigin - FVector(Spacing * (NumAges + 3), 0.f, 0.f);

		if (UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")))
		{
			AStaticMeshActor* Ground = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(),
				FTransform(FRotator::ZeroRotator, *AgesOrigin + FVector(-Spacing * 8.f, 0.f, 2.f), FVector(60.f, 40.f, 1.f)));
			if (Ground)
			{
				Ground->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
				Ground->GetStaticMeshComponent()->SetStaticMesh(Plane);
				if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
				{
					UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(M, Ground);
					Mid->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.42f, 0.38f, 0.30f));
					Ground->GetStaticMeshComponent()->SetMaterial(0, Mid);
				}
				ProofActors.Add(Ground);
			}
		}

		auto SpawnAt = [&](const FIHPersonView& V, const FVector& At)
		{
			const FTransform T(FRotator(0.f, -90.f, 0.f), At + FVector(0.f, 0.f, 100.f));
			AIHCharacter* C = World->SpawnActorDeferred<AIHCharacter>(AIHCharacter::StaticClass(), T, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (!C) return;
			C->ApplyPersonView(V); // stored; applied (scaled to the ground) at BeginPlay
			C->FinishSpawning(T);
			ProofActors.Add(C);
			const FIHCharacterLook& L = C->GetLook();
			UE_LOG(LogItsHistory, Display, TEXT("IH_CASTPROOF %s age=%.1f band=%s height=%.0fcm heads=%.2f grey=%.2f valid=%d"),
				*V.FullName(), V.AgeYears, *UEnum::GetValueAsString(L.BodyBand), L.HeightCm, L.HeadsTall, L.GreyFraction, L.bValid ? 1 : 0);
		};

		// Row 1: the player at every age.
		FIHPersonView Me;
		if (Sim()->GetPerson(Sim()->GetPlayerPerson(), Me))
		{
			for (int32 i = 0; i < NumAges; ++i)
			{
				FIHPersonView V = Me;
				V.AgeYears = Ages[i];
				V.Stage = StageFor(Ages[i]);
				V.bIsPlayer = false; // no ink ring: we're comparing bodies
				SpawnAt(V, *AgesOrigin - FVector(Spacing * i, 0.f, 0.f));
			}
		}

		// Row 2: a real family. The living adult with known parents and the most children.
		int32 Best = -1, BestKids = 0;
		TMap<int32, TArray<int32>> Kids;
		for (int32 Id : Sim()->GetLivingPeople())
		{
			FIHPersonView V;
			if (!Sim()->GetPerson(Id, V)) continue;
			if (V.Mother >= 0) Kids.FindOrAdd(V.Mother).Add(Id);
		}
		for (const TPair<int32, TArray<int32>>& K : Kids)
		{
			FIHPersonView P;
			if (!Sim()->GetPerson(K.Key, P) || P.Mother < 0 || P.Father < 0) continue;
			if (K.Value.Num() > BestKids) { Best = K.Key; BestKids = K.Value.Num(); }
		}
		TArray<int32> Family;
		FIHPersonView Parent;
		if (Best >= 0 && Sim()->GetPerson(Best, Parent))
		{
			Family = { Parent.Mother, Parent.Father, Best };
			if (Parent.Partner >= 0) Family.Add(Parent.Partner);
			TArray<int32> Children = Kids[Best];
			Children.Sort();
			for (int32 i = 0; i < FMath::Min(Children.Num(), 4); ++i) Family.Add(Children[i]);
		}
		for (int32 i = 0; i < Family.Num(); ++i)
		{
			FIHPersonView V;
			if (Sim()->GetPerson(Family[i], V)) { V.bIsPlayer = false; SpawnAt(V, *FamilyOrigin - FVector(Spacing * i, 0.f, 0.f)); }
		}
		*FamilyCount = Family.Num();
		UE_LOG(LogItsHistory, Display, TEXT("IH_CASTPROOF family of %d around person %d"), Family.Num(), Best);
	}, [Sim]() { return Sim() && Sim()->GetPhase() == EIHPhase::Living; });

	auto Frame = [=](const FVector& Origin, int32 Count, float Yaw, float Pitch, float Extra)
	{
		const FVector Mid = Origin - FVector(Spacing * (FMath::Max(Count, 1) - 1) * 0.5f, 0.f, -80.f);
		if (Cam()) Cam()->SetView(Mid, Yaw, Pitch, FMath::Max(Spacing * Count * 1.6f, 700.f) + Extra, true);
	};
	Add(0.5f, TEXT("frame ages"), [=]() { Frame(*AgesOrigin, NumAges, 90.f, -8.f, 0.f); },
		[]() { return !GShaderCompilingManager || GShaderCompilingManager->GetNumRemainingJobs() == 0; });
	Add(3.0f, TEXT("cast_ages"), [=, this]() { Shot(TEXT("cast_ages")); });
	Add(0.5f, TEXT("frame ages 3q"), [=]() { Frame(*AgesOrigin, NumAges, 60.f, -12.f, 0.f); });
	Add(3.0f, TEXT("cast_ages_3q"), [=, this]() { Shot(TEXT("cast_ages_3q")); });
	Add(0.5f, TEXT("frame family"), [=]() { Frame(*FamilyOrigin, *FamilyCount, 90.f, -8.f, 0.f); });
	Add(3.0f, TEXT("cast_family"), [=, this]() { Shot(TEXT("cast_family")); });
	Add(0.5f, TEXT("frame both"), [=]() { Frame(*AgesOrigin, NumAges + 3 + *FamilyCount, 90.f, -22.f, 0.f); });
	Add(3.0f, TEXT("cast_both"), [=, this]() { Shot(TEXT("cast_both")); });
	Add(1.0f, TEXT("done"), [=, this]() { UE_LOG(LogItsHistory, Display, TEXT("IH_SHOTS done count=%d"), ShotsTaken); });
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
