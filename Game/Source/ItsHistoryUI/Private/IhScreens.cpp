#include "IhScreens.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/PlayerCameraManager.h"
#include "CommonButtonBase.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CapsuleComponent.h"
#include "Components/CheckBox.h"
#include "Components/PanelWidget.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/Widget.h"
#include "IHPlayerController.h"
#include "IHSettings.h"
#include "IHSimSubsystem.h"
#include "IhAccessibilitySettings.h"
#include "IhButton.h"
#include "IhRadialMenu.h"
#include "IhUIConverters.h"
#include "IhUISettings.h"
#include "IhUIStyle.h"
#include "IhUISubsystem.h"
#include "IhViewModels.h"
#include "ItsHistoryUI/SettingsMenu.h"
#include "ItsHistoryUIModule.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Character.h"
#include "IHCharacter.h"
#include "Engine/World.h"
#include "IHCinematicsSubsystem.h"
#include "IHCinematicsTypes.h"
#include "IHTownDirector.h"
#include "ItsHistoryUI/SkipOverlay.h"
#include "ItsHistoryUI/SpeechBubbles.h"
#include "Kismet/KismetSystemLibrary.h"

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

	static void ShowIf(UWidget* Widget, bool bShow, ESlateVisibility Shown = ESlateVisibility::SelfHitTestInvisible)
	{
		if (Widget)
		{
			Widget->SetVisibility(bShow ? Shown : ESlateVisibility::Collapsed);
		}
	}

	static void SetText(const TWeakObjectPtr<UTextBlock>& Block, const FText& Text)
	{
		if (UTextBlock* T = Block.Get())
		{
			T->SetText(Text);
		}
	}

	static void SetActive(UCommonButtonBase* Button, bool bActive)
	{
		if (UIhButton* B = Cast<UIhButton>(Button))
		{
			B->SetActive(bActive);
		}
	}

	static void SetHint(UCommonButtonBase* Button, const FText& Hint)
	{
		if (UIhButton* B = Cast<UIhButton>(Button))
		{
			B->SetHint(Hint);
		}
	}

	static void SetLabel(UCommonButtonBase* Button, const FText& Label)
	{
		if (UIhButton* B = Cast<UIhButton>(Button))
		{
			B->SetLabel(Label);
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
		// Slice's Demo preset (packaged first playable) isn't on the picker.
		if (static_cast<uint8>(Preset) > static_cast<uint8>(EIHLifePreset::Unhurried))
		{
			return LOCTEXT("LifeLengthDemo", "Demo: a whole life in about 40 minutes.");
		}
		return FText::GetEmpty();
	}
}

// --- Title ----------------------------------------------------------------------------------

UIhTitleScreen::UIhTitleScreen(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bPausesGame = true;
}

void UIhTitleScreen::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (NewRunButton) { NewRunButton->OnClicked().AddUObject(this, &UIhTitleScreen::HandleNewRun); }
	if (ContinueButton) { ContinueButton->OnClicked().AddUObject(this, &UIhTitleScreen::HandleContinue); }
	if (SettingsButton) { SettingsButton->OnClicked().AddUObject(this, &UIhTitleScreen::HandleSettings); }
	if (AchievementsButton) { AchievementsButton->OnClicked().AddUObject(this, &UIhTitleScreen::HandleAchievements); }
	if (QuitButton) { QuitButton->OnClicked().AddUObject(this, &UIhTitleScreen::HandleQuit); }
	// Creator credit: exactly "Apoth/TP" (UIHSettings::CreatorCredit = "A game by Apoth/TP").
	IhScreensImpl::SetTextIf(CreatorText, FText::FromString(UIHSettings::Get()->CreatorCredit));
}

void UIhTitleScreen::NativeOnActivated()
{
	Super::NativeOnActivated();
	UIhUISubsystem* UI = GetUISubsystem();
	const UIHSimSubsystem* Sim = UI ? UI->GetSimSubsystem() : nullptr;
	// Continue only when a life is under way.
	const bool bRun = Sim && Sim->GetPhase() != EIHPhase::Boot && Sim->GetPhase() != EIHPhase::Ended;
	IhScreensImpl::ShowIf(ContinueButton, bRun, ESlateVisibility::Visible);
	FText Info;
	if (bRun && UI)
	{
		const FIhHudVM& Hud = UI->GetHud();
		if (Hud.bValid)
		{
			Info = FText::Format(LOCTEXT("TitleContinueInfo", "Life {0} · {1}, {2} · {3}"),
				FText::AsNumber(Hud.LifeNumber), Hud.Name, FText::AsNumber(Hud.Age), Hud.YearLabel);
		}
	}
	IhScreensImpl::SetTextIf(ContinueInfoText, Info);
	IhScreensImpl::ShowIf(ContinueInfoText, bRun && !Info.IsEmpty(), ESlateVisibility::HitTestInvisible);
	IhScreensImpl::SetHint(ContinueButton, Info);
	if (UI)
	{
		const TArray<FIhAchievementVM> All = UI->GetAchievements();
		int32 Earned = 0;
		for (const FIhAchievementVM& A : All)
		{
			Earned += A.bEarned ? 1 : 0;
		}
		IhScreensImpl::SetHint(AchievementsButton, FText::Format(LOCTEXT("TitleAch", "{0} / {1}"), FText::AsNumber(Earned), FText::AsNumber(All.Num())));
	}
	SetDefaultFocus(bRun ? ContinueButton.Get() : NewRunButton.Get());
}

bool UIhTitleScreen::Implemented(FName Event) const
{
	return GetClass()->IsFunctionImplementedInScript(Event);
}

void UIhTitleScreen::HandleNewRun()
{
	OnNewRunRequested();
	if (!Implemented(GET_FUNCTION_NAME_CHECKED(UIhTitleScreen, OnNewRunRequested)))
	{
		if (UIhUISubsystem* UI = GetUISubsystem())
		{
			UI->OpenScreen(EIhScreen::NewRun);
		}
	}
}

void UIhTitleScreen::HandleContinue()
{
	OnContinueRequested();
	if (!Implemented(GET_FUNCTION_NAME_CHECKED(UIhTitleScreen, OnContinueRequested)))
	{
		DeactivateWidget();
	}
}

void UIhTitleScreen::HandleSettings()
{
	OnSettingsRequested();
	if (!Implemented(GET_FUNCTION_NAME_CHECKED(UIhTitleScreen, OnSettingsRequested)))
	{
		if (UIhUISubsystem* UI = GetUISubsystem())
		{
			UI->OpenScreen(EIhScreen::Settings);
		}
	}
}

void UIhTitleScreen::HandleAchievements()
{
	OnAchievementsRequested();
	if (!Implemented(GET_FUNCTION_NAME_CHECKED(UIhTitleScreen, OnAchievementsRequested)))
	{
		if (UIhUISubsystem* UI = GetUISubsystem())
		{
			UI->OpenScreen(EIhScreen::Achievements);
		}
	}
}

void UIhTitleScreen::HandleQuit()
{
	OnQuitRequested();
	if (!Implemented(GET_FUNCTION_NAME_CHECKED(UIhTitleScreen, OnQuitRequested)))
	{
		UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
	}
}

// --- New run ---------------------------------------------------------------------------------

UIhNewRunScreen::UIhNewRunScreen(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bIsBackHandler = true;
	bPausesGame = true;
}

void UIhNewRunScreen::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (BriskButton) { BriskButton->OnClicked().AddWeakLambda(this, [this]() { SelectLifeLength(EIHLifePreset::Brisk); }); }
	if (StandardButton) { StandardButton->OnClicked().AddWeakLambda(this, [this]() { SelectLifeLength(EIHLifePreset::Standard); }); }
	if (UnhurriedButton) { UnhurriedButton->OnClicked().AddWeakLambda(this, [this]() { SelectLifeLength(EIHLifePreset::Unhurried); }); }
	if (BeginButton) { BeginButton->OnClicked().AddUObject(this, &UIhNewRunScreen::HandleBegin); }
	SetDefaultFocus(BeginButton);
}

void UIhNewRunScreen::NativeOnActivated()
{
	Super::NativeOnActivated();
	// The card hints: "12 hours a life" from the sim's pacing config.
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		for (const FIhLifePresetVM& P : UI->GetLifePresets())
		{
			UCommonButtonBase* Card = P.Preset == EIHLifePreset::Brisk ? BriskButton.Get()
				: P.Preset == EIHLifePreset::Unhurried ? UnhurriedButton.Get() : StandardButton.Get();
			IhScreensImpl::SetLabel(Card, P.Name);
			IhScreensImpl::SetHint(Card, P.bDefault
				? FText::Format(LOCTEXT("PresetHintDefault", "{0} · Recommended"), P.HoursText) : P.HoursText);
		}
	}
	const UIhUISubsystem* UI = GetUISubsystem();
	const UIHSimSubsystem* Sim = UI ? UI->GetSimSubsystem() : nullptr;
	bBeginArmed = false;
	SelectLifeLength(Sim ? Sim->GetLifePreset() : UIHSettings::Get()->LifePreset);
	RefreshConfirm();
}

bool UIhNewRunScreen::IsRunUnderway() const
{
	const UIhUISubsystem* UI = GetUISubsystem();
	const UIHSimSubsystem* Sim = UI ? UI->GetSimSubsystem() : nullptr;
	// The same test as the title's Continue.
	return Sim && Sim->GetPhase() != EIHPhase::Boot && Sim->GetPhase() != EIHPhase::Ended;
}

void UIhNewRunScreen::RefreshConfirm()
{
	const bool bUnderway = IsRunUnderway();
	int32 LifeNumber = 0;
	std::string PlayerName;
	if (bUnderway)
	{
		if (UIhUISubsystem* UI = GetUISubsystem())
		{
			const FIhHudVM& Hud = UI->GetHud();
			if (Hud.bValid)
			{
				LifeNumber = Hud.LifeNumber;
				PlayerName = IhUI::ToUtf8(Hud.Name.ToString());
			}
		}
	}
	const ih::ui::NewRunConfirmVM RunConfirm = ih::ui::newRunConfirm(bUnderway, LifeNumber, PlayerName, bBeginArmed);
	bBeginArmed = RunConfirm.armed;
	IhScreensImpl::SetLabel(BeginButton, IhUI::ToText(RunConfirm.beginLabel));
	IhScreensImpl::SetTextIf(WarningText, IhUI::ToText(RunConfirm.warning));
	IhScreensImpl::ShowIf(WarningText, !RunConfirm.warning.empty(), ESlateVisibility::HitTestInvisible);
}

