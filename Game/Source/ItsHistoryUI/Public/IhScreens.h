// Every screen, code-first. Each class builds its designed layout in C++
// (IhScreenLayouts.cpp) when its widget tree is empty, so the native class
// works with no Widget Blueprint at all, and an empty WBP_* (created by
// Game/Scripts/ith_ui_widgets.py) shows the same thing. A WBP_* with its own
// designer tree wins: it may provide any of the bound names below (all
// BindWidgetOptional) and hook the BlueprintImplementableEvents for motion.
// Screen designs: https://claude.ai/artifact/HJf9aPYMFVU5Ld8UQ8cbUK (see
// Docs/Studios/UI.md).
#pragma once

#include "CoreMinimal.h"
#include "IHTypes.h"
#include "IhActivatableScreen.h"
#include "IhUITypes.h"

#include "IhScreens.generated.h"

class UBorder;
class UCanvasPanelSlot;
class UCheckBox;
class UCommonButtonBase;
class UIhButton;
class UIhRadialMenu;
class UPanelWidget;
class USlider;
class UTextBlock;
class UIHCinematicsSubsystem;
struct FIHSkipFrame;
class UVerticalBox;
class UWidget;

// Pooled rows of the code-built lists (not UHT types; the widgets belong to
// the screen's WidgetTree).
struct FIhNeedRow
{
	TWeakObjectPtr<UTextBlock> Label;
	TWeakObjectPtr<UTextBlock> State;
	FIhBar Bar;
};

struct FIhPersonRow
{
	TWeakObjectPtr<UWidget> Root;
	TWeakObjectPtr<UBorder> Disc;
	TWeakObjectPtr<UTextBlock> Initial;
	TWeakObjectPtr<UTextBlock> Name;
	TWeakObjectPtr<UTextBlock> Detail;
	TWeakObjectPtr<UTextBlock> Echo;
	FIhBar Closeness;
};

struct FIhNoteRow
{
	TWeakObjectPtr<UWidget> Root;
	TWeakObjectPtr<UTextBlock> Stamp;
	TWeakObjectPtr<UTextBlock> Text;
	TWeakObjectPtr<UTextBlock> Hint;
};

// A Notebook find (UI-26): an amber bar when it touches a past self, the kind
// heading and where/when, the record's words as written, wear and echo lines.
struct FIhFindRow
{
	TWeakObjectPtr<UWidget> Root;
	TWeakObjectPtr<UBorder> EchoBar;
	TWeakObjectPtr<UTextBlock> Heading;
	TWeakObjectPtr<UTextBlock> Title;
	TWeakObjectPtr<UTextBlock> Body;
	TWeakObjectPtr<UTextBlock> Hint;
	TWeakObjectPtr<UTextBlock> EchoLine;
};

// A Settings on/off row (Field indexes the screen's table of FIhAccessibility flags).
struct FIhToggleRow
{
	TWeakObjectPtr<UIhButton> Button;
	int32 Field = 0;
	FText Label;
};

struct FIhCardRow
{
	TWeakObjectPtr<UBorder> Root;
	TWeakObjectPtr<UTextBlock> Title;
	TWeakObjectPtr<UTextBlock> Body;
	TWeakObjectPtr<UTextBlock> Tag;
};

// --- Title ------------------------------------------------------------------------

UCLASS()
class ITSHISTORYUI_API UIhTitleScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

public:
	UIhTitleScreen(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void BuildCodeLayout(FIhLayoutBuilder& Build) override;

	// Each request fires its event; when a Blueprint doesn't implement it the
	// screen does the obvious thing itself (open New run, close, open
	// Settings / Achievements, quit).
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnNewRunRequested();
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnContinueRequested();
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnSettingsRequested();
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnAchievementsRequested();
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnQuitRequested();

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> NewRunButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> ContinueButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> SettingsButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> AchievementsButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> QuitButton;
	// Filled with UIHSettings::CreatorCredit ("A game by Apoth/TP").
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CreatorText;
	// "Life 2 · Ines Varga, 24" under Continue (hidden with no run).
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ContinueInfoText;

private:
	bool Implemented(FName Event) const;
	void HandleNewRun();
	void HandleContinue();
	void HandleSettings();
	void HandleAchievements();
	void HandleQuit();
};

// --- New run (life length) -----------------------------------------------------------

