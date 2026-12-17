// IT'S HISTORY - a game by Apoth/TP. Cinematics studio (CIN-01): plays the time-skip.
#include "IHCinematicsSubsystem.h"

#include "CineCameraActor.h"
#include "CineCameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include "IHBuildingActor.h"
#include "IHSimSubsystem.h"
#include "ItsHistorySim.h"

#include "IHCinematicsState.h"
#include "IHGameplaySubsystem.h"

using IHCine::ToV;
using IHCine::ToF;

namespace
{

	EIHSkipBeat ToBeat(ihcine::Beat B)
	{
		switch (B)
		{
		case ihcine::Beat::Lift: return EIHSkipBeat::Lift;
		case ihcine::Beat::Years: return EIHSkipBeat::Years;
		case ihcine::Beat::Title: return EIHSkipBeat::Title;
		case ihcine::Beat::Descend: return EIHSkipBeat::Descend;
		case ihcine::Beat::Loop: return EIHSkipBeat::Loop;
		case ihcine::Beat::Epilogue: return EIHSkipBeat::Epilogue;
		default: return EIHSkipBeat::Done;
		}
	}

	ihcine::SkipKind ToKind(EIHSkipKind K)
	{
		return K == EIHSkipKind::Loop ? ihcine::SkipKind::Loop : (K == EIHSkipKind::RunEnd ? ihcine::SkipKind::RunEnd : ihcine::SkipKind::Gap);
	}

	int32 SeasonOf(const FIHDate& D) { return FMath::Clamp(D.Week / 13, 0, 3); }
}

UIHCinematicsSubsystem::UIHCinematicsSubsystem() = default;

UIHCinematicsSubsystem::~UIHCinematicsSubsystem()
{
	delete State;
	State = nullptr;
}

bool UIHCinematicsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UIHCinematicsSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	delete State;
	State = new FIHCinematicsState();
	LoadTuning();
	LoadSceneTuning();
	UGameInstance* GI = InWorld.GetGameInstance();
	Sim = GI ? GI->GetSubsystem<UIHSimSubsystem>() : nullptr;
	if (UIHGameplaySubsystem* Gameplay = GI ? GI->GetSubsystem<UIHGameplaySubsystem>() : nullptr)
	{
#if IHCIN_GPL_MOMENT_WITH
		Gameplay->OnMomentWith.AddDynamic(this, &UIHCinematicsSubsystem::HandleMomentWith);
#else
		Gameplay->OnMoment.AddDynamic(this, &UIHCinematicsSubsystem::HandleMoment);
#endif
	}
	if (Sim)
	{
		Sim->OnPhaseChanged.AddDynamic(this, &UIHCinematicsSubsystem::HandlePhaseChanged);
		Sim->OnTimeSkipResolved.AddDynamic(this, &UIHCinematicsSubsystem::HandleTimeSkipResolved);
		Sim->OnVerbDone.AddDynamic(this, &UIHCinematicsSubsystem::HandleVerbDone);
	}
	if (!IConsoleManager::Get().FindConsoleObject(TEXT("ih.cine.preview")))
	{
		PreviewCommand = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("ih.cine.preview"),
			TEXT("Play the time-skip sequence without dying: ih.cine.preview <gap years> [loop|end]. Changes nothing in the sim."),
			FConsoleCommandWithArgsDelegate::CreateWeakLambda(this, [this](const TArray<FString>& Args)
			{
				const int32 Gap = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 34;
				const FString Mode = Args.Num() > 1 ? Args[1] : FString();
				Preview(Gap, Mode == TEXT("loop") ? EIHSkipKind::Loop : (Mode == TEXT("end") ? EIHSkipKind::RunEnd : EIHSkipKind::Gap));
			}),
			ECVF_Default);
	}
}