void UIhNewRunScreen::SelectLifeLength(EIHLifePreset Preset)
{
	Selected = Preset;
	IhScreensImpl::SetActive(BriskButton, Preset == EIHLifePreset::Brisk);
	IhScreensImpl::SetActive(StandardButton, Preset == EIHLifePreset::Standard);
	IhScreensImpl::SetActive(UnhurriedButton, Preset == EIHLifePreset::Unhurried);
	IhScreensImpl::SetTextIf(LifeLengthText, IhScreensImpl::LifeLengthLabel(GetUISubsystem(), Preset));
	OnLifeLengthSelected(Preset);
}

void UIhNewRunScreen::HandleBegin()
{
	// A life under way: the first press only says what Begin will end.
	if (!ih::ui::newRunBeginStarts(IsRunUnderway(), bBeginArmed))
	{
		bBeginArmed = true;
		RefreshConfirm();
		return;
	}
	bBeginArmed = false;
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		UI->StartNewRun(Selected, 0);
		// The title (under this card) goes too: the town is the game.
		UI->CloseScreen(EIhScreen::Title);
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
	if (UltraSpeedButton) { UltraSpeedButton->OnClicked().AddWeakLambda(this, [this]() { SetSpeed(EIHSpeed::Ultra); }); }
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
	if (DayButton)
	{
		DayButton->OnClicked().AddWeakLambda(this, [this]()
		{
			if (UIhUISubsystem* UI = GetUISubsystem()) { UI->ToggleScreen(EIhScreen::Day); }
		});
	}
	if (SkipAheadButton)
	{
		SkipAheadButton->OnClicked().AddWeakLambda(this, [this]()
		{
			if (UIhUISubsystem* UI = GetUISubsystem()) { UI->SkipAhead(); }
		});
	}
	if (LiveOutButton)
	{
		LiveOutButton->OnClicked().AddWeakLambda(this, [this]()
		{
			if (UIhUISubsystem* UI = GetUISubsystem()) { UI->LiveOutTheYears(); }
		});
	}
	// The HUD never takes keyboard focus: a clicked speed or chip button would
	// otherwise swallow Space (Slate's Accept), arrows and Tab that Slice's
	// camera and pause bindings need.
	for (UCommonButtonBase* B : { PauseButton.Get(), NormalSpeedButton.Get(), FastSpeedButton.Get(), FasterSpeedButton.Get(), UltraSpeedButton.Get(), NotebookButton.Get(), LifeOverviewButton.Get(), DayButton.Get(), SkipAheadButton.Get(), LiveOutButton.Get() })
	{
		if (B)
		{
			B->SetIsFocusable(false);
			B->OnClicked().AddLambda([]()
			{
				if (FSlateApplication::IsInitialized()) { FSlateApplication::Get().SetAllUserFocusToGameViewport(); }
			});
		}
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
	bClaimedHud = false;
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		UI->OnHudChanged.AddUniqueDynamic(this, &UIhHudScreen::HandleHudChanged);
		UI->OnOmen.AddUniqueDynamic(this, &UIhHudScreen::HandleOmen);
		UI->OnAchievementShown.AddUniqueDynamic(this, &UIhHudScreen::HandleAchievement);
		UI->OnNews.AddUniqueDynamic(this, &UIhHudScreen::HandleNews);
		UI->OnVerbResult.AddUniqueDynamic(this, &UIhHudScreen::HandleVerbResult);
		UI->RefreshNearbyFromWorld();
		HandleHudChanged(UI->GetHud());
	}
	// Slice's placeholder HUD stops drawing only once this one has painted
	// (first NativeTick), so there is never a frame with no HUD at all.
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
		if (bClaimedHud)
		{
			UI->SetHudActive(false);
		}
	}
	bClaimedHud = false;
	// No stale bubbles when the HUD comes back: hide the pool, re-pick at once.
	for (FIhSpeechBubble& B : SpeechBubbles)
	{
		IhScreensImpl::ShowIf(B.Box.Get(), false);
		B.PersonId = INDEX_NONE;
	}
	SpeechTimer = 0.2f;
	Super::NativeOnDeactivated();
}

void UIhHudScreen::TickSpeechBubbles(float DeltaTime)
{
	UIhUISubsystem* UI = GetUISubsystem();
	APlayerController* PC = GetOwningPlayer();
	AIHTownDirector* Town = AIHTownDirector::Get(this);
	if (!UI || !PC || !Town || !PC->PlayerCameraManager)
	{
		for (FIhSpeechBubble& B : SpeechBubbles)
		{
			IhScreensImpl::ShowIf(B.Box.Get(), false);
			B.PersonId = INDEX_NONE;
		}
		return;
	}
	const FVector Camera = PC->PlayerCameraManager->GetCameraLocation();
	const float ViewScale = FMath::Max(UWidgetLayoutLibrary::GetViewportScale(this), 0.01f);
	const FVector2D View = UWidgetLayoutLibrary::GetViewportSize(this) / ViewScale;
	auto HeadOf = [Town](int32 PersonId, FVector& Out) -> bool
	{
		const ACharacter* C = Town->FindCharacter(PersonId);
		if (!C)
		{
			return false;
		}
		const UCapsuleComponent* Capsule = C->GetCapsuleComponent();
		Out = C->GetActorLocation() + FVector(0.f, 0.f, (Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 90.f) + 35.f);
		return true;
	};
	auto Project = [PC, View](const FVector& Where, FVector2D& Out) -> bool
	{
		return UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, Where, Out, true) &&
			Out.X >= 0.f && Out.Y >= 0.f && Out.X <= View.X && Out.Y <= View.Y;
	};

	// Who shows, a few times a second (NPC life's words; Libs/UI picks and trims).
	SpeechTimer += DeltaTime;
	if (SpeechTimer >= 0.2f)
	{
		SpeechTimer = 0.f;
		TArray<FIhSpeakingNow> Speaking;
		UI->GetSpeakingNow(Speaking);
		const int32 Player = UI->GetPlayerPersonId();
		std::vector<ih::ui::SpeechInput> In;
		for (const FIhSpeakingNow& S : Speaking)
		{
			if (S.PersonId == Player)
			{
				continue; // the player's own character never gets a bubble from NPC life
			}
			FVector Head;
			FVector2D Screen;
			ih::ui::SpeechInput I;
			I.personId = S.PersonId;
			I.line = IhUI::ToUtf8(S.Line);
			I.toPlayer = S.ToPerson == Player && Player != INDEX_NONE;
			I.onScreen = HeadOf(S.PersonId, Head) && Project(Head, Screen);
			I.distanceCm = I.onScreen ? FVector::Dist(Camera, Head) : 0.0;
			I.quiet = ih::ui::isQuietTopic(IhUI::ToUtf8(S.Topic.ToString()));
			In.push_back(I);
		}
		ih::ui::SpeechBubbleRules Rules;
		Rules.maxBubbles = SpeechBubbles.Num();
		const std::vector<ih::ui::SpeechBubbleVM> Picked = ih::ui::pickSpeechBubbles(In, Rules);
		for (int32 i = 0; i < SpeechBubbles.Num(); ++i)
		{
			FIhSpeechBubble& B = SpeechBubbles[i];
			if (i < static_cast<int32>(Picked.size()))
			{
				const ih::ui::SpeechBubbleVM& V = Picked[size_t(i)];
				B.PersonId = V.personId;
				B.bToPlayer = V.toPlayer;
				IhScreensImpl::SetText(B.Text, IhUI::ToText(V.text));
				// Quiet lines (condolences, graveside memories, farewells): a fainter
				// panel, muted words and a hairline ink edge when said to the player.
				const float BubbleFill = V.quiet ? 0.72f : 0.92f;
				const float BubbleEdge = V.toPlayer ? (V.quiet ? 1.f : 1.5f) : 0.f;
				SetBoxTone(B.Box.Get(), EIhTone::Panel, BubbleFill, V.toPlayer ? EIhTone::InkOnDark : EIhTone::Clear, BubbleEdge);
				SetTextTone(B.Text.Get(), V.quiet ? EIhTone::Muted : EIhTone::PanelText);
				if (UBorder* Bubble = B.Box.Get())
				{
					Bubble->SetRenderOpacity(V.alpha);
				}
			}
			else
			{
				B.PersonId = INDEX_NONE;
			}
		}
	}

	// Every frame: follow the heads (hidden when off screen or gone).
	for (FIhSpeechBubble& B : SpeechBubbles)
	{
		FVector Head;
		FVector2D Screen;
		const bool bShow = B.PersonId != INDEX_NONE && HeadOf(B.PersonId, Head) && Project(Head, Screen);
		IhScreensImpl::ShowIf(B.Box.Get(), bShow, ESlateVisibility::HitTestInvisible);
		if (bShow)
		{
			if (UCanvasPanelSlot* CanvasSlot = B.CanvasSlot.Get())
			{
				CanvasSlot->SetPosition(Screen);
				// Behind every HUD panel (they sit at ZOrder 0); nearer bubbles on top.
				CanvasSlot->SetZOrder(B.bToPlayer ? -1 : -51 - FMath::Clamp(static_cast<int32>(FVector::Dist(Camera, Head) / 100.f), 0, 49));
			}
		}
	}
}