UCLASS()
class ITSHISTORYUI_API UIhNewRunScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

public:
	UIhNewRunScreen(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category = "It's History") void SelectLifeLength(EIHLifePreset Preset);
	UFUNCTION(BlueprintPure, Category = "It's History") EIHLifePreset GetSelectedLifeLength() const { return Selected; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void BuildCodeLayout(FIhLayoutBuilder& Build) override;

	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnLifeLengthSelected(EIHLifePreset Preset);
	// Called after UIhUISubsystem::StartNewRun (UIHSimSubsystem::StartNewRun) has begun the run.
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnBeginRun(EIHLifePreset Preset);

	// The sim's pace presets (SimConfig::pacing): Brisk, Standard, Unhurried.
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> BriskButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> StandardButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> UnhurriedButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> BeginButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> LifeLengthText;
	// Shown after the first Begin press while a life is under way (UI-11):
	// "A new run starts a new town. The run you are in (life 3, Mara) ends ..."
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> WarningText;

private:
	void HandleBegin();
	bool IsRunUnderway() const;
	void RefreshConfirm();
	EIHLifePreset Selected = EIHLifePreset::Standard;
	// Begin was pressed once while a life is under way; the next press starts.
	bool bBeginArmed = false;
};

// --- HUD -------------------------------------------------------------------------------

UCLASS()
class ITSHISTORYUI_API UIhHudScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

public:
	UIhHudScreen(const FObjectInitializer& ObjectInitializer);

	// Time controls: forwarded to UIHSimSubsystem::SetSpeed / TogglePause.
	UFUNCTION(BlueprintCallable, Category = "It's History") void SetSpeed(EIHSpeed Speed);
	UFUNCTION(BlueprintCallable, Category = "It's History") void TogglePause();

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void BuildCodeLayout(FIhLayoutBuilder& Build) override;

	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnHudUpdated(const FIhHudVM& Hud);
	// A ticker line: significant town news or something about the player (text already filtered).
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void PlayNewsTicker(const FIHFactView& Fact, bool bReduceMotion);
	// A verb finished (the character walked there and did it): toast or story card.
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void PlayVerbResult(const FIHVerbOption& Verb, const FIHVerbResult& Result, bool bReduceMotion);
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void PlayOmenToast(const FIhOmenToastVM& Omen, bool bReduceMotion);
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void PlayAchievementToast(const FIhAchievementVM& Achievement, bool bReduceMotion);
	// The amber echo pulse: a nearby person carries a trace of a past life.
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnEchoNearbyChanged(bool bEchoNearby, bool bReduceMotion);

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> NameText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> AgeText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> DateText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> TimeText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> TownText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> SpeedText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UWidget> EchoIndicator;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ActionsText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> PauseButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> NormalSpeedButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> FastSpeedButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> FasterSpeedButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> UltraSpeedButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> NotebookButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> LifeOverviewButton;
	// "Your day" (UI-09): plan, Autopilot, habits.
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> DayButton;
	// Gameplay layer (UI-07): what the character is doing, and the pacing
	// buttons (shown only while Gameplay offers them).
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ActivityText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> SkipAheadButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> LiveOutButton;

	// How often the clock text refreshes (the visual day moves every frame).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "It's History") float ClockRefreshSeconds = 0.25f;
	// How often the nearby list is re-read from the world (who is around you).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "It's History") float NearbyRefreshSeconds = 0.5f;
	// Code layout: how long toasts stay (the design: omens 6 s).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "It's History") float OmenToastSeconds = 6.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "It's History") float ToastSeconds = 4.5f;

