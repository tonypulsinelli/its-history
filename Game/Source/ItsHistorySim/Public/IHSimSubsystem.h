// Owns the simulation for the whole game session and is the one door into it.
//
// - Runs the clock: one sim day per ih::realSecondsPerSimDay(preset) real seconds at Normal speed.
// - Turns sim state into UE views (IHTypes.h) for the town, HUD, audio and art.
// - Carries out player verbs through ih::PlayerApi.
// - Plays the life beats: Living -> Dying -> TimeSkip -> Reborn -> Living (or Ended).
//   The time-skip runs ih::Simulation::resolveAfterlife() on a worker thread;
//   while Phase == TimeSkip nothing may read the sim (GetSimulation() returns null).
//
// Studios: bind the delegates, call the BlueprintCallable functions. Native code
// that needs the raw sim (UI view models) can use GetSimulation() and the native
// delegates; see Docs/INTEGRATION.md.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "HAL/CriticalSection.h"
#include "Async/Future.h"
#include <atomic>
#include "IHTypes.h"
#include "IHSimSubsystem.generated.h"

namespace ih
{
	class Simulation;
	struct Fact;
}
class FIHPlayerAgent;

DECLARE_MULTICAST_DELEGATE_OneParam(FIHOnSimReadyNative, ih::Simulation& /*Sim*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FIHOnFactNative, const ih::Fact& /*Fact*/);

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FIHOnStepped);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnFact, const FIHFactView&, Fact);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnAchievement, const FString&, Achievement);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FIHOnPhaseChanged, EIHPhase, NewPhase, EIHPhase, OldPhase);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnFocusChanged, const FIHFocus&, Focus);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FIHOnVerbDone, const FIHVerbOption&, Verb, const FIHVerbResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnSpeedChanged, EIHSpeed, Speed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnTimeSkip, const FIHTimeSkipView&, Skip);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnBirthChoice, const TArray<FIHBirthChoiceView>&, Choices);