void UIhHudScreen::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	UIhUISubsystem* UI = GetUISubsystem();
	if (!UI)
	{
		return;
	}
	// Ticking means we are in the viewport and painting: take over the HUD.
	if (!bClaimedHud && IsActivated())
	{
		bClaimedHud = true;
		UI->SetHudActive(true);
	}
	ClockTimer += InDeltaTime;
	if (ClockTimer >= ClockRefreshSeconds)
	{
		ClockTimer = 0.f;
		UI->RefreshClock();
		const FIhHudVM& Hud = UI->GetHud();
		IhScreensImpl::SetTextIf(DateText, Hud.Date);
		IhScreensImpl::SetTextIf(TimeText, FText::Format(LOCTEXT("HudTimeTick", "{0} · {1}"), Hud.Weekday, Hud.TimeOfDay));
		RefreshPrompt();
	}
	TickSpeechBubbles(InDeltaTime);
	NearbyTimer += InDeltaTime;
	if (NearbyTimer >= NearbyRefreshSeconds)
	{
		NearbyTimer = 0.f;
		UI->RefreshNearbyFromWorld();
	}
	if (AreMomentsHeld())
	{
		// Shot run: anything already up goes at once.
		IhScreensImpl::ShowIf(OmenToast.Get(), false);
		IhScreensImpl::ShowIf(AchievementToast.Get(), false);
		IhScreensImpl::ShowIf(NewsToast.Get(), false);
	}
	TickToast(OmenToast.Get(), OmenTimer, InDeltaTime);
	TickToast(AchievementToast.Get(), AchievementTimer, InDeltaTime);
	TickToast(NewsToast.Get(), NewsTimer, InDeltaTime);
}

