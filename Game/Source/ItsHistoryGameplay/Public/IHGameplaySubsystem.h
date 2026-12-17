// IT'S HISTORY - a game by Apoth/TP. Gameplay studio (GPL-03).
//
// Runs the player's moment-to-moment loop on top of UIHSimSubsystem using the
// rules in Libs/Gameplay: every played day (one visual day/night cycle) is a
// season of the character's life. Owns needs and mood, the plan queue and
// Autopilot, school and work stances, dares and habits, and the pacing
// director (which sets the sim's speed until the player picks one).
//
// Outcomes go through the sim (COL-08): a Deadly dare is the sim's TakeRisk
// verb; education effort, lifestyle and the loop window use the SIM-10..13
// hooks once they exist (detected at build time, see the Build.cs). Until a
// hook lands its numbers are published for the UI and change nothing.
// UI owns every widget: bind the delegates and read the views.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "IHGameplayTypes.h"

#include "IHGameplaySubsystem.generated.h"

class UIHSimSubsystem;
struct FIHGameplayState; // Libs/Gameplay state, private

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnStanceRequested, const FIHObligationView&, Obligation);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FIHOnBeatRequested, const FIHObligationView&, Obligation, const FIHBeatView&, Beat);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnSeasonEnded, const FIHSeasonSummary&, Summary);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnActivityChanged, const FIHActivityView&, Activity);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FIHOnGameplayMoment, FName, Id, FText, Label);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FIHOnGameplayMomentWith, FName, Id, FText, Label, int32, OtherPersonId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIHOnSignsChanged, const TArray<FIHSignView>&, Signs);

