// IT'S HISTORY - a game by Apoth/TP. Cinematics studio (CIN-01).
//
// Plays the time-skip between lives. When Dying ends it takes the view from
// the gameplay camera and starts the lift while the sim resolves the gap on its
// worker; when OnTimeSkipResolved fires it plans the whole sequence with
// Libs/Cinematics (ihcine::planTimeSkip) and plays it: a cine camera, the fade,
// and every frame an FIHSkipFrame for the studios that dress the moment:
//   UI     counter, headline cards and the title from OnSkipFrame / OnSkipCue
//   Audio  "The Years", bells, title and landing from OnSkipCue
//   VFX    seasons racing past and the Echo embers from OnSkipFrame
//   World  the grade blend (OldGradeWeight / EchoWeight / NewGradeWeight)
// It reads only the views ItsHistorySim publishes (never the raw sim), so the
// time-skip rule holds. Nothing here changes the sim: replays are untouched.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "IHTypes.h"
#include "IHCinematicsTypes.h"

#include "IHCinematicsSubsystem.generated.h"

class UIHSimSubsystem;
class ACineCameraActor;
class AIHBuildingActor;
class IConsoleObject;
struct FIHCinematicsState; // Libs/Cinematics state, private

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnSkipFrame, const FIHSkipFrame&, Frame);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FIHOnSkipCue, FName, Cue, int32, Arg);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnSkipStarted, EIHSkipKind, Kind);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FIHOnSkipEnded);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnDyingFrame, float, Alpha);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnSceneFrame, const FIHSceneFrame&, Frame);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FIHOnSceneCue, FName, Cue, int32, Arg);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnSceneStarted, EIHSceneKind, Kind);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnSceneEnded, EIHSceneKind, Kind);

UCLASS()
class ITSHISTORYCINEMATICS_API UIHCinematicsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	UIHCinematicsSubsystem();
	virtual ~UIHCinematicsSubsystem() override;

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// --- events ------------------------------------------------------------
	// Every frame while the time-skip plays (also during the pre-roll, with Time 0).
	// OnSkipStarted fires once the gap is resolved and the plan (and its kind) is known.
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Cinematics") FIHOnSkipFrame OnSkipFrame;
	// skip.lift, skip.years (Arg = years roll in ms), skip.bell (Arg = strike),
	// skip.headline (Arg = card), skip.title (Arg = gap years), skip.descend,
	// skip.land, skip.loop, skip.nobody_left, skip.end.
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Cinematics") FIHOnSkipCue OnSkipCue;
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Cinematics") FIHOnSkipStarted OnSkipStarted;
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Cinematics") FIHOnSkipEnded OnSkipEnded;
	// Every frame of the Dying beat, 0..1.
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Cinematics") FIHOnDyingFrame OnDyingFrame;
	// Death (Dying), birth (Reborn) and milestone scenes: every frame, cues, start and end.
	// Cues: death.settle (Arg = kind), death.music_stop, death.silence (Arg = ms), death.release;
	// birth.motif (Arg 1 = loop), birth.breath, birth.face (Arg = sim id), birth.echo (Arg = sim id,
	// -1 = scene accent), birth.handoff; milestone.in (Arg = ms), milestone.<recipe cue>, milestone.out.
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Cinematics") FIHOnSceneFrame OnSceneFrame;
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Cinematics") FIHOnSceneCue OnSceneCue;
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Cinematics") FIHOnSceneStarted OnSceneStarted;
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Cinematics") FIHOnSceneEnded OnSceneEnded;

	// --- control -------------------------------------------------------------
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Cinematics") bool IsPlaying() const { return bActive; }
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Cinematics") const FIHSkipFrame& GetFrame() const { return Frame; }
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Cinematics") EIHSceneKind GetSceneKind() const { return SceneKind; }
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Cinematics") const FIHSceneFrame& GetSceneFrame() const { return SceneFrame; }
	// Play a milestone scene now (debug and tests; milestones normally come from Gameplay's OnMoment).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Cinematics") bool PlayMilestone(FName MilestoneId);
	// The player pressed skip: jump to the descent (or the epilogue). Cards and bells in between are dropped.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Cinematics") void SkipAhead();
	// The player's skip (Enter / gamepad B, or a UI button): a milestone or first look ends now
	// (control back to the player), a death jumps to its still last frame, the time-skip jumps
	// to the descent. Returns false when nothing was playing.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Cinematics") bool SkipCurrent();
	// UI's Reduce motion setting: no orbit, fades instead of camera moves. Read at the next skip.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Cinematics") void SetReduceMotion(bool bOn) { bReduceMotion = bOn; }
	// Which gap headlines may get a card (UI's content filters). Unset = all. Read
	// when the gap resolves; a rejected headline gets no card and no counter pause.
	// FIHSkipFrame::HeadlineIndex still indexes FIHTimeSkipView::Headlines.
	// Capture UObjects by TWeakObjectPtr: the filter outlives nothing but this world.
	void SetHeadlineFilter(TFunction<bool(const FIHFactView&)> Allow) { HeadlineFilter = MoveTemp(Allow); }
	// A building's wear (0..1) in the sequence now; false if it isn't tracked.
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Cinematics") bool GetBuildingWear(int32 BuildingId, float& OutWear) const;
	// Debug: play the sequence for any gap without dying (ih.cine.preview <gap> [loop|end]).
	void Preview(int32 GapYears, EIHSkipKind Kind);

	// Seconds the view takes to return to the gameplay camera at the end.
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Cinematics") float BlendBackSeconds = 0.8f;

