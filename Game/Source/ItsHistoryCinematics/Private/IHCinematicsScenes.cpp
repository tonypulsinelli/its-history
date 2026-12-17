// IT'S HISTORY - a game by Apoth/TP. Cinematics studio: the death (CIN-02),
// birth / first look (CIN-03) and milestone (CIN-04) scenes, played from the
// plans in Libs/Cinematics on the same cine camera as the time-skip.
#include "IHCinematicsSubsystem.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "CineCameraActor.h"
#include "CineCameraComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include "IHBuildingActor.h"
#include "IHCharacter.h"
#include "IHSettings.h"
#include "IHSimSubsystem.h"
#include "ItsHistorySim.h"
#include "IHCinematicsState.h"

using IHCine::ToF;
using IHCine::ToV;

namespace
{
	FName Name(const std::string& S) { return FName(UTF8_TO_TCHAR(S.c_str())); }

	ihcine::CameraPose Pose(const FVector& Location, const FVector& Target, float Fov, float FStop)
	{
		ihcine::CameraPose P;
		P.position = ToV(Location);
		P.target = ToV(Target);
		P.fovDeg = Fov;
		P.fstop = FStop;
		P.focusCm = FVector::Dist(Location, Target);
		return P;
	}

	// Rough standing height by age, for framing (a toddler is about 80 cm).
	double HeightForAge(float Age)
	{
		if (Age < 2.f) return 75.0;
		if (Age < 6.f) return 80.0 + (Age - 2.f) * 9.0;
		if (Age < 13.f) return 116.0 + (Age - 6.f) * 6.0;
		if (Age < 17.f) return 158.0 + (Age - 13.f) * 3.0;
		return 170.0;
	}

	bool LoadJson(const TCHAR* File, FString& Out)
	{
		const FString Candidates[] = {
			FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data/Cinematics") / File,
			FPaths::ProjectDir() / TEXT("../Data/Cinematics") / File,
		};
		for (const FString& C : Candidates)
		{
			if (FFileHelper::LoadFileToString(Out, *C)) return true;
		}
		return false;
	}

	template <class TTuning, class TApply>
	void LoadOne(const TCHAR* File, TTuning& Tuning, TApply Apply)
	{
		FString Text;
		if (!LoadJson(File, Text))
		{
			UE_LOG(LogItsHistory, Log, TEXT("IH_CINE no %s found, using built-in defaults"), File);
			return;
		}
		std::string Error;
		if (!Apply(std::string(TCHAR_TO_UTF8(*Text)), Tuning, Error))
		{
			UE_LOG(LogItsHistory, Warning, TEXT("IH_CINE %s: %s (using defaults)"), File, UTF8_TO_TCHAR(Error.c_str()));
		}
	}
}

void UIHCinematicsSubsystem::LoadSceneTuning()
{
	if (!State) return;
	LoadOne(TEXT("death.json"), State->DeathTuning, ihcine::applyDeathTuningJson);
	LoadOne(TEXT("birth.json"), State->BirthTuning, ihcine::applyBirthTuningJson);
	LoadOne(TEXT("milestones.json"), State->MilestoneTuning, ihcine::applyMilestoneTuningJson);
}

void UIHCinematicsSubsystem::EnsureCamera()
{
	UWorld* World = GetWorld();
	if (Camera || !World) return;
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Camera = World->SpawnActor<ACineCameraActor>(ACineCameraActor::StaticClass(), FTransform::Identity, Params);
	// CIN-05: one camera body for every scene, the same one the baked Level Sequences use
	// (SourceArt/Cinematics/Baked): a Super 35 gate and a fast prime, so the plans' f-stops are real.
	if (UCineCameraComponent* C = Camera ? Camera->GetCineCameraComponent() : nullptr)
	{
		C->Filmback.SensorWidth = 24.89f;
		C->Filmback.SensorHeight = 14.0f; // 16:9, like the screen (and the baked sequences)
		C->bConstrainAspectRatio = false; // never pillarbox: the letterbox is UI's, by weight
		C->LensSettings.MinFStop = 1.2f;
		C->LensSettings.MaxFStop = 22.f;
		C->LensSettings.MinimumFocusDistance = 15.f;
		C->FocusSettings.FocusMethod = ECameraFocusMethod::Manual;
		C->FocusSettings.bSmoothFocusChanges = false; // the plans already ease focus; smoothing would blur cuts
	}
}

