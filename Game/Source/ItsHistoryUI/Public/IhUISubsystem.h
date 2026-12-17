// The UI's door into the game. Reads the town only through ItsHistorySim's
// contract (UIHSimSubsystem and the IHTypes.h views; Docs/INTEGRATION.md),
// turns it into the view models in IhUITypes.h, and drives the screens.
//
// - Initialize depends on UIHSimSubsystem and binds its delegates. World::onFact
//   and World::onAchievement belong to UIHSimSubsystem: never bound here.
// - Verbs come from UIHSimSubsystem::GetVerbsFor(GetFocus()) and are performed
//   only through AIHPlayerController::ChooseVerb (the character walks there first).
// - Time speed goes through UIHSimSubsystem::SetSpeed / TogglePause.
// - The HUD screen calls SetUIOwnsHud(true) while it is up.
// - With IH_UI_USE_RAW_SIM (default 0, see ItsHistoryUI.Build.cs) the Libs/UI
//   builders add detail from the raw ih::Simulation (GetSimulation()); they never
//   run while the phase is TimeSkip, and the time-skip "before" snapshot is
//   captured when the Dying beat starts.
#pragma once

#include "CoreMinimal.h"
#include "Components/SlateWrapperTypes.h"
#include "Containers/Ticker.h"
#include "IHSimSubsystem.h"
#include "IHTypes.h"
#include "IhUITypes.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "IhUISubsystem.generated.h"

class APlayerController;
class UEnhancedInputComponent;
class UIhActivatableScreen;
class UIhGameplayBridge;
class UIhBuildBridge;
class UIhSpeechBridge;
class UIhHudViewModel;
class UIhNotebookViewModel;
class UIhPeopleViewModel;
class UIhPrimaryLayout;
class UIhUITheme;
class UIhWheelViewModel;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;
struct FIhUIRawState;
struct FIhKinInfo;
namespace ih
{
	class Simulation;
	struct Fact;
}

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIhOnHudChanged, const FIhHudVM&, Hud);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FIhOnNotebookChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FIhOnWheelChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIhOnOmen, const FIhOmenToastVM&, Omen);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIhOnAchievementShown, const FIhAchievementVM&, Achievement);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIhOnNews, const FIHFactView&, Fact);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FIhOnVerbResult, const FIHVerbOption&, Verb, const FIHVerbResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIhOnDeath, const FIhDeathVM&, Death);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIhOnTimeSkipReady, const FIhTimeSkipVM&, TimeSkip);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIhOnReborn, const FIhRebirthVM&, Rebirth);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIhOnRunEnded, const FIhDeathVM&, LastDeath);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FIhOnAccessibilityChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FIhOnPeopleChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIhUIOnBirthChoice, const TArray<FIHBirthChoiceView>&, Choices);

// One of this run's past selves who died by suicide (only the player's
// character can). Their death text is matched exactly, by name, cause and age,
// so nobody else's death is ever relabelled. Not a UHT type.
struct FIhSuicideSelf
{
	int32 PersonId = INDEX_NONE;
	FString Name;
	FString Cause;      // FIHLifeView::CauseOfDeath: the sim's raw cause text
	float AgeYears = -1.f;
	int32 DeathYear = 0;
};

// Screens the subsystem knows how to open (classes from UIhUISettings; the
// native C++ class with its code-built layout when no WBP_* exists).
UENUM(BlueprintType)
enum class EIhScreen : uint8
{
	Hud,
	Wheel,
	Notebook,
	LifeOverview,
	Death,
	TimeSkip,
	Rebirth,
	Achievements,
	Settings,
	Title,
	NewRun,
	BuildBuy, // build and buy mode panels (COL-15)
	GameplayCard, // stance, beat, dawn, chapter, milestone and dare cards (UI-07)
	Day // "Your day": plan queue, Autopilot, habits (UI-09); keep last
};