void UIHCinematicsSubsystem::Deinitialize()
{
	if (Sim)
	{
		Sim->OnPhaseChanged.RemoveDynamic(this, &UIHCinematicsSubsystem::HandlePhaseChanged);
		Sim->OnTimeSkipResolved.RemoveDynamic(this, &UIHCinematicsSubsystem::HandleTimeSkipResolved);
		Sim->OnVerbDone.RemoveDynamic(this, &UIHCinematicsSubsystem::HandleVerbDone);
	}
	if (UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
	{
		if (UIHGameplaySubsystem* Gameplay = GI->GetSubsystem<UIHGameplaySubsystem>())
		{
#if IHCIN_GPL_MOMENT_WITH
			Gameplay->OnMomentWith.RemoveDynamic(this, &UIHCinematicsSubsystem::HandleMomentWith);
#else
			Gameplay->OnMoment.RemoveDynamic(this, &UIHCinematicsSubsystem::HandleMoment);
#endif
		}
	}
	ApplyTimeScale(1.f);
	if (PreviewCommand)
	{
		IConsoleManager::Get().UnregisterConsoleObject(PreviewCommand);
		PreviewCommand = nullptr;
	}
	HeadlineFilter.Reset();
	delete State;
	State = nullptr;
	Super::Deinitialize();
}

TStatId UIHCinematicsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UIHCinematicsSubsystem, STATGROUP_Tickables);
}

void UIHCinematicsSubsystem::LoadTuning()
{
	const FString Candidates[] = {
		FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data/Cinematics/timeskip.json"),
		FPaths::ProjectDir() / TEXT("../Data/Cinematics/timeskip.json"),
	};
	for (const FString& C : Candidates)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *C)) continue;
		std::string Error;
		if (ihcine::applyTuningJson(TCHAR_TO_UTF8(*Text), State->Tuning, Error))
		{
			UE_LOG(LogItsHistory, Log, TEXT("IH_CINE tuning loaded from %s"), *C);
		}
		else
		{
			UE_LOG(LogItsHistory, Warning, TEXT("IH_CINE %s: %s (using defaults)"), *C, UTF8_TO_TCHAR(Error.c_str()));
		}
		return;
	}
	UE_LOG(LogItsHistory, Log, TEXT("IH_CINE no timeskip.json found, using built-in defaults"));
}

// --- phases ------------------------------------------------------------------------

void UIHCinematicsSubsystem::HandlePhaseChanged(EIHPhase NewPhase, EIHPhase OldPhase)
{
	// A new run or a load sets the sim's phase straight from Boot (Old == Boot) without a
	// Boot broadcast: whatever was playing belongs to the old run, so drop it and give the view back.
	if (OldPhase == EIHPhase::Boot || NewPhase == EIHPhase::Boot)
	{
		if (bActive) EndSkip(true);
		if (SceneKind != EIHSceneKind::None) EndScene(false);
		RecognizedLife = -1; // a new run or a load: recognition starts over
		Recognized.Reset();
	}
	// Defensive (the sim today only goes Dying -> TimeSkip): a death that doesn't go on to the time-skip: stop the slow-motion;
	// the run's end keeps its last still frame, anything else gets the player's view back.
	if (OldPhase == EIHPhase::Dying && NewPhase != EIHPhase::TimeSkip && SceneKind == EIHSceneKind::Death)
	{
		EndScene(true, NewPhase == EIHPhase::Ended);
	}

	if (NewPhase == EIHPhase::Dying)
	{
		// A preview still playing hands the view back before the real death plays.
		if (bPreview) EndSkip(true);
		if (SceneKind != EIHSceneKind::None) EndScene(false);
		CaptureDeath();
		BeginDeathScene();
	}
	else if (NewPhase == EIHPhase::TimeSkip)
	{
		// A real death ends any preview that was playing.
		if (bPreview) EndSkip(false);
		// The death's look (drained colour, bars) fades out over the lift instead of popping.
		CarrySaturation = SceneKind == EIHSceneKind::Death ? SceneFrame.Saturation : 1.f;
		CarryLetterbox = SceneKind == EIHSceneKind::Death ? SceneFrame.Letterbox : 0.f;
		CarryVignette = SceneKind == EIHSceneKind::Death ? SceneFrame.Vignette : 0.f;
		CarryTime = 0.0;
		// The death hands its camera straight to the lift.
		if (SceneKind == EIHSceneKind::Death) EndScene(false, true);
		else if (SceneKind != EIHSceneKind::None) EndScene(false);
		ApplyTimeScale(1.f);
		BeginSkip();
	}
#if !IHCIN_SLICE_SKIP_HOLD
	else if (bActive && !bPreview && NewPhase == EIHPhase::Reborn)
	{
		// Without Slice's hold the sim leaves the time-skip after TimeSkipSeconds:
		// go straight to the descent so the new life is still where the camera lands.
		SkipAhead();
	}
#endif
	else if (bActive && !bPreview && (NewPhase == EIHPhase::Living || NewPhase == EIHPhase::Boot))
	{
		// Control returns to the player (or a new run starts): the sequence ends here,
		// unless the camera is still landing (Tick ends it on the last frame).
		const bool bLanding = NewPhase == EIHPhase::Living && bPlanned && Frame.Beat == EIHSkipBeat::Descend;
		if (!bLanding) EndSkip(true);
	}
	if ((NewPhase == EIHPhase::Living || NewPhase == EIHPhase::Boot) && SceneKind == EIHSceneKind::Birth)
	{
		// Control is back with the player: finish the first look by blending to the follow camera.
		EndScene(true);
	}
}