AIHCharacter* UIHCinematicsSubsystem::FindCharacter(int32 PersonId) const
{
	if (PersonId < 0 || !GetWorld()) return nullptr;
	for (TActorIterator<AIHCharacter> It(GetWorld()); It; ++It)
	{
		if (It->GetSimId() == PersonId) return *It;
	}
	return nullptr;
}

bool UIHCinematicsSubsystem::GetGameplayPose(FVector& OutLocation, FVector& OutTarget, float& OutFov) const
{
	// The follow camera on the player's pawn, even while the cine camera is the view target.
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (const UCameraComponent* Cam = Pawn ? Pawn->FindComponentByClass<UCameraComponent>() : nullptr)
	{
		OutLocation = Cam->GetComponentLocation();
		OutTarget = OutLocation + Cam->GetForwardVector() * 1000.0;
		OutFov = Cam->FieldOfView;
		return true;
	}
	if (PC && PC->PlayerCameraManager && PC->GetViewTarget() != Camera)
	{
		OutLocation = PC->PlayerCameraManager->GetCameraLocation();
		OutTarget = OutLocation + PC->PlayerCameraManager->GetCameraRotation().Vector() * 1000.0;
		OutFov = PC->PlayerCameraManager->GetFOVAngle();
		return true;
	}
	return false;
}

void UIHCinematicsSubsystem::ApplyPost(float Saturation, float Vignette, float Blur, float ExposureBias)
{
	UCineCameraComponent* C = Camera ? Camera->GetCineCameraComponent() : nullptr;
	if (!C) return;
	FPostProcessSettings& P = C->PostProcessSettings;
	C->PostProcessBlendWeight = 1.f;
	// Only touch what the scene changes: the life's grade (Lighting's LUTs, the atmosphere's
	// grade volume) must show through untouched at rest, so no saturation override at 1.
	P.bOverride_ColorSaturation = Saturation < 0.999f;
	P.ColorSaturation = FVector4(Saturation, Saturation, Saturation, 1.f);
	// CIN-05 film look per scene: a little grain and lens fringe, more where the moment is
	// raw (dying, the eyes opening), almost none in the everyday milestones.
	float Grain = 0.f, Fringe = 0.f, MotionBlur = -1.f; // -1 = leave the project's motion blur
	switch (SceneKind)
	{
	case EIHSceneKind::Death: Grain = 0.35f; Fringe = 0.6f; break;
	case EIHSceneKind::Birth: Grain = 0.25f; Fringe = 1.0f; break;
	case EIHSceneKind::Milestone: Grain = 0.12f; Fringe = 0.2f; break;
	default:
		if (bActive) { Grain = 0.28f; Fringe = 0.3f; MotionBlur = bReduceMotion ? 0.f : 0.25f; } // the time-skip: a soft orbit, none under reduce motion
		break;
	}
	P.bOverride_FilmGrainIntensity = Grain > 0.f;
	P.FilmGrainIntensity = Grain;
	P.bOverride_SceneFringeIntensity = Fringe > 0.f;
	P.SceneFringeIntensity = Fringe;
	P.bOverride_MotionBlurAmount = MotionBlur >= 0.f;
	P.MotionBlurAmount = FMath::Max(MotionBlur, 0.f);
	P.bOverride_VignetteIntensity = Vignette > 0.f;
	P.VignetteIntensity = Vignette;
	P.bOverride_AutoExposureBias = ExposureBias != 0.f;
	P.AutoExposureBias = ExposureBias;
	if (Blur > 0.f)
	{
		// The eyes opening: a wide aperture focused just in front of the lens.
		C->CurrentAperture = FMath::Lerp(C->CurrentAperture, 1.2f, Blur);
		C->FocusSettings.ManualFocusDistance = FMath::Lerp(C->FocusSettings.ManualFocusDistance, 15.f, Blur);
	}
}

void UIHCinematicsSubsystem::ApplyTimeScale(float Scale)
{
	// Slow the townsfolk, not the world: the sim's clock and phase timers keep real time,
	// so a slowed death never stretches the Dying beat and replays are untouched.
	UWorld* World = GetWorld();
	if (!World) return;
	const float S = FMath::Clamp(Scale, 0.05f, 1.f);
	for (TActorIterator<AIHCharacter> It(World); It; ++It) It->CustomTimeDilation = S;
}