// A townsperson talking right now (UI-15 speech bubbles; NPC life's words).
struct FIhSpeakingNow
{
	int32 PersonId = INDEX_NONE;
	FString Line;
	int32 ToPerson = INDEX_NONE;
	FName Topic; // NPC life's FIHNpcSpeech::Topic (Condole, Remember, Farewell get the quiet style)
};

UCLASS(meta = (DisplayName = "It's History UI Subsystem"))
class ITSHISTORYUI_API UIhUISubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	UIhUISubsystem();
	virtual ~UIhUISubsystem() override;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintPure, Category = "It's History|UI")
	UIHSimSubsystem* GetSimSubsystem() const { return SimSubsystem; }

	// --- time (forwarded to UIHSimSubsystem) ------------------------------------
	UFUNCTION(BlueprintCallable, Category = "It's History|Time")
	void SetSpeed(EIHSpeed Speed);

	UFUNCTION(BlueprintCallable, Category = "It's History|Time")
	void TogglePause();

	// Screens with bPausesGame push/pop these: the clock pauses while any is
	// open and the previous speed comes back when the last one closes.
	void PushPause();
	void PopPause();

	// New run from the title screen: sets the life-length preset, then
	// UIHSimSubsystem::StartNewRun(Seed).
	UFUNCTION(BlueprintCallable, Category = "It's History|Run")
	void StartNewRun(EIHLifePreset LifeLength, int32 Seed = 0);

	// Shot runs (console ih.ui.moments hold|release): gameplay cards stay queued
	// and HUD toasts are not shown, so town shots aren't covered. Never used in
	// play. A held stance/beat card, a pausing milestone or a card parked while
	// showing keeps Gameplay's moment open: with pauseOnMoments that pauses the
	// clock (and cancels skip or a set speed) until release. Bridge-only cards
	// (chapter, dawn, dare, loop day) that arrive while held don't pause it.
	UFUNCTION(BlueprintCallable, Category = "It's History|Debug") void SetMomentsHeld(bool bHold);
	UFUNCTION(BlueprintPure, Category = "It's History|Debug") bool AreMomentsHeld() const { return bMomentsHeld; }
	// Proof runs (console ih.ui.hud hide|show): the whole HUD layer (name plate,
	// needs, clock, nearby, key hints, bubbles, toasts) is collapsed until shown
	// again. Panels and cards are untouched (use ih.ui.moments for cards). Lasts
	// across a menu cover and a rebuilt layout. Never used in play.
	UFUNCTION(BlueprintCallable, Category = "It's History|Debug") void SetHudHidden(bool bHide);
	UFUNCTION(BlueprintPure, Category = "It's History|Debug") bool IsHudHidden() const { return bHudHidden; }
	// Townspeople talking right now and the player's person id (UI-15 bubbles).
	void GetSpeakingNow(TArray<FIhSpeakingNow>& Out);
	int32 GetPlayerPersonId() const;

	// The three life-length presets with the sim's hours (SimConfig::pacing):
	// the running sim's config on the raw path, the shipped defaults otherwise.
	UFUNCTION(BlueprintPure, Category = "It's History|Run")
	TArray<FIhLifePresetVM> GetLifePresets() const;

	// --- verbs (performed only through AIHPlayerController::ChooseVerb) -------
	// The wheel for the current focus (UIHSimSubsystem::GetFocus()).
	UFUNCTION(BlueprintCallable, Category = "It's History|Verbs")
	void RefreshWheel();

	// Hands the verb to the player controller (walk there, then DoVerb). The
	// result arrives later through OnVerbResult. False if it can't be chosen.
	UFUNCTION(BlueprintCallable, Category = "It's History|Verbs")
	bool ChooseVerb(const FIHVerbOption& Verb);

	// The player controller path, after any confirm (the wheel's "Take a risk"
	// asks first: UIhGameplayBridge::OpenRiskConfirm). Not for Blueprints: use ChooseVerb.
	bool PerformConfirmedVerb(const FIHVerbOption& Verb);

	// A topic from the wheel's topic list. Gated (pencil) topics are refused.
	UFUNCTION(BlueprintCallable, Category = "It's History|Verbs")
	bool ChooseTopic(int32 FactId);

	// The topic list is paged (at most 8 ink + 2 pencil topics a page):
	// WheelViewModel's Topics is the current page, TopicPage / TopicPageCount say which.
	UFUNCTION(BlueprintCallable, Category = "It's History|Verbs")
	void SetWheelTopicPage(int32 Page);
	// Next page, wrapping round to the first.
	UFUNCTION(BlueprintCallable, Category = "It's History|Verbs")
	void NextWheelTopicPage();
	UFUNCTION(BlueprintCallable, Category = "It's History|Verbs")
	void PreviousWheelTopicPage();

	// Life-card stances (UIHSimSubsystem::SetOpenToRomance / SetTryingForChild).
	UFUNCTION(BlueprintCallable, Category = "It's History|Verbs")
	void SetOpenToRomance(bool bOpen);
	UFUNCTION(BlueprintCallable, Category = "It's History|Verbs")
	void SetTryingForChild(bool bTrying);

	// --- engine-owned inputs ------------------------------------------------------
	// Needs (0..1). Neither the sim nor the contract has needs yet; a gameplay
	// system may feed them. Below 0.2 a need is flagged critical.
	UFUNCTION(BlueprintCallable, Category = "It's History|UI")
	void SetNeeds(float Hunger, float Energy, float Hygiene, float Social, float Fun, float Purpose);

	// People near the character, nearest first (HUD nearby list, echo pulse).
	UFUNCTION(BlueprintCallable, Category = "It's History|UI")
	void SetNearbyPeople(const TArray<int32>& PersonIds);

	// --- gameplay layer (UIHGameplaySubsystem, card UI-07) ----------------------------------
	// The dare confirm: shows the sim's own chance first; the dare happens only
	// on "Do it" (UIHGameplaySubsystem::TryDare, the sim rolls). False if the
	// gameplay layer isn't running or has no such dare.
	UFUNCTION(BlueprintCallable, Category = "It's History|Gameplay")
	bool OpenDareConfirm(FName DareId);
	// The HUD's pacing buttons (shown only while Gameplay offers them).
	UFUNCTION(BlueprintCallable, Category = "It's History|Gameplay")
	bool SkipAhead();
	UFUNCTION(BlueprintCallable, Category = "It's History|Gameplay")
	void LiveOutTheYears();
	// Notebook "Finds" (UI-26): records this life has read that touch a past self
	// or anyone, newest first with Echo amber on top, and past homes felt this life.
	UFUNCTION(BlueprintPure, Category = "It's History|Notebook")
	FIhFindsVM GetFinds() const;
	// "Your day" (UI-09). The plan is empty (bAvailable false) without a life.
	UFUNCTION(BlueprintPure, Category = "It's History|Gameplay")
	FIhDayPlanVM GetDayPlan() const;
	UFUNCTION(BlueprintCallable, Category = "It's History|Gameplay")
	bool PlanActivity(FName ActivityId);
	// Index into GetDayPlan().Queue.
	UFUNCTION(BlueprintCallable, Category = "It's History|Gameplay")
	bool CancelPlanned(int32 Index);
	UFUNCTION(BlueprintCallable, Category = "It's History|Gameplay")
	void SetAutopilot(bool bOn);
	// Refused for a habit the character is too young for.
	UFUNCTION(BlueprintCallable, Category = "It's History|Gameplay")
	bool SetHabit(FName HabitId, bool bOn);
	// Pulls mood, needs, activity and pacing from Gameplay; rebuilds the HUD
	// only when something shown changed. RefreshClock calls it.
	void RefreshGameplayHud();

