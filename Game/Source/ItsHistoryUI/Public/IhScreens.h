// Thin C++ bases for every screen. Each WBP_* derives from one of these and
// must contain the BindWidget names below (BindWidgetOptional may be left out).
// Layout, styling and animation live in the Widget Blueprints; the
// BlueprintImplementableEvents are where they hook in. Screen designs:
// https://claude.ai/artifact/HJf9aPYMFVU5Ld8UQ8cbUK (see Docs/Studios/UI.md).
#pragma once

#include "CoreMinimal.h"
#include "IHTypes.h"
#include "IhActivatableScreen.h"
#include "IhUITypes.h"

#include "IhScreens.generated.h"

class UCheckBox;
class UCommonButtonBase;
class UIhRadialMenu;
class USlider;
class UTextBlock;
class UWidget;

// --- Title ------------------------------------------------------------------------

UCLASS(Abstract)
class ITSHISTORYUI_API UIhTitleScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;

	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnNewRunRequested();
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnContinueRequested();
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnSettingsRequested();
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnAchievementsRequested();
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnQuitRequested();

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidget)) TObjectPtr<UCommonButtonBase> NewRunButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> ContinueButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> SettingsButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> AchievementsButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> QuitButton;
	// Filled with UIHSettings::CreatorCredit ("A game by Apoth/TP").
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CreatorText;

private:
	void HandleNewRun() { OnNewRunRequested(); }
	void HandleContinue() { OnContinueRequested(); }
	void HandleSettings() { OnSettingsRequested(); }
	void HandleAchievements() { OnAchievementsRequested(); }
	void HandleQuit() { OnQuitRequested(); }
};

// --- New run (life length) -----------------------------------------------------------

UCLASS(Abstract)
class ITSHISTORYUI_API UIhNewRunScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "It's History") void SelectLifeLength(EIHLifePreset Preset);
	UFUNCTION(BlueprintPure, Category = "It's History") EIHLifePreset GetSelectedLifeLength() const { return Selected; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;

	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnLifeLengthSelected(EIHLifePreset Preset);
	// Called after UIhUISubsystem::StartNewRun (UIHSimSubsystem::StartNewRun) has begun the run.
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnBeginRun(EIHLifePreset Preset);

	// The sim's pace presets (SimConfig::pacing): Brisk, Standard, Unhurried.
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidget)) TObjectPtr<UCommonButtonBase> BriskButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidget)) TObjectPtr<UCommonButtonBase> StandardButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidget)) TObjectPtr<UCommonButtonBase> UnhurriedButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidget)) TObjectPtr<UCommonButtonBase> BeginButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> LifeLengthText;

private:
	void HandleBegin();
	EIHLifePreset Selected = EIHLifePreset::Standard;
};

// --- HUD -------------------------------------------------------------------------------

UCLASS(Abstract)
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
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> NotebookButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> LifeOverviewButton;

	// How often the clock text refreshes (the visual day moves every frame).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "It's History") float ClockRefreshSeconds = 0.25f;

private:
	UFUNCTION() void HandleHudChanged(const FIhHudVM& Hud);
	UFUNCTION() void HandleOmen(const FIhOmenToastVM& Omen);
	UFUNCTION() void HandleAchievement(const FIhAchievementVM& Achievement);
	UFUNCTION() void HandleNews(const FIHFactView& Fact);
	UFUNCTION() void HandleVerbResult(const FIHVerbOption& Verb, const FIHVerbResult& Result);
	bool bLastEchoNearby = false;
	float ClockTimer = 0.f;
};

// --- Interaction wheel ----------------------------------------------------------------------

// Opens when the player focuses a person, building or record (UIHSimSubsystem
// OnFocusChanged). Wedges are UIHSimSubsystem::GetVerbsFor(GetFocus()); a
// chosen wedge goes to AIHPlayerController::ChooseVerb, which walks there,
// performs it and clears the focus (which closes the wheel).
UCLASS(Abstract)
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

	// "Talk about..." opens the topic list (ink first, gated pencil entries shown dim).
	// The radial menu switches to topics too; a Blueprint may show its own list instead.
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnTopicPickerRequested(const TArray<FIhWheelTopicVM>& Topics);
	// The verb was handed to the player controller (the result comes to the HUD later).
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnVerbChosen(const FIHVerbOption& Verb);
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnWedgeHoveredInfo(const FIhWheelVerbVM& Verb);
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnTopicHoveredInfo(const FIhWheelTopicVM& Topic);

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidget)) TObjectPtr<UIhRadialMenu> RadialMenu;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> TargetNameText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> RelationText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ReasonText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ActionsText;
	// Player-only echo note, drawn in EchoAmber.
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> EchoText;

private:
	UFUNCTION() void HandleWedgeChosen(int32 WedgeIndex, FName WedgeId);
	UFUNCTION() void HandleWedgeHovered(int32 WedgeIndex, FName WedgeId);
	UFUNCTION() void HandleWheelChanged();
	void Refresh();
	bool bShowingTopics = false;
};