private:
	UFUNCTION() void HandleHudChanged(const FIhHudVM& Hud);
	UFUNCTION() void HandleOmen(const FIhOmenToastVM& Omen);
	UFUNCTION() void HandleAchievement(const FIhAchievementVM& Achievement);
	UFUNCTION() void HandleNews(const FIHFactView& Fact);
	UFUNCTION() void HandleVerbResult(const FIHVerbOption& Verb, const FIHVerbResult& Result);
	void ApplyNeeds(const FIhHudVM& Hud);
	void ApplyNearby(const FIhHudVM& Hud);
	void ApplySpeed(const FIhHudVM& Hud);
	void ApplyGameplay(const FIhHudVM& Hud);
	void RefreshPrompt();
	void ShowToast(UWidget* Root, float& Timer, float Seconds);
	void TickToast(UWidget* Root, float& Timer, float DeltaTime);
	bool AreMomentsHeld() const; // ih.ui.moments hold (shot runs)
	bool bLastEchoNearby = false;
	bool bClaimedHud = false;
	float ClockTimer = 0.f;
	float NearbyTimer = 0.f;

	// Townsfolk speech bubbles (UI-15): a small pool behind the HUD panels,
	// moved over each speaker's head every frame.
	struct FIhSpeechBubble
	{
		TWeakObjectPtr<UBorder> Box;
		TWeakObjectPtr<UTextBlock> Text;
		TWeakObjectPtr<UCanvasPanelSlot> CanvasSlot;
		int32 PersonId = INDEX_NONE;
		bool bToPlayer = false;
	};
	TArray<FIhSpeechBubble> SpeechBubbles;
	float SpeechTimer = 0.f;
	void TickSpeechBubbles(float DeltaTime);

	// Code layout (null with a designer tree).
	TArray<FIhNeedRow> NeedRows;
	TArray<FIhPersonRow> NearbyRows;
	TWeakObjectPtr<UTextBlock> NeedsMoodText;
	TWeakObjectPtr<UTextBlock> NearbyCountText;
	TWeakObjectPtr<UTextBlock> NearbyEmptyText;
	TWeakObjectPtr<UTextBlock> EchoNoteText;
	TWeakObjectPtr<UWidget> OmenToast;
	TWeakObjectPtr<UTextBlock> OmenTitleText;
	TWeakObjectPtr<UTextBlock> OmenBodyText;
	TWeakObjectPtr<UTextBlock> OmenHintText;
	TWeakObjectPtr<UWidget> AchievementToast;
	TWeakObjectPtr<UTextBlock> AchievementNameText;
	TWeakObjectPtr<UTextBlock> AchievementBodyText;
	TWeakObjectPtr<UWidget> NewsToast;
	TWeakObjectPtr<UTextBlock> NewsLabelText;
	TWeakObjectPtr<UTextBlock> NewsBodyText;
	TWeakObjectPtr<UWidget> PromptRoot;
	TWeakObjectPtr<UTextBlock> PromptKeyText;
	TWeakObjectPtr<UTextBlock> PromptVerbText;
	TWeakObjectPtr<UTextBlock> PromptTargetText;
	float OmenTimer = 0.f;
	float AchievementTimer = 0.f;
	float NewsTimer = 0.f;
};

// --- Interaction wheel ----------------------------------------------------------------------

// Opens when the player focuses a person, building or record (UIHSimSubsystem
// OnFocusChanged). Wedges are UIHSimSubsystem::GetVerbsFor(GetFocus()); a
// chosen wedge goes to AIHPlayerController::ChooseVerb, which walks there,
// performs it and clears the focus (which closes the wheel).
UCLASS()
class ITSHISTORYUI_API UIhWheelScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

public:
	UIhWheelScreen(const FObjectInitializer& ObjectInitializer);

	// From the topic picker: say this. Gated (pencil) topics are refused.
	UFUNCTION(BlueprintCallable, Category = "It's History") bool ChooseTopic(int32 FactId);
	// Back to the verbs from the topic list, or close the wheel.
	UFUNCTION(BlueprintCallable, Category = "It's History") void Cancel();
	UFUNCTION(BlueprintCallable, Category = "It's History") bool ConfirmHovered();
	UFUNCTION(BlueprintCallable, Category = "It's History") void SetStick(FVector2D Stick);
	UFUNCTION(BlueprintPure, Category = "It's History") bool IsShowingTopics() const { return bShowingTopics; }
	// The topic list is paged (8 ink + 2 pencil a page); a "More..." wedge turns it too.
	UFUNCTION(BlueprintCallable, Category = "It's History") void NextTopicPage();
	UFUNCTION(BlueprintCallable, Category = "It's History") void PreviousTopicPage();

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual bool NativeOnHandleBackAction() override;
	virtual void BuildCodeLayout(FIhLayoutBuilder& Build) override;

	// "Talk about..." opens the topic list (ink first, gated pencil entries shown dim).
	// The radial menu switches to topics too; a Blueprint may show its own list instead.
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnTopicPickerRequested(const TArray<FIhWheelTopicVM>& Topics);
	// The verb was handed to the player controller (the result comes to the HUD later).
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnVerbChosen(const FIHVerbOption& Verb);
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnWedgeHoveredInfo(const FIhWheelVerbVM& Verb);
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnTopicHoveredInfo(const FIhWheelTopicVM& Topic);

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UIhRadialMenu> RadialMenu;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> TargetNameText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> RelationText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ReasonText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ActionsText;
	// Player-only echo note, drawn in EchoAmber.
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> EchoText;
	// "TALK ABOUT · PAGE 1 / 2" over the wheel while the topic list shows.
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ModeText;