private:
	bool IsLivingForGameplay() const;

public:

	// --- omens (the sim's: ih::Soul::omens, written in the Almanac at the town hall) ---
	// Read-only: gameplay never authors omens. Shown in the Notebook's Omens tab.
	UFUNCTION(BlueprintCallable, Category = "It's History|Omens")
	void DismissOmenToast();
	UFUNCTION(BlueprintPure, Category = "It's History|Omens")
	TArray<FIhOmenVM> GetOmens() const { return Omens; }
	// Omens met of omens dealt, and whether the next birth is the player's choice.
	UFUNCTION(BlueprintPure, Category = "It's History|Omens")
	FIhOmenMeterVM GetOmenMeter() const { return OmenMeter; }
	// A one-line note about the player as a HUD news toast (brief cards' season news, UI-22).
	void ShowBriefNews(const FString& Text);
	// A Sign stirred since the Notebook's Omens page was last opened (UI-21):
	// the tab shows a dot. Never says which Sign or what it is.
	UFUNCTION(BlueprintPure, Category = "It's History") bool HasNewSigns() const { return bNewSigns; }
	UFUNCTION(BlueprintCallable, Category = "It's History") void MarkSignsSeen();
	// Gameplay's OnSignsChanged (via the gameplay bridge).
	void HandleSignsChanged();

	// --- reads ------------------------------------------------------------------------
	UFUNCTION(BlueprintPure, Category = "It's History|UI")
	FIhHudVM GetHud() const { return LastHud; }

	// Rebuilds only the clock and date (the HUD calls this a few times a second;
	// the sim steps weekly but the visual day moves every frame).
	UFUNCTION(BlueprintCallable, Category = "It's History|UI")
	void RefreshClock();

	UFUNCTION(BlueprintCallable, Category = "It's History|UI")
	TArray<FIhAchievementVM> GetAchievements() const;

	UFUNCTION(BlueprintPure, Category = "It's History|Life")
	FIhDeathVM GetLastDeath() const { return LastDeath; }
	UFUNCTION(BlueprintPure, Category = "It's History|Life")
	FIhTimeSkipVM GetLastTimeSkip() const { return LastTimeSkip; }
	UFUNCTION(BlueprintPure, Category = "It's History|Life")
	FIhRebirthVM GetLastRebirth() const { return LastRebirth; }

	UFUNCTION(BlueprintPure, Category = "It's History|UI")
	FIhPalette GetActivePalette() const;

	UFUNCTION(BlueprintCallable, Category = "It's History|UI")
	void RefreshAll();

	// Screens call these while they are up, so the costly lists are rebuilt only when seen.
	void SetNotebookVisible(bool bVisible);
	void SetPeopleVisible(bool bVisible);

	// The HUD screen calls this once it is actually on screen (its first tick)
	// with true, and on deactivate with false: forwards to
	// UIHSimSubsystem::SetUIOwnsHud so the placeholder HUD stops drawing.
	void SetHudActive(bool bActive);

	// The HUD's nearby list from the town itself (characters within
	// UIhUISettings::NearbyRadiusCm of the player's), unless a gameplay system
	// feeds SetNearbyPeople. The HUD calls this a few times a second.
	void RefreshNearbyFromWorld();

	// --- birth choice (all omens met: UIHSimSubsystem::OnBirthChoiceRequested) ---
	// The time-skip screen shows these; answer with ChooseBirth.
	UFUNCTION(BlueprintPure, Category = "It's History|Rebirth")
	TArray<FIHBirthChoiceView> GetBirthChoices() const;
	UFUNCTION(BlueprintPure, Category = "It's History|Rebirth")
	bool IsAwaitingBirthChoice() const;
	// An index into GetBirthChoices(), or -1 to leave it to fate.
	UFUNCTION(BlueprintCallable, Category = "It's History|Rebirth")
	void ChooseBirth(int32 Index);

	// The wheel screen calls this while it is up: adds/removes the wheel's
	// confirm / cancel / stick mapping context (same priority as the main one).
	void SetWheelInputActive(bool bActive);

	// --- layout and screens ---------------------------------------------------------
	// Creates the root layout for a local player, adds it to the viewport, adds
	// the input mapping context and pushes the HUD.
	UFUNCTION(BlueprintCallable, Category = "It's History|UI")
	UIhPrimaryLayout* CreatePrimaryLayout(APlayerController* Owner, TSubclassOf<UIhPrimaryLayout> LayoutClass);

	UFUNCTION(BlueprintPure, Category = "It's History|UI")
	UIhPrimaryLayout* GetPrimaryLayout() const;

	// Pushes the screen (class from UIhUISettings) on its layer. Returns the
	// open one if it is already up.
	UFUNCTION(BlueprintCallable, Category = "It's History|UI")
	UIhActivatableScreen* OpenScreen(EIhScreen Screen);

	UFUNCTION(BlueprintCallable, Category = "It's History|UI")
	void CloseScreen(EIhScreen Screen);

	UFUNCTION(BlueprintCallable, Category = "It's History|UI")
	void ToggleScreen(EIhScreen Screen);

	UFUNCTION(BlueprintPure, Category = "It's History|UI")
	UIhActivatableScreen* GetOpenScreen(EIhScreen Screen) const;

	// The class OpenScreen uses: the WBP_* from UIhUISettings when it exists,
	// else the native class (code-built layout).
	TSubclassOf<UIhActivatableScreen> ScreenClass(EIhScreen Screen) const;
	static TSubclassOf<UIhActivatableScreen> NativeScreenClass(EIhScreen Screen);
	static bool ParseScreen(const FString& Name, EIhScreen& Out);

	// CommonUI routes input (back, input modes) only through
	// UCommonGameViewportClient. Without it (DefaultEngine.ini not set) the UI
	// falls back to APlayerController::SetInputMode and its own back action.
	static bool IsCommonUIInputRouted(const UObject* WorldContext);

	// CommonUI's own back binding needs a Default Back Action: a field on the
	// UCommonUIInputData Blueprint assigned as "Input Data" in Project
	// Settings > Common Input. Without one,
	// every bIsBackHandler screen logs "Cannot create action binding ... no
	// action provided" on activation, so screens keep back to the UI's own
	// Enhanced Input action (IA_UI_Back: Esc, gamepad B) instead.
	static bool UsesCommonUIBack(const UObject* WorldContext);

	// Steps back on the topmost open screen that closes on back (the wheel
	// included). False when none did.
	bool RequestBackOnTop();

	// Screens report activation here (input mode fallback, back routing).
	void NotifyScreenActive(UIhActivatableScreen* Screen, bool bActive);

	// Opens a screen for a screenshot or a look (console: ih.ui.open / ih.ui.shot).
	// Life-beat screens with nothing to show yet get a preview of this life.
	UIhActivatableScreen* StageScreen(EIhScreen Screen);
	// --- view models and events -------------------------------------------------------
	UPROPERTY(BlueprintReadOnly, Transient, Category = "It's History|ViewModels")
	TObjectPtr<UIhHudViewModel> HudViewModel;
	UPROPERTY(BlueprintReadOnly, Transient, Category = "It's History|ViewModels")
	TObjectPtr<UIhNotebookViewModel> NotebookViewModel;
	UPROPERTY(BlueprintReadOnly, Transient, Category = "It's History|ViewModels")
	TObjectPtr<UIhPeopleViewModel> PeopleViewModel;
	UPROPERTY(BlueprintReadOnly, Transient, Category = "It's History|ViewModels")
	TObjectPtr<UIhWheelViewModel> WheelViewModel;

	// Colours and fonts. Loaded from UIhUISettings::Theme; may be replaced.
	UPROPERTY(BlueprintReadWrite, Transient, Category = "It's History|UI")
	TObjectPtr<UIhUITheme> Theme;

	UPROPERTY(BlueprintAssignable, Category = "It's History|Events") FIhOnHudChanged OnHudChanged;
	UPROPERTY(BlueprintAssignable, Category = "It's History|Events") FIhOnNotebookChanged OnNotebookChanged;
	UPROPERTY(BlueprintAssignable, Category = "It's History|Events") FIhOnWheelChanged OnWheelChanged;
	UPROPERTY(BlueprintAssignable, Category = "It's History|Events") FIhOnOmen OnOmen;
	UPROPERTY(BlueprintAssignable, Category = "It's History|Events") FIhOnAchievementShown OnAchievementShown;
	// Town news worth a ticker line (significant, or about the player). Text is filtered.
	UPROPERTY(BlueprintAssignable, Category = "It's History|Events") FIhOnNews OnNews;
	UPROPERTY(BlueprintAssignable, Category = "It's History|Events") FIhOnVerbResult OnVerbResult;
	UPROPERTY(BlueprintAssignable, Category = "It's History|Events") FIhOnDeath OnDeath;
	// Fired when the skip is resolved, and again (richer) when it ends with IH_UI_USE_RAW_SIM.
	UPROPERTY(BlueprintAssignable, Category = "It's History|Events") FIhOnTimeSkipReady OnTimeSkipReady;
	UPROPERTY(BlueprintAssignable, Category = "It's History|Events") FIhOnReborn OnReborn;
	UPROPERTY(BlueprintAssignable, Category = "It's History|Events") FIhOnRunEnded OnRunEnded;
	UPROPERTY(BlueprintAssignable, Category = "It's History|Events") FIhOnAccessibilityChanged OnAccessibilityChanged;
	// PeopleViewModel was rebuilt (while the People screen is up).
	UPROPERTY(BlueprintAssignable, Category = "It's History|Events") FIhOnPeopleChanged OnPeopleChanged;
	// The time-skip paused for the player to pick a birth.
	UPROPERTY(BlueprintAssignable, Category = "It's History|Events") FIhUIOnBirthChoice OnBirthChoice;