// --- People (life overview) ----------------------------------------------------------------

UCLASS(Abstract)
class ITSHISTORYUI_API UIhPeopleScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

public:
	UIhPeopleScreen(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;

	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnPeopleUpdated(const TArray<FIhPersonVM>& People);

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CountText;
};

// --- Notebook -------------------------------------------------------------------------------

UENUM(BlueprintType)
enum class EIhNotebookTab : uint8 { Ink, Pencil, Omens };

UCLASS(Abstract)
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

	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnNotebookUpdated(const TArray<FIhNotebookEntryVM>& Ink, const TArray<FIhNotebookEntryVM>& Pencil, const TArray<FIhOmenVM>& Omens);
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnTabSelected(EIhNotebookTab Tab);

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> InkTabButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> PencilTabButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> OmensTabButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> InkCountText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> PencilCountText;
	// "Signs met: 2 of 4. Written in the Almanac at the town hall." / "Next time, you choose."
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> BirthChoiceText;

private:
	UFUNCTION() void HandleNotebookChanged();
	void HandleInkTab() { SelectTab(EIhNotebookTab::Ink); }
	void HandlePencilTab() { SelectTab(EIhNotebookTab::Pencil); }
	void HandleOmensTab() { SelectTab(EIhNotebookTab::Omens); }
};

// --- Death ----------------------------------------------------------------------------------

UCLASS(Abstract)
class ITSHISTORYUI_API UIhDeathScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

public:
	UIhDeathScreen(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category = "It's History") void ShowDeath(const FIhDeathVM& Death);

protected:
	virtual void NativeOnInitialized() override;

	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnDeathShown(const FIhDeathVM& Death, bool bReduceMotion);
	// Continue: closes the card (the Dying beat ends by itself), or starts a
	// new run when the run is over. This event fires first.
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnContinueRequested(bool bRunEnded);

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidget)) TObjectPtr<UCommonButtonBase> ContinueButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> NameText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> YearsText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CauseText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> EpitaphText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> LedgerText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> RunEndText;
	// Shown only after a suicide: FIhDeathVM::CareNote, plainly, no animation.
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CareText;

private:
	void HandleContinue();
	FIhDeathVM Shown;
};

// --- Time-skip -----------------------------------------------------------------------------

UCLASS(Abstract)
class ITSHISTORYUI_API UIhTimeSkipScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

public:
	UIhTimeSkipScreen(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category = "It's History") void ShowTimeSkip(const FIhTimeSkipVM& TimeSkip);

protected:
	virtual void NativeOnInitialized() override;

	// Beats: title card, then the slow pan (building changes), then people.
	// May fire twice: when the skip is resolved, and richer at its end (IH_UI_USE_RAW_SIM).
	// UIHSimSubsystem::GetPhaseAlpha() paces the sequence (TimeSkipSeconds).
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnTimeSkipShown(const FIhTimeSkipVM& TimeSkip, bool bReduceMotion);
	// Continue closes the card; the beat itself advances on the sim's clock.
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnContinueRequested();

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidget)) TObjectPtr<UCommonButtonBase> ContinueButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> GapTitleText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> YearsText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> PopulationText;

private:
	void HandleContinue();
};

// --- Rebirth --------------------------------------------------------------------------------

UCLASS(Abstract)
class ITSHISTORYUI_API UIhRebirthScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

public:
	UIhRebirthScreen(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category = "It's History") void ShowRebirth(const FIhRebirthVM& Rebirth);
	// Birth choice (Rebirth.bHasChoice: the omens unlocked one): reports which
	// mother was picked. The sim asks through PlayerAgent::chooseBirth; Slice's
	// agent does not forward that to the UI yet (see Docs/Studios/UI.md).
	UFUNCTION(BlueprintCallable, Category = "It's History") void ChooseCandidate(int32 MotherId) { OnCandidateChosen(MotherId); }

protected:
	virtual void NativeOnInitialized() override;

	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnRebirthShown(const FIhRebirthVM& Rebirth, bool bReduceMotion);
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnCandidateChosen(int32 MotherId);
	// Continue closes the card; control returns when the Reborn beat ends.
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnContinueRequested();

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidget)) TObjectPtr<UCommonButtonBase> ContinueButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> GapTitleText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> NameText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> BirthText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ParentsText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> HouseText;

private:
	void HandleContinue();
};

// --- Achievements -----------------------------------------------------------------------------

UCLASS(Abstract)
class ITSHISTORYUI_API UIhAchievementsScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

public:
	UIhAchievementsScreen(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnActivated() override;

	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnAchievementsShown(const TArray<FIhAchievementVM>& Achievements, int32 Earned, int32 Total);

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CountText;
};

// --- Settings ----------------------------------------------------------------------------------

UCLASS(Abstract)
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

private:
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
