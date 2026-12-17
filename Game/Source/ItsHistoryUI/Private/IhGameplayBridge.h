// The UI's door into the gameplay layer (card UI-07): Gameplay's
// UIHGameplaySubsystem (Docs/Studios/gameplay.md) asks for a stance, a beat
// answer, a season's dawn card and milestone cards through its delegates; this
// turns each into a card (words from Libs/UI GameplayCards), shows them one at
// a time on UIhGameplayCardScreen, and sends the player's choice back.
//
// Owned by UIhUISubsystem. Private to the module: no gameplay type appears in
// the UI's public headers.
//
// Moments: Gameplay calls BeginMoment itself before asking for a stance or a
// beat (and before a milestone), and ChooseStance / AnswerBeatChoice end it.
// For the cards the UI adds (dawn, chapter, dare) the bridge begins the moment
// and ends it when the last queued card closes, so the director, not the UI's
// own pause stack, holds the clock (a UI SetSpeed would count as the player's
// override and switch the director off).
#pragma once

#include "CoreMinimal.h"
#include "IHGameplayTypes.h"
#include "IHTypes.h"
#include "IhUITypes.h"
#include "UObject/Object.h"

#include "IhGameplayBridge.generated.h"

class UIHGameplaySubsystem;
class UIhGameplayCardScreen;
class UIhUISubsystem;

UCLASS(Transient)
class UIhGameplayBridge : public UObject
{
	GENERATED_BODY()

public:
	// Binds to Gameplay's delegates (no-op when the gameplay subsystem isn't there).
	void Start(UIhUISubsystem* InOwner, UIHGameplaySubsystem* InGameplay);
	void Stop();
	bool IsRunning() const { return Gameplay != nullptr; }
	// Gameplay's Signs for this life (UI-21). False when Gameplay isn't running.
	bool GetSigns(TArray<FIHSignView>& Out) const;
	// The safe one-line text of the last moment with this id (Cinematics' milestone line, UI-20).
	FText GetMomentLine(FName Id) const { return Id == LastMomentId ? LastMomentLine : FText::GetEmpty(); }

	// HUD fields: mood band, activity line, Skip ahead / Live out the years.
	// Needs go through UIhUISubsystem::SetNeeds. Returns true when something
	// the HUD shows changed since the last call (the caller rebuilds the HUD).
	bool Poll(float OutNeeds[6], bool& bOutNeedsChanged);
	void FillHud(FIhHudVM& Hud) const;

	// "Your day" (UI-09): queue, activities, Autopilot, habits.
	FIhDayPlanVM BuildDayPlan() const;
	bool PlanActivity(FName Id);
	bool CancelPlanned(int32 Index);
	void SetAutopilot(bool bOn);
	bool SetHabit(FName Id, bool bOn);

	// Pacing buttons.
	bool SkipAhead();
	void LiveOutTheYears();

	// The dare confirm: shows the sim's chance first; TryDare only on "Do it".
	bool OpenDareConfirm(FName DareId);
	// The wheel's "Take a risk" verb: the same confirm as a dare, with the sim's
	// chance when Gameplay publishes it. "Do it" performs the verb through
	// UIhUISubsystem::PerformConfirmedVerb (the player controller walks there).
	void OpenRiskConfirm(const FIHVerbOption& Verb);
	// A new chapter of this life (the HUD saw the stage change).
	void ShowChapter(EIHLifeStage Stage);
	// Console / screenshots: a stance card for the current obligation (or school).
	void StagePreview();

	// A full-screen menu (title, new run, settings, achievements) is in front:
	// the card on screen is put back at the front of the queue, unanswered, and
	// nothing shows until the menu goes. The card layer sits above the menus,
	// so without this a card would cover them and take their input.
	void SetHeld(bool bInHeld);

	// Life ended or a new run started: drop queued cards (no moment is ended:
	// Gameplay clears its own moments when the phase leaves Living).
	void ClearQueue();

private:
	UFUNCTION() void HandleStanceRequested(const FIHObligationView& Obligation);
	UFUNCTION() void HandleBeatRequested(const FIHObligationView& Obligation, const FIHBeatView& Beat);
	UFUNCTION() void HandleSeasonEnded(const FIHSeasonSummary& Summary);
	UFUNCTION() void HandleSignsChanged(const TArray<FIHSignView>& Signs);
	UFUNCTION() void HandleActivityChanged(const FIHActivityView& Activity);
	UFUNCTION() void HandleMoment(FName Id, FText Label);

	enum class EAction : uint8 { None, Stance, Beat, BeatResult, Dare, Moment, RiskVerb };
	struct FPending
	{
		FIhGameplayCardVM Card;
		EAction Action = EAction::None;
		FName Id;            // dare or moment id
		bool bGameplayMoment = false; // Gameplay began this moment itself
		FIHVerbOption Verb;  // RiskVerb: what "Do it" performs
	};

	void Enqueue(FPending&& Card, bool bFront = false);
	void ShowNext();
	void OnChoice(int32 Index);
	void OnContinue();
	void OnScreenClosed();
	// No screen to show it on: Gameplay's default for that card.
	void ResolveUnseen(const FPending& P);
	UIhGameplayCardScreen* OpenCardScreen();

	UPROPERTY(Transient) TObjectPtr<UIhUISubsystem> Owner;
	UPROPERTY(Transient) TObjectPtr<UIHGameplaySubsystem> Gameplay;

	TArray<FPending> Queue;
	bool bShowing = false;
	FPending Current;
	// Whether the bridge began a moment that is still open.
	bool bOurMoment = false;
	// QA-28: a life starts part-way through a season, so the first season Gameplay
	// closes is a sliver (or nothing at all at birth). It gets no dawn card.
	bool bFirstSeasonOfLife = true;
	// SetHeld: a menu is in front. bParking: the bridge is closing the card to park it.
	bool bHeld = false;
	bool bParking = false;

	// Last values shown on the HUD (Poll compares).
	float LastNeeds[6] = {-1.f, -1.f, -1.f, -1.f, -1.f, -1.f};
	EIHMoodBand LastBand = EIHMoodBand::Okay;
	bool bHaveMood = false;
	FText MoodLabel;
	FText ActivityLine;
	bool bAutopilotNow = false;
	bool bOfferSkip = false;
	FText SkipLabel;
	bool bOfferLiveOut = false;
	FText LiveOutLabel;
	// Counts cards shown, so a brief card's timer closes only its own card (UI-22).
	int32 CardSerial = 0;
	FName LastMomentId;
	FText LastMomentLine;
};