private:
	// UIHSimSubsystem delegates (exact signatures from IHSimSubsystem.h).
	UFUNCTION() void HandleStepped();
	UFUNCTION() void HandleFact(const FIHFactView& Fact);
	UFUNCTION() void HandleAchievement(const FString& Achievement);
	UFUNCTION() void HandlePhaseChanged(EIHPhase NewPhase, EIHPhase OldPhase);
	UFUNCTION() void HandleFocusChanged(const FIHFocus& Focus);
	UFUNCTION() void HandleVerbDone(const FIHVerbOption& Verb, const FIHVerbResult& Result);
	UFUNCTION() void HandleSpeedChanged(EIHSpeed Speed);
	UFUNCTION() void HandleTimeSkipResolved(const FIHTimeSkipView& Skip);
	UFUNCTION() void HandleBirthChoiceRequested(const TArray<FIHBirthChoiceView>& Choices);
	void HandleSimReady(ih::Simulation& Sim);
	void HandleFactNative(const ih::Fact& Fact);

	void BindSimDelegates();
	void UnbindSimDelegates();

	void RebuildHud();
	void RebuildNotebook();
	void RebuildPeople();
	void BeginLife();
	void BuildDeath();
	void BuildTimeSkip(const FIHTimeSkipView& Skip);
	void BuildRebirth();
	void BuildRunEnded();
	FIhPersonVM MakePerson(const FIHPersonView& P, const FIHLifeView& Life, const FIhKinInfo* PlayerKin = nullptr) const;
	// Mirrors ih::World::closeKin from the views' Mother/Father ids: parent,
	// child, sibling, ancestor/descendant to three generations, first cousin.
	bool IsCloseKin(const FIhKinInfo& A, const FIhKinInfo& B) const;
	void MakeKinInfo(const FIHPersonView& P, FIhKinInfo& Out) const;
	// No romance with minors or close kin: both Adult or older, and not kin.
	bool RomanceAllowed(const FIHPersonView& P, const FIHLifeView& Life, const FIhKinInfo* PlayerKin) const;
	// Splits AllWheelTopics into WheelTopicPage's page and publishes it.
	void PublishWheelTopicPage();
	void AutoPauseForImportantEvent();
	void HandleAccessibilityChanged();
