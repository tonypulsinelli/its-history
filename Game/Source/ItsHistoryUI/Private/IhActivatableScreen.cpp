#include "IhActivatableScreen.h"

#include "Engine/GameInstance.h"
#include "IhAccessibilitySettings.h"
#include "IhUISubsystem.h"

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

UIhUISubsystem* UIhActivatableScreen::GetUISubsystem() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	return GameInstance ? GameInstance->GetSubsystem<UIhUISubsystem>() : nullptr;
}

bool UIhActivatableScreen::ShouldReduceMotion() const
{
	return GetDefault<UIhAccessibilitySettings>()->GetSettings().bReduceMotion;
}

void UIhActivatableScreen::NativeOnActivated()
{
	Super::NativeOnActivated();
	if (bPausesGame && !bHoldsPause)
	{
		if (UIhUISubsystem* UI = GetUISubsystem())
		{
			UI->PushPause();
			bHoldsPause = true;
		}
	}
	PlayIntro(ShouldReduceMotion());
}

void UIhActivatableScreen::NativeOnDeactivated()
{
	if (bHoldsPause)
	{
		if (UIhUISubsystem* UI = GetUISubsystem())
		{
			UI->PopPause();
		}
		bHoldsPause = false;
	}
	PlayOutro(ShouldReduceMotion());
	Super::NativeOnDeactivated();
}