private:
	UFUNCTION() void HandlePhaseChanged(EIHPhase NewPhase, EIHPhase OldPhase);
	UFUNCTION() void HandleTimeSkipResolved(const FIHTimeSkipView& Skip);
	UFUNCTION() void HandleMoment(FName Id, FText Label);
	UFUNCTION() void HandleMomentWith(FName Id, FText Label, int32 OtherPersonId);
	bool PlayMilestoneWith(FName MilestoneId, int32 OtherPersonId, const FVector* PlaceDoor = nullptr);
	// CIN-09 recognition: the first time in a life the player finds a trace of a past self.
	UFUNCTION() void HandleVerbDone(const FIHVerbOption& Verb, const FIHVerbResult& Result);
	void CheckRecognition(double RealDelta);
	bool Recognize(FName Id, int32 OtherPersonId, const FVector* Place);

	// Scenes (IHCinematicsScenes.cpp).
	void LoadSceneTuning();
	void BeginDeathScene();
	void BeginBirthScene();
	void TickScene(double RealDelta);
	void EndScene(bool bBlendBack, bool bKeepCamera = false);
	void RestoreView(bool bBlendBack);
	void ApplyPost(float Saturation, float Vignette, float Blur, float ExposureBias);
	void ApplyTimeScale(float Scale);
	bool GetGameplayPose(FVector& OutLocation, FVector& OutTarget, float& OutFov) const;
	class AIHCharacter* FindCharacter(int32 PersonId) const;
	void EnsureCamera();

	void LoadTuning();
	void CaptureDeath();
	void BeginSkip();
	void PlanFrom(const FIHTimeSkipView& Skip);
	void EndSkip(bool bBlendBack);
	void ApplyCamera(const FVector& Location, const FVector& Target, float Fov, float FStop, float FocusCm);
	void ApplyFade(float Fade);
	void ApplyBuildings(double PrevTime, double Time);
	void FillFrame(double Time);
	AIHBuildingActor* FindBuilding(int32 Id) const;

	UPROPERTY(Transient) TObjectPtr<UIHSimSubsystem> Sim;
	UPROPERTY(Transient) TObjectPtr<ACineCameraActor> Camera;
	UPROPERTY(Transient) TObjectPtr<AActor> PreviousViewTarget;

	FIHCinematicsState* State = nullptr; // owned
	FIHSkipFrame Frame;
	TFunction<bool(const FIHFactView&)> HeadlineFilter;
	TArray<int32> HeadlineMap; // plan headline -> FIHTimeSkipView::Headlines index
	TMap<int32, FIHBuildingView> ViewsAfter; // buildings after the gap, for stage swaps
	TSet<int32> StageApplied;
	bool bActive = false;
	bool bPlanned = false;
	bool bReduceMotion = false;
	bool bSkipPending = false; // skip pressed while the gap was still resolving
	int32 RecognizedLife = -1;  // the life Recognized belongs to
	TSet<FName> Recognized;     // recognition scenes already played this life (each once)
	double RecognizeTimer = 0.0;
	bool bMilestoneNearPose = false; // the milestone started from a made-up follow pose
	bool bPreview = false;
	double PreRoll = 0.0;   // seconds of lift played while the sim resolved
	double PlanTime = 0.0;
	int32 StartSeason = 0;
	IConsoleObject* PreviewCommand = nullptr;

	// Scenes.
	EIHSceneKind SceneKind = EIHSceneKind::None;
	FIHSceneFrame SceneFrame;
	double SceneTime = 0.0;
	TArray<int32> FamilyIds;      // birth: family index -> sim person id
	float CarrySaturation = 1.f;  // the death's look, faded out over the lift
	float CarryLetterbox = 0.f;
	float CarryVignette = 0.f;
	double CarryTime = 0.0;
};
