#include "IhScreens.h"

#include "CommonButtonBase.h"
#include "Components/CheckBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/Widget.h"
#include "IHSettings.h"
#include "IHSimSubsystem.h"
#include "IhAccessibilitySettings.h"
#include "IhRadialMenu.h"
#include "IhUIConverters.h"
#include "IhUISubsystem.h"
#include "IhViewModels.h"

#define LOCTEXT_NAMESPACE "ItsHistoryUI"

namespace IhScreensImpl
{
	// The wheel's "More..." wedge in the topic list (turns the page).
	static const FName NextTopicPageWedge(TEXT("IhNextTopicPage"));

	static void SetTextIf(UTextBlock* Block, const FText& Text)
	{
		if (Block)
		{
			Block->SetText(Text);
		}
	}

	static FText YearText(int32 Year)
	{
		return FText::AsNumber(Year, &FNumberFormattingOptions::DefaultNoGrouping());
	}

	static FText SpeedLabel(EIHSpeed Speed)
	{
		switch (Speed)
		{
		case EIHSpeed::Paused: return LOCTEXT("SpeedPaused", "Paused");
		case EIHSpeed::Normal: return LOCTEXT("SpeedNormal", "Normal");
		case EIHSpeed::Fast: return LOCTEXT("SpeedFast", "Fast");
		case EIHSpeed::Faster: return LOCTEXT("SpeedFaster", "Faster");
		case EIHSpeed::Ultra: return LOCTEXT("SpeedUltra", "Ultra");
		}
		return FText::GetEmpty();
	}

	static FText PaletteLabel(EIhColorSafePalette Palette)
	{
		switch (Palette)
		{
		case EIhColorSafePalette::Off: return LOCTEXT("PaletteOff", "Off");
		case EIhColorSafePalette::Deuteranopia: return LOCTEXT("PaletteDeut", "Deuteranopia");
		case EIhColorSafePalette::Protanopia: return LOCTEXT("PaletteProt", "Protanopia");
		case EIhColorSafePalette::Tritanopia: return LOCTEXT("PaletteTrit", "Tritanopia");
		}
		return FText::GetEmpty();
	}

	// The sim's pace presets (SimConfig::pacing: Brisk 12 h, Standard 18 h,
	// Unhurried 24 h for an 80-year life). Name and hours come from the config.
	static FText LifeLengthLabel(const UIhUISubsystem* UI, EIHLifePreset Preset)
	{
		const TArray<FIhLifePresetVM> Presets = UI ? UI->GetLifePresets() : TArray<FIhLifePresetVM>();
		for (const FIhLifePresetVM& P : Presets)
		{
			if (P.Preset == Preset)
			{
				return FText::Format(LOCTEXT("LifeLength", "{0}: {1}."), P.Name, P.HoursText);
			}
		}
		return FText::GetEmpty();
	}
}

// --- Title ----------------------------------------------------------------------------------

void UIhTitleScreen::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	NewRunButton->OnClicked().AddUObject(this, &UIhTitleScreen::HandleNewRun);
	if (ContinueButton) { ContinueButton->OnClicked().AddUObject(this, &UIhTitleScreen::HandleContinue); }
	if (SettingsButton) { SettingsButton->OnClicked().AddUObject(this, &UIhTitleScreen::HandleSettings); }
	if (AchievementsButton) { AchievementsButton->OnClicked().AddUObject(this, &UIhTitleScreen::HandleAchievements); }
	if (QuitButton) { QuitButton->OnClicked().AddUObject(this, &UIhTitleScreen::HandleQuit); }
	// Creator credit: exactly "Apoth/TP" (UIHSettings::CreatorCredit = "A game by Apoth/TP").
	IhScreensImpl::SetTextIf(CreatorText, FText::FromString(UIHSettings::Get()->CreatorCredit));
}

// --- New run ---------------------------------------------------------------------------------

void UIhNewRunScreen::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BriskButton->OnClicked().AddWeakLambda(this, [this]() { SelectLifeLength(EIHLifePreset::Brisk); });
	StandardButton->OnClicked().AddWeakLambda(this, [this]() { SelectLifeLength(EIHLifePreset::Standard); });
	UnhurriedButton->OnClicked().AddWeakLambda(this, [this]() { SelectLifeLength(EIHLifePreset::Unhurried); });
	BeginButton->OnClicked().AddUObject(this, &UIhNewRunScreen::HandleBegin);
}