void UIHCinematicsSubsystem::CaptureDeath()
{
	// The sim can still be read while Dying plays; not once the time-skip starts.
	if (Sim) StartSeason = SeasonOf(Sim->GetDate());
}

void UIHCinematicsSubsystem::BeginSkip()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!World || !State) return;

	ihcine::SkipInput& In = State->Input;
	In = ihcine::SkipInput();
	In.startSeason = StartSeason;
	In.reduceMotion = bReduceMotion;

	// The town's middle and size, from the building actors the director placed.
	FVector Sum = FVector::ZeroVector;
	int32 N = 0;
	for (TActorIterator<AIHBuildingActor> It(World); It; ++It)
	{
		Sum += It->GetActorLocation();
		++N;
	}
	const FVector Centre = N > 0 ? Sum / double(N) : FVector::ZeroVector;
	double Radius = 8000.0;
	for (TActorIterator<AIHBuildingActor> It(World); It; ++It)
	{
		Radius = FMath::Max(Radius, FVector::Dist2D(It->GetActorLocation(), Centre) + 2000.0);
	}
	In.townCentre = ToV(Centre);
	In.townRadiusCm = Radius;

	// Start exactly where the gameplay camera is; the life ended where it looks.
	if (PC && PC->PlayerCameraManager)
	{
		const FVector Loc = PC->PlayerCameraManager->GetCameraLocation();
		const FVector Fwd = PC->PlayerCameraManager->GetCameraRotation().Vector();
		FVector Target = Loc + Fwd * 1000.0;
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(IHCineDeathPlace), false);
		Params.AddIgnoredActor(PC->GetPawn());
		if (World->LineTraceSingleByChannel(Hit, Loc, Loc + Fwd * 20000.0, ECC_Visibility, Params)) Target = Hit.ImpactPoint;
		In.hasStartPose = true;
		In.startPose.position = ToV(Loc);
		In.startPose.target = ToV(Target);
		In.startPose.fovDeg = PC->PlayerCameraManager->GetFOVAngle();
		In.startPose.fstop = State->Tuning.fstopClose;
		In.startPose.focusCm = FVector::Dist(Loc, Target);
		In.deathPlace = ToV(Target);
	}
	else
	{
		In.deathPlace = In.townCentre;
	}

	EnsureCamera();
	if (PC && Camera)
	{
		if (PC->GetViewTarget() != Camera) PreviousViewTarget = PC->GetViewTarget();
		const ihcine::CameraPose P = ihcine::liftPose(In, State->Tuning, 0.0);
		ApplyCamera(ToF(P.position), ToF(P.target), float(P.fovDeg), float(P.fstop), float(P.focusCm));
		PC->SetViewTargetWithBlend(Camera, 0.f);
	}
	bActive = true;
	bPlanned = false;
	PreRoll = 0.0;
	bSkipPending = false;
	PlanTime = 0.0;
	StageApplied.Reset();
	ViewsAfter.Reset();
	Frame = FIHSkipFrame();
}