// --- death (Dying) -------------------------------------------------------------------

void UIHCinematicsSubsystem::BeginDeathScene()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!State || !Sim || !PC || !PC->PlayerCameraManager || bPreview) return;

	const FIHLifeView& Life = Sim->GetLastLife();
	ihcine::DeathInput In;
	In.kind = ihcine::DeathKind(FMath::Clamp(int32(Life.DeathKind), 0, 6)); // same order as EIHDeathKind
	In.ageYears = Life.AgeYears;
	In.personId = Life.Person;
	In.reduceMotion = bReduceMotion;
	In.secondsAvailable = UIHSettings::Get()->DyingSeconds;

	const FVector CamLoc = PC->PlayerCameraManager->GetCameraLocation();
	const FVector CamFwd = PC->PlayerCameraManager->GetCameraRotation().Vector();
	In.startPose = Pose(CamLoc, CamLoc + CamFwd * 1000.0, PC->PlayerCameraManager->GetFOVAngle(), State->DeathTuning.fstopClose);

	FIHPersonView Dead;
	const bool bHaveDead = Sim->GetPerson(Life.Person, Dead);
	const AIHCharacter* Body = FindCharacter(Life.Person);
	FVector BodyPlace = Body ? Body->GetActorLocation() : ToF(In.startPose.target);
	if (!Body)
	{
		// No actor for the dead (not placed, or already gone): use what the camera looks at.
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(IHCineBodyPlace), false);
		Params.AddIgnoredActor(PC->GetPawn());
		if (World->LineTraceSingleByChannel(Hit, CamLoc, CamLoc + CamFwd * 20000.0, ECC_Visibility, Params)) BodyPlace = Hit.ImpactPoint;
		UE_LOG(LogItsHistory, Warning, TEXT("IH_CINE death: no character for person %d, body place guessed"), Life.Person);
	}
	In.bodyPlace = ToV(BodyPlace);
	// A suicide whose body we can't see for sure always looks to the sky: the Home shot's
	// keep-away guarantee is only as good as the body's place.
	const bool bBodyKnown = Body != nullptr;
	if (AIHBuildingActor* Home = (bBodyKnown || In.kind != ihcine::DeathKind::Suicide) ? FindBuilding(Life.Home) : nullptr)
	{
		In.hasHomeDoor = true;
		In.homeDoor = ToV(Home->GetDoorLocation());
	}
	// Who is there: everyone near the body; kin are parents, children and the partner.
	for (TActorIterator<AIHCharacter> It(World); It; ++It)
	{
		const FIHPersonView& P = It->GetPersonView();
		if (P.Id == Life.Person || It->IsIndoors()) continue;
		if (FVector::Dist(It->GetActorLocation(), BodyPlace) > State->DeathTuning.kinRadiusCm) continue;
		const bool bKin = bHaveDead && (P.Id == Dead.Mother || P.Id == Dead.Father || P.Id == Dead.Partner || P.Mother == Dead.Id || P.Father == Dead.Id);
		In.people.push_back(ihcine::DeathPerson{ToV(It->GetActorLocation()), bKin});
		// Childbirth: the newborn is the youngest child of the dead nearby.
		if (In.kind == ihcine::DeathKind::Childbirth && P.Mother == Dead.Id && P.AgeYears < 0.1f)
		{
			In.hasNewborn = true;
			In.newbornPlace = ToV(It->GetActorLocation());
		}
	}
	const FIHDate Date = Sim->GetDate();
	In.night = (Date.DayAlpha > 0.72f || Date.DayAlpha < 0.05f) ? 1.0 : 0.0;

	State->Death = ihcine::planDeath(In, State->DeathTuning);
	EnsureCamera();
	if (!Camera) return; // nothing taken yet: the gameplay view stays
	if (PC->GetViewTarget() != Camera) PreviousViewTarget = PC->GetViewTarget();
	PC->SetViewTargetWithBlend(Camera, 0.f);
	SceneKind = EIHSceneKind::Death;
	SceneTime = 0.0;
	SceneFrame = FIHSceneFrame();
	SceneFrame.Kind = SceneKind;
	UE_LOG(LogItsHistory, Log, TEXT("IH_CINE death scene planned: kind=%d shot=%d duration=%.2fs people=%d"),
		int32(In.kind), int32(State->Death.shot), State->Death.duration, int32(In.people.size()));
	OnSceneStarted.Broadcast(SceneKind);
	for (const ihcine::Cue& C : ihcine::cuesBetween(State->Death, -1.0, 0.0)) OnSceneCue.Broadcast(Name(C.id), C.arg);
	TickScene(0.0);
}