void UIhNewRunScreen::NativeOnActivated()
{
	Super::NativeOnActivated();
	SelectLifeLength(UIHSettings::Get()->LifePreset);
}

void UIhNewRunScreen::SelectLifeLength(EIHLifePreset Preset)
{
	Selected = Preset;
	IhScreensImpl::SetTextIf(LifeLengthText, IhScreensImpl::LifeLengthLabel(GetUISubsystem(), Preset));
	OnLifeLengthSelected(Preset);
}

void UIhNewRunScreen::HandleBegin()
{
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		UI->StartNewRun(Selected, 0);
	}
	OnBeginRun(Selected);
	DeactivateWidget();
}

// --- HUD -------------------------------------------------------------------------------------

UIhHudScreen::UIhHudScreen(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InputMode = EIhScreenInputMode::Game;
	bPausesGame = false;
}

void UIhHudScreen::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (PauseButton) { PauseButton->OnClicked().AddUObject(this, &UIhHudScreen::TogglePause); }
	if (NormalSpeedButton) { NormalSpeedButton->OnClicked().AddWeakLambda(this, [this]() { SetSpeed(EIHSpeed::Normal); }); }
	if (FastSpeedButton) { FastSpeedButton->OnClicked().AddWeakLambda(this, [this]() { SetSpeed(EIHSpeed::Fast); }); }
	if (FasterSpeedButton) { FasterSpeedButton->OnClicked().AddWeakLambda(this, [this]() { SetSpeed(EIHSpeed::Faster); }); }
	if (NotebookButton)
	{
		NotebookButton->OnClicked().AddWeakLambda(this, [this]()
		{
			if (UIhUISubsystem* UI = GetUISubsystem()) { UI->ToggleScreen(EIhScreen::Notebook); }
		});
	}
	if (LifeOverviewButton)
	{
		LifeOverviewButton->OnClicked().AddWeakLambda(this, [this]()
		{
			if (UIhUISubsystem* UI = GetUISubsystem()) { UI->ToggleScreen(EIhScreen::LifeOverview); }
		});
	}
}

void UIhHudScreen::SetSpeed(EIHSpeed Speed)
{
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		UI->SetSpeed(Speed);
	}
}

void UIhHudScreen::TogglePause()
{
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		UI->TogglePause();
	}
}

void UIhHudScreen::NativeOnActivated()
{
	Super::NativeOnActivated();
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		UI->OnHudChanged.AddUniqueDynamic(this, &UIhHudScreen::HandleHudChanged);
		UI->OnOmen.AddUniqueDynamic(this, &UIhHudScreen::HandleOmen);
		UI->OnAchievementShown.AddUniqueDynamic(this, &UIhHudScreen::HandleAchievement);
		UI->OnNews.AddUniqueDynamic(this, &UIhHudScreen::HandleNews);
		UI->OnVerbResult.AddUniqueDynamic(this, &UIhHudScreen::HandleVerbResult);
		// Our HUD is up: Slice's placeholder canvas HUD stops drawing.
		UI->SetHudActive(true);
		HandleHudChanged(UI->GetHud());
	}
}

void UIhHudScreen::NativeOnDeactivated()
{
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		UI->OnHudChanged.RemoveDynamic(this, &UIhHudScreen::HandleHudChanged);
		UI->OnOmen.RemoveDynamic(this, &UIhHudScreen::HandleOmen);
		UI->OnAchievementShown.RemoveDynamic(this, &UIhHudScreen::HandleAchievement);
		UI->OnNews.RemoveDynamic(this, &UIhHudScreen::HandleNews);
		UI->OnVerbResult.RemoveDynamic(this, &UIhHudScreen::HandleVerbResult);
		UI->SetHudActive(false);
	}
	Super::NativeOnDeactivated();
}

void UIhHudScreen::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	ClockTimer += InDeltaTime;
	if (ClockTimer >= ClockRefreshSeconds)
	{
		ClockTimer = 0.f;
		if (UIhUISubsystem* UI = GetUISubsystem())
		{
			UI->RefreshClock();
			const FIhHudVM& Hud = UI->GetHud();
			IhScreensImpl::SetTextIf(DateText, Hud.Date);
			IhScreensImpl::SetTextIf(TimeText, FText::Format(LOCTEXT("HudTimeTick", "{0} {1}"), Hud.Weekday, Hud.TimeOfDay));
		}
	}
}