void UIHCinematicsSubsystem::HandleTimeSkipResolved(const FIHTimeSkipView& Skip)
{
	if (!bActive) BeginSkip();
	PlanFrom(Skip);
}

void UIHCinematicsSubsystem::PlanFrom(const FIHTimeSkipView& Skip)
{
	if (!State) return;
	ihcine::SkipInput& In = State->Input;
	// A loop is the sim's causal rule, not a short gap.
	const bool bLoop = Skip.GapYears <= 0 && !Skip.CausalRule.IsEmpty();
	const EIHSkipKind Kind = !Skip.bReborn ? EIHSkipKind::RunEnd : (bLoop ? EIHSkipKind::Loop : EIHSkipKind::Gap);
	In.kind = ToKind(Kind);
	In.fromYear = Skip.FromYear;
	In.toYear = Skip.ToYear;
	In.populationBefore = Skip.PopulationBefore;
	In.populationAfter = Skip.PopulationAfter;
	In.preRollSeconds = PreRoll;
	// Only headlines UI will show get a card (and a pause in the counter).
	In.headlines.clear();
	HeadlineMap.Reset();
	for (int32 i = 0; i < Skip.Headlines.Num(); ++i)
	{
		const FIHFactView& H = Skip.Headlines[i];
		if (HeadlineFilter && !HeadlineFilter(H)) continue;
		In.headlines.push_back(ihcine::SkipHeadline{H.Id, H.Year, double(H.Significance)});
		HeadlineMap.Add(i);
	}

	// Buildings: wear before the gap (from the view), after it (from the town now).
	In.buildings.clear();
	ViewsAfter.Reset();
	if (Sim && !bPreview)
	{
		for (const FIHBuildingView& V : Sim->GetBuildings()) ViewsAfter.Add(V.Id, V);
	}
	for (const TPair<int32, FIHBuildingView>& After : ViewsAfter)
	{
		const float* Before = Skip.ConditionBefore.Find(After.Key);
		const double WearBefore = Before ? FMath::Clamp(1.0 - double(*Before) / 100.0, 0.0, 1.0) : double(After.Value.Wear);
		In.buildings.push_back(ihcine::SkipBuilding{After.Key, WearBefore, double(After.Value.Wear)});
	}
	std::sort(In.buildings.begin(), In.buildings.end(), [](const ihcine::SkipBuilding& A, const ihcine::SkipBuilding& B) { return A.id < B.id; });

	// Where the new life starts: its home's front door.
	In.birthPlace = In.townCentre;
	In.endSeason = In.startSeason;
	if (Sim && !bPreview && Kind != EIHSkipKind::RunEnd)
	{
		In.endSeason = SeasonOf(Sim->GetDate());
		const FIHLifeView Life = Sim->GetPlayerLife();
		if (AIHBuildingActor* Home = FindBuilding(Life.Home)) In.birthPlace = ToV(Home->GetDoorLocation());
	}
	else if (bPreview)
	{
		for (TActorIterator<AIHBuildingActor> It(GetWorld()); It; ++It)
		{
			if (It->Kind == EIHBuildingKind::House) { In.birthPlace = ToV(It->GetDoorLocation()); break; }
		}
	}

	State->Plan = ihcine::planTimeSkip(In, State->Tuning);
	bPlanned = true;
	PlanTime = 0.0;
	StageApplied.Reset();
#if IHCIN_SLICE_SKIP_HOLD
	if (Sim && !bPreview) Sim->SetTimeSkipHold(float(State->Plan.duration));
#endif
#if IHCIN_SLICE_OWNS_SKIP
	if (Sim && !bPreview) Sim->SetCinematicOwnsSkip(true);
#endif
	UE_LOG(LogItsHistory, Log, TEXT("IH_CINE skip planned: kind=%d gap=%d duration=%.2fs cards=%d buildings=%d preroll=%.2fs"),
		int32(Kind), State->Plan.gapYears, State->Plan.duration, int32(State->Plan.cards.size()), int32(State->Plan.buildings.size()), PreRoll);
	OnSkipStarted.Broadcast(Kind);
	for (const ihcine::Cue& C : ihcine::cuesBetween(State->Plan, -1.0, 0.0)) OnSkipCue.Broadcast(FName(UTF8_TO_TCHAR(C.id.c_str())), C.arg);
}

