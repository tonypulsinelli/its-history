// Accessibility settings, saved per user in GameUserSettings.ini as one
// key=value line written by ih::ui::serialise (stable, locale-independent).
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "IhUITypes.h"

#include "IhAccessibilitySettings.generated.h"

UCLASS(Config = GameUserSettings, meta = (DisplayName = "It's History Accessibility"))
class ITSHISTORYUI_API UIhAccessibilitySettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	// The parsed, clamped settings.
	UFUNCTION(BlueprintPure, Category = "It's History|Accessibility")
	FIhAccessibility GetSettings() const;

	// Clamps, saves to GameUserSettings and applies.
	UFUNCTION(BlueprintCallable, Category = "It's History|Accessibility")
	void SetSettings(const FIhAccessibility& NewSettings);

	// Applies what can be applied globally (UI scale). Text scale and palette
	// are read by UIhUITheme::GetFont / GetActivePalette.
	UFUNCTION(BlueprintCallable, Category = "It's History|Accessibility")
	void Apply() const;

	UFUNCTION(BlueprintPure, Category = "It's History|Accessibility")
	static UIhAccessibilitySettings* GetIhAccessibilitySettings();

	// Fired after SetSettings. UIhUISubsystem re-broadcasts it to Blueprint.
	FSimpleMulticastDelegate OnChanged;

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

private:
	// "autoPauseOnImportant=1;colorSafePalette=Off;...;version=1"
	UPROPERTY(Config, VisibleAnywhere, Category = "Accessibility")
	FString Serialized;
};
