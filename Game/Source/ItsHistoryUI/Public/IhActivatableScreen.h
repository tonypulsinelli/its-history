// Base for every It's History screen: input mode, optional pause, and
// Blueprint hooks for intro/outro animations (skipped when Reduce Motion is on).
#pragma once

#include "CommonActivatableWidget.h"
#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"

#include "IhActivatableScreen.generated.h"

class UIhUISubsystem;

UENUM(BlueprintType)
enum class EIhScreenInputMode : uint8
{
	Game, // the HUD: world gets input, UI only where clicked
	Menu, // menus and the wheel: UI gets input
	All,  // both
};

UCLASS(Abstract, meta = (DisplayName = "It's History Screen"))
class ITSHISTORYUI_API UIhActivatableScreen : public UCommonActivatableWidget
{
	GENERATED_BODY()

public:
	UIhActivatableScreen(const FObjectInitializer& ObjectInitializer);

	virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;

	UFUNCTION(BlueprintPure, Category = "It's History|UI")
	UIhUISubsystem* GetUISubsystem() const;

	UFUNCTION(BlueprintPure, Category = "It's History|UI")
	bool ShouldReduceMotion() const;

protected:
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;

	// Play the intro (Reduce Motion: snap to the end state instead).
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History|Animation")
	void PlayIntro(bool bReduceMotion);

	UFUNCTION(BlueprintImplementableEvent, Category = "It's History|Animation")
	void PlayOutro(bool bReduceMotion);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "It's History|Input")
	EIhScreenInputMode InputMode = EIhScreenInputMode::Menu;

	UPROPERTY(EditDefaultsOnly, Category = "It's History|Input")
	EMouseCaptureMode GameMouseCaptureMode = EMouseCaptureMode::CaptureDuringMouseDown;

	// Pauses the sim clock while this screen is active.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "It's History|Input")
	bool bPausesGame = false;

private:
	bool bHoldsPause = false;
};