void UIHCinematicsSubsystem::EndSkip(bool bBlendBack)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (bBlendBack && PC)
	{
		AActor* Back = PC->GetPawn() ? static_cast<AActor*>(PC->GetPawn()) : PreviousViewTarget.Get();
		if (Back && Back != Camera) PC->SetViewTargetWithBlend(Back, BlendBackSeconds, VTBlend_EaseInOut, 2.f);
		ApplyFade(0.f);
	}
#if IHCIN_SLICE_OWNS_SKIP
	if (Sim && !bPreview) Sim->SetCinematicOwnsSkip(false);
#endif
	bActive = false;
	ApplyPost(1.f, 0.f, 0.f, 0.f); // drop the time-skip's grain, fringe and motion blur
	bPlanned = false;
	bPreview = false;
	OnSkipEnded.Broadcast();
}

void UIHCinematicsSubsystem::SkipAhead()
{
	if (!bActive || !State) return;
	if (!bPlanned)
	{
		bSkipPending = true; // applied the moment the plan arrives
		return;
	}
	PlanTime = FMath::Max(PlanTime, State->Plan.skipToTime);
}

bool UIHCinematicsSubsystem::SkipCurrent()
{
	if (!State) return false;
	switch (SceneKind)
	{
	case EIHSceneKind::Milestone:
		EndScene(false);
		return true;
	case EIHSceneKind::Birth:
#if IHCIN_SLICE_REBORN_HOLD
		if (Sim) Sim->SetRebornHold(0.f); // the sim's own Reborn length decides when play resumes
#endif
		EndScene(true);
		return true;
	case EIHSceneKind::Death:
		// The sim's Dying phase keeps its length; the scene jumps to its still last frame
		// (cues on the way still fire, so the music stops cleanly).
		if (SceneTime < State->Death.duration)
		{
			TickScene(State->Death.duration - SceneTime);
			return true;
		}
		return false;
	default:
		break;
	}
	if (bActive && bPreview)
	{
		EndSkip(true);
		return true;
	}
	if (bActive)
	{
		SkipAhead();
		return true;
	}
	return false;
}

// --- every frame -------------------------------------------------------------------

void UIHCinematicsSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!State) return;
	// Scenes run on real time, whatever the world's dilation (debug slomo included).
	const AWorldSettings* WS = GetWorld() ? GetWorld()->GetWorldSettings() : nullptr;
	const float Dilation = WS ? FMath::Max(0.01f, WS->GetEffectiveTimeDilation()) : 1.f;
	const double RealDelta = double(DeltaTime) / double(Dilation);
	if (Sim && Sim->GetPhase() == EIHPhase::Dying) OnDyingFrame.Broadcast(Sim->GetPhaseAlpha());
	if (SceneKind != EIHSceneKind::None || bActive)
	{
		// The skip key works in the packaged game without any UI: Enter or gamepad B.
		APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		// A press meant for the death scene can't also skip the whole time-skip: ignore the first 0.3 s of the lift.
		// Nor can the press that opened something (a record's panel) skip the scene it started.
		const bool bJustLifted = (bActive && SceneKind == EIHSceneKind::None && CarryTime < 0.3) || (SceneKind != EIHSceneKind::None && SceneTime < 0.3);
		if (PC && !bJustLifted && (PC->WasInputKeyJustPressed(EKeys::Enter) || PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Right)))
		{
			SkipCurrent();
		}
	}
	if (SceneKind != EIHSceneKind::None) TickScene(RealDelta);
	else if (!bActive) CheckRecognition(RealDelta);
	if (!bActive) return;
	CarryTime += RealDelta;
	// The death's drained colour, vignette and bars ease out over the first 1.5 s of the lift.
	const float CarryA = FMath::SmoothStep(0.f, 1.f, float(CarryTime / 1.5));
	ApplyPost(FMath::Lerp(CarrySaturation, 1.f, CarryA), FMath::Lerp(CarryVignette, 0.f, CarryA), 0.f, 0.f);
	const float CarriedLetterbox = FMath::Lerp(CarryLetterbox, 0.f, CarryA);

	if (!bPlanned)
	{
		// The sim is still resolving the gap: keep lifting (it holds part-way if this takes long).
		PreRoll += DeltaTime;
		const ihcine::SkipTuning& T = State->Tuning;
		double LiftFade = 0.0;
		const ihcine::CameraPose P = ihcine::liftPose(State->Input, T, PreRoll, &LiftFade);
		ApplyCamera(ToF(P.position), ToF(P.target), float(P.fovDeg), float(P.fstop), float(P.focusCm));
		if (State->Input.reduceMotion) ApplyFade(float(LiftFade)); // only reduced motion dips; leave other fades alone
		Frame.Fade = float(LiftFade);
		const double Lift = T.liftSeconds > 0 ? FMath::Min(PreRoll, T.liftSeconds * T.preRollMaxFraction) / T.liftSeconds : 1.0;
		const double S = Lift * Lift * (3.0 - 2.0 * Lift);
		Frame.Beat = EIHSkipBeat::Lift;
		Frame.EchoWeight = float(T.echoDuringYears * S);
		Frame.OldGradeWeight = 1.f - Frame.EchoWeight;
		Frame.NewGradeWeight = 0.f;
		Frame.CameraLocation = ToF(P.position);
		Frame.CameraTarget = ToF(P.target);
		Frame.CameraFov = float(P.fovDeg);
		Frame.Letterbox = CarriedLetterbox;
		OnSkipFrame.Broadcast(Frame);
		return;
	}

	if (bSkipPending)
	{
		bSkipPending = false;
		PlanTime = FMath::Max(PlanTime, State->Plan.skipToTime);
	}
	const ihcine::SkipPlan& Plan = State->Plan;
	const double Prev = PlanTime;
	PlanTime = FMath::Min(PlanTime + double(DeltaTime), Plan.duration);
	for (const ihcine::Cue& C : ihcine::cuesBetween(Plan, Prev, PlanTime))
	{
		// SkipAhead drops what it jumped over, except the beat changes.
		if (PlanTime - Prev > 0.5 && (C.id == "skip.headline" || C.id == "skip.bell")) continue;
		OnSkipCue.Broadcast(FName(UTF8_TO_TCHAR(C.id.c_str())), C.arg);
	}
	FillFrame(PlanTime);
	Frame.Letterbox = CarriedLetterbox;
	ApplyBuildings(Prev, PlanTime);
	OnSkipFrame.Broadcast(Frame);

	if (PlanTime >= Plan.duration)
	{
		// Hold the last frame until the sim hands control back. In Reborn the
		// first look at the new family takes over from where the descent landed;
		// a preview, or a sim already back in Living, ends now. The run's end stays dark.
		const EIHPhase Phase = Sim ? Sim->GetPhase() : EIHPhase::Living;
		if (!bPreview && Phase == EIHPhase::Reborn)
		{
			EndSkip(false);
			BeginBirthScene();
		}
		else if (bPreview || (Phase != EIHPhase::TimeSkip && Phase != EIHPhase::Ended))
		{
			EndSkip(true);
		}
	}
}