UCLASS()
class ITSHISTORYGAMEPLAY_API UIHGameplaySubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	UIHGameplaySubsystem();
	virtual ~UIHGameplaySubsystem() override;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual bool IsTickableWhenPaused() const override { return false; }

	// --- views -------------------------------------------------------------
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Gameplay") FIHMoodView GetMood() const;
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Gameplay") FIHActivityView GetActivity() const { return Current; }
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Gameplay") TArray<FIHActivityView> GetQueue() const;
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Gameplay") FIHPacingView GetPacing() const { return Pacing; }
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Gameplay") FIHObligationView GetObligation() const;
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Gameplay") TArray<FIHDareView> GetDares() const;
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Gameplay") TArray<FIHHabitView> GetHabits() const;
	// For the wheel's Take a risk confirm (UI): the chance a risk at Danger (0..1)
	// kills, as the sim will roll it. Danger <= 0 = the plain TakeRisk verb's chance.
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Gameplay") float GetRiskChance(float Danger) const;
	// Seasons (played days) until the sim takes another risk, rounded up; 0 = ready.
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Gameplay") int32 GetRiskCooldownSeasons() const;
	// Activities the player can queue now (stage allows, not asleep-only).
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Gameplay") TArray<FIHActivityView> GetActivities() const;
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Gameplay") bool IsAutopilot() const { return bAutopilot; }
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Gameplay") const FIHSeasonSummary& GetLastSeason() const { return LastSeason; }
	// Chapter card for a life stage (Narrative's beats.json, else gameplay.json).
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Gameplay") FText GetChapterTitle(EIHLifeStage Stage) const;
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Gameplay") FText GetChapterSubtitle(EIHLifeStage Stage) const;
	// Today's beat card (bValid false outside a school or work beat).
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Gameplay") const FIHBeatView& GetBeat() const { return Beat; }
	// Signs (GPL-05): one entry per omen of the current life, in the Almanac's
	// order, read live from the sim. Empty between lives and during a time skip.
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Gameplay") TArray<FIHSignView> GetSigns() const;

	// --- the plan ------------------------------------------------------------
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay") bool QueueActivity(FName Id);
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay") bool CancelQueued(int32 Index);
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay") bool MoveQueued(int32 From, int32 To);
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay") void SetAutopilot(bool bOn);

	// --- school and work -----------------------------------------------------
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay") void ChooseStance(EIHStance Stance);
	// Pick a choice on today's beat card; returns the card's result line to show.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay") FText AnswerBeatChoice(int32 Choice);
	// A beat without a card (no beats.json): the UI's own numbers.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay") void AnswerBeat(float PerformanceDelta, FName Moodlet);

	// --- risk and health -----------------------------------------------------
	// False if not available (see GetDares().Reason). Deadly runs the sim's TakeRisk verb.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay") bool TryDare(FName Id);
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay") bool SetHabit(FName Id, bool bOn);

	// --- pacing ----------------------------------------------------------------
	// The player picked a speed (Slice's keys can call this; any SetSpeed the
	// director didn't make counts too). Holds until the next moment.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay") void SetPlayerSpeed(EIHSpeed Speed);
	// Hand the speed back to the director.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay") void ReturnToDirector();
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay") bool SkipAhead();
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay") void LiveOutTheYears();
	// --- demo hooks (GPL-06: Slice's M1 tour; console ih.gpl.autopilot, ih.gpl.nextmilestone) ---
	// Autopilot on or off now, whatever the UI last asked (a later SetAutopilot still wins).
	// On: an idle character picks at once instead of waiting out the current half hour.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay") void SetAutopilotForced(bool bOn);
	// Runs the clock at Ultra, through the same speed request Skip ahead uses, until the
	// next milestone moment fires; that moment then takes the clock as usual and the
	// director has it back after EndMoment. While skipping, stance pickers and beat cards
	// are skipped (last stance kept) and a loop day doesn't slow it. The player picking a
	// speed (SetPlayerSpeed or any outside SetSpeed) cancels it. Gameplay never steps the
	// sim: Slice's subsystem still runs the clock. False when no life is being lived.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay") bool SkipToNextMilestone();
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Gameplay") bool IsSkippingToMilestone() const { return bSkipToMilestone; }
	// A milestone or other moment: drops to Normal (pauses if bPause) and ends a manual speed.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay") void BeginMoment(FName Id, bool bPause);
	// The player dismissed the moment's card: the director takes the clock back.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay") void EndMoment();
	// True between BeginMoment and EndMoment; OpenMomentId is that moment's id (NAME_None when closed).
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Gameplay") bool IsMomentOpen() const { return bMoment; }
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Gameplay") FName GetOpenMomentId() const { return bMoment ? OpenMomentId : NAME_None; }

	// --- events ------------------------------------------------------------------
	// School or work is starting and no stance is set this season. If nothing is
	// bound, the last stance (Head down at first) is kept so the game never waits.
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Gameplay") FIHOnStanceRequested OnStanceRequested;
	// Halfway through the block. If nothing is bound, the beat is skipped.
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Gameplay") FIHOnBeatRequested OnBeatRequested;
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Gameplay") FIHOnSeasonEnded OnSeasonEnded;
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Gameplay") FIHOnActivityChanged OnActivityChanged;
	// Milestones (age and event), omens met, loop days, dares: the UI and audio cue on these.
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Gameplay") FIHOnGameplayMoment OnMoment;
	// Fires right alongside OnMoment, for every moment, with the same Id and Label plus
	// the sim person id of the other person in it, or -1: the friend, partner or spouse
	// (first_friend, first_love, wedding), the newborn (child_born), the deceased (loss).
	// For Cinematics, who frames the scene on that person.
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Gameplay") FIHOnGameplayMomentWith OnMomentWith;
	// At a season close, when any Sign changed band (None, Faint, Strong, Peak:
	// edges at progress signs.signsFrom, intensity signs.strongFrom and 1). Carries GetSigns().
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Gameplay") FIHOnSignsChanged OnSignsChanged;

	// The loaded gameplay.json path ("" = built-in defaults).
	const FString& GetConfigPath() const { return ConfigPath; }

