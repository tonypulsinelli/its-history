// Project Settings > Game > It's History UI. Which Widget Blueprints the UI
// subsystem pushes for each screen. Defaults point at the UI studio's content
// folder (Game/Content/ItsHistory/UI/), so nothing needs configuring once the
// WBP_* assets exist; an unset or missing class simply means "no screen" and
// Slice's placeholder canvas HUD keeps drawing.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "UObject/SoftObjectPtr.h"

#include "IhUISettings.generated.h"

class UIhActivatableScreen;
class UIhPrimaryLayout;
class UIhUITheme;

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "It's History UI"))
class ITSHISTORYUI_API UIhUISettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UIhUISettings();
	virtual FName GetCategoryName() const override { return TEXT("Game"); }
	static const UIhUISettings* Get() { return GetDefault<UIhUISettings>(); }

	// Create the layout and HUD automatically for the first local player when a
	// run starts. Off: call UIhUISubsystem::CreatePrimaryLayout yourself.
	UPROPERTY(Config, EditAnywhere, Category = "Layout")
	bool bAutoCreateLayout = true;

	// Push the death, time-skip and rebirth screens on the life beats, and the
	// wheel when the player focuses a person or building.
	UPROPERTY(Config, EditAnywhere, Category = "Layout")
	bool bAutoScreens = true;

	// Add the UI's Enhanced Input mapping context (priority 1, above Slice's 0).
	UPROPERTY(Config, EditAnywhere, Category = "Input")
	bool bAddInputMappingContext = true;

	UPROPERTY(Config, EditAnywhere, Category = "Input")
	int32 InputMappingPriority = 1;

	UPROPERTY(Config, EditAnywhere, Category = "Layout")
	TSoftClassPtr<UIhPrimaryLayout> PrimaryLayoutClass;

	UPROPERTY(Config, EditAnywhere, Category = "Screens")
	TSoftClassPtr<UIhActivatableScreen> HudScreenClass;
	UPROPERTY(Config, EditAnywhere, Category = "Screens")
	TSoftClassPtr<UIhActivatableScreen> WheelScreenClass;
	UPROPERTY(Config, EditAnywhere, Category = "Screens")
	TSoftClassPtr<UIhActivatableScreen> NotebookScreenClass;
	UPROPERTY(Config, EditAnywhere, Category = "Screens")
	TSoftClassPtr<UIhActivatableScreen> LifeOverviewScreenClass;
	UPROPERTY(Config, EditAnywhere, Category = "Screens")
	TSoftClassPtr<UIhActivatableScreen> DeathScreenClass;
	UPROPERTY(Config, EditAnywhere, Category = "Screens")
	TSoftClassPtr<UIhActivatableScreen> TimeSkipScreenClass;
	UPROPERTY(Config, EditAnywhere, Category = "Screens")
	TSoftClassPtr<UIhActivatableScreen> RebirthScreenClass;
	UPROPERTY(Config, EditAnywhere, Category = "Screens")
	TSoftClassPtr<UIhActivatableScreen> AchievementsScreenClass;
	UPROPERTY(Config, EditAnywhere, Category = "Screens")
	TSoftClassPtr<UIhActivatableScreen> SettingsScreenClass;

	// Colours and fonts (DA_UITheme). Unset: code tokens and engine fonts.
	UPROPERTY(Config, EditAnywhere, Category = "Theme")
	TSoftObjectPtr<UIhUITheme> Theme;
};
