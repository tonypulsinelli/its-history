// Root widget: four CommonUI stacks, bottom to top. WBP_PrimaryLayout must
// contain UCommonActivatableWidgetStack widgets with exactly these names.
#pragma once

#include "CommonUserWidget.h"
#include "CoreMinimal.h"

#include "IhPrimaryLayout.generated.h"

class UCommonActivatableWidget;
class UCommonActivatableWidgetStack;

UENUM(BlueprintType)
enum class EIhUILayer : uint8
{
	Game,     // HUD
	GameMenu, // wheel, people, notebook (the game keeps running unless the screen pauses)
	Menu,     // title, settings, achievements, death, time-skip, rebirth
	Modal,    // confirmations
};

UCLASS(Abstract, meta = (DisplayName = "It's History Primary Layout"))
class ITSHISTORYUI_API UIhPrimaryLayout : public UCommonUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "It's History|UI", meta = (DeterminesOutputType = "ScreenClass"))
	UCommonActivatableWidget* PushScreen(EIhUILayer Layer, TSubclassOf<UCommonActivatableWidget> ScreenClass);

	UFUNCTION(BlueprintCallable, Category = "It's History|UI")
	void PopScreen(UCommonActivatableWidget* Screen);

	UFUNCTION(BlueprintCallable, Category = "It's History|UI")
	void ClearLayer(EIhUILayer Layer);

	UFUNCTION(BlueprintPure, Category = "It's History|UI")
	UCommonActivatableWidgetStack* GetLayer(EIhUILayer Layer) const;

protected:
	UPROPERTY(BlueprintReadOnly, Category = "It's History|UI", meta = (BindWidget))
	TObjectPtr<UCommonActivatableWidgetStack> GameLayer;

	UPROPERTY(BlueprintReadOnly, Category = "It's History|UI", meta = (BindWidget))
	TObjectPtr<UCommonActivatableWidgetStack> GameMenuLayer;

	UPROPERTY(BlueprintReadOnly, Category = "It's History|UI", meta = (BindWidget))
	TObjectPtr<UCommonActivatableWidgetStack> MenuLayer;

	UPROPERTY(BlueprintReadOnly, Category = "It's History|UI", meta = (BindWidget))
	TObjectPtr<UCommonActivatableWidgetStack> ModalLayer;
};