void UIhHudScreen::HandleHudChanged(const FIhHudVM& Hud)
{
	using namespace IhScreensImpl;
	SetTextIf(NameText, Hud.Name);
	SetTextIf(AgeText, Hud.bValid ? FText::Format(LOCTEXT("HudAge", "{0}, age {1}"), Hud.StageLabel, FText::AsNumber(Hud.Age)) : FText::GetEmpty());
	SetTextIf(DateText, Hud.Date);
	SetTextIf(TimeText, FText::Format(LOCTEXT("HudTime", "{0} {1}"), Hud.Weekday, Hud.TimeOfDay));
	SetTextIf(TownText, FText::Format(LOCTEXT("HudTown", "{0}  |  pop. {1}"), Hud.TownName, FText::AsNumber(Hud.Population)));
	SetTextIf(SpeedText, SpeedLabel(Hud.Speed));
	SetTextIf(ActionsText, Hud.bValid ? FText::Format(LOCTEXT("HudActions", "{0} actions left this week"), FText::AsNumber(Hud.ActionsLeft)) : FText::GetEmpty());
	if (EchoIndicator)
	{
		EchoIndicator->SetVisibility(Hud.bEchoNearby ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (Hud.bEchoNearby != bLastEchoNearby)
	{
		bLastEchoNearby = Hud.bEchoNearby;
		OnEchoNearbyChanged(Hud.bEchoNearby, ShouldReduceMotion());
	}
	OnHudUpdated(Hud);
}

void UIhHudScreen::HandleOmen(const FIhOmenToastVM& Omen)
{
	PlayOmenToast(Omen, ShouldReduceMotion());
}

void UIhHudScreen::HandleAchievement(const FIhAchievementVM& Achievement)
{
	PlayAchievementToast(Achievement, ShouldReduceMotion());
}

void UIhHudScreen::HandleNews(const FIHFactView& Fact)
{
	PlayNewsTicker(Fact, ShouldReduceMotion());
}

void UIhHudScreen::HandleVerbResult(const FIHVerbOption& Verb, const FIHVerbResult& Result)
{
	PlayVerbResult(Verb, Result, ShouldReduceMotion());
}

// --- Wheel -----------------------------------------------------------------------------------

UIhWheelScreen::UIhWheelScreen(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// All: the UI's wheel context (gamepad confirm / cancel / stick) still reaches Enhanced Input.
	InputMode = EIhScreenInputMode::All;
	bPausesGame = true;
	bIsBackHandler = true;
}

void UIhWheelScreen::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	RadialMenu->OnWedgeChosen.AddUniqueDynamic(this, &UIhWheelScreen::HandleWedgeChosen);
	RadialMenu->OnWedgeHovered.AddUniqueDynamic(this, &UIhWheelScreen::HandleWedgeHovered);
}

void UIhWheelScreen::NativeOnActivated()
{
	Super::NativeOnActivated();
	bShowingTopics = false;
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		UI->OnWheelChanged.AddUniqueDynamic(this, &UIhWheelScreen::HandleWheelChanged);
		UI->SetWheelInputActive(true);
		RadialMenu->ApplyPalette(UI->GetActivePalette());
		UI->RefreshWheel();
	}
	Refresh();
}

void UIhWheelScreen::NativeOnDeactivated()
{
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		UI->OnWheelChanged.RemoveDynamic(this, &UIhWheelScreen::HandleWheelChanged);
		UI->SetWheelInputActive(false);
		// Backing out of the wheel drops the focus (ChooseVerb already cleared it).
		UIHSimSubsystem* Sim = UI->GetSimSubsystem();
		if (Sim && Sim->GetFocus().IsSet())
		{
			Sim->SetFocus(FIHFocus());
		}
	}
	Super::NativeOnDeactivated();
}

bool UIhWheelScreen::NativeOnHandleBackAction()
{
	if (bShowingTopics)
	{
		bShowingTopics = false;
		Refresh();
		return true;
	}
	return Super::NativeOnHandleBackAction();
}

void UIhWheelScreen::HandleWheelChanged()
{
	Refresh();
}