public:
	// UIhTimeSkipScreen while Cinematics plays: hide the HUD and in-game panels, hold cards.
	void SetCinematicCover(bool bCover);
	// Cinematics' death, birth and milestone scenes (UI-20), polled by the layout
	// every frame. OutWeight = letterbox bars 0..1 (the scene's, else the
	// time-skip's carry-over); OutLine = the milestone's one line while the scene
	// shows text. True while a scene or the time-skip sequence plays.
	bool GetSceneBars(float& OutWeight, FText& OutLine) const;
	// While a scene or the time-skip plays: hide the HUD and in-game panels, hold cards.
	void SetSceneCover(bool bCover);
private:
	// UI's Reduce motion setting, handed to the time-skip cinematic (UI-10).
	void PushReduceMotionToCinematics();
	FIhPalette CurrentPalette() const;
	// Sim text as the UI may show it: the content filter, and no method in a
	// death text about a past self who died by suicide. Every sim string the UE
	// path shows goes through here (news, verb results, records, stories,
	// notebook, topics, headlines). AboutPerson: a person id the text is known
	// to be about (a record's Subject); if they died by suicide, their death
	// phrase loses its cause whatever it says. Year: when the text was written
	// (a fact's Year, a record's YearWritten), or INDEX_NONE if unknown.
	FText ShownText(const FString& SimText, int32 AboutPerson = INDEX_NONE, int32 Year = INDEX_NONE) const;
	FString ShownString(const FString& SimText, int32 AboutPerson = INDEX_NONE, int32 Year = INDEX_NONE) const;

	// Layout, screens and input.
	void EnsureLayout();
	APlayerController* GetLocalController() const;
	void InstallInput(APlayerController* Owner);
	// No CommonGameViewportClient: input mode and back routing done here.
	void ApplyFallbackInput();
	void OnBackAction(const FInputActionValue& Value);
	void RemoveInput();
	void OnNotebookAction(const FInputActionValue& Value);
	void OnLifeOverviewAction(const FInputActionValue& Value);
	void OnDayAction(const FInputActionValue& Value);
	void OnWheelConfirmAction(const FInputActionValue& Value);
	void OnWheelCancelAction(const FInputActionValue& Value);
	void OnWheelStickAction(const FInputActionValue& Value);

	UPROPERTY(Transient) TObjectPtr<UIHSimSubsystem> SimSubsystem;
	UPROPERTY(Transient) TObjectPtr<UIhGameplayBridge> GameplayBridge;
	// Build mode (UI-13): opens the build-buy screen for UIHBuildSubsystem and feeds it.
	UPROPERTY(Transient) TObjectPtr<UIhBuildBridge> BuildBridge;
	// Townsfolk speech (UI-15): who is talking, for the HUD's bubbles.
	UPROPERTY(Transient) TObjectPtr<UIhSpeechBridge> SpeechBridge;
	// The life stage the HUD last showed, for the chapter card.
	int32 HudStagePerson = INDEX_NONE;
	EIHLifeStage HudStage = EIHLifeStage::Infant;
	UPROPERTY(Transient) TObjectPtr<UIhPrimaryLayout> PrimaryLayout;
	UPROPERTY(Transient) TMap<EIhScreen, TObjectPtr<UIhActivatableScreen>> OpenScreens;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> InputContext;
	UPROPERTY(Transient) TObjectPtr<UEnhancedInputComponent> UIInput;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> WheelInputContext;
	// Fallback only: Esc / gamepad B while a closable screen is up.
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> BackInputContext;
	// Activation order of the open screens (top last), for the fallback.
	TArray<TWeakObjectPtr<UIhActivatableScreen>> ActiveScreens;
	bool bBackContextOn = false;
	void SetBackContext(APlayerController* PC, bool bOn);
	bool bWarnedNoCommonViewport = false;
	UPROPERTY(Transient) TArray<TObjectPtr<UInputAction>> InputActions;
	TWeakObjectPtr<APlayerController> InputOwner;

	// Engine-owned HUD inputs.
	float Needs[6] = {1.f, 1.f, 1.f, 1.f, 1.f, 1.f};
	bool bHasNeeds = false;
	TArray<int32> NearbyPeople;
	// Set once a gameplay system calls SetNearbyPeople: the HUD stops reading the town itself.
	bool bNearbyExternal = false;
	// A past-life home within reach of the player's character (RefreshNearbyFromWorld).
	FText NearbyPlaceEcho;
	// UI-26: this life's finds. Homes whose echo this life felt, in order; and,
	// until Slice's GetReadRecords is on main, the records read through verbs.
	TArray<int32> FeltHomeIds;
	TArray<int32> ReadRecordIds;
	void ResetLifeFinds();

	// This life's omens, refreshed from the sim (raw path) or from the Almanac
	// record and the sim's omen facts (contract path).
	void RefreshOmens();
	void ApplyOmenFact(const FIHFactView& Fact);
	TArray<FIhOmenVM> Omens;
	FIhOmenMeterVM OmenMeter;
	bool bOmenToast = false;
	FIhOmenToastVM OmenToast;
	// Contract path: the sim writes one birth's "dealt" omen facts back to back
	// (consecutive fact ids); one that doesn't follow the last starts a new list.
	int32 LastDealtOmenFact = INDEX_NONE;

	// Pause stack for bPausesGame screens.
	int32 PauseCount = 0;
	bool bWePaused = false;
	EIHSpeed SpeedBeforePause = EIHSpeed::Normal;
	// Auto-pause (accessibility): the speed before it, given back when the next
	// life starts (Reborn -> Living) so a new life never begins paused by an
	// event of the last one. Cleared if the player picks a speed themselves.
	bool bAutoPaused = false;
	EIHSpeed SpeedBeforeAutoPause = EIHSpeed::Normal;

	// The wheel's full topic list (ink, then pencil) and the page shown.
	TArray<FIhWheelTopicVM> AllWheelTopics;
	int32 WheelTopicPage = 0;
	FIHFocus WheelTopicFocus;

	bool bNotebookVisible = false;
	bool bPeopleVisible = false;
	bool bNotebookDirty = true;
	bool bNewSigns = false;
	bool bPeopleDirty = true;
	bool bHudActive = false;
	bool bLayoutUnavailable = false; // no WBP_PrimaryLayout asset (checked once per run)

	// This run's past selves who died by suicide (only the player's character
	// can), so their death texts never show the method.
	TArray<FIhSuicideSelf> SuicidePastSelves;
	TArray<FString> AchievementsAtLifeStart;
	FIhHudVM LastHud;
	FIhDeathVM LastDeath;
	FIhTimeSkipVM LastTimeSkip;
	FIhRebirthVM LastRebirth;
	FDelegateHandle AccessibilityHandle;
	// A full-screen menu (title, new run, settings, achievements) is the Menu
	// layer's active screen: the HUD layers are hidden and gameplay cards wait.
	// Polled (CommonUI removes a closed screen only after its transition).
	bool TickMenuCover(float DeltaSeconds);
	void SetMenuCover(bool bCover);
	FTSTicker::FDelegateHandle MenuCoverTicker;
	bool bMenuCover = false;
	// The time-skip screen is showing Cinematics' sequence: covered like a menu (UI-10).
	bool bCinematicCover = false;
	// A Cinematics scene (death, birth, milestone) is playing (UI-20).
	bool bSceneCover = false;
	// ih.ui.moments hold (shot runs): gameplay cards wait in the queue, HUD toasts stay hidden.
	bool bMomentsHeld = false;
	// ih.ui.hud hide (proof runs). HudShownVisibility = the Game layer's own visibility to restore.
	void ApplyHudHidden();
	bool bHudHidden = false;
	ESlateVisibility HudShownVisibility = ESlateVisibility::Visible;
	ESlateVisibility CoveredLayerVisibility[3] = { ESlateVisibility::Visible, ESlateVisibility::Visible, ESlateVisibility::Visible };
	// OpenScreen covers at once; the poll may not uncover before this (CommonUI's transition).
	double MenuCoverHoldUntil = 0.0;
	static constexpr double MenuCoverHoldSeconds = 1.0;
	FDelegateHandle SimReadyHandle;
	FDelegateHandle FactNativeHandle;

	// IH_UI_USE_RAW_SIM state (the time-skip snapshot etc.). Defined in the cpp;
	// a raw pointer keeps Libs/UI types out of this header.
	FIhUIRawState* Raw = nullptr;
};