private:
	UFUNCTION() void HandleWedgeChosen(int32 WedgeIndex, FName WedgeId);
	UFUNCTION() void HandleWedgeHovered(int32 WedgeIndex, FName WedgeId);
	UFUNCTION() void HandleWheelChanged();
	void Refresh();
	bool bShowingTopics = false;
};

// --- People (life overview) ----------------------------------------------------------------

UCLASS()
class ITSHISTORYUI_API UIhPeopleScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

public:
	UIhPeopleScreen(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual void BuildCodeLayout(FIhLayoutBuilder& Build) override;

	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnPeopleUpdated(const TArray<FIhPersonVM>& People);

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CountText;
	// Code layout: rows are added here (pooled).
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UVerticalBox> PeopleList;

private:
	UFUNCTION() void HandlePeopleChanged();
	TArray<FIhPersonRow> Rows;
	TWeakObjectPtr<UTextBlock> EmptyText;
};

// --- Notebook -------------------------------------------------------------------------------

UENUM(BlueprintType)
enum class EIhNotebookTab : uint8 { Ink, Pencil, Omens, Finds };

UCLASS()
class ITSHISTORYUI_API UIhNotebookScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

public:
	UIhNotebookScreen(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category = "It's History") void SelectTab(EIhNotebookTab Tab);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual void BuildCodeLayout(FIhLayoutBuilder& Build) override;

	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnNotebookUpdated(const TArray<FIhNotebookEntryVM>& Ink, const TArray<FIhNotebookEntryVM>& Pencil, const TArray<FIhOmenVM>& Omens);
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnTabSelected(EIhNotebookTab Tab);

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> InkTabButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> PencilTabButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> OmensTabButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> FindsTabButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> InkCountText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> PencilCountText;
	// "Signs met: 2 of 4. Written in the Almanac at the town hall." / "Next time, you choose."
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> BirthChoiceText;
	// Code layout: the Topics page (ink and pencil columns) and the Omens page.
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UWidget> TopicsPage;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UWidget> OmensPage;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UVerticalBox> InkList;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UVerticalBox> PencilList;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UVerticalBox> OmenList;
	// Finds (UI-26): records this life has read, then "Houses that felt like home".
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UWidget> FindsPage;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UVerticalBox> FindsList;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> FindsEmptyText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> FindsHomesHeaderText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UVerticalBox> FoundHomesList;
	// For a designer tree: the Finds page's view.
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnFindsUpdated(const FIhFindsVM& Finds);

private:
	UFUNCTION() void HandleNotebookChanged();
	void FillNotes(UVerticalBox* List, TArray<FIhNoteRow>& Pool, const TArray<FIhNotebookEntryVM>& Entries, bool bInk);
	TArray<FIhNoteRow> InkRows;
	TArray<FIhNoteRow> PencilRows;
	TArray<FIhNoteRow> OmenRows;
	TArray<FIhFindRow> FindRows;
	TArray<FIhNoteRow> HomeRows;
	void FillFinds();
	EIhNotebookTab CurrentTab = EIhNotebookTab::Ink;
	void HandleInkTab() { SelectTab(EIhNotebookTab::Ink); }
	void HandlePencilTab() { SelectTab(EIhNotebookTab::Pencil); }
	void HandleOmensTab() { SelectTab(EIhNotebookTab::Omens); }
	void HandleFindsTab() { SelectTab(EIhNotebookTab::Finds); }
};

// --- Death ----------------------------------------------------------------------------------

UCLASS()
class ITSHISTORYUI_API UIhDeathScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

public:
	UIhDeathScreen(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category = "It's History") void ShowDeath(const FIhDeathVM& Death);