// --- birth (Reborn) ------------------------------------------------------------------

void UIHCinematicsSubsystem::BeginBirthScene()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!State || !Sim || !PC || !PC->PlayerCameraManager)
	{
		RestoreView(true);
		return;
	}

	const FIHLifeView Life = Sim->GetPlayerLife();
	FIHPersonView Me;
	Sim->GetPerson(Life.Person, Me);

	ihcine::BirthInput In;
	In.personId = Life.Person;
	In.reduceMotion = bReduceMotion;
	In.loop = State->Plan.kind == ihcine::SkipKind::Loop;
	In.yourBlood = Me.bDescendantOfPastSelf;
	const FVector CamLoc = PC->PlayerCameraManager->GetCameraLocation();
	const FVector CamFwd = PC->PlayerCameraManager->GetCameraRotation().Vector();
	In.startPose = Pose(CamLoc, CamLoc + CamFwd * 1000.0, PC->PlayerCameraManager->GetFOVAngle(), State->BirthTuning.fstopNewborn);
	FVector Door = ToF(State->Input.birthPlace);
	if (AIHBuildingActor* Home = FindBuilding(Life.Home))
	{
		Door = Home->GetDoorLocation();
		In.pastLifeHome = Home->GetView().bPastLifeHome;
	}
	In.homeDoor = ToV(Door);
	const AIHCharacter* Baby = FindCharacter(Life.Person);
	In.newbornPlace = ToV(Baby ? Baby->GetActorLocation() : Door);

	// The family: parents, then brothers and sisters, wherever the director has put them.
	FamilyIds.Reset();
	auto AddMember = [&](int32 Id, ihcine::FamilyRole Role)
	{
		FIHPersonView P;
		if (Id < 0 || !Sim->GetPerson(Id, P) || !P.bAlive) return;
		const AIHCharacter* Actor = FindCharacter(Id);
		// Not placed yet: stand them in a small arc in front of the door.
		const FVector Place = Actor ? Actor->GetActorLocation() : Door + FVector(120.0 * (FamilyIds.Num() - 1), -150.0, 0.0);
		In.family.push_back(ihcine::BirthFamilyMember{ToV(Place), Role, P.bRemembersPastSelf});
		FamilyIds.Add(Id);
	};
	AddMember(Me.Mother, ihcine::FamilyRole::Mother);
	AddMember(Me.Father, ihcine::FamilyRole::Father);
	for (int32 Id : Sim->GetLivingPeople())
	{
		if (FamilyIds.Num() >= 6) break;
		FIHPersonView P;
		if (Id == Me.Id || FamilyIds.Contains(Id) || !Sim->GetPerson(Id, P)) continue;
		if (Me.Mother >= 0 && P.Mother == Me.Mother) AddMember(Id, ihcine::FamilyRole::Sibling);
	}

	// Only the time left in Reborn (Slice's SetRebornHold, when it lands, makes room for the whole scene).
	const float Reborn = UIHSettings::Get()->RebornSeconds;
	double Available = FMath::Max(0.0, double(Reborn) - double(Sim->GetPhaseTime()));
#if IHCIN_SLICE_REBORN_HOLD
	const double Nominal = ihcine::birthNominalSeconds(State->BirthTuning, In.loop, FMath::Min(int32(In.family.size()), In.loop ? State->BirthTuning.loopMaxFaces : State->BirthTuning.maxFaces));
	Available = FMath::Max(Available, Nominal);
	Sim->SetRebornHold(float(Nominal));