void UIhWheelScreen::Refresh()
{
	UIhUISubsystem* UI = GetUISubsystem();
	if (!UI || !UI->WheelViewModel)
	{
		return;
	}
	const UIhWheelViewModel* VM = UI->WheelViewModel;
	if (bShowingTopics)
	{
		TArray<FIhRadialWedge> Wedges;
		for (const FIhWheelTopicVM& T : VM->GetTopics())
		{
			Wedges.Add(IhUI::MakeWedge(T));
		}
		// More than one page (8 ink + 2 pencil topics each): one last wedge turns the page.
		if (VM->GetTopicPageCount() > 1)
		{
			FIhRadialWedge More;
			More.Id = IhScreensImpl::NextTopicPageWedge;
			More.Label = FText::Format(LOCTEXT("MoreTopics", "More... ({0}/{1})"),
				FText::AsNumber(VM->GetTopicPage() + 1), FText::AsNumber(VM->GetTopicPageCount()));
			Wedges.Add(More);
		}
		RadialMenu->SetWedges(Wedges);
	}
	else
	{
		RadialMenu->SetWedgesFromVerbs(VM->GetVerbs());
	}
	IhScreensImpl::SetTextIf(ReasonText, FText::GetEmpty());
	IhScreensImpl::SetTextIf(TargetNameText, VM->GetTargetName());
	IhScreensImpl::SetTextIf(RelationText, VM->GetRelationText());
	IhScreensImpl::SetTextIf(EchoText, VM->GetbHasEcho() ? VM->GetEchoNote() : FText::GetEmpty());
	IhScreensImpl::SetTextIf(ActionsText, FText::Format(LOCTEXT("WheelActions", "{0} actions left this week"), FText::AsNumber(VM->GetActionsLeft())));
}

void UIhWheelScreen::HandleWedgeHovered(int32 WedgeIndex, FName WedgeId)
{
	UIhUISubsystem* UI = GetUISubsystem();
	if (!UI || !UI->WheelViewModel)
	{
		return;
	}
	if (bShowingTopics)
	{
		const TArray<FIhWheelTopicVM>& Topics = UI->WheelViewModel->GetTopics();
		IhScreensImpl::SetTextIf(ReasonText, Topics.IsValidIndex(WedgeIndex) ? Topics[WedgeIndex].Reason : FText::GetEmpty());
		if (Topics.IsValidIndex(WedgeIndex))
		{
			OnTopicHoveredInfo(Topics[WedgeIndex]);
		}
		return;
	}
	const TArray<FIhWheelVerbVM>& Verbs = UI->WheelViewModel->GetVerbs();
	IhScreensImpl::SetTextIf(ReasonText, Verbs.IsValidIndex(WedgeIndex) ? Verbs[WedgeIndex].Reason : FText::GetEmpty());
	if (Verbs.IsValidIndex(WedgeIndex))
	{
		OnWedgeHoveredInfo(Verbs[WedgeIndex]);
	}
}

void UIhWheelScreen::HandleWedgeChosen(int32 WedgeIndex, FName WedgeId)
{
	UIhUISubsystem* UI = GetUISubsystem();
	if (!UI || !UI->WheelViewModel)
	{
		return;
	}
	if (bShowingTopics)
	{
		if (WedgeId == IhScreensImpl::NextTopicPageWedge)
		{
			NextTopicPage();
			return;
		}
		const TArray<FIhWheelTopicVM>& Topics = UI->WheelViewModel->GetTopics();
		if (Topics.IsValidIndex(WedgeIndex))
		{
			ChooseTopic(Topics[WedgeIndex].FactId);
		}
		return;
	}
	if (!UI->WheelViewModel->GetVerbs().IsValidIndex(WedgeIndex))
	{
		return;
	}
	const FIhWheelVerbVM Verb = UI->WheelViewModel->GetVerbs()[WedgeIndex];
	if (!Verb.bEnabled)
	{
		IhScreensImpl::SetTextIf(ReasonText, Verb.Reason);
		return;
	}
	if (Verb.bOpensTopics)
	{
		bShowingTopics = true;
		Refresh();
		OnTopicPickerRequested(UI->WheelViewModel->GetTopics());
		return;
	}
	// Performed only through AIHPlayerController::ChooseVerb; it clears the
	// focus, which closes this screen.
	if (UI->ChooseVerb(Verb.Option))
	{
		OnVerbChosen(Verb.Option);
	}
}

bool UIhWheelScreen::ChooseTopic(int32 FactId)
{
	UIhUISubsystem* UI = GetUISubsystem();
	if (!UI || !UI->WheelViewModel)
	{
		return false;
	}
	for (const FIhWheelTopicVM& T : UI->WheelViewModel->GetTopics())
	{
		if (T.FactId != FactId)
		{
			continue;
		}
		if (!T.bSelectable)
		{
			IhScreensImpl::SetTextIf(ReasonText, T.Reason);
			return false;
		}
		const FIHVerbOption Option = T.Option;
		if (UI->ChooseTopic(FactId))
		{
			OnVerbChosen(Option);
			return true;
		}
		return false;
	}
	return false;
}