void UIhHudScreen::HandleHudChanged(const FIhHudVM& Hud)
{
	using namespace IhScreensImpl;
	SetTextIf(NameText, Hud.bValid ? Hud.Name : LOCTEXT("HudNoLife", "Nobody yet"));
	SetTextIf(AgeText, Hud.bValid
		? FText::Format(LOCTEXT("HudAge", "Life {0} · {1}, age {2}"), FText::AsNumber(Hud.LifeNumber), Hud.StageLabel, FText::AsNumber(Hud.Age))
		: FText::GetEmpty());
	SetTextIf(DateText, Hud.Date);
	SetTextIf(TimeText, FText::Format(LOCTEXT("HudTimeDot", "{0} · {1}"), Hud.Weekday, Hud.TimeOfDay));
	SetTextIf(TownText, FText::Format(LOCTEXT("HudTown", "{0} · pop. {1}"), Hud.TownName, FText::AsNumber(Hud.Population)));
	SetTextIf(SpeedText, Hud.bPaused ? SpeedLabel(EIHSpeed::Paused) : SpeedLabel(Hud.Speed));
	SetTextIf(ActionsText, Hud.bValid ? FText::Format(LOCTEXT("HudActions", "{0} actions left this week"), FText::AsNumber(Hud.ActionsLeft)) : FText::GetEmpty());
	if (EchoIndicator)
	{
		EchoIndicator->SetVisibility(Hud.bEchoNearby ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	IhScreensImpl::SetText(EchoNoteText, Hud.EchoNote.IsEmpty() ? LOCTEXT("HudEchoDefault", "Something here feels familiar.") : Hud.EchoNote);
	ApplySpeed(Hud);
	ApplyNeeds(Hud);
	ApplyGameplay(Hud);
	ApplyNearby(Hud);
	if (Hud.bEchoNearby != bLastEchoNearby)
	{
		bLastEchoNearby = Hud.bEchoNearby;
		OnEchoNearbyChanged(Hud.bEchoNearby, ShouldReduceMotion());
	}
	OnHudUpdated(Hud);
}

void UIhHudScreen::ApplySpeed(const FIhHudVM& Hud)
{
	using namespace IhScreensImpl;
	IhScreensImpl::SetActive(PauseButton, Hud.bPaused);
	IhScreensImpl::SetActive(NormalSpeedButton, !Hud.bPaused && Hud.Speed == EIHSpeed::Normal);
	IhScreensImpl::SetActive(FastSpeedButton, !Hud.bPaused && Hud.Speed == EIHSpeed::Fast);
	IhScreensImpl::SetActive(FasterSpeedButton, !Hud.bPaused && Hud.Speed == EIHSpeed::Faster);
	IhScreensImpl::SetActive(UltraSpeedButton, !Hud.bPaused && Hud.Speed == EIHSpeed::Ultra);
}

void UIhHudScreen::ApplyNeeds(const FIhHudVM& Hud)
{
	if (NeedRows.Num() == 0)
	{
		return;
	}
	static const FText DefaultLabels[] = {
		LOCTEXT("NeedHunger", "Hunger"), LOCTEXT("NeedEnergy", "Energy"), LOCTEXT("NeedHygiene", "Hygiene"),
		LOCTEXT("NeedSocial", "Social"), LOCTEXT("NeedFun", "Fun"), LOCTEXT("NeedPurpose", "Purpose") };
	const FText Dash = LOCTEXT("NeedNoData", "—");
	for (int32 i = 0; i < NeedRows.Num(); ++i)
	{
		FIhNeedRow& Row = NeedRows[i];
		const bool bData = Hud.bHasNeeds && Hud.Needs.IsValidIndex(i);
		IhScreensImpl::SetText(Row.Label, bData && !Hud.Needs[i].Label.IsEmpty() ? Hud.Needs[i].Label : DefaultLabels[FMath::Min(i, 5)]);
		if (!bData)
		{
			// No needs data from the game yet: say so, don't guess.
			IhSlot::SetBar(Row.Bar, 0.f);
			IhScreensImpl::SetText(Row.State, Dash);
			SetTextTone(Row.State.Get(), EIhTone::Muted);
			continue;
		}
		const FIhNeedVM& Need = Hud.Needs[i];
		IhSlot::SetBar(Row.Bar, Need.Value);
		// Words as well as colour, so the state reads in greyscale.
		const bool bLow = !Need.bCritical && Need.Value < 0.35f;
		IhScreensImpl::SetText(Row.State, Need.bCritical ? LOCTEXT("NeedCritical", "Critical")
			: bLow ? LOCTEXT("NeedLow", "Low") : LOCTEXT("NeedOk", "OK"));
		SetTextTone(Row.State.Get(), Need.bCritical ? EIhTone::Danger : bLow ? EIhTone::Warning : EIhTone::Muted);
		SetBoxTone(Row.Bar.Fill.Get(), Need.bCritical ? EIhTone::Danger : bLow ? EIhTone::Warning : EIhTone::Good);
	}
	IhScreensImpl::SetText(NeedsMoodText, !Hud.bHasNeeds ? LOCTEXT("NeedsNoData", "no reading yet")
		: Hud.bHasGameplay ? Hud.MoodLabel : FText::GetEmpty());
}

void UIhHudScreen::ApplyGameplay(const FIhHudVM& Hud)
{
	if (ActivityText)
	{
		ActivityText->SetText(Hud.ActivityLine);
		ActivityText->SetVisibility(Hud.bHasGameplay && !Hud.ActivityLine.IsEmpty() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	const auto Offer = [](UCommonButtonBase* Button, bool bShow, const FText& Label)
	{
		if (!Button)
		{
			return;
		}
		if (UIhButton* B = Cast<UIhButton>(Button))
		{
			if (!Label.IsEmpty())
			{
				B->SetLabel(Label);
			}
		}
		Button->SetVisibility(bShow ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	};
	Offer(SkipAheadButton, Hud.bHasGameplay && Hud.bOfferSkip, Hud.SkipLabel);
	Offer(LiveOutButton, Hud.bHasGameplay && Hud.bOfferLiveOut, Hud.LiveOutLabel);
}

void UIhHudScreen::ApplyNearby(const FIhHudVM& Hud)
{
	if (NearbyRows.Num() == 0)
	{
		return;
	}
	IhScreensImpl::SetText(NearbyCountText, FText::AsNumber(Hud.Nearby.Num()));
	if (UTextBlock* Empty = NearbyEmptyText.Get())
	{
		Empty->SetVisibility(Hud.Nearby.Num() == 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	for (int32 i = 0; i < NearbyRows.Num(); ++i)
	{
		FIhPersonRow& Row = NearbyRows[i];
		const bool bShow = Hud.Nearby.IsValidIndex(i);
		IhScreensImpl::ShowIf(Row.Root.Get(), bShow);
		if (bShow)
		{
			IhRows::FillPerson(*this, Row, Hud.Nearby[i], true);
		}
	}
}

void UIhHudScreen::RefreshPrompt()
{
	UWidget* Root = PromptRoot.Get();
	if (!Root)
	{
		return;
	}
	const AIHPlayerController* PC = Cast<AIHPlayerController>(GetOwningPlayer());
	const UIhUISubsystem* UI = GetUISubsystem();
	const UIHSimSubsystem* Sim = UI ? UI->GetSimSubsystem() : nullptr;
	FText Verb;
	FText Target;
	if (PC && Sim && Sim->GetPhase() == EIHPhase::Living)
	{
		const FIHFocus& Hover = PC->GetHover();
		if (Hover.IsSet() && Hover.Kind == EIHFocusKind::Person)
		{
			FIHPersonView P;
			if (Sim->GetPerson(Hover.Id, P))
			{
				Verb = LOCTEXT("PromptTalk", "Talk to");
				Target = FText::FromString(FString::Printf(TEXT("%s %s"), *P.FirstName, *P.LastName).TrimStartAndEnd());
			}
		}
		else if (Hover.IsSet() && Hover.Kind == EIHFocusKind::Building)
		{
			FIHBuildingView B;
			if (Sim->GetBuilding(Hover.Id, B))
			{
				Verb = LOCTEXT("PromptBuilding", "Go to");
				Target = FText::FromString(B.Name);
			}
		}
		else if (Hover.IsSet() && Hover.Kind == EIHFocusKind::Record)
		{
			Verb = LOCTEXT("PromptRecord", "Read");
			Target = LOCTEXT("PromptRecordTarget", "the record");
		}
	}
	const bool bShow = !Verb.IsEmpty();
	Root->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (bShow)
	{
		IhScreensImpl::SetText(PromptKeyText, LOCTEXT("PromptKey", "Click"));
		IhScreensImpl::SetText(PromptVerbText, Verb);
		IhScreensImpl::SetText(PromptTargetText, Target);
	}
}

void UIhHudScreen::ShowToast(UWidget* Root, float& Timer, float Seconds)
{
	if (Root)
	{
		Root->SetVisibility(ESlateVisibility::HitTestInvisible);
		Timer = Seconds;
	}
}

void UIhHudScreen::TickToast(UWidget* Root, float& Timer, float DeltaTime)
{
	if (!Root || Timer <= 0.f)
	{
		return;
	}
	Timer -= DeltaTime;
	// Fades out over its last half second (Reduce Motion: just goes).
	const float Alpha = ShouldReduceMotion() ? 1.f : FMath::Clamp(Timer / 0.5f, 0.f, 1.f);
	Root->SetRenderOpacity(Alpha);
	if (Timer <= 0.f)
	{
		Root->SetVisibility(ESlateVisibility::Collapsed);
		Root->SetRenderOpacity(1.f);
	}
}

void UIhHudScreen::HandleOmen(const FIhOmenToastVM& Omen)
{
	if (AreMomentsHeld())
	{
		return; // shot run: the omen is in the Notebook, no toast over the town
	}
	IhScreensImpl::SetText(OmenTitleText, Omen.Title.IsEmpty() ? LOCTEXT("OmenDefaultTitle", "Omen") : Omen.Title);
	IhScreensImpl::SetText(OmenBodyText, Omen.Text);
	IhScreensImpl::SetText(OmenHintText, Omen.Hint.IsEmpty() ? LOCTEXT("OmenDefaultHint", "It's in your Notebook.") : Omen.Hint);
	ShowToast(OmenToast.Get(), OmenTimer, OmenToastSeconds);
	PlayOmenToast(Omen, ShouldReduceMotion());
}

void UIhHudScreen::HandleAchievement(const FIhAchievementVM& Achievement)
{
	if (AreMomentsHeld())
	{
		return;
	}
	IhScreensImpl::SetText(AchievementNameText, Achievement.Name);
	IhScreensImpl::SetText(AchievementBodyText, Achievement.Description);
	ShowToast(AchievementToast.Get(), AchievementTimer, ToastSeconds);
	PlayAchievementToast(Achievement, ShouldReduceMotion());
}

void UIhHudScreen::HandleNews(const FIHFactView& Fact)
{
	if (AreMomentsHeld())
	{
		return;
	}
	IhScreensImpl::SetText(NewsLabelText, Fact.bInvolvesPlayer
		? FText::Format(LOCTEXT("NewsYou", "You · Year {0}"), IhScreensImpl::YearText(Fact.Year))
		: FText::Format(LOCTEXT("NewsTown", "Town news · Year {0}"), IhScreensImpl::YearText(Fact.Year)));
	IhScreensImpl::SetText(NewsBodyText, FText::FromString(Fact.Text));
	ShowToast(NewsToast.Get(), NewsTimer, ToastSeconds);
	PlayNewsTicker(Fact, ShouldReduceMotion());
}

bool UIhHudScreen::AreMomentsHeld() const
{
	const UIhUISubsystem* UI = GetUISubsystem();
	return UI && UI->AreMomentsHeld();
}

void UIhHudScreen::HandleVerbResult(const FIHVerbOption& Verb, const FIHVerbResult& Result)
{
	IhScreensImpl::SetText(NewsLabelText, Verb.Label);
	const FText Body = !Result.StoryText.IsEmpty() ? FText::FromString(Result.StoryText) : Result.Message;
	IhScreensImpl::SetText(NewsBodyText, Body);
	if (!Body.IsEmpty() || !Verb.Label.IsEmpty())
	{
		ShowToast(NewsToast.Get(), NewsTimer, ToastSeconds);
	}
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
	if (RadialMenu)
	{
		RadialMenu->OnWedgeChosen.AddUniqueDynamic(this, &UIhWheelScreen::HandleWedgeChosen);
		RadialMenu->OnWedgeHovered.AddUniqueDynamic(this, &UIhWheelScreen::HandleWedgeHovered);
		SetDefaultFocus(RadialMenu);
	}
}

void UIhWheelScreen::NativeOnActivated()
{
	Super::NativeOnActivated();
	bShowingTopics = false;
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		UI->OnWheelChanged.AddUniqueDynamic(this, &UIhWheelScreen::HandleWheelChanged);
		UI->SetWheelInputActive(true);
		if (RadialMenu)
		{
			RadialMenu->ApplyPalette(UI->GetActivePalette());
		}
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
	IhScreensImpl::SetTextIf(ModeText, bShowingTopics
		? (VM->GetTopicPageCount() > 1
			? FText::Format(LOCTEXT("WheelModeTopicsPaged", "Talk about · page {0} / {1}"), FText::AsNumber(VM->GetTopicPage() + 1), FText::AsNumber(VM->GetTopicPageCount()))
			: LOCTEXT("WheelModeTopics", "Talk about"))
		: FText::GetEmpty());
	IhScreensImpl::ShowIf(ModeText, bShowingTopics, ESlateVisibility::HitTestInvisible);
	if (!RadialMenu)
	{
		// A Blueprint without the radial shows its own list (OnTopicPickerRequested).
	}
	else if (bShowingTopics)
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
	// focus, which closes this screen. "Take a risk" asks first (the dare
	// confirm), so for it this event means the card opened, not the act.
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
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		UI->OnPeopleChanged.AddUniqueDynamic(this, &UIhPeopleScreen::HandlePeopleChanged);
		UI->SetPeopleVisible(true); // rebuilds (and broadcasts OnPeopleChanged)
	}
	HandlePeopleChanged();
}

void UIhPeopleScreen::NativeOnDeactivated()
{
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		UI->OnPeopleChanged.RemoveDynamic(this, &UIhPeopleScreen::HandlePeopleChanged);
		UI->SetPeopleVisible(false);
	}
	Super::NativeOnDeactivated();
}

void UIhPeopleScreen::HandlePeopleChanged()
{
	UIhUISubsystem* UI = GetUISubsystem();
	if (!UI || !UI->PeopleViewModel)
	{
		return;
	}
	const TArray<FIhPersonVM>& People = UI->PeopleViewModel->GetPeople();
	IhScreensImpl::SetTextIf(CountText, FText::AsNumber(People.Num()));
	if (PeopleList && WidgetTree)
	{
		// Pooled rows: grow when needed, hide the rest.
		FIhLayoutBuilder Build(*this, *WidgetTree);
		while (Rows.Num() < People.Num())
		{
			FIhPersonRow Row = IhRows::MakePerson(Build, false);
			IhSlot::V(PeopleList, Row.Root.Get(), FMargin(0.f, 0.f, 0.f, 8.f));
			Rows.Add(Row);
		}
		for (int32 i = 0; i < Rows.Num(); ++i)
		{
			const bool bShow = People.IsValidIndex(i);
			IhScreensImpl::ShowIf(Rows[i].Root.Get(), bShow);
			if (bShow)
			{
				IhRows::FillPerson(*this, Rows[i], People[i], false);
			}
		}
		IhScreensImpl::ShowIf(EmptyText.Get(), People.Num() == 0, ESlateVisibility::HitTestInvisible);
	}
	OnPeopleUpdated(People);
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
	if (FindsTabButton) { FindsTabButton->OnClicked().AddUObject(this, &UIhNotebookScreen::HandleFindsTab); }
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
	CurrentTab = Tab;
	// The code layout has three pages: Topics (ink and pencil side by side), Omens and Finds.
	const bool bOmens = Tab == EIhNotebookTab::Omens;
	const bool bFinds = Tab == EIhNotebookTab::Finds;
	IhScreensImpl::ShowIf(TopicsPage, !bOmens && !bFinds);
	IhScreensImpl::ShowIf(OmensPage, bOmens);
	IhScreensImpl::ShowIf(FindsPage, bFinds);
	IhScreensImpl::SetActive(InkTabButton, !bOmens && !bFinds);
	IhScreensImpl::SetActive(PencilTabButton, Tab == EIhNotebookTab::Pencil);
	IhScreensImpl::SetActive(OmensTabButton, bOmens);
	IhScreensImpl::SetActive(FindsTabButton, bFinds);
	if (bFinds)
	{
		FillFinds();
	}
	if (bOmens)
	{
		if (UIhUISubsystem* UI = GetUISubsystem())
		{
			UI->MarkSignsSeen(); // rebuilds the Notebook, which clears the tab's dot
		}
	}
	OnTabSelected(Tab);
}

void UIhNotebookScreen::FillNotes(UVerticalBox* List, TArray<FIhNoteRow>& Pool, const TArray<FIhNotebookEntryVM>& Entries, bool bInk)
{
	if (!List || !WidgetTree)
	{
		return;
	}
	FIhLayoutBuilder Build(*this, *WidgetTree);
	while (Pool.Num() < Entries.Num())
	{
		FIhNoteRow Row = IhRows::MakeNote(Build, bInk);
		IhSlot::V(List, Row.Root.Get(), FMargin(0.f, 0.f, 0.f, 14.f));
		Pool.Add(Row);
	}
	for (int32 i = 0; i < Pool.Num(); ++i)
	{
		FIhNoteRow& Row = Pool[i];
		const bool bShow = Entries.IsValidIndex(i);
		IhScreensImpl::ShowIf(Row.Root.Get(), bShow);
		if (!bShow)
		{
			continue;
		}
		const FIhNotebookEntryVM& E = Entries[i];
		IhScreensImpl::SetText(Row.Stamp, E.LearnedDate.IsEmpty() ? E.Stamp
			: FText::Format(LOCTEXT("NoteStamp", "{0} · {1}"), E.Stamp, E.LearnedDate));
		IhScreensImpl::SetText(Row.Text, E.Text);
		IhScreensImpl::SetText(Row.Hint, E.Hint);
		IhScreensImpl::ShowIf(Row.Hint.Get(), !E.Hint.IsEmpty(), ESlateVisibility::HitTestInvisible);
	}
}

void UIhNotebookScreen::FillFinds()
{
	UIhUISubsystem* UI = GetUISubsystem();
	if (!UI || !WidgetTree)
	{
		return;
	}
	const FIhFindsVM Finds = UI->GetFinds();
	IhScreensImpl::SetLabel(FindsTabButton, Finds.Header.IsEmpty() ? LOCTEXT("NotebookFinds", "Finds") : Finds.Header);
	IhScreensImpl::SetTextIf(FindsEmptyText, Finds.bEmpty ? Finds.Empty : FText::GetEmpty());
	IhScreensImpl::ShowIf(FindsEmptyText.Get(), Finds.bEmpty, ESlateVisibility::HitTestInvisible);
	FIhLayoutBuilder Build(*this, *WidgetTree);
	if (FindsList)
	{
		while (FindRows.Num() < Finds.Finds.Num())
		{
			// [amber bar] heading · meta / title / the words / wear / echo line
			FIhFindRow Row;
			UHorizontalBox* Line = Build.HBox();
			UBorder* EchoBar = Build.Box(EIhTone::Echo, 0.f, FMargin(1.5f, 0.f));
			IhSlot::H(Line, EchoBar, FMargin(0.f, 0.f, 10.f, 0.f), VAlign_Fill);
			UVerticalBox* Box = Build.VBox();
			UTextBlock* Heading = Build.Text(FText::GetEmpty(), EIhFontRole::Record, 11.f, IhStyle::Medium, EIhTone::PencilOnPaper);
			UTextBlock* Title = Build.Para(FText::GetEmpty(), EIhFontRole::Record, 15.f, IhStyle::Bold, EIhTone::PaperText);
			UTextBlock* Body = Build.Para(FText::GetEmpty(), EIhFontRole::Record, 14.f, IhStyle::Regular, EIhTone::PaperText);
			UTextBlock* Hint = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 12.f, IhStyle::Regular, EIhTone::PencilOnPaper);
			UTextBlock* Echo = Build.Para(FText::GetEmpty(), EIhFontRole::Handwriting, 18.f, IhStyle::Regular, EIhTone::Echo);
			IhSlot::V(Box, Heading);
			IhSlot::V(Box, Title, FMargin(0.f, 2.f, 0.f, 0.f));
			IhSlot::V(Box, Body, FMargin(0.f, 4.f, 0.f, 0.f));
			IhSlot::V(Box, Hint, FMargin(0.f, 3.f, 0.f, 0.f));
			IhSlot::V(Box, Echo, FMargin(0.f, 3.f, 0.f, 0.f));
			IhSlot::H(Line, Box, FMargin(0.f), VAlign_Top, 1.f);
			IhSlot::V(FindsList, Line, FMargin(0.f, 0.f, 0.f, 18.f));
			Row.Root = Line;
			Row.EchoBar = EchoBar;
			Row.Heading = Heading;
			Row.Title = Title;
			Row.Body = Body;
			Row.Hint = Hint;
			Row.EchoLine = Echo;
			FindRows.Add(Row);
		}
		for (int32 i = 0; i < FindRows.Num(); ++i)
		{
			FIhFindRow& Row = FindRows[i];
			const bool bShow = Finds.Finds.IsValidIndex(i);
			IhScreensImpl::ShowIf(Row.Root.Get(), bShow);
			if (!bShow)
			{
				continue;
			}
			const FIhFindVM& F = Finds.Finds[i];
			IhScreensImpl::SetText(Row.Heading, F.Meta.IsEmpty() ? F.Heading
				: FText::Format(LOCTEXT("FindHeading", "{0} · {1}"), F.Heading, F.Meta));
			IhScreensImpl::SetText(Row.Title, F.Title);
			IhScreensImpl::ShowIf(Row.Title.Get(), !F.Title.IsEmpty(), ESlateVisibility::HitTestInvisible);
			IhScreensImpl::SetText(Row.Body, F.Body);
			IhScreensImpl::SetText(Row.Hint, F.Wear);
			IhScreensImpl::ShowIf(Row.Hint.Get(), !F.Wear.IsEmpty(), ESlateVisibility::HitTestInvisible);
			IhScreensImpl::SetText(Row.EchoLine, F.EchoLine);
			IhScreensImpl::ShowIf(Row.EchoLine.Get(), F.bEcho && !F.EchoLine.IsEmpty(), ESlateVisibility::HitTestInvisible);
			// Amber only for a past self's papers; the bar keeps its space so rows line up.
			if (UBorder* Bar = Row.EchoBar.Get())
			{
				Bar->SetRenderOpacity(F.bEcho ? 1.f : 0.f);
			}
			SetTextTone(Row.Heading.Get(), F.bEcho ? EIhTone::Echo : EIhTone::PencilOnPaper);
		}
	}
	IhScreensImpl::SetTextIf(FindsHomesHeaderText, Finds.HomesHeader);
	IhScreensImpl::ShowIf(FindsHomesHeaderText.Get(), Finds.Homes.Num() > 0, ESlateVisibility::HitTestInvisible);
	if (FoundHomesList)
	{
		while (HomeRows.Num() < Finds.Homes.Num())
		{
			FIhNoteRow Row = IhRows::MakeNote(Build, false);
			SetTextTone(Row.Text.Get(), EIhTone::Echo);
			IhSlot::V(FoundHomesList, Row.Root.Get(), FMargin(0.f, 0.f, 0.f, 12.f));
			HomeRows.Add(Row);
		}
		for (int32 i = 0; i < HomeRows.Num(); ++i)
		{
			FIhNoteRow& Row = HomeRows[i];
			const bool bShow = Finds.Homes.IsValidIndex(i);
			IhScreensImpl::ShowIf(Row.Root.Get(), bShow);
			if (!bShow)
			{
				continue;
			}
			IhScreensImpl::SetText(Row.Stamp, FText::GetEmpty());
			IhScreensImpl::SetText(Row.Text, Finds.Homes[i].Name);
			IhScreensImpl::SetText(Row.Hint, Finds.Homes[i].Line);
			IhScreensImpl::ShowIf(Row.Hint.Get(), true, ESlateVisibility::HitTestInvisible);
		}
	}
	OnFindsUpdated(Finds);
}

void UIhNotebookScreen::HandleNotebookChanged()
{
	UIhUISubsystem* UI = GetUISubsystem();
	if (!UI || !UI->NotebookViewModel)
	{
		return;
	}
	const UIhNotebookViewModel* VM = UI->NotebookViewModel;
	// A Sign stirred since the Omens page was last read: a dot on its tab (UI-21).
	if (UI->HasNewSigns() && CurrentTab == EIhNotebookTab::Omens && IsActivated())
	{
		UI->MarkSignsSeen();
	}
	if (OmensTabButton)
	{
		IhScreensImpl::SetLabel(OmensTabButton, UI->HasNewSigns() ? LOCTEXT("NotebookOmensNew", "Omens •") : LOCTEXT("NotebookOmens", "Omens"));
	}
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

	FillNotes(InkList, InkRows, VM->GetInk(), true);
	FillNotes(PencilList, PencilRows, VM->GetPencil(), false);
	if (CurrentTab == EIhNotebookTab::Finds)
	{
		FillFinds(); // a record just read shows at once
	}
	if (OmenList && WidgetTree)
	{
		const TArray<FIhOmenVM>& Omens = VM->GetOmens();
		FIhLayoutBuilder Build(*this, *WidgetTree);
		while (OmenRows.Num() < Omens.Num())
		{
			FIhNoteRow Row = IhRows::MakeNote(Build, true);
			IhSlot::V(OmenList, Row.Root.Get(), FMargin(0.f, 0.f, 0.f, 16.f));
			SetTextTone(Row.Text.Get(), EIhTone::OmenOnPaper);
			SetTextTone(Row.Stamp.Get(), EIhTone::OmenOnPaper);
			OmenRows.Add(Row);
		}
		for (int32 i = 0; i < OmenRows.Num(); ++i)
		{
			FIhNoteRow& Row = OmenRows[i];
			const bool bShow = Omens.IsValidIndex(i);
			IhScreensImpl::ShowIf(Row.Root.Get(), bShow);
			if (!bShow)
			{
				continue;
			}
			const FIhOmenVM& O = Omens[i];
			IhScreensImpl::SetText(Row.Stamp, FText::Format(LOCTEXT("OmenStamp", "Sign {0} · {1}"), FText::AsNumber(O.Index + 1),
				O.bFulfilled ? LOCTEXT("OmenMet", "came to pass") : LOCTEXT("OmenWaiting", "not yet")));
			IhScreensImpl::SetText(Row.Text, O.Text);
			IhScreensImpl::SetText(Row.Hint, O.Hint);
			IhScreensImpl::ShowIf(Row.Hint.Get(), !O.Hint.IsEmpty(), ESlateVisibility::HitTestInvisible);
			// Met signs read as done: pencil grey, not violet.
			SetTextTone(Row.Text.Get(), O.bFulfilled ? EIhTone::PencilOnPaper : EIhTone::OmenOnPaper);
		}
	}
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
	if (ContinueButton)
	{
		ContinueButton->OnClicked().AddUObject(this, &UIhDeathScreen::HandleContinue);
		SetDefaultFocus(ContinueButton);
	}
}

void UIhDeathScreen::ShowDeath(const FIhDeathVM& Death)
{
	using namespace IhScreensImpl;
	Shown = Death;
	SetTextIf(NameText, Death.Name);
	SetTextIf(YearsText, !Death.BirthYearLabel.IsEmpty() && !Death.DeathYearLabel.IsEmpty()
		? FText::Format(LOCTEXT("DeathYearLabels", "{0} – {1}"), Death.BirthYearLabel, Death.DeathYearLabel)
		: FText::Format(LOCTEXT("DeathYears", "{0} – {1}"), YearText(Death.BirthYear), YearText(Death.DeathYear)));
	// Plain words only: never a suicide's method; "Killed by <name>" as a plain line.
	SetTextIf(CauseText, Death.Cause);
	SetTextIf(CareText, Death.bSuicide ? Death.CareNote : FText::GetEmpty());
	if (CareText)
	{
		CareText->SetVisibility(Death.bSuicide && !Death.CareNote.IsEmpty() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	SetTextIf(EpitaphText, Death.Epitaph);
	IhScreensImpl::ShowIf(EpitaphText, !Death.Epitaph.IsEmpty(), ESlateVisibility::HitTestInvisible);
	const FText House = Death.bHadHome
		? FText::Format(LOCTEXT("LedgerHouse", "{0}: {1}"), Death.HouseName, Death.HouseStage)
		: LOCTEXT("LedgerNoHouse", "No house of your own");
	const FText Ledger = Death.bDetailedLedger
		? FText::Format(LOCTEXT("Ledger", "{0}\nChildren living: {1} of {2}\nPeople who remember you: {3}\nThings you wrote: {4}"),
			House, FText::AsNumber(Death.ChildrenAlive), FText::AsNumber(Death.ChildrenTotal), FText::AsNumber(Death.RememberedBy),
			FText::AsNumber(Death.RecordsAuthored))
		: FText::Format(LOCTEXT("LedgerShort", "{0}\nChildren: {1}"), House, FText::AsNumber(Death.ChildrenTotal));
	SetTextIf(LedgerText, Ledger);
	const FText EndText = Death.bRunEnded ? Death.RunEndText : (Death.bEpilogue ? Death.EpilogueText : FText::GetEmpty());
	SetTextIf(RunEndText, EndText);
	IhScreensImpl::ShowIf(RunEndText, !EndText.IsEmpty(), ESlateVisibility::HitTestInvisible);
	SetTextIf(RunEndTitleText, Death.bRunEnded ? Death.RunEndTitle : FText::GetEmpty());
	IhScreensImpl::ShowIf(RunEndTitleText, Death.bRunEnded && !Death.RunEndTitle.IsEmpty(), ESlateVisibility::HitTestInvisible);
	IhScreensImpl::SetLabel(ContinueButton, Death.bRunEnded ? LOCTEXT("DeathNewRun", "Begin a new run") : LOCTEXT("DeathLetGo", "Let go"));
	OnDeathShown(Death, ShouldReduceMotion());
}

void UIhDeathScreen::HandleContinue()
{
	OnContinueRequested(Shown.bRunEnded);
	if (Shown.bRunEnded)
	{
		if (UIhUISubsystem* UI = GetUISubsystem())
		{
			const UIHSimSubsystem* Sim = UI->GetSimSubsystem();
			UI->StartNewRun(Sim ? Sim->GetLifePreset() : UIHSettings::Get()->LifePreset, 0);
		}
	}
	DeactivateWidget();
}

// --- Time-skip ---------------------------------------------------------------------------------

UIhTimeSkipScreen::UIhTimeSkipScreen(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bPausesGame = false; // the TimeSkip beat runs on the sim's own timer
	// Esc / gamepad B: skip ahead under the cinematic, "Leave it to fate" at a
	// birth choice, Continue on the card (NativeOnHandleBackAction).
	bIsBackHandler = true;
}

void UIhTimeSkipScreen::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (ContinueButton)
	{
		ContinueButton->OnClicked().AddUObject(this, &UIhTimeSkipScreen::HandleContinue);
		SetDefaultFocus(ContinueButton);
	}
	if (FateButton)
	{
		FateButton->OnClicked().AddWeakLambda(this, [this]() { ChooseBirth(INDEX_NONE); });
	}
	if (SkipButton)
	{
		SkipButton->OnClicked().AddUObject(this, &UIhTimeSkipScreen::SkipCinematic);
	}
	HideBirthChoices();
}

void UIhTimeSkipScreen::NativeOnActivated()
{
	Super::NativeOnActivated();
	// A new time-skip (or back on top mid-skip): decide from Cinematics at once,
	// so neither the card nor the overlay shows for a wrong frame. A pooled widget
	// never keeps an old choice, and takes the skip as the subsystem has it now
	// (the gap may have resolved while a menu covered this screen).
	if (bChoiceOpen && !(GetUISubsystem() && GetUISubsystem()->IsAwaitingBirthChoice()))
	{
		HideBirthChoices();
	}
	if (const UIhUISubsystem* UI = GetUISubsystem())
	{
		ShownSkip = UI->GetLastTimeSkip();
	}
	const UIHCinematicsSubsystem* Cine = GetCinematics();
	bSawCinematic = Cine && Cine->IsPlaying();
	bCanSkip = false;
	const bool bOn = bSawCinematic && !bChoiceOpen;
	bCinematicMode = !bOn; // force SetCinematicMode to apply the look (OnCinematicOverlay fires each activation)
	SetCinematicMode(bOn);
}

void UIhTimeSkipScreen::NativeOnDeactivated()
{
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		UI->SetCinematicCover(false);
	}
	Super::NativeOnDeactivated();
}

UIHCinematicsSubsystem* UIhTimeSkipScreen::GetCinematics() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UIHCinematicsSubsystem>() : nullptr;
}

void UIhTimeSkipScreen::SkipCinematic()
{
	UIHCinematicsSubsystem* Cine = GetCinematics();
	if (Cine && Cine->IsPlaying() && bCanSkip)
	{
		Cine->SkipAhead();
		bCanSkip = false;
		IhScreensImpl::ShowIf(SkipButton, false, ESlateVisibility::Visible);
	}
}

void UIhTimeSkipScreen::SetCinematicMode(bool bOn)
{
	if (bCinematicMode == bOn)
	{
		return;
	}
	bCinematicMode = bOn;
	using namespace IhScreensImpl;
	// The HUD and in-game panels step aside while the picture is the cinematic.
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		UI->SetCinematicCover(bOn);
	}
	// The card and its veil step aside; the picture is the screen now. The veil
	// stays hit-testable (only see-through), so clicks never reach the town.
	if (CardVeil)
	{
		CardVeil->SetRenderOpacity(bOn ? 0.f : 1.f);
	}
	ShowIf(CardPanel, !bOn);
	ShowIf(CinePanel, bOn);
	if (bOn)
	{
		ShowIf(CineCounterPlate, false);
		ShowIf(CineHeadlineCard, false);
		ShowIf(CineTitlePlate, false);
		// Skip shows (and takes focus) only when the frame offers it.
		bCanSkip = false;
		ShowIf(SkipButton, false, ESlateVisibility::Visible);
		if (SkipButton)
		{
			SetDefaultFocus(SkipButton);
		}
	}
	else if (bChoiceOpen && ChoiceButtons.Num() > 0 && ChoiceButtons[0].IsValid())
	{
		// The birth choice arrived under the cinematic: its cards take focus now they show.
		SetDefaultFocus(ChoiceButtons[0].Get());
		ChoiceButtons[0]->SetFocus();
	}
	else if (ContinueButton)
	{
		SetDefaultFocus(ContinueButton);
	}
	OnCinematicOverlay(bOn);
}

void UIhTimeSkipScreen::ApplyCinematicFrame(const FIHSkipFrame& Frame)
{
	using namespace IhScreensImpl;
	ih::ui::SkipFrameIn In;
	In.kind = Frame.Kind == EIHSkipKind::Loop ? ih::ui::SkipKind::Loop
		: (Frame.Kind == EIHSkipKind::RunEnd ? ih::ui::SkipKind::RunEnd : ih::ui::SkipKind::Gap);
	In.beat = static_cast<ih::ui::SkipBeat>(FMath::Clamp(static_cast<int32>(Frame.Beat), 0, static_cast<int32>(ih::ui::SkipBeat::Done)));
	In.gapYears = Frame.GapYears;
	In.yearShown = Frame.YearShown;
	In.populationShown = Frame.PopulationShown;
	In.headlineFact = Frame.HeadlineFact;
	In.headlineAlpha = Frame.HeadlineAlpha;
	In.titleVisible = Frame.bTitleVisible;
	In.planned = Frame.Duration > 0.f; // SkipAhead does nothing until the plan exists
	std::vector<ih::ui::SkipHeadline> Allowed;
	for (const FIhHeadlineVM& H : ShownSkip.AllowedHeadlines)
	{
		ih::ui::SkipHeadline Entry;
		Entry.factId = H.FactId;
		Entry.year = H.Year;
		Entry.text = IhUI::ToUtf8(H.Text.ToString());
		Allowed.push_back(Entry);
	}
	const ih::ui::SkipOverlayVM V = ih::ui::buildSkipOverlay(In, Allowed, IhUI::ToUtf8(ShownSkip.Title.ToString()));
	ShowIf(CineCounterPlate, V.showCounter);
	if (V.showCounter)
	{
		SetTextIf(CineCounterText, IhUI::ToText(V.counter));
		SetTextIf(CinePopulationText, IhUI::ToText(V.population));
		ShowIf(CinePopulationText, !V.population.empty());
	}
	ShowIf(CineHeadlineCard, V.showHeadline);
	if (V.showHeadline)
	{
		SetTextIf(CineHeadlineYearText, IhUI::ToText(V.headlineYear));
		SetTextIf(CineHeadlineText, IhUI::ToText(V.headline));
		if (CineHeadlineCard)
		{
			CineHeadlineCard->SetRenderOpacity(V.headlineAlpha);
		}
	}
	ShowIf(CineTitlePlate, V.showTitle);
	if (V.showTitle)
	{
		SetTextIf(CineTitleText, IhUI::ToText(V.title));
		ShowIf(CineTitleText, true);
	}
	if (bCanSkip != V.canSkip)
	{
		bCanSkip = V.canSkip;
		ShowIf(SkipButton, V.canSkip, ESlateVisibility::Visible);
		if (V.canSkip && SkipButton)
		{
			SkipButton->SetFocus(); // so Enter presses it
		}
	}
}

void UIhTimeSkipScreen::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	// Over the cinematic (UI-10): the birth choice still takes the card, and once
	// a cinematic has played the card never comes back for this skip.
	const UIHCinematicsSubsystem* Cine = GetCinematics();
	const bool bPlaying = Cine && Cine->IsPlaying();
	bSawCinematic |= bPlaying;
	SetCinematicMode(bSawCinematic && !bChoiceOpen);
	if (bCinematicMode)
	{
		if (bPlaying)
		{
			ApplyCinematicFrame(Cine->GetFrame());
		}
		else
		{
			// Ended: nothing over the picture until the rebirth card.
			IhScreensImpl::ShowIf(CineCounterPlate, false);
			IhScreensImpl::ShowIf(CineHeadlineCard, false);
			IhScreensImpl::ShowIf(CineTitlePlate, false);
			bCanSkip = false;
			IhScreensImpl::ShowIf(SkipButton, false, ESlateVisibility::Visible);
		}
		return;
	}
	// A cinematic still to roll (the lift holds for the birth choice): keep the years a surprise.
	IhScreensImpl::ShowIf(ChangesPanel, !bSawCinematic);
	const UIhUISubsystem* UI = GetUISubsystem();
	const UIHSimSubsystem* Sim = UI ? UI->GetSimSubsystem() : nullptr;
	if (Sim && Progress.Fill.IsValid())
	{
		const EIHPhase Phase = Sim->GetPhase();
		IhSlot::SetBar(Progress, Phase == EIHPhase::TimeSkip ? Sim->GetPhaseAlpha() : (Phase == EIHPhase::Dying ? 0.f : 1.f));
	}
}

void UIhTimeSkipScreen::ShowTimeSkip(const FIhTimeSkipVM& TimeSkip)
{
	using namespace IhScreensImpl;
	ShownSkip = TimeSkip;
	SetTextIf(GapTitleText, TimeSkip.Title);
	SetTextIf(YearsText, TimeSkip.EndYear > 0
		? FText::Format(LOCTEXT("SkipYears", "{0} – {1}"), YearText(TimeSkip.StartYear), YearText(TimeSkip.EndYear))
		: YearText(TimeSkip.StartYear));
	SetTextIf(PopulationText, TimeSkip.PopulationAfter > 0
		? FText::Format(LOCTEXT("SkipPop", "Population {0} to {1} · {2} born, {3} died"), FText::AsNumber(TimeSkip.PopulationBefore),
			FText::AsNumber(TimeSkip.PopulationAfter), FText::AsNumber(TimeSkip.BirthsInGap), FText::AsNumber(TimeSkip.DeathsInGap))
		: FText::Format(LOCTEXT("SkipPopBefore", "Population {0}"), FText::AsNumber(TimeSkip.PopulationBefore)));
	if (ChangesText)
	{
		TArray<FString> Lines;
		for (int32 i = 0; i < TimeSkip.Headlines.Num() && i < 4; ++i)
		{
			Lines.Add(FString::Printf(TEXT("%d  %s"), TimeSkip.Headlines[i].Year, *TimeSkip.Headlines[i].Text.ToString()));
		}
		for (int32 i = 0; i < TimeSkip.BuildingChanges.Num() && i < 3; ++i)
		{
			Lines.Add(TimeSkip.BuildingChanges[i].Text.ToString());
		}
		for (int32 i = 0; i < TimeSkip.PeopleYouKnew.Num() && i < 4; ++i)
		{
			Lines.Add(TimeSkip.PeopleYouKnew[i].Line.ToString());
		}
		Lines.RemoveAll([](const FString& L) { return L.TrimStartAndEnd().IsEmpty(); });
		ChangesText->SetText(Lines.Num() > 0 ? FText::FromString(FString::Join(Lines, TEXT("\n")))
			: LOCTEXT("SkipQuiet", "The years pass. The town keeps its own counsel."));
	}
	OnTimeSkipShown(TimeSkip, ShouldReduceMotion());
}

void UIhTimeSkipScreen::ShowBirthChoices(const TArray<FIHBirthChoiceView>& Choices)
{
	const bool bCodeList = BirthChoiceList != nullptr && WidgetTree != nullptr;
	if (!bCodeList && !GetClass()->IsFunctionImplementedInScript(GET_FUNCTION_NAME_CHECKED(UIhTimeSkipScreen, OnBirthChoicesShown)))
	{
		// Nothing here can show the choice: don't leave the sim waiting.
		UE_LOG(LogItsHistoryUI, Warning, TEXT("UIhTimeSkipScreen: no birth-choice list in this layout; leaving it to fate."));
		ChooseBirth(INDEX_NONE);
		return;
	}
	bChoiceOpen = Choices.Num() > 0;
	if (bCodeList)
	{
		FIhLayoutBuilder Build(*this, *WidgetTree);
		while (ChoiceButtons.Num() < Choices.Num())
		{
			const int32 Index = ChoiceButtons.Num();
			UIhButton* Card = Build.Button(FText::GetEmpty(), EIhButtonLook::Card);
			Card->SetFixedWidth(250.f);
			Card->OnClicked().AddWeakLambda(this, [this, Index]() { ChooseBirth(Index); });
			BirthChoiceList->AddChild(Card);
			if (UHorizontalBoxSlot* CardSlot = Cast<UHorizontalBoxSlot>(Card->Slot))
			{
				CardSlot->SetPadding(FMargin(8.f, 0.f));
				CardSlot->SetVerticalAlignment(VAlign_Fill);
			}
			ChoiceButtons.Add(Card);
		}
		for (int32 i = 0; i < ChoiceButtons.Num(); ++i)
		{
			UIhButton* Card = ChoiceButtons[i].Get();
			if (!Card)
			{
				continue;
			}
			const bool bShow = Choices.IsValidIndex(i);
			Card->SetVisibility(bShow ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
			if (!bShow)
			{
				continue;
			}
			const FIHBirthChoiceView& C = Choices[i];
			TArray<FString> Lines;
			Lines.Add(C.FatherName.IsEmpty()
				? FString::Printf(TEXT("%s %s"), *LOCTEXT("ChoiceMother", "Mother:").ToString(), *C.MotherName)
				: FString::Printf(TEXT("%s %s & %s"), *LOCTEXT("ChoiceParents", "Parents:").ToString(), *C.MotherName, *C.FatherName));
			if (!C.HomeName.IsEmpty())
			{
				Lines.Add(FString::Printf(TEXT("%s %s"), *LOCTEXT("ChoiceHome", "Home:").ToString(), *C.HomeName));
			}
			if (C.DueInDays > 0)
			{
				Lines.Add(FText::Format(LOCTEXT("ChoiceDue", "Due in {0} days"), FText::AsNumber(C.DueInDays)).ToString());
			}
			if (C.bPastLifeHome)
			{
				Lines.Add(LOCTEXT("ChoicePastHome", "A roof you lived under before.").ToString());
			}
			if (C.bYourBlood)
			{
				Lines.Add(LOCTEXT("ChoiceBlood", "She descends from a past self.").ToString());
			}
			Card->SetLabel(FText::FromString(C.Family.IsEmpty() ? C.MotherName : C.Family));
			Card->SetHint(FText::FromString(FString::Join(Lines, TEXT("\n"))));
			Card->SetEchoAccent(C.bPastLifeHome || C.bYourBlood);
		}
		IhScreensImpl::ShowIf(BirthChoicePanel, bChoiceOpen);
		IhScreensImpl::ShowIf(ContinueButton, !bChoiceOpen, ESlateVisibility::Visible);
		if (bChoiceOpen && ChoiceButtons.Num() > 0 && ChoiceButtons[0].IsValid())
		{
			ChoiceButtons[0]->SetFocus();
		}
	}
	OnBirthChoicesShown(Choices, ShouldReduceMotion());
}

void UIhTimeSkipScreen::ChooseBirth(int32 Index)
{
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		if (UI->IsAwaitingBirthChoice())
		{
			UI->ChooseBirth(Index);
		}
	}
	HideBirthChoices();
}

void UIhTimeSkipScreen::HideBirthChoices()
{
	bChoiceOpen = false;
	IhScreensImpl::ShowIf(BirthChoicePanel, false);
	IhScreensImpl::ShowIf(ContinueButton, true, ESlateVisibility::Visible);
}

bool UIhTimeSkipScreen::NativeOnHandleBackAction()
{
	if (bChoiceOpen)
	{
		ChooseBirth(INDEX_NONE);
		return true;
	}
	if (bCinematicMode)
	{
		// Back skips ahead where it can; it never closes the screen under the cinematic.
		SkipCinematic();
		return true;
	}
	// On the card, Esc is Continue (OnContinueRequested fires for designer layouts too).
	HandleContinue();
	return true;
}

void UIhTimeSkipScreen::HandleContinue()
{
	if (bChoiceOpen)
	{
		return; // the choice comes first (or "Leave it to fate")
	}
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
	if (ContinueButton)
	{
		ContinueButton->OnClicked().AddUObject(this, &UIhRebirthScreen::HandleContinue);
		SetDefaultFocus(ContinueButton);
	}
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
	SetTextIf(LifeText, Rebirth.LifeNumber > 0 ? FText::Format(LOCTEXT("RebirthLife", "Life {0}"), FText::AsNumber(Rebirth.LifeNumber)) : FText::GetEmpty());
	SetTextIf(CausalText, Rebirth.bCausalLoop ? Rebirth.CausalTitle : FText::GetEmpty());
	IhScreensImpl::ShowIf(CausalText, Rebirth.bCausalLoop && !Rebirth.CausalTitle.IsEmpty(), ESlateVisibility::HitTestInvisible);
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
	if (AchievementList && WidgetTree)
	{
		// Two cards a row; rows and cards are pooled.
		FIhLayoutBuilder Build(*this, *WidgetTree);
		while (Cards.Num() < All.Num())
		{
			UHorizontalBox* Row = nullptr;
			if (Cards.Num() % 2 == 0)
			{
				Row = Build.HBox();
				IhSlot::V(AchievementList, Row, FMargin(0.f, 0.f, 0.f, 10.f));
			}
			else
			{
				Row = Cast<UHorizontalBox>(Cards.Last().Root->GetParent());
			}
			FIhCardRow Card = IhRows::MakeCard(Build);
			if (Row)
			{
				IhSlot::H(Row, Card.Root.Get(), FMargin(0.f, 0.f, Cards.Num() % 2 == 0 ? 10.f : 0.f, 0.f), VAlign_Fill, 1.f);
			}
			Cards.Add(Card);
		}
		static const FText Categories[] = {
			LOCTEXT("AchLife", "Life"), LOCTEXT("AchLegacy", "Legacy"), LOCTEXT("AchKnowledge", "Knowledge"),
			LOCTEXT("AchLoop", "Causal loop"), LOCTEXT("AchTown", "Town fate") };
		for (int32 i = 0; i < Cards.Num(); ++i)
		{
			FIhCardRow& Card = Cards[i];
			const bool bShow = All.IsValidIndex(i);
			// Keep the grid's last odd cell: hide only the content.
			if (UBorder* Root = Card.Root.Get())
			{
				Root->SetVisibility(bShow ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden);
			}
			if (!bShow)
			{
				continue;
			}
			const FIhAchievementVM& A = All[i];
			const bool bSecret = A.bHidden && !A.bEarned;
			const uint8 Cat = FMath::Min<uint8>(static_cast<uint8>(A.Category), 4);
			IhScreensImpl::SetText(Card.Tag, FText::Format(LOCTEXT("AchTag", "{0} · {1}"), Categories[Cat],
				A.bEarned ? LOCTEXT("AchEarned", "earned") : LOCTEXT("AchNotYet", "not yet")));
			IhScreensImpl::SetText(Card.Title, bSecret ? LOCTEXT("AchSecret", "???") : A.Name);
			IhScreensImpl::SetText(Card.Body, bSecret ? LOCTEXT("AchSecretBody", "Hidden until it happens.") : A.Description);
			SetTextTone(Card.Tag.Get(), A.bEarned ? EIhTone::Echo : EIhTone::Muted);
			SetTextTone(Card.Title.Get(), A.bEarned ? EIhTone::PanelText : EIhTone::Muted);
			SetBoxTone(Card.Root.Get(), EIhTone::PanelRaised, A.bEarned ? 1.f : 0.55f,
				A.bEarned ? EIhTone::Echo : EIhTone::Clear, A.bEarned ? 1.f : 0.f);
		}
	}
	OnAchievementsShown(All, Earned, All.Num());
}

// --- Settings ----------------------------------------------------------------------------------------

namespace IhScreensImpl
{
	// The on/off rows of the code-built Settings screen (FIhToggleRow::Field).
	static bool FIhAccessibility::* const ToggleFields[] = {
		&FIhAccessibility::bHighContrast,
		&FIhAccessibility::bReduceMotion,
		&FIhAccessibility::bPlainNotebookFont,
		&FIhAccessibility::bSubtitles,
		&FIhAccessibility::bHoldToToggle,
		&FIhAccessibility::bNarration,
		&FIhAccessibility::bAutoPauseOnImportant,
		&FIhAccessibility::bFlashingOff,
	};
}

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
	if (CloseButton) { CloseButton->OnClicked().AddUObject(this, &UIhSettingsScreen::HandleClose); }
	if (ResetButton) { ResetButton->OnClicked().AddUObject(this, &UIhSettingsScreen::ResetToDefaults); }
	for (int32 i = 0; i < ToggleRows.Num(); ++i)
	{
		if (UIhButton* B = ToggleRows[i].Button.Get())
		{
			B->OnClicked().AddWeakLambda(this, [this, i]() { Toggle(i); });
		}
	}
}