private:
	void LoadConfig();
	void ResetForLife(int32 Person);
	void StepPlayed(double PlayedHours, float ClockHour);
	void StartNextActivity(float ClockHour);
	void CloseSeason(int32 PlayedDay);
	// Autopilot context from NPC life's plan (NPC-13), when that module is built.
	void ReadWhoIsHome(bool& bFamilyHome, bool& bCompanyNearby);
	void RunDirector();
	void ApplySpeed(EIHSpeed Speed);
	void RefreshLoopDay(int32 SimDay);
	void RefreshLife();
	EIHSpeed ToEngineSpeed(uint8 GameplaySpeed) const;
	// The sim would run TakeRisk now (living, actions left, not yet today).
	bool SimTakesRisk() const;
	double SimRiskChance() const;
	// The sim's death chance for a dare of this danger (0..1).
	double DareChance(double Danger) const;
	int32 SimRiskCooldownDays() const;
	// Switches the sim levers that habits carry (HabitDef::simLever: keepToYourself).
	void SyncSimLevers();

	UFUNCTION() void HandlePhaseChanged(EIHPhase NewPhase, EIHPhase OldPhase);
	UFUNCTION() void HandleSpeedChanged(EIHSpeed NewSpeed);
	// Every sim fact, by id (bound to the sim's native fact event).
	void HandleFactId(int32 FactId);
	void LoadBeats();
	void LoadSignHints();
	void DealBeat();
	// Quiet seasons (QA-05): a beat card on a day without school or work, when due
	// (ihg::dealQuietBeat). True when a card was dealt (Beat holds it).
	bool DealQuietBeat();
	void FillBeatView(const FString& Deck); // Beat from State's card, and the deal history
	int32 CareerLevel() const;
	// A milestone moment: Narrative's scene text when there is one, else the label.
	// With = the other person for OnMomentWith (-1 = none).
	void FireMilestone(FName Id, int32 SimDay, int32 Other, int32 Child, int32 With = -1);
	// Broadcasts OnMoment, then OnMomentWith with the same Id and Label.
	void BroadcastMoment(FName Id, const FText& Label, int32 OtherPersonId = -1);
	// The pacing in effect for the current pace preset (brief cards at Demo, GPL-04);
	// sets Slice's pace scale. Runs at each new life and when the preset changes.
	void RefreshPace();
	double PresetSecondsPerSimDay() const;
	// Season close: fire OnSignsChanged if any Sign's band moved since the last close.
	void RefreshSigns(bool bBroadcast);

	UPROPERTY(Transient) TObjectPtr<UIHSimSubsystem> SimSub;

	// Raw pointer (owned, freed in the cpp) so the header and the UHT-generated
	// constructors never need the complete type.
	FIHGameplayState* State = nullptr;
	FString ConfigPath;
	FString BeatsPath;
	FDelegateHandle FactHandle;
	FIHBeatView Beat;

	int32 LifePerson = -1;
	double LastSimTime = -1.0; // sim day + alpha we last advanced to
	int32 LastPlayedDay = -1;
	int32 BirthPlayedDay = -1; // the played day the life was first seen on (no dawn card closes it)
	float LastAge = 0.f;
	bool bAutopilot = true;
	bool bPlayerOverride = false;
	bool bSettingSpeed = false;   // our own SetSpeed calls aren't the player's
	bool bMoment = false;
	bool bMomentPauses = false;
	FName OpenMomentId;
	bool bStancePending = false;
	bool bBeatAsked = false;
	bool bSkipping = false;
	bool bSkipToMilestone = false; // SkipToNextMilestone: Ultra until the next milestone moment
	bool bMilestoneMoment = false; // the moment is a milestone card (brief cards end it by themselves)
	float MomentHeldSeconds = 0.f;
	double PaceSecondsPerSimDay = -1.0; // the preset pace RefreshPace last saw
	double SkipHoursLeft = 0.0; // played hours until the skip target
	double CalmHours = 0.0;
	int32 DaresToday = 0;
	FIHActivityView Current;
	FIHPacingView Pacing;
	FIHSeasonSummary LastSeason;
	// Each Sign's band (EIHSignBand) and id at the last season close, in GetSigns() order.
	TArray<uint8> SignBands;
	TArray<FName> SignIds;
};
