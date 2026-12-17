// Root widget: four CommonUI stacks, bottom to top. A WBP_PrimaryLayout with
// its own tree should contain UCommonActivatableWidgetStack widgets with
// exactly these names; with an empty tree (or no WBP at all) the layout
// builds the four stacks itself, full screen, in this order.
#pragma once

#include "CommonUserWidget.h"
#include "CoreMinimal.h"

#include "IhPrimaryLayout.generated.h"

class UCommonActivatableWidget;
class UCommonActivatableWidgetStack;
class UOverlay;
class USizeBox;
class UTextBlock;

UENUM(BlueprintType)
enum class EIhUILayer : uint8
{
	Game,     // HUD
	GameMenu, // wheel, people, notebook (the game keeps running unless the screen pauses)
	Menu,     // title, settings, achievements, death, time-skip, rebirth
	Modal,    // confirmations
};

UCLASS(meta = (DisplayName = "It's History Primary Layout"))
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
	virtual void NativeOnInitialized() override;
	// Polls Cinematics' scenes for the letterbox bars and the milestone line (UI-20).
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	void ApplySceneBars(float Weight, const FText& Line);

	// Letterbox bars over the game and its panels, under the menus (code-built
	// layout only): each bar is 12% of the screen's height at weight 1.
	UPROPERTY(Transient) TObjectPtr<UOverlay> SceneBars;
	UPROPERTY(Transient) TObjectPtr<USizeBox> SceneBarTop;
	UPROPERTY(Transient) TObjectPtr<USizeBox> SceneBarBottom;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> SceneLine;
	FText ShownSceneLine;
	static constexpr float SceneBarScreenFraction = 0.12f;

	UPROPERTY(BlueprintReadOnly, Category = "It's History|UI", meta = (BindWidgetOptional))
	TObjectPtr<UCommonActivatableWidgetStack> GameLayer;

	UPROPERTY(BlueprintReadOnly, Category = "It's History|UI", meta = (BindWidgetOptional))
	TObjectPtr<UCommonActivatableWidgetStack> GameMenuLayer;

	UPROPERTY(BlueprintReadOnly, Category = "It's History|UI", meta = (BindWidgetOptional))
	TObjectPtr<UCommonActivatableWidgetStack> MenuLayer;

	UPROPERTY(BlueprintReadOnly, Category = "It's History|UI", meta = (BindWidgetOptional))
	TObjectPtr<UCommonActivatableWidgetStack> ModalLayer;
};