void UIhWheelScreen::NextTopicPage()
{
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		UI->NextWheelTopicPage(); // broadcasts OnWheelChanged, which refreshes the wedges
		if (bShowingTopics && UI->WheelViewModel)
		{
			OnTopicPickerRequested(UI->WheelViewModel->GetTopics());
		}
	}
}

void UIhWheelScreen::PreviousTopicPage()
{
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		UI->PreviousWheelTopicPage();
		if (bShowingTopics && UI->WheelViewModel)
		{
			OnTopicPickerRequested(UI->WheelViewModel->GetTopics());
		}
	}
}

void UIhWheelScreen::Cancel()
{
	if (bShowingTopics)
	{
		bShowingTopics = false;
		Refresh();
		return;
	}
	DeactivateWidget();
}

bool UIhWheelScreen::ConfirmHovered()
{
	return RadialMenu && RadialMenu->ConfirmHovered();
}

void UIhWheelScreen::SetStick(FVector2D Stick)
{
	if (RadialMenu)
	{
		RadialMenu->SetStickInput(Stick);
	}
}

// --- People ----------------------------------------------------------------------------------

UIhPeopleScreen::UIhPeopleScreen(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bIsBackHandler = true;
}

void UIhPeopleScreen::NativeOnActivated()
{
	Super::NativeOnActivated();
	UIhUISubsystem* UI = GetUISubsystem();
	if (UI && UI->PeopleViewModel)
	{
		UI->SetPeopleVisible(true);
		const TArray<FIhPersonVM>& People = UI->PeopleViewModel->GetPeople();
		IhScreensImpl::SetTextIf(CountText, FText::AsNumber(People.Num()));
		OnPeopleUpdated(People);
	}
}

void UIhPeopleScreen::NativeOnDeactivated()
{
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		UI->SetPeopleVisible(false);
	}
	Super::NativeOnDeactivated();
}

// --- Notebook --------------------------------------------------------------------------------

UIhNotebookScreen::UIhNotebookScreen(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bIsBackHandler = true;
}

void UIhNotebookScreen::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (InkTabButton) { InkTabButton->OnClicked().AddUObject(this, &UIhNotebookScreen::HandleInkTab); }
	if (PencilTabButton) { PencilTabButton->OnClicked().AddUObject(this, &UIhNotebookScreen::HandlePencilTab); }
	if (OmensTabButton) { OmensTabButton->OnClicked().AddUObject(this, &UIhNotebookScreen::HandleOmensTab); }
}

void UIhNotebookScreen::NativeOnActivated()
{
	Super::NativeOnActivated();
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		UI->OnNotebookChanged.AddUniqueDynamic(this, &UIhNotebookScreen::HandleNotebookChanged);
		UI->SetNotebookVisible(true); // rebuilds and broadcasts OnNotebookChanged
	}
	HandleNotebookChanged();
	SelectTab(EIhNotebookTab::Ink);
}

void UIhNotebookScreen::NativeOnDeactivated()
{
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		UI->OnNotebookChanged.RemoveDynamic(this, &UIhNotebookScreen::HandleNotebookChanged);
		UI->SetNotebookVisible(false);
	}
	Super::NativeOnDeactivated();
}

void UIhNotebookScreen::SelectTab(EIhNotebookTab Tab)
{
	OnTabSelected(Tab);
}

void UIhNotebookScreen::HandleNotebookChanged()
{
	UIhUISubsystem* UI = GetUISubsystem();
	if (!UI || !UI->NotebookViewModel)
	{
		return;
	}
	const UIhNotebookViewModel* VM = UI->NotebookViewModel;
	IhScreensImpl::SetTextIf(InkCountText, FText::AsNumber(VM->GetInk().Num()));
	IhScreensImpl::SetTextIf(PencilCountText, FText::AsNumber(VM->GetPencil().Num()));
	// The birth-choice meter: omens met of omens dealt, from the sim. Omens are
	// always written in the Almanac at the town hall; the text says so.
	const FIhOmenMeterVM Meter = UI->GetOmenMeter();
	IhScreensImpl::SetTextIf(BirthChoiceText, !Meter.bEnabled
		? LOCTEXT("BirthChoiceNone", "Next life: wherever the soul lands.")
		: Meter.bBirthChoiceUnlocked
			? FText::Format(LOCTEXT("BirthChoiceUnlocked", "Every sign came to pass. Next time, you choose between up to {0} births."),
				FText::AsNumber(Meter.BirthChoices))
			: FText::Format(LOCTEXT("BirthChoiceMeter", "Signs come to pass: {0} of {1}. They are written in {2}."),
				FText::AsNumber(Meter.Met), FText::AsNumber(Meter.Total), Meter.Place));
	OnNotebookUpdated(VM->GetInk(), VM->GetPencil(), VM->GetOmens());
}