void UIhSettingsScreen::NativeOnActivated()
{
	Super::NativeOnActivated();
	RevertEdits();
}

void UIhSettingsScreen::RevertEdits()
{
	Edited = GetDefault<UIhAccessibilitySettings>()->GetSettings();
	bDiscardArmed = false;
	PushToWidgets();
	OnSettingsShown(Edited);
}

void UIhSettingsScreen::SetEdited(const FIhAccessibility& Settings)
{
	Edited = Settings;
	MarkEdited();
}

void UIhSettingsScreen::ApplyEdits()
{
	GetMutableDefault<UIhAccessibilitySettings>()->SetSettings(Edited);
	Edited = GetDefault<UIhAccessibilitySettings>()->GetSettings(); // clamped
	bDiscardArmed = false;
	PushToWidgets();
}

void UIhSettingsScreen::ResetToDefaults()
{
	// The shipped defaults, as an edit: Apply still saves them.
	Edited = IhUI::Convert(ih::ui::AccessibilitySettings{});
	MarkEdited();
}

void UIhSettingsScreen::MarkEdited()
{
	bDiscardArmed = false;
	PushToWidgets();
}

bool UIhSettingsScreen::NativeOnHandleBackAction()
{
	const ih::ui::AccessibilitySettings Applied = IhUI::ToCore(GetDefault<UIhAccessibilitySettings>()->GetSettings());
	if (!ih::ui::settingsBackLeaves(Applied, IhUI::ToCore(Edited), bDiscardArmed))
	{
		// Unapplied edits: stay once and say so.
		bDiscardArmed = true;
		PushToWidgets();
		return true;
	}
	return Super::NativeOnHandleBackAction();
}