protected:
	virtual void NativeOnInitialized() override;
	virtual void BuildCodeLayout(FIhLayoutBuilder& Build) override;

	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnDeathShown(const FIhDeathVM& Death, bool bReduceMotion);
	// Continue: closes the card (the Dying beat ends by itself), or starts a
	// new run when the run is over. This event fires first.
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnContinueRequested(bool bRunEnded);

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> ContinueButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> NameText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> YearsText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CauseText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> EpitaphText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> LedgerText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> RunEndText;
	// Shown only after a suicide: FIhDeathVM::CareNote, plainly, no animation.
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CareText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> RunEndTitleText;

private:
	void HandleContinue();
	FIhDeathVM Shown;
};

// --- Time-skip -----------------------------------------------------------------------------

UCLASS()
class ITSHISTORYUI_API UIhTimeSkipScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

public:
	UIhTimeSkipScreen(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category = "It's History") void ShowTimeSkip(const FIhTimeSkipVM& TimeSkip);
	// The omens unlocked a birth choice (UIHSimSubsystem::OnBirthChoiceRequested):
	// the sim waits until UIhUISubsystem::ChooseBirth (or fate, -1).
	UFUNCTION(BlueprintCallable, Category = "It's History") void ShowBirthChoices(const TArray<FIHBirthChoiceView>& Choices);
	UFUNCTION(BlueprintCallable, Category = "It's History") void ChooseBirth(int32 Index);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void BuildCodeLayout(FIhLayoutBuilder& Build) override;
	// While a birth choice is open, back leaves it to fate instead of closing.
	virtual bool NativeOnHandleBackAction() override;

	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnBirthChoicesShown(const TArray<FIHBirthChoiceView>& Choices, bool bReduceMotion);

	// Beats: title card, then the slow pan (building changes), then people.
	// May fire twice: when the skip is resolved, and richer at its end (IH_UI_USE_RAW_SIM).
	// UIHSimSubsystem::GetPhaseAlpha() paces the sequence (TimeSkipSeconds).
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnTimeSkipShown(const FIhTimeSkipVM& TimeSkip, bool bReduceMotion);
	// Continue closes the card; the beat itself advances on the sim's clock.
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnContinueRequested();

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> ContinueButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> GapTitleText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> YearsText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> PopulationText;
	// "What happened": headlines, buildings, people you knew (one text, lines).
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ChangesText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UWidget> BirthChoicePanel;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UPanelWidget> BirthChoiceList;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> FateButton;

	// --- Over the time-skip cinematic (UI-10) ------------------------------------------
	// While UIHCinematicsSubsystem plays, the card and its veil step aside and only
	// this overlay is drawn over the picture (Libs/UI SkipOverlay decides the words).
	// The card comes back for the birth choice, and when no cinematic plays.
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UWidget> CardPanel;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UWidget> CardVeil;
	// "What happened" (ChangesText's box): hidden while a cinematic is still to roll.
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UWidget> ChangesPanel;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UWidget> CinePanel;
	// The counter's plate and the title's plate (hidden with their text).
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UWidget> CineCounterPlate;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UWidget> CineTitlePlate;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CineCounterText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CinePopulationText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UWidget> CineHeadlineCard;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CineHeadlineYearText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CineHeadlineText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CineTitleText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> SkipButton;
	// Fires when the overlay switches on or off (a designer layout can animate it).
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnCinematicOverlay(bool bShown);

public:
	// The player asked to skip ahead: Cinematics jumps to the descent (or the epilogue).
	UFUNCTION(BlueprintCallable, Category = "It's History") void SkipCinematic();

protected:
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;

private:
	void HandleContinue();
	void HideBirthChoices();
	UIHCinematicsSubsystem* GetCinematics() const;
	void SetCinematicMode(bool bOn);
	void ApplyCinematicFrame(const FIHSkipFrame& Frame);
	FIhBar Progress;
	TArray<TWeakObjectPtr<UIhButton>> ChoiceButtons;
	bool bChoiceOpen = false;
	FIhTimeSkipVM ShownSkip;
	bool bCinematicMode = false;
	bool bSawCinematic = false; // this skip had a cinematic: never fall back to the card after it ends
	bool bCanSkip = false;
};

// --- Rebirth --------------------------------------------------------------------------------

UCLASS()
class ITSHISTORYUI_API UIhRebirthScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

