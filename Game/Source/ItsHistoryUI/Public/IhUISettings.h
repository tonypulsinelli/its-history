// Project Settings > Game > It's History UI. Which Widget Blueprints the UI
// subsystem pushes for each screen. Defaults point at the UI studio's content
// folder (Game/Content/ItsHistory/UI/, made by Game/Scripts/ith_ui_widgets.py).
// A WBP_* that exists wins; an unset or missing one falls back to the native
// C++ class, which builds the designed layout in code, so the UI is up even
// with no assets at all.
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
	UPROPERTY(Config, EditAnywhere, Category = "Screens")
	TSoftClassPtr<UIhActivatableScreen> TitleScreenClass;
	UPROPERTY(Config, EditAnywhere, Category = "Screens")
	TSoftClassPtr<UIhActivatableScreen> NewRunScreenClass;
	UPROPERTY(Config, EditAnywhere, Category = "Screens")
	TSoftClassPtr<UIhActivatableScreen> BuildBuyScreenClass;
	UPROPERTY(Config, EditAnywhere, Category = "Screens")
	TSoftClassPtr<UIhActivatableScreen> GameplayCardScreenClass;
	UPROPERTY(Config, EditAnywhere, Category = "Screens")
	TSoftClassPtr<UIhActivatableScreen> DayScreenClass;

	// The HUD's "nearby" list and echo panel: characters and past-life homes
	// within this distance of the player's character (cm).
	UPROPERTY(Config, EditAnywhere, Category = "HUD", meta = (ClampMin = "100"))
	float NearbyRadiusCm = 1500.f;
	// QA-27: the player is "at" a building (its indoor people count as nearby) within
	// this distance of the building's centre: a 9 m house's corner is about 6.4 m out.
	UPROPERTY(Config, EditAnywhere, Category = "HUD", meta = (ClampMin = "100"))
	float NearbyAtBuildingCm = 750.f;

	// Colours and fonts (DA_IH_UITheme). Unset or missing: code tokens, and the
	// fonts from /Game/ItsHistory/UI/Fonts or SourceArt/UI/Fonts (UIhUITheme::MakeFont).
	UPROPERTY(Config, EditAnywhere, Category = "Theme")
	TSoftObjectPtr<UIhUITheme> Theme;
};
