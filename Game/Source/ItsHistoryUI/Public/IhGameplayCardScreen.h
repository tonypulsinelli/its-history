// One screen for every gameplay card (card UI-07): the stance picker, the
// beat card, the dawn card, chapter and milestone cards, and the dare
// confirm. UIhGameplayBridge fills it from UIHGameplaySubsystem and acts on
// the choice; the words come from Libs/UI GameplayCards (ih::ui).
#pragma once

#include "CoreMinimal.h"
#include "IhActivatableScreen.h"
#include "IhUITypes.h"

#include "IhGameplayCardScreen.generated.h"

class UCommonButtonBase;
class UIhButton;
class UTextBlock;
class UVerticalBox;
class UWidget;

UCLASS()
class ITSHISTORYUI_API UIhGameplayCardScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

public:
	UIhGameplayCardScreen(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category = "It's History") void ShowCard(const FIhGameplayCardVM& Card);
	UFUNCTION(BlueprintPure, Category = "It's History") const FIhGameplayCardVM& GetCard() const { return Shown; }

	// Set by UIhGameplayBridge: a choice (index into Card.Choices) and Continue.
	TFunction<void(int32)> OnChoiceChosen;
	TFunction<void()> OnContinued;
	// The screen was deactivated (by the bridge's own close or anything else).
	TFunction<void()> OnClosed;

	// Most choice buttons a card can show (a stance card has five).
	static constexpr int32 MaxChoices = 6;

protected:
	virtual void NativeOnInitialized() override;
	virtual void BuildCodeLayout(FIhLayoutBuilder& Build) override;
	virtual bool NativeOnHandleBackAction() override;
	virtual void NativeOnDeactivated() override;

	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnCardShown(const FIhGameplayCardVM& Card, bool bReduceMotion);

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> KickerText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> TitleText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> BodyText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> LinesText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> ContinueButton;

private:
	void HandleChoice(int32 Index);
	void HandleContinue();
	int32 FallbackChoice() const;

	FIhGameplayCardVM Shown;
	TArray<TWeakObjectPtr<UIhButton>> ChoiceButtons;
	TArray<TWeakObjectPtr<UTextBlock>> ChoiceReasons;
	TWeakObjectPtr<UWidget> CardPanel;
};