public:
	UIhRebirthScreen(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category = "It's History") void ShowRebirth(const FIhRebirthVM& Rebirth);
	// Reports which mother was picked (Blueprint hook only). The choice itself
	// is offered on the time-skip card (UIhTimeSkipScreen::ShowBirthChoices).
	UFUNCTION(BlueprintCallable, Category = "It's History") void ChooseCandidate(int32 MotherId) { OnCandidateChosen(MotherId); }

protected:
	virtual void NativeOnInitialized() override;
	virtual void BuildCodeLayout(FIhLayoutBuilder& Build) override;

	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnRebirthShown(const FIhRebirthVM& Rebirth, bool bReduceMotion);
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnCandidateChosen(int32 MotherId);
	// Continue closes the card; control returns when the Reborn beat ends.
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnContinueRequested();

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> ContinueButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> GapTitleText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> NameText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> BirthText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ParentsText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> HouseText;
	// "Life 3" and the causal-loop line, when there is one.
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> LifeText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CausalText;

private:
	void HandleContinue();
};

// --- Achievements -----------------------------------------------------------------------------

UCLASS()
class ITSHISTORYUI_API UIhAchievementsScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

public:
	UIhAchievementsScreen(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnActivated() override;
	virtual void BuildCodeLayout(FIhLayoutBuilder& Build) override;

	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnAchievementsShown(const TArray<FIhAchievementVM>& Achievements, int32 Earned, int32 Total);

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CountText;
	// Code layout: cards are added here (pooled, two per row).
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UVerticalBox> AchievementList;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> CloseButton;

private:
	TArray<FIhCardRow> Cards;
};

// --- Settings ----------------------------------------------------------------------------------

UCLASS()
class ITSHISTORYUI_API UIhSettingsScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

public:
	UIhSettingsScreen(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category = "It's History") void ApplyEdits();
	UFUNCTION(BlueprintCallable, Category = "It's History") void RevertEdits();
	UFUNCTION(BlueprintPure, Category = "It's History") FIhAccessibility GetEdited() const { return Edited; }
	UFUNCTION(BlueprintCallable, Category = "It's History") void SetEdited(const FIhAccessibility& Settings);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void BuildCodeLayout(FIhLayoutBuilder& Build) override;

	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnSettingsShown(const FIhAccessibility& Settings);

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<USlider> TextScaleSlider;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<USlider> UIScaleSlider;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> PaletteButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> PaletteText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCheckBox> HighContrastCheck;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCheckBox> ReduceMotionCheck;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCheckBox> PlainNotebookFontCheck;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCheckBox> SubtitlesCheck;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCheckBox> HoldToToggleCheck;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCheckBox> NarrationCheck;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCheckBox> AutoPauseCheck;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCheckBox> FlashingOffCheck;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> ApplyButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> CloseButton;
	// UI-11: back to the shipped defaults (still needs Apply), and the line
	// that says how many edits are not applied yet.
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> ResetButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> StatusText;

	// Back with unapplied edits stays once and says so; the second Back leaves.
	virtual bool NativeOnHandleBackAction() override;

private:
	void ResetToDefaults();
	void HandleClose();
	// Any edit disarms a pending "Back again to leave".
	void MarkEdited();
	bool bDiscardArmed = false;
	// Code layout: steppers and toggles are buttons (no engine slider / check box looks).
	void StepTextScale(float Delta);
	void StepUIScale(float Delta);
	void Toggle(int32 Row);
	TArray<FIhToggleRow> ToggleRows;
	TWeakObjectPtr<UTextBlock> TextScaleValue;
	TWeakObjectPtr<UTextBlock> UIScaleValue;

	void PushToWidgets();
	void CyclePalette();
	UFUNCTION() void HandleTextScale(float Value);
	UFUNCTION() void HandleUIScale(float Value);
	UFUNCTION() void HandleHighContrast(bool bChecked);
	UFUNCTION() void HandleReduceMotion(bool bChecked);
	UFUNCTION() void HandlePlainNotebookFont(bool bChecked);
	UFUNCTION() void HandleSubtitles(bool bChecked);
	UFUNCTION() void HandleHoldToToggle(bool bChecked);
	UFUNCTION() void HandleNarration(bool bChecked);
	UFUNCTION() void HandleAutoPause(bool bChecked);
	UFUNCTION() void HandleFlashingOff(bool bChecked);
	FIhAccessibility Edited;
};