#endif
	if (Available < 1.0)
	{
		// No time for a first look: hand the view straight back from where the descent landed.
		RestoreView(true);
		return;
	}
	In.secondsAvailable = Available;
	FVector GLoc, GTarget;
	float GFov = 40.f;
	if (GetGameplayPose(GLoc, GTarget, GFov) && FVector::Dist(GTarget, Door) < 5000.0)
	{
		In.hasGameplayPose = true;
		In.gameplayPose = Pose(GLoc, GTarget, GFov, State->BirthTuning.fstopNewborn);
	}

	State->Birth = ihcine::planBirth(In, State->BirthTuning);
	EnsureCamera();
	if (!Camera)
	{
		RestoreView(true);
		return;
	}
	if (PC->GetViewTarget() != Camera) PC->SetViewTargetWithBlend(Camera, 0.f);
	SceneKind = EIHSceneKind::Birth;
	SceneTime = 0.0;
	SceneFrame = FIHSceneFrame();
	SceneFrame.Kind = SceneKind;
	UE_LOG(LogItsHistory, Log, TEXT("IH_CINE birth scene planned: duration=%.2fs family=%d faces=%d loop=%d"),
		State->Birth.duration, int32(In.family.size()), int32(State->Birth.faces.size()), In.loop ? 1 : 0);
	OnSceneStarted.Broadcast(SceneKind);
	for (const ihcine::Cue& C : ihcine::cuesBetween(State->Birth, -1.0, 0.0)) OnSceneCue.Broadcast(Name(C.id), C.arg);
	TickScene(0.0);
}

// --- milestones (Living) -------------------------------------------------------------

void UIHCinematicsSubsystem::HandleMoment(FName Id, FText Label)
{
	PlayMilestone(Id);
}

void UIHCinematicsSubsystem::HandleMomentWith(FName Id, FText Label, int32 OtherPersonId)
{
	PlayMilestoneWith(Id, OtherPersonId);
}

bool UIHCinematicsSubsystem::PlayMilestone(FName MilestoneId)
{
	return PlayMilestoneWith(MilestoneId, -1);
}

bool UIHCinematicsSubsystem::PlayMilestoneWith(FName MilestoneId, int32 OtherPersonId, const FVector* PlaceDoor)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!State || !Sim || !PC || bActive || SceneKind != EIHSceneKind::None) return false;
	if (Sim->GetPhase() != EIHPhase::Living) return false;
	const std::string Id = TCHAR_TO_UTF8(*MilestoneId.ToString());
	if (!ihcine::findRecipe(State->MilestoneTuning, Id)) return false; // loop_day, dare...: not a scene

	const FIHLifeView Life = Sim->GetPlayerLife();
	FIHPersonView Me;
	Sim->GetPerson(Life.Person, Me);
	const AIHCharacter* Pawn = FindCharacter(Life.Person);
	if (!Pawn) return false;

	ihcine::MilestoneInput In;
	In.id = Id;
	In.personId = Life.Person;
	In.reduceMotion = bReduceMotion;
	In.subjectPlace = ToV(Pawn->GetActorLocation());
	In.subjectHeightCm = HeightForAge(Me.AgeYears);
	FVector GLoc, GTarget;
	float GFov = 40.f;
	if (!GetGameplayPose(GLoc, GTarget, GFov)) return false;
	if (Pawn->IsHidden())
	{
		UE_LOG(LogItsHistory, Log, TEXT("IH_CINE milestone %s skipped: player not shown"), *MilestoneId.ToString());
		return false;
	}
	// Zoomed out, panned away or on the overview after a time jump, the gameplay camera can be
	// hundreds of metres off: start (and end) from a follow pose near the player instead,
	// and cut back to wherever the player left the camera at the end.
	bMilestoneNearPose = FVector::Dist(GLoc, Pawn->GetActorLocation()) > 6000.0;
	if (bMilestoneNearPose)
	{
		const FVector Me3 = Pawn->GetActorLocation();
		FVector Away = (GLoc - Me3).GetSafeNormal2D();
		if (Away.IsNearlyZero()) Away = FVector(-1, 0, 0);
		GLoc = Me3 + Away * 1784.0 + FVector(0, 0, 1606.0); // 24 m out at 42 degrees down, the default follow
		GTarget = Me3 + FVector(0, 0, 100.0);
		GFov = 40.f;
	}
	In.startPose = Pose(GLoc, GTarget, GFov, State->MilestoneTuning.fstopWide);
	// The other person: Gameplay's (friend, love, newborn, the one lost), else the partner,
	// else a parent nearby (first steps, first word).
	// The first of them who is actually standing nearby (the one lost usually isn't in the world).
	for (const int32 OtherId : {OtherPersonId, Me.Partner, Me.Mother, Me.Father})
	{
		const AIHCharacter* Other = FindCharacter(OtherId);
		if (Other && FVector::Dist(Other->GetActorLocation(), Pawn->GetActorLocation()) < 2500.0 && !Other->IsIndoors())
		{
			In.hasOther = true;
			In.otherPlace = ToV(Other->GetActorLocation());
			break;
		}
	}
	if (PlaceDoor)
	{
		In.hasPlaceDoor = true;
		In.placeDoor = ToV(*PlaceDoor);
	}
	else if (AIHBuildingActor* Place = FindBuilding(Me.Workplace))
	{
		In.hasPlaceDoor = true;
		In.placeDoor = ToV(Place->GetDoorLocation());
	}

	State->Milestone = ihcine::planMilestone(In, State->MilestoneTuning);
	if (!State->Milestone.reduceMotion)
	{
		EnsureCamera();
		if (!Camera) return false;
		if (PC->GetViewTarget() != Camera) PreviousViewTarget = PC->GetViewTarget();
		PC->SetViewTargetWithBlend(Camera, 0.f);
	}
	SceneKind = EIHSceneKind::Milestone;
	SceneTime = 0.0;
	SceneFrame = FIHSceneFrame();
	SceneFrame.Kind = SceneKind;
	SceneFrame.MilestoneId = MilestoneId;
	UE_LOG(LogItsHistory, Log, TEXT("IH_CINE milestone scene %s: shot=%d duration=%.2fs other=%d"),
		*MilestoneId.ToString(), int32(State->Milestone.shot), State->Milestone.duration, In.hasOther ? 1 : 0);
	OnSceneStarted.Broadcast(SceneKind);
	for (const ihcine::Cue& C : ihcine::cuesBetween(State->Milestone, -1.0, 0.0)) OnSceneCue.Broadcast(Name(C.id), C.arg);
	TickScene(0.0);
	return true;
}