// --- Death -----------------------------------------------------------------------------------

UIhDeathScreen::UIhDeathScreen(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// The sim's clock is already stopped in Dying / Ended.
	bPausesGame = false;
}

void UIhDeathScreen::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	ContinueButton->OnClicked().AddUObject(this, &UIhDeathScreen::HandleContinue);
}

void UIhDeathScreen::ShowDeath(const FIhDeathVM& Death)
{
	using namespace IhScreensImpl;
	Shown = Death;
	SetTextIf(NameText, Death.Name);
	SetTextIf(YearsText, !Death.BirthYearLabel.IsEmpty() && !Death.DeathYearLabel.IsEmpty()
		? FText::Format(LOCTEXT("DeathYearLabels", "{0} - {1}"), Death.BirthYearLabel, Death.DeathYearLabel)
		: FText::Format(LOCTEXT("DeathYears", "{0} - {1}"), YearText(Death.BirthYear), YearText(Death.DeathYear)));
	// Plain words only: never a suicide's method; "Killed by <name>" as a plain line.
	SetTextIf(CauseText, Death.Cause);
	SetTextIf(CareText, Death.bSuicide ? Death.CareNote : FText::GetEmpty());
	if (CareText)
	{
		CareText->SetVisibility(Death.bSuicide ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	SetTextIf(EpitaphText, Death.Epitaph);
	const FText House = Death.bHadHome
		? FText::Format(LOCTEXT("LedgerHouse", "{0}: {1}"), Death.HouseName, Death.HouseStage)
		: LOCTEXT("LedgerNoHouse", "No house of your own");
	const FText Ledger = Death.bDetailedLedger
		? FText::Format(LOCTEXT("Ledger", "{0}\nChildren living: {1} of {2}\nPeople who remember you: {3}\nThings you wrote: {4}"),
			House, FText::AsNumber(Death.ChildrenAlive), FText::AsNumber(Death.ChildrenTotal), FText::AsNumber(Death.RememberedBy),
			FText::AsNumber(Death.RecordsAuthored))
		: FText::Format(LOCTEXT("LedgerShort", "{0}\nChildren: {1}"), House, FText::AsNumber(Death.ChildrenTotal));
	SetTextIf(LedgerText, Ledger);
	SetTextIf(RunEndText, Death.bRunEnded ? Death.RunEndText : (Death.bEpilogue ? Death.EpilogueText : FText::GetEmpty()));
	OnDeathShown(Death, ShouldReduceMotion());
}

void UIhDeathScreen::HandleContinue()
{
	OnContinueRequested(Shown.bRunEnded);
	if (Shown.bRunEnded)
	{
		if (UIhUISubsystem* UI = GetUISubsystem())
		{
			UI->StartNewRun(UIHSettings::Get()->LifePreset, 0);
		}
	}
	DeactivateWidget();
}

// --- Time-skip ---------------------------------------------------------------------------------

UIhTimeSkipScreen::UIhTimeSkipScreen(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bPausesGame = false; // the TimeSkip beat runs on the sim's own timer
}

void UIhTimeSkipScreen::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	ContinueButton->OnClicked().AddUObject(this, &UIhTimeSkipScreen::HandleContinue);
}

void UIhTimeSkipScreen::ShowTimeSkip(const FIhTimeSkipVM& TimeSkip)
{
	using namespace IhScreensImpl;
	SetTextIf(GapTitleText, TimeSkip.Title);
	SetTextIf(YearsText, TimeSkip.EndYear > 0
		? FText::Format(LOCTEXT("SkipYears", "{0} - {1}"), YearText(TimeSkip.StartYear), YearText(TimeSkip.EndYear))
		: YearText(TimeSkip.StartYear));
	SetTextIf(PopulationText, FText::Format(LOCTEXT("SkipPop", "Population {0} to {1}"), FText::AsNumber(TimeSkip.PopulationBefore),
		FText::AsNumber(TimeSkip.PopulationAfter)));
	OnTimeSkipShown(TimeSkip, ShouldReduceMotion());
}

void UIhTimeSkipScreen::HandleContinue()
{
	OnContinueRequested();
	DeactivateWidget();
}

// --- Rebirth -------------------------------------------------------------------------------------

UIhRebirthScreen::UIhRebirthScreen(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bPausesGame = false;
}

void UIhRebirthScreen::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	ContinueButton->OnClicked().AddUObject(this, &UIhRebirthScreen::HandleContinue);
}