void UIhSettingsScreen::HandleClose()
{
	// The Back button behaves like Esc (RequestBack runs NativeOnHandleBackAction first).
	RequestBack();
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
	IhScreensImpl::SetText(TextScaleValue, FText::Format(LOCTEXT("ScaleValue", "{0}%"), FText::AsNumber(FMath::RoundToInt(Edited.TextScale * 100.f))));
	IhScreensImpl::SetText(UIScaleValue, FText::Format(LOCTEXT("ScaleValue", "{0}%"), FText::AsNumber(FMath::RoundToInt(Edited.UIScale * 100.f))));
	for (const FIhToggleRow& Row : ToggleRows)
	{
		UIhButton* B = Row.Button.Get();
		if (B && Row.Field >= 0 && Row.Field < static_cast<int32>(UE_ARRAY_COUNT(IhScreensImpl::ToggleFields)))
		{
			const bool bOn = Edited.*(IhScreensImpl::ToggleFields[Row.Field]);
			B->SetLabel(bOn ? LOCTEXT("ToggleOn", "On") : LOCTEXT("ToggleOff", "Off"));
			B->SetActive(bOn);
		}
	}
	const ih::ui::AccessibilitySettings Applied = IhUI::ToCore(GetDefault<UIhAccessibilitySettings>()->GetSettings());
	const ih::ui::SettingsStatusVM EditStatus = ih::ui::settingsStatus(Applied, IhUI::ToCore(Edited), bDiscardArmed);
	bDiscardArmed = EditStatus.discardArmed;
	IhScreensImpl::SetTextIf(StatusText, IhUI::ToText(EditStatus.status));
	if (UIhButton* ApplyBtn = Cast<UIhButton>(ApplyButton.Get()))
	{
		ApplyBtn->SetDimmed(!EditStatus.applyEnabled);
		ApplyBtn->SetActive(EditStatus.applyEnabled);
	}
	if (UIhButton* ResetBtn = Cast<UIhButton>(ResetButton.Get()))
	{
		ResetBtn->SetDimmed(!EditStatus.resetEnabled);
	}
	// Apply / Reset just dimmed under keyboard or gamepad focus: move focus to Back.
	const bool bApplyLost = ApplyButton && !EditStatus.applyEnabled && ApplyButton->HasAnyUserFocus();
	const bool bResetLost = ResetButton && !EditStatus.resetEnabled && ResetButton->HasAnyUserFocus();
	if ((bApplyLost || bResetLost) && CloseButton)
	{
		CloseButton->SetFocus();
	}
}