// --- every frame -----------------------------------------------------------------------

void UIHCinematicsSubsystem::TickScene(double RealDelta)
{
	if (!State) return;
	const double Prev = SceneTime;
	SceneTime += RealDelta;
	SceneFrame.Time = float(SceneTime);

	if (SceneKind == EIHSceneKind::Death)
	{
		const ihcine::DeathPlan& P = State->Death;
		SceneTime = FMath::Min(SceneTime, P.duration);
		for (const ihcine::Cue& C : ihcine::cuesBetween(P, Prev, SceneTime)) OnSceneCue.Broadcast(Name(C.id), C.arg);
		const ihcine::DeathFrame F = ihcine::sampleDeath(P, SceneTime);
		ApplyCamera(ToF(F.camera.position), ToF(F.camera.target), float(F.camera.fovDeg), float(F.camera.fstop), float(F.camera.focusCm));
		ApplyPost(float(F.saturation), float(F.vignette), 0.f, 0.f);
		ApplyFade(float(F.fade));
		ApplyTimeScale(float(F.worldTimeScale));
		SceneFrame.Beat = FName(ANSI_TO_TCHAR(ihcine::deathBeatName(F.beat)));
		SceneFrame.Duration = float(P.duration);
		SceneFrame.Letterbox = float(F.letterbox);
		SceneFrame.Saturation = float(F.saturation);
		SceneFrame.Vignette = float(F.vignette);
		SceneFrame.Fade = float(F.fade);
		SceneFrame.WorldTimeScale = float(F.worldTimeScale);
		OnSceneFrame.Broadcast(SceneFrame);
		// The scene holds its last, still frame until the time-skip lifts from it.
		return;
	}

	if (SceneKind == EIHSceneKind::Birth)
	{
		const ihcine::BirthPlan& P = State->Birth;
		SceneTime = FMath::Min(SceneTime, P.duration);
		for (const ihcine::Cue& C : ihcine::cuesBetween(P, Prev, SceneTime))
		{
			// Faces and Echo cues name family indexes: hand out sim ids instead.
			int32 Arg = C.arg;
			if ((C.id == "birth.face" || C.id == "birth.echo") && FamilyIds.IsValidIndex(C.arg)) Arg = FamilyIds[C.arg];
			OnSceneCue.Broadcast(Name(C.id), Arg);
		}
		const ihcine::BirthFrame F = ihcine::sampleBirth(P, SceneTime);
		ApplyCamera(ToF(F.camera.position), ToF(F.camera.target), float(F.camera.fovDeg), float(F.camera.fstop), float(F.camera.focusCm));
		ApplyPost(1.f, float(F.vignette), float(F.blur), float(F.exposureLift));
		ApplyFade(float(F.fade));
		SceneFrame.Beat = FName(ANSI_TO_TCHAR(ihcine::birthBeatName(F.beat)));
		SceneFrame.Duration = float(P.duration);
		SceneFrame.Letterbox = float(F.letterbox);
		SceneFrame.Saturation = 1.f;
		SceneFrame.Vignette = float(F.vignette);
		SceneFrame.Fade = float(F.fade);
		SceneFrame.Echo = float(F.echo);
		SceneFrame.FacePerson = FamilyIds.IsValidIndex(F.face) ? FamilyIds[F.face] : -1;
		SceneFrame.EchoHighlight.Reset();
		for (int32 i = 0; i < int32(F.echoHighlight.size()) && i < FamilyIds.Num(); ++i)
		{
			if (F.echoHighlight[size_t(i)] > 0.0) SceneFrame.EchoHighlight.Add(FamilyIds[i], float(F.echoHighlight[size_t(i)]));
		}
		OnSceneFrame.Broadcast(SceneFrame);
		if (SceneTime >= P.duration) EndScene(true);
		return;
	}

	if (SceneKind == EIHSceneKind::Milestone)
	{
		const ihcine::MilestonePlan& P = State->Milestone;
		// A death or anything else that takes the camera cancels the moment.
		if (!Sim || Sim->GetPhase() != EIHPhase::Living || bActive)
		{
			EndScene(false);
			return;
		}
		SceneTime = FMath::Min(SceneTime, P.duration);
		for (const ihcine::Cue& C : ihcine::cuesBetween(P, Prev, SceneTime)) OnSceneCue.Broadcast(Name(C.id), C.arg);
		FVector GLoc, GTarget;
		float GFov = 40.f;
		ihcine::CameraPose Now;
		const bool bNow = !bMilestoneNearPose && GetGameplayPose(GLoc, GTarget, GFov);
		if (bNow) Now = Pose(GLoc, GTarget, GFov, State->MilestoneTuning.fstopWide);
		const ihcine::MilestoneFrame F = ihcine::sampleMilestone(P, SceneTime, bNow ? &Now : nullptr);
		if (F.cameraActive)
		{
			ApplyCamera(ToF(F.camera.position), ToF(F.camera.target), float(F.camera.fovDeg), float(F.camera.fstop), float(F.camera.focusCm));
			ApplyPost(1.f, 0.f, 0.f, 0.f);
		}
		ApplyTimeScale(float(F.worldTimeScale));
		SceneFrame.Beat = FName(ANSI_TO_TCHAR(ihcine::milestoneBeatName(F.beat)));
		SceneFrame.Duration = float(P.duration);
		SceneFrame.Letterbox = float(F.letterbox);
		SceneFrame.Echo = float(F.echo);
		SceneFrame.WorldTimeScale = float(F.worldTimeScale);
		// Recognition scenes have no line yet (Narrative owns the words): Echo and bars only.
		SceneFrame.bShowText = F.showText && !SceneFrame.MilestoneId.ToString().StartsWith(TEXT("recognize_"));
		OnSceneFrame.Broadcast(SceneFrame);
		if (SceneTime >= P.duration) EndScene(false); // the plan already ended on the gameplay camera
	}
}