void UIhRebirthScreen::ShowRebirth(const FIhRebirthVM& Rebirth)
{
	using namespace IhScreensImpl;
	SetTextIf(GapTitleText, Rebirth.GapTitle);
	SetTextIf(NameText, Rebirth.Name);
	SetTextIf(BirthText, Rebirth.BirthDate);
	if (Rebirth.MotherName.IsEmpty())
	{
		SetTextIf(ParentsText, FText::GetEmpty());
	}
	else
	{
		SetTextIf(ParentsText, Rebirth.FatherName.IsEmpty()
			? FText::Format(LOCTEXT("ParentsOne", "Born to {0}"), Rebirth.MotherName)
			: FText::Format(LOCTEXT("ParentsTwo", "Born to {0} and {1}"), Rebirth.MotherName, Rebirth.FatherName));
	}
	SetTextIf(HouseText, Rebirth.HouseName);
	OnRebirthShown(Rebirth, ShouldReduceMotion());
}

void UIhRebirthScreen::HandleContinue()
{
	OnContinueRequested();
	DeactivateWidget();
}

// --- Achievements -----------------------------------------------------------------------------------

UIhAchievementsScreen::UIhAchievementsScreen(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bIsBackHandler = true;
	bPausesGame = true;
}

void UIhAchievementsScreen::NativeOnActivated()
{
	Super::NativeOnActivated();
	UIhUISubsystem* UI = GetUISubsystem();
	if (!UI)
	{
		return;
	}
	const TArray<FIhAchievementVM> All = UI->GetAchievements();
	int32 Earned = 0;
	for (const FIhAchievementVM& A : All)
	{
		Earned += A.bEarned ? 1 : 0;
	}
	IhScreensImpl::SetTextIf(CountText, FText::Format(LOCTEXT("AchCount", "{0} / {1}"), FText::AsNumber(Earned), FText::AsNumber(All.Num())));
	OnAchievementsShown(All, Earned, All.Num());
}

// --- Settings ----------------------------------------------------------------------------------------

UIhSettingsScreen::UIhSettingsScreen(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bIsBackHandler = true;
	bPausesGame = true;
}

void UIhSettingsScreen::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (TextScaleSlider)
	{
		TextScaleSlider->SetMinValue(ih::ui::kMinTextScale);
		TextScaleSlider->SetMaxValue(ih::ui::kMaxTextScale);
		TextScaleSlider->OnValueChanged.AddUniqueDynamic(this, &UIhSettingsScreen::HandleTextScale);
	}
	if (UIScaleSlider)
	{
		UIScaleSlider->SetMinValue(ih::ui::kMinUiScale);
		UIScaleSlider->SetMaxValue(ih::ui::kMaxUiScale);
		UIScaleSlider->OnValueChanged.AddUniqueDynamic(this, &UIhSettingsScreen::HandleUIScale);
	}
	if (HighContrastCheck) { HighContrastCheck->OnCheckStateChanged.AddUniqueDynamic(this, &UIhSettingsScreen::HandleHighContrast); }
	if (ReduceMotionCheck) { ReduceMotionCheck->OnCheckStateChanged.AddUniqueDynamic(this, &UIhSettingsScreen::HandleReduceMotion); }
	if (PlainNotebookFontCheck) { PlainNotebookFontCheck->OnCheckStateChanged.AddUniqueDynamic(this, &UIhSettingsScreen::HandlePlainNotebookFont); }
	if (SubtitlesCheck) { SubtitlesCheck->OnCheckStateChanged.AddUniqueDynamic(this, &UIhSettingsScreen::HandleSubtitles); }
	if (HoldToToggleCheck) { HoldToToggleCheck->OnCheckStateChanged.AddUniqueDynamic(this, &UIhSettingsScreen::HandleHoldToToggle); }
	if (NarrationCheck) { NarrationCheck->OnCheckStateChanged.AddUniqueDynamic(this, &UIhSettingsScreen::HandleNarration); }
	if (AutoPauseCheck) { AutoPauseCheck->OnCheckStateChanged.AddUniqueDynamic(this, &UIhSettingsScreen::HandleAutoPause); }
	if (FlashingOffCheck) { FlashingOffCheck->OnCheckStateChanged.AddUniqueDynamic(this, &UIhSettingsScreen::HandleFlashingOff); }
	if (PaletteButton) { PaletteButton->OnClicked().AddUObject(this, &UIhSettingsScreen::CyclePalette); }
	if (ApplyButton) { ApplyButton->OnClicked().AddUObject(this, &UIhSettingsScreen::ApplyEdits); }
}