void UIHCinematicsSubsystem::FillFrame(double Time)
{
	const ihcine::SkipPlan& Plan = State->Plan;
	const ihcine::SkipFrame F = ihcine::sampleTimeSkip(Plan, Time);
	Frame.Kind = Plan.kind == ihcine::SkipKind::Loop ? EIHSkipKind::Loop : (Plan.kind == ihcine::SkipKind::RunEnd ? EIHSkipKind::RunEnd : EIHSkipKind::Gap);
	Frame.Beat = ToBeat(F.beat);
	Frame.Time = float(F.time);
	Frame.Duration = float(Plan.duration);
	Frame.BeatAlpha = float(F.beatAlpha);
	Frame.SequenceAlpha = float(F.sequenceAlpha);
	Frame.YearsProgress = float(F.yearsProgress);
	Frame.GapYears = Plan.gapYears;
	Frame.YearShown = F.yearShown;
	Frame.PopulationShown = F.populationShown;
	Frame.SeasonPhase = float(F.seasonPhase);
	Frame.OldGradeWeight = float(F.oldGrade);
	Frame.EchoWeight = float(F.echo);
	Frame.NewGradeWeight = float(F.newGrade);
	Frame.Fade = float(F.fade);
	Frame.bTitleVisible = F.titleVisible;
	Frame.HeadlineIndex = -1;
	Frame.HeadlineFact = -1;
	Frame.HeadlineAlpha = 0.f;
	if (F.card >= 0 && F.card < int(Plan.cards.size()))
	{
		const int32 Local = Plan.cards[size_t(F.card)].headline;
		Frame.HeadlineIndex = HeadlineMap.IsValidIndex(Local) ? HeadlineMap[Local] : -1;
		Frame.HeadlineFact = int32(Plan.cards[size_t(F.card)].fact);
		Frame.HeadlineAlpha = float(F.cardAlpha);
	}
	Frame.CameraLocation = ToF(F.camera.position);
	Frame.CameraTarget = ToF(F.camera.target);
	Frame.CameraFov = float(F.camera.fovDeg);
	ApplyCamera(Frame.CameraLocation, Frame.CameraTarget, Frame.CameraFov, float(F.camera.fstop), float(F.camera.focusCm));
	ApplyFade(Frame.Fade);
}

void UIHCinematicsSubsystem::ApplyCamera(const FVector& Location, const FVector& Target, float Fov, float FStop, float FocusCm)
{
	if (!Camera) return;
	// Safety net for every shot: never under the ground. A lens with nothing at all below it
	// is under the terrain (a body or door below it would otherwise show a flat grey frame):
	// put it back just above the first surface found from high overhead.
	FVector Loc = Location;
	if (UWorld* World = GetWorld())
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(IHCineGround), false);
		Params.AddIgnoredActor(Camera);
		if (!World->LineTraceSingleByChannel(Hit, Loc, Loc - FVector(0, 0, 50000.0), ECC_WorldStatic, Params))
		{
			// Every static surface above the lens; the ground is the lowest one (roofs and
			// trees are higher). Characters don't count.
			TArray<FHitResult> Hits;
			World->LineTraceMultiByObjectType(Hits, Loc + FVector(0, 0, 50000.0), Loc, FCollisionObjectQueryParams(ECC_WorldStatic), Params);
			double Ground = -1e30;
			bool bFound = false;
			for (const FHitResult& H : Hits)
			{
				if (Cast<APawn>(H.GetActor()) || H.ImpactNormal.Z < 0.5) continue;
				if (!bFound || H.ImpactPoint.Z < Ground) Ground = H.ImpactPoint.Z;
				bFound = true;
			}
			if (bFound) Loc.Z = FMath::Max(Loc.Z, Ground + 60.0);
		}
	}
	const FVector Dir = (Target - Loc).GetSafeNormal();
	Camera->SetActorLocationAndRotation(Loc, Dir.IsNearlyZero() ? Camera->GetActorRotation() : Dir.Rotation());
	if (UCineCameraComponent* C = Camera->GetCineCameraComponent())
	{
		C->SetFieldOfView(Fov);
		C->CurrentAperture = FStop;
		C->FocusSettings.FocusMethod = ECameraFocusMethod::Manual;
		C->FocusSettings.ManualFocusDistance = FocusCm;
	}
}