void UIHCinematicsSubsystem::RestoreView(bool bBlendBack)
{
	// Hand the view back to the player and clear everything a scene put on screen.
	ApplyTimeScale(1.f);
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (PC && Camera && PC->GetViewTarget() == Camera)
	{
		AActor* Back = PC->GetPawn() ? static_cast<AActor*>(PC->GetPawn()) : PreviousViewTarget.Get();
		if (Back && Back != Camera) PC->SetViewTargetWithBlend(Back, bBlendBack ? BlendBackSeconds : 0.f, VTBlend_EaseInOut, 2.f);
	}
	ApplyFade(0.f);
	ApplyPost(1.f, 0.f, 0.f, 0.f);
}

void UIHCinematicsSubsystem::EndScene(bool bBlendBack, bool bKeepCamera)
{
	const EIHSceneKind Ended = SceneKind;
	if (Ended == EIHSceneKind::None) return;
	SceneKind = EIHSceneKind::None;
	// A milestone ends exactly on the gameplay camera, so its cut back is invisible;
	// a birth blends; a death handed to the time-skip keeps the cine camera (bKeepCamera),
	// any other ending (a new run, a load) gives the view back.
	if (bKeepCamera) ApplyTimeScale(1.f);
	else RestoreView(bBlendBack);
	SceneFrame = FIHSceneFrame();
	OnSceneEnded.Broadcast(Ended);
}