void UIhSettingsScreen::StepTextScale(float Delta)
{
	Edited.TextScale = FMath::Clamp(FMath::RoundToFloat((Edited.TextScale + Delta) * 20.f) / 20.f, ih::ui::kMinTextScale, ih::ui::kMaxTextScale);
	MarkEdited();
}

void UIhSettingsScreen::StepUIScale(float Delta)
{
	Edited.UIScale = FMath::Clamp(FMath::RoundToFloat((Edited.UIScale + Delta) * 20.f) / 20.f, ih::ui::kMinUiScale, ih::ui::kMaxUiScale);
	MarkEdited();
}

void UIhSettingsScreen::Toggle(int32 Row)
{
	if (ToggleRows.IsValidIndex(Row))
	{
		const int32 Field = ToggleRows[Row].Field;
		if (Field >= 0 && Field < static_cast<int32>(UE_ARRAY_COUNT(IhScreensImpl::ToggleFields)))
		{
			bool& Value = Edited.*(IhScreensImpl::ToggleFields[Field]);
			Value = !Value;
			MarkEdited();
		}
	}
}

void UIhSettingsScreen::CyclePalette()
{
	Edited.Palette = static_cast<EIhColorSafePalette>((static_cast<uint8>(Edited.Palette) + 1) % 4);
	MarkEdited();
}