void UIHCinematicsSubsystem::ApplyFade(float Fade)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager) return;
	if (Fade <= 0.f) PC->PlayerCameraManager->StopCameraFade();
	else PC->PlayerCameraManager->SetManualCameraFade(Fade, FLinearColor::Black, false);
}

void UIHCinematicsSubsystem::ApplyBuildings(double PrevTime, double Time)
{
#if IHCIN_SLICE_OWNS_SKIP
	// Only once Slice's director has stepped back; until then it animates wear itself.
	if (bPreview) return;
	const ihcine::SkipPlan& Plan = State->Plan;
	for (size_t i = 0; i < Plan.buildings.size(); ++i)
	{
		const ihcine::BuildingTrack& T = Plan.buildings[i];
		AIHBuildingActor* B = FindBuilding(T.id);
		if (!B) continue;
		if (Time >= T.stageAt && !StageApplied.Contains(T.id))
		{
			StageApplied.Add(T.id);
			if (const FIHBuildingView* After = ViewsAfter.Find(T.id)) B->ApplyView(*After);
		}
		B->ApplyWear(float(ihcine::buildingWearAt(Plan, i, Time)));
	}
#endif
}

bool UIHCinematicsSubsystem::GetBuildingWear(int32 BuildingId, float& OutWear) const
{
	if (!State || !bPlanned) return false;
	const ihcine::SkipPlan& Plan = State->Plan;
	for (size_t i = 0; i < Plan.buildings.size(); ++i)
	{
		if (Plan.buildings[i].id != BuildingId) continue;
		OutWear = float(ihcine::buildingWearAt(Plan, i, PlanTime));
		return true;
	}
	return false;
}

AIHBuildingActor* UIHCinematicsSubsystem::FindBuilding(int32 Id) const
{
	if (Id < 0 || !GetWorld()) return nullptr;
	for (TActorIterator<AIHBuildingActor> It(GetWorld()); It; ++It)
	{
		if (It->GetSimId() == Id) return *It;
	}
	return nullptr;
}

// --- debug ---------------------------------------------------------------------------

void UIHCinematicsSubsystem::Preview(int32 GapYears, EIHSkipKind Kind)
{
	if (!State || (Sim && Sim->GetPhase() != EIHPhase::Living)) return;
	if (bActive) EndSkip(true);
	// A milestone on screen gives way first, so it can't hand the view back mid-preview.
	if (SceneKind != EIHSceneKind::None) EndScene(false);
	bPreview = true;
	if (Sim) StartSeason = SeasonOf(Sim->GetDate());
	BeginSkip();

	// A made-up gap over the town as it stands: buildings age, recent news becomes headlines.
	FIHTimeSkipView Skip;
	const int32 Gap = Kind == EIHSkipKind::Loop ? 0 : FMath::Clamp(GapYears, 0, 200);
	Skip.bReborn = Kind != EIHSkipKind::RunEnd;
	Skip.FromYear = Sim ? Sim->GetDate().Year : 0;
	Skip.ToYear = Skip.FromYear + Gap;
	Skip.GapYears = Gap;
	if (Kind == EIHSkipKind::Loop) Skip.CausalRule = TEXT("preview");
	Skip.PopulationBefore = Sim ? Sim->GetLivingPeople().Num() : 0;
	Skip.PopulationAfter = Skip.PopulationBefore;
	if (Sim)
	{
		TArray<FIHFactView> Recent = Sim->GetRecentFacts(8);
		for (int32 i = 0; i < Recent.Num(); ++i)
		{
			FIHFactView H = Recent[i];
			H.Year = Skip.FromYear + (Gap * (i + 1)) / (Recent.Num() + 1);
			Skip.Headlines.Add(H);
		}
	}
	// No buildings: a preview never touches the town's wear.
	PlanFrom(Skip);
}