UCLASS()
class ITSHISTORYSIM_API UIHSimSubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	UIHSimSubsystem();
	virtual ~UIHSimSubsystem() override;

	static UIHSimSubsystem* Get(const UObject* WorldContext);

	// USubsystem
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// FTickableGameObject
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }
	virtual bool IsTickableWhenPaused() const override { return false; }
	virtual UWorld* GetTickableGameObjectWorld() const override;

	// --- run -------------------------------------------------------------

	// Builds a fresh town and starts the first life (the next child born).
	// Seed 0 = settings seed, or random when that is 0 too.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Run")
	void StartNewRun(int32 Seed = 0);

	// SLC-17 save/load. A slot is a plain name (letters, digits, - and _) saved as
	// Saved/SaveGames/<Slot>.ihsave. Saving needs a readable sim (not mid time-skip).
	// Loading replaces the whole town and life: it bumps GetRunNumber() (so studios
	// that cache by run, like NPC life's day plan, rebuild), then re-announces the
	// sim like a new run (OnSimReadyNative, Boot -> Living/Ended, OnStepped).
	// On failure nothing changes and OutError says why.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Run")
	bool SaveToSlot(const FString& Slot, FText& OutError);
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Run")
	bool LoadFromSlot(const FString& Slot, FText& OutError);
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Run")
	bool HasSaveInSlot(const FString& Slot) const;
	static FString SlotPath(const FString& Slot);

	// Life length preset for this session (never saved to settings). Applies to the
	// running clock at once and to later runs; StartNewRun keeps it.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Run")
	void SetLifePreset(EIHLifePreset Preset);

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Run")
	EIHLifePreset GetLifePreset() const;

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Run")
	EIHPhase GetPhase() const { return Phase; }

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Run")
	bool HasRun() const { return Sim != nullptr; }

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Run")
	int32 GetSeed() const { return RunSeed; }

	// Counts StartNewRun calls this session: caches keyed by person id reset when it changes.
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Run")
	int32 GetRunNumber() const { return RunNumber; }

	// Seconds into the current phase, and 0..1 through it (Dying, TimeSkip, Reborn).
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Run")
	float GetPhaseTime() const { return PhaseTime; }
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Run")
	float GetPhaseAlpha() const;

	// The last time-skip (valid from Dying's end through Reborn, and after Ended).
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Run")
	const FIHTimeSkipView& GetLastTimeSkip() const { return LastSkip; }

	/** Town average building condition, 0 (ruin) .. 1 (kept), over standing buildings. Refreshed each step.
	 *  Proof shots can force it with the cvar ih.town.upkeep (0..1; below 0 = off, the default). */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|World")
	float GetTownUpkeep() const;

	/** Something from a past life is in the world right now (a person who remembers you, a home, a record). */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|World")
	bool HasEchoes() const { return EchoPeople.Num() + EchoBuildings.Num() + EchoRecords.Num() > 0; }

	/** Years between the last life and this one (0 in the first life). */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|World")
	int32 GetCurrentLifeGapYears() const { return CurrentLifeGap; }

	/** True while the time-skip is paused for the player to pick their next birth (all omens met). */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Rebirth")
	bool IsAwaitingBirthChoice() const;

	/** The births on offer while IsAwaitingBirthChoice(), likeliest first. */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Rebirth")
	TArray<FIHBirthChoiceView> GetBirthChoices() const;

	/** Answer the choice: an index into GetBirthChoices(), or -1 to leave it to fate. */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Rebirth")
	void ChooseBirth(int32 Index);

	// The life that just ended (valid from Dying on).
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Run")
	const FIHLifeView& GetLastLife() const { return LastLife; }

	// --- clock -----------------------------------------------------------

	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Clock")
	void SetSpeed(EIHSpeed NewSpeed);

	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Clock")
	void TogglePause();

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Clock")
	EIHSpeed GetSpeed() const { return Speed; }

	// The speed actually in effect (infancy plays faster).
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Clock")
	EIHSpeed GetEffectiveSpeed() const;

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Clock")
	FIHDate GetDate() const;

	// Real seconds per sim day at Normal speed (from the sim's pace preset).
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Clock")
	float GetSecondsPerSimDay() const { return float(SecondsPerSimDay / PaceScale); }

	// Multiplies SIM time per real second at every speed: 2 = the sim runs twice as fast (a played
	// season takes HALF the preset's real time), 0.5 = twice as slow. Clamped to 0.1..16; 1 = preset.
	// Gameplay's pacing.normalScale means the opposite (2 = slower), so Gameplay passes 1/normalScale
	// (GPL-04, #173). Don't flip this: Tick does DayAccumulator += DeltaTime * Mult * PaceScale.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Clock")
	void SetPaceScale(float Scale);

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Clock")
	float GetPaceScale() const { return float(PaceScale); }

	// Keeps the sim in Reborn for at least this many more seconds (Cinematics' first look, SLC-13).
	// Called during Reborn it counts from now; called before (Dying/TimeSkip) it applies to the next
	// Reborn. 0 releases the hold. Capped at 60 s so a lost release can't stall a run.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Clock")
	void SetRebornHold(float Seconds);

	// Steps whole weeks right now (debug, shots). Stops early if the player dies.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Clock")
	void AdvanceWeeks(int32 Weeks);

	// Steps until the player's character is at least this old (debug, shots).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Clock")
	void AdvanceToAge(float Years);

	// --- views -----------------------------------------------------------

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Views")
	FIHLifeView GetPlayerLife() const;

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Views")
	int32 GetPlayerPerson() const;

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Views")
	bool GetPerson(int32 Id, FIHPersonView& Out) const;

	// Everyone alive and in town, by id.
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Views")
	TArray<int32> GetLivingPeople() const;

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Views")
	TArray<FIHBuildingView> GetBuildings() const;

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Views")
	bool GetBuilding(int32 Id, FIHBuildingView& Out) const;

	// Legible, undestroyed records kept in a building.
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Views")
	TArray<FIHRecordView> GetRecordsAt(int32 Building) const;

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Views")
	bool GetRecord(int32 Id, FIHRecordView& Out) const;

	// Records this incarnation has read (UI-26): legible, undestroyed records holding at least one fact
	// the current life knows with source Read or PublicRecord. Newest read first (ties: newest written first). Empty between lives.
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Views")
	TArray<FIHRecordView> GetReadRecords() const;

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Views")
	TArray<FIHNotebookEntryView> GetNotebook() const;

	// Newest last.
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Views")
	TArray<FIHFactView> GetRecentFacts(int32 Max = 6, bool bOnlyPlayerRelated = false) const;

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Views")
	int32 GetSchool() const;
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Views")
	int32 GetTownHall() const;
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Views")
	int32 GetCemetery() const;

	// Town weather events (SIM-25): a storm or flood the sim has rolled, and how many days remain.
	// False / 0 while the time-skip owns the sim. Lighting reads these for its sky and water.
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Views")
	bool IsStorming() const;
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Views")
	bool IsFlooded() const;
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Views")
	int32 StormDaysLeft() const;
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Views")
	int32 FloodDaysLeft() const;

	// --- focus and verbs -------------------------------------------------

	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Verbs")
	void SetFocus(const FIHFocus& NewFocus);

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Verbs")
	const FIHFocus& GetFocus() const { return Focus; }

	// What the player can do with a person, building or record right now.
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Verbs")
	TArray<FIHVerbOption> GetVerbsFor(const FIHFocus& Target) const;

	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Verbs")
	FIHVerbResult DoVerb(const FIHVerbOption& Verb);

	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Verbs")
	void SetOpenToRomance(bool bOpen);

	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Verbs")
	void SetTryingForChild(bool bTrying);

	// --- UI hand-off -----------------------------------------------------

	// The UI studio's HUD calls this with true when it takes over; the
	// placeholder canvas HUD then stops drawing.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|UI")
	void SetUIOwnsHud(bool bOwns) { bUIOwnsHud = bOwns; }

	UFUNCTION(BlueprintPure, Category = "ItsHistory|UI")
	bool UIOwnsHud() const { return bUIOwnsHud; }

	// --- events ----------------------------------------------------------

	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Events") FIHOnStepped OnStepped;
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Events") FIHOnFact OnFact;
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Events") FIHOnAchievement OnAchievement;
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Events") FIHOnPhaseChanged OnPhaseChanged;
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Events") FIHOnFocusChanged OnFocusChanged;
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Events") FIHOnVerbDone OnVerbDone;
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Events") FIHOnSpeedChanged OnSpeedChanged;
	// Fired when the time-skip's years have been simulated (start of the sequence).
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Events") FIHOnTimeSkip OnTimeSkipResolved;

	/** The time-skip has paused for the player to pick a birth. A UI that owns the HUD must bind this and call ChooseBirth, or fate decides. */
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Rebirth")
	FIHOnBirthChoice OnBirthChoiceRequested;

	// --- native access ---------------------------------------------------

	// Null before a run and while the time-skip worker owns the sim.
	ih::Simulation* GetSimulation() const;
	FIHOnSimReadyNative OnSimReadyNative;
	FIHOnFactNative OnFactNative;

	// Same seed + years on any platform must log the same hash (determinism check).
	static FString RunHashCheck(int32 Seed, int32 Years);

	// Debug: end the current life now.
	void DebugDie(const FString& Cause);