// --- recognition (CIN-09) --------------------------------------------------------------
// The first time in a life the player finds a trace of a past self, a short Echo scene
// plays (milestones.json recognize_* recipes). Each kind plays once a life; nothing is
// said aloud, so a new life never "knows" more than it should.

bool UIHCinematicsSubsystem::Recognize(FName Id, int32 OtherPersonId, const FVector* Place)
{
	if (!Sim) return false;
	const FIHLifeView Life = Sim->GetPlayerLife();
	if (Life.Person != RecognizedLife)
	{
		RecognizedLife = Life.Person;
		Recognized.Reset();
	}
	if (Recognized.Contains(Id)) return false;
	FIHPersonView Me;
	if (!Sim->GetPerson(Life.Person, Me) || Me.AgeYears < 4.f) return false; // too young to feel it
	if (!PlayMilestoneWith(Id, OtherPersonId, Place)) return false;
	Recognized.Add(Id);
	UE_LOG(LogItsHistory, Log, TEXT("IH_CINE recognition %s (person %d)"), *Id.ToString(), Life.Person);
	return true;
}

void UIHCinematicsSubsystem::HandleVerbDone(const FIHVerbOption& Verb, const FIHVerbResult& Result)
{
	if (!Sim || !Result.bSuccess || Verb.Record < 0) return;
	if (Verb.Verb != EIHVerb::VisitHeadstone && Verb.Verb != EIHVerb::ReadRecord) return;
	FIHRecordView Record;
	if (!Sim->GetRecord(Verb.Record, Record) || !Record.bEcho) return; // only about or by a past self
	const bool bGrave = Verb.Verb == EIHVerb::VisitHeadstone || Record.Kind == EIHRecordKind::Headstone;
	FVector Door = FVector::ZeroVector;
	const AIHBuildingActor* Where = FindBuilding(Record.Location);
	if (Where) Door = Where->GetDoorLocation();
	Recognize(bGrave ? FName(TEXT("recognize_grave")) : FName(TEXT("recognize_words")), -1, Where ? &Door : nullptr);
}

void UIHCinematicsSubsystem::CheckRecognition(double RealDelta)
{
	// Twice a second is plenty: these are places and people you walk up to.
	RecognizeTimer += RealDelta;
	if (RecognizeTimer < 0.5) return;
	RecognizeTimer = 0.0;
	UWorld* World = GetWorld();
	if (!World || !Sim || !State || Sim->GetPhase() != EIHPhase::Living) return;
	const FIHLifeView Life = Sim->GetPlayerLife();
	const AIHCharacter* Pawn = FindCharacter(Life.Person);
	if (!Pawn || Pawn->IsIndoors()) return;
	const FVector At = Pawn->GetActorLocation();
	if (Life.Person != RecognizedLife)
	{
		RecognizedLife = Life.Person;
		Recognized.Reset();
	}

	// A roof you lived under before (not the one you live under now).
	static const FName Home(TEXT("recognize_home"));
	if (!Recognized.Contains(Home))
	{
		for (TActorIterator<AIHBuildingActor> It(World); It; ++It)
		{
			const FIHBuildingView& B = It->GetView();
			if (!B.bPastLifeHome || B.Id == Life.Home) continue;
			const FVector Door = It->GetDoorLocation();
			if (FVector::Dist2D(Door, At) > 1500.0) continue;
			if (Recognize(Home, -1, &Door)) return;
			break;
		}
	}
	// Someone who knew you before, close enough to look you in the face.
	static const FName Face(TEXT("recognize_face"));
	if (!Recognized.Contains(Face))
	{
		for (TActorIterator<AIHCharacter> It(World); It; ++It)
		{
			const FIHPersonView& P = It->GetPersonView();
			if (P.Id == Life.Person || !P.bAlive || !P.bRemembersPastSelf || It->IsIndoors()) continue;
			if (FVector::Dist(It->GetActorLocation(), At) > 400.0) continue;
			if (Recognize(Face, P.Id, nullptr)) return;
			break;
		}
	}
}
