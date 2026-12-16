#include "IhActivatableScreen.h"

#include "Blueprint/WidgetTree.h"
#include "Components/PanelWidget.h"
#include "Engine/GameInstance.h"
#include "IhAccessibilitySettings.h"
#include "IhButton.h"
#include "IhUISettings.h"
#include "IhUIStyle.h"
#include "IhUISubsystem.h"
#include "IhUITheme.h"
#include "InputCoreTypes.h"

UIhActivatableScreen::UIhActivatableScreen(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

TOptional<FUIInputConfig> UIhActivatableScreen::GetDesiredInputConfig() const
{
	switch (InputMode)
	{
	case EIhScreenInputMode::Game:
		return FUIInputConfig(ECommonInputMode::Game, GameMouseCaptureMode);
	case EIhScreenInputMode::All:
		return FUIInputConfig(ECommonInputMode::All, GameMouseCaptureMode);
	case EIhScreenInputMode::Menu:
		return FUIInputConfig(ECommonInputMode::Menu, EMouseCaptureMode::NoCapture);
	}
	return TOptional<FUIInputConfig>();
}

FReply UIhActivatableScreen::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	// With CommonUI routing but no default back action, a Menu screen keeps
	// keys away from Enhanced Input, so the UI's IA_UI_Back can't fire: the
	// focused screen takes Esc / gamepad B itself. Handled keys never reach
	// the viewport, so this can't step back twice.
	// Back goes to the top screen, not to whichever one holds focus.
	const FKey Key = InKeyEvent.GetKey();
	if (bWantsBack && !bIsBackHandler && (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right) &&
		!InKeyEvent.IsRepeat())
	{
		UIhUISubsystem* UI = GetUISubsystem();
		if (UI ? UI->RequestBackOnTop() : RequestBack())
		{
			return FReply::Handled();
		}
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

UIhUISubsystem* UIhActivatableScreen::GetUISubsystem() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	return GameInstance ? GameInstance->GetSubsystem<UIhUISubsystem>() : nullptr;
}

bool UIhActivatableScreen::ShouldReduceMotion() const
{
	return GetDefault<UIhAccessibilitySettings>()->GetSettings().bReduceMotion;
}

void UIhActivatableScreen::NativeOnInitialized()
{
	// Code-first layout: only when nothing (no Widget Blueprint tree) provided
	// one. An empty root panel (the default canvas some editor versions give a
	// new Widget Blueprint) counts as nothing.
	if (WidgetTree && !IsDesignTime())
	{
		const UPanelWidget* RootPanel = Cast<UPanelWidget>(WidgetTree->RootWidget);
		if (RootPanel && RootPanel->GetChildrenCount() == 0)
		{
			WidgetTree->RootWidget = nullptr;
		}
	}
	if (WidgetTree && !WidgetTree->RootWidget && !IsDesignTime())
	{
		FIhLayoutBuilder Build(*this, *WidgetTree);
		BuildCodeLayout(Build);
		bCodeLayout = WidgetTree->RootWidget != nullptr;
		if (bCodeLayout)
		{
			RestyleCodeLayout();
		}
	}
	// CommonUI's back binding needs both CommonGameViewportClient and a default
	// back action in CommonInputSettings. Without either, the UI subsystem's own
	// Enhanced Input back action calls RequestBack instead (and CommonUI doesn't
	// log "Cannot create action binding ... no action provided").
	bWantsBack = bIsBackHandler;
	// Menus stay in the focus path when their empty space is clicked, so Esc /
	// gamepad B still reach NativeOnKeyDown (CommonUI's Menu mode keeps keys
	// from Enhanced Input). The HUD never takes focus.
	if (InputMode != EIhScreenInputMode::Game)
	{
		SetIsFocusable(true);
	}
	if (bIsBackHandler && !UIhUISubsystem::UsesCommonUIBack(this))
	{
		bIsBackHandler = false;
	}
	Super::NativeOnInitialized();
}

UWidget* UIhActivatableScreen::NativeGetDesiredFocusTarget() const
{
	if (UWidget* FromBlueprint = Super::NativeGetDesiredFocusTarget())
	{
		return FromBlueprint;
	}
	if (UWidget* Preferred = DefaultFocus.Get())
	{
		if (Preferred->IsVisible() && Preferred->GetIsEnabled())
		{
			return Preferred;
		}
	}
	// The HUD never takes keyboard focus: the town keeps the keys.
	if (InputMode == EIhScreenInputMode::Game)
	{
		return nullptr;
	}
	for (const TWeakObjectPtr<UIhButton>& B : StyledButtons)
	{
		UIhButton* Button = B.Get();
		if (Button && Button->IsVisible() && Button->GetIsEnabled())
		{
			return Button;
		}
	}
	// No button: the screen itself holds focus, so back keys still reach it.
	return const_cast<UIhActivatableScreen*>(this);
}

bool UIhActivatableScreen::RequestBack()
{
	if (!IsActivated())
	{
		return false;
	}
	// Screens that step back inside themselves (the wheel's topic list) say so here.
	if (NativeOnHandleBackAction())
	{
		return true;
	}
	if (bWantsBack)
	{
		DeactivateWidget();
		return true;
	}
	return false;
}

void UIhActivatableScreen::NativeOnActivated()
{
	Super::NativeOnActivated();
	UIhUISubsystem* UI = GetUISubsystem();
	if (bPausesGame && !bHoldsPause && UI)
	{
		UI->PushPause();
		bHoldsPause = true;
	}
	if (bCodeLayout)
	{
		if (UI)
		{
			UI->OnAccessibilityChanged.AddUniqueDynamic(this, &UIhActivatableScreen::HandleAccessibilityChanged);
		}
		RestyleCodeLayout();
	}
	if (UI)
	{
		UI->NotifyScreenActive(this, true);
	}
	PlayIntro(ShouldReduceMotion());
}

void UIhActivatableScreen::NativeOnDeactivated()
{
	UIhUISubsystem* UI = GetUISubsystem();
	if (bHoldsPause)
	{
		if (UI)
		{
			UI->PopPause();
		}
		bHoldsPause = false;
	}
	if (UI)
	{
		UI->OnAccessibilityChanged.RemoveDynamic(this, &UIhActivatableScreen::HandleAccessibilityChanged);
	}
	PlayOutro(ShouldReduceMotion());
	Super::NativeOnDeactivated();
	if (UI)
	{
		UI->NotifyScreenActive(this, false);
	}
}

void UIhActivatableScreen::HandleAccessibilityChanged()
{
	RestyleCodeLayout();
}

FIhPalette UIhActivatableScreen::GetPalette() const
{
	return IhStyle::Palette(this);
}

UIhUITheme* UIhActivatableScreen::GetTheme() const
{
	return IhStyle::Theme(this);
}

// --- style registry ---------------------------------------------------------------

void UIhActivatableScreen::RegisterText(UTextBlock* Text, EIhFontRole Role, float Size, FName Weight, EIhTone Tone, float Alpha)
{
	if (!Text)
	{
		return;
	}
	FIhStyledText& E = StyledTexts.AddDefaulted_GetRef();
	E.Widget = Text;
	E.Role = Role;
	E.Size = Size;
	E.Weight = Weight;
	E.Tone = Tone;
	E.Alpha = Alpha;
	ApplyText(E, GetPalette(), GetTheme());
}

void UIhActivatableScreen::RegisterBox(UBorder* Box, EIhTone Fill, float Radius, float Alpha, EIhTone Outline, float OutlineWidth)
{
	if (!Box)
	{
		return;
	}
	FIhStyledBox& E = StyledBoxes.AddDefaulted_GetRef();
	E.Widget = Box;
	E.Fill = Fill;
	E.Radius = Radius;
	E.Alpha = Alpha;
	E.Outline = Outline;
	E.OutlineWidth = OutlineWidth;
	ApplyBox(E, GetPalette());
}

void UIhActivatableScreen::RegisterButton(UIhButton* Button)
{
	if (Button)
	{
		StyledButtons.Add(Button);
	}
}

void UIhActivatableScreen::SetTextTone(UTextBlock* Text, EIhTone Tone, float Alpha)
{
	if (!Text)
	{
		return;
	}
	for (FIhStyledText& E : StyledTexts)
	{
		if (E.Widget.Get() == Text)
		{
			if (E.Tone != Tone || E.Alpha != Alpha)
			{
				E.Tone = Tone;
				E.Alpha = Alpha;
				Text->SetColorAndOpacity(FSlateColor(IhStyle::Tone(GetPalette(), Tone, Alpha)));
			}
			return;
		}
	}
}

void UIhActivatableScreen::SetBoxTone(UBorder* Box, EIhTone Fill, float Alpha, EIhTone Outline, float OutlineWidth)
{
	if (!Box)
	{
		return;
	}
	for (FIhStyledBox& E : StyledBoxes)
	{
		if (E.Widget.Get() == Box)
		{
			if (E.Fill != Fill || E.Alpha != Alpha || E.Outline != Outline || E.OutlineWidth != OutlineWidth)
			{
				E.Fill = Fill;
				E.Alpha = Alpha;
				E.Outline = Outline;
				E.OutlineWidth = OutlineWidth;
				ApplyBox(E, GetPalette());
			}
			return;
		}
	}
}

void UIhActivatableScreen::ApplyText(const FIhStyledText& E, const FIhPalette& Palette, UIhUITheme* Theme) const
{
	if (UTextBlock* Text = E.Widget.Get())
	{
		if (Theme)
		{
			Text->SetFont(Theme->MakeFont(E.Role, E.Size, E.Weight));
		}
		Text->SetColorAndOpacity(FSlateColor(IhStyle::Tone(Palette, E.Tone, E.Alpha)));
	}
}

void UIhActivatableScreen::ApplyBox(const FIhStyledBox& E, const FIhPalette& Palette) const
{
	if (UBorder* Box = E.Widget.Get())
	{
		Box->SetBrush(IhStyle::Rounded(IhStyle::Tone(Palette, E.Fill, E.Alpha), E.Radius,
			IhStyle::Tone(Palette, E.Outline), E.OutlineWidth));
	}
}

void UIhActivatableScreen::RestyleCodeLayout()
{
	const FIhPalette Palette = GetPalette();
	UIhUITheme* Theme = GetTheme();
	StyledTexts.RemoveAll([](const FIhStyledText& E) { return !E.Widget.IsValid(); });
	StyledBoxes.RemoveAll([](const FIhStyledBox& E) { return !E.Widget.IsValid(); });
	StyledButtons.RemoveAll([](const TWeakObjectPtr<UIhButton>& B) { return !B.IsValid(); });
	for (const FIhStyledText& E : StyledTexts)
	{
		ApplyText(E, Palette, Theme);
	}
	for (const FIhStyledBox& E : StyledBoxes)
	{
		ApplyBox(E, Palette);
	}
	for (const TWeakObjectPtr<UIhButton>& B : StyledButtons)
	{
		B->Restyle();
	}
}