private:
	void StepOneDay();
	void AnnounceFreshSim(const TCHAR* Why);
	void StepToWeekEnd();
	void AfterSteps();
	void DetectLifeChange();
	void SetPhase(EIHPhase NewPhase);
	void BeginTimeSkip();
	void FinishTimeSkip();
	void FlushPendingFacts();
	void RefreshEchoes();
	FIHFactView MakeFactView(const ih::Fact& F) const;
	FIHRecordView MakeRecordView(int32 Id) const;
	bool IsSimReadable() const { return Sim != nullptr && !bWorkerBusy; }
	bool PlayerCanAct(FText& OutReason) const;
	void PlayEventSound(FName Event) const;

	// Raw pointers so this header needs only forward declarations (owned; freed in cpp).
	ih::Simulation* Sim = nullptr;
	FIHPlayerAgent* Agent = nullptr;
	int32 RunSeed = 0;
	int32 RunNumber = 0;

	EIHPhase Phase = EIHPhase::Boot;
	float PhaseTime = 0.f;
	// SetRebornHold: Reborn ends no earlier than this PhaseTime (pending until Reborn starts).
	float RebornHoldSeconds = 0.f;
	bool bRebornHoldPending = false;
	EIHSpeed Speed = EIHSpeed::Normal;
	float DayAccumulator = 0.f;
	double SecondsPerSimDay = 2.4;
	double PaceScale = 1.0;
	TOptional<EIHLifePreset> LifePresetOverride;
	bool bUIOwnsHud = false;
	bool bBirthChoiceAnnounced = false;
	float TownUpkeep = 1.f;
	int32 CurrentLifeGap = 0;
	void RefreshUpkeep();
	FIHFocus Focus;

	int32 TrackedPerson = -1; // the player's incarnation we last saw alive
	FIHLifeView LastLife;
	FIHTimeSkipView LastSkip;

	// Time-skip worker.
	TFuture<bool> SkipFuture;
	std::atomic<bool> bWorkerBusy { false };
	EIHSpeed ResumeSpeed = EIHSpeed::Normal;
	int32 SkipFromDay = 0;
	struct FSkipFact { int32 Id; float Significance; };
	TArray<FSkipFact> SkipFacts; // written only by the worker while it runs

	// Facts raised on the game thread during a step, broadcast after it.
	TArray<int32> PendingFacts;
	TArray<FString> PendingAchievements;
	FCriticalSection PendingLock;

	// Echo sets, refreshed every step.
	TSet<int32> EchoPeople, EchoDescendants, EchoBuildings, EchoRecords;
};