// Designer widgets (sliders, check boxes): MarkEdited re-pushes values, which
// these widgets don't echo back as changes (SetValue / SetIsChecked fire nothing).
void UIhSettingsScreen::HandleTextScale(float Value) { Edited.TextScale = Value; MarkEdited(); }
void UIhSettingsScreen::HandleUIScale(float Value) { Edited.UIScale = Value; MarkEdited(); }
void UIhSettingsScreen::HandleHighContrast(bool bChecked) { Edited.bHighContrast = bChecked; MarkEdited(); }
void UIhSettingsScreen::HandleReduceMotion(bool bChecked) { Edited.bReduceMotion = bChecked; MarkEdited(); }
void UIhSettingsScreen::HandlePlainNotebookFont(bool bChecked) { Edited.bPlainNotebookFont = bChecked; MarkEdited(); }
void UIhSettingsScreen::HandleSubtitles(bool bChecked) { Edited.bSubtitles = bChecked; MarkEdited(); }
void UIhSettingsScreen::HandleHoldToToggle(bool bChecked) { Edited.bHoldToToggle = bChecked; MarkEdited(); }
void UIhSettingsScreen::HandleNarration(bool bChecked) { Edited.bNarration = bChecked; MarkEdited(); }
void UIhSettingsScreen::HandleAutoPause(bool bChecked) { Edited.bAutoPauseOnImportant = bChecked; MarkEdited(); }
void UIhSettingsScreen::HandleFlashingOff(bool bChecked) { Edited.bFlashingOff = bChecked; MarkEdited(); }

#undef LOCTEXT_NAMESPACE