void UIhSettingsScreen::NativeOnActivated()
{
	Super::NativeOnActivated();
	RevertEdits();
}

void UIhSettingsScreen::RevertEdits()
{
	Edited = GetDefault<UIhAccessibilitySettings>()->GetSettings();
	PushToWidgets();
	OnSettingsShown(Edited);
}

void UIhSettingsScreen::SetEdited(const FIhAccessibility& Settings)
{
	Edited = Settings;
	PushToWidgets();
}

void UIhSettingsScreen::ApplyEdits()
{
	GetMutableDefault<UIhAccessibilitySettings>()->SetSettings(Edited);
	Edited = GetDefault<UIhAccessibilitySettings>()->GetSettings(); // clamped
	PushToWidgets();
}

void UIhSettingsScreen::PushToWidgets()
{
	if (TextScaleSlider) { TextScaleSlider->SetValue(Edited.TextScale); }
	if (UIScaleSlider) { UIScaleSlider->SetValue(Edited.UIScale); }
	if (HighContrastCheck) { HighContrastCheck->SetIsChecked(Edited.bHighContrast); }
	if (ReduceMotionCheck) { ReduceMotionCheck->SetIsChecked(Edited.bReduceMotion); }
	if (PlainNotebookFontCheck) { PlainNotebookFontCheck->SetIsChecked(Edited.bPlainNotebookFont); }
	if (SubtitlesCheck) { SubtitlesCheck->SetIsChecked(Edited.bSubtitles); }
	if (HoldToToggleCheck) { HoldToToggleCheck->SetIsChecked(Edited.bHoldToToggle); }
	if (NarrationCheck) { NarrationCheck->SetIsChecked(Edited.bNarration); }
	if (AutoPauseCheck) { AutoPauseCheck->SetIsChecked(Edited.bAutoPauseOnImportant); }
	if (FlashingOffCheck) { FlashingOffCheck->SetIsChecked(Edited.bFlashingOff); }
	IhScreensImpl::SetTextIf(PaletteText, IhScreensImpl::PaletteLabel(Edited.Palette));
}

void UIhSettingsScreen::CyclePalette()
{
	Edited.Palette = static_cast<EIhColorSafePalette>((static_cast<uint8>(Edited.Palette) + 1) % 4);
	IhScreensImpl::SetTextIf(PaletteText, IhScreensImpl::PaletteLabel(Edited.Palette));
}

void UIhSettingsScreen::HandleTextScale(float Value) { Edited.TextScale = Value; }
void UIhSettingsScreen::HandleUIScale(float Value) { Edited.UIScale = Value; }
void UIhSettingsScreen::HandleHighContrast(bool bChecked) { Edited.bHighContrast = bChecked; }
void UIhSettingsScreen::HandleReduceMotion(bool bChecked) { Edited.bReduceMotion = bChecked; }
void UIhSettingsScreen::HandlePlainNotebookFont(bool bChecked) { Edited.bPlainNotebookFont = bChecked; }
void UIhSettingsScreen::HandleSubtitles(bool bChecked) { Edited.bSubtitles = bChecked; }
void UIhSettingsScreen::HandleHoldToToggle(bool bChecked) { Edited.bHoldToToggle = bChecked; }
void UIhSettingsScreen::HandleNarration(bool bChecked) { Edited.bNarration = bChecked; }
void UIhSettingsScreen::HandleAutoPause(bool bChecked) { Edited.bAutoPauseOnImportant = bChecked; }
void UIhSettingsScreen::HandleFlashingOff(bool bChecked) { Edited.bFlashingOff = bChecked; }

#undef LOCTEXT_NAMESPACE
