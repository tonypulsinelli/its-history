// "Your day" (card UI-09): the plan queue, activities to add, the Autopilot
// switch, the habits menu and the dares (each opens the dare card), on Gameplay's UIHGameplaySubsystem (through
// UIhUISubsystem; words from Libs/UI DayPlan). Opens from the HUD's "Your day"
// chip or the Y key. The game keeps running behind it.
#pragma once

#include "CoreMinimal.h"
#include "IhActivatableScreen.h"
#include "IhUITypes.h"

#include "IhDayScreen.generated.h"

class UCommonButtonBase;
class UIhButton;
class UTextBlock;

UCLASS()
class ITSHISTORYUI_API UIhDayScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

public:
	UIhDayScreen(const FObjectInitializer& ObjectInitializer);

	// Re-reads the plan from the gameplay layer and shows it.
	UFUNCTION(BlueprintCallable, Category = "It's History") void Refresh();
	UFUNCTION(BlueprintPure, Category = "It's History") const FIhDayPlanVM& GetPlan() const { return Shown; }

	// Rows each code-built list can show.
	static constexpr int32 MaxQueueRows = 8;
	static constexpr int32 MaxActivityRows = 20;
	static constexpr int32 MaxHabitRows = 8;
	static constexpr int32 MaxDareRows = 8;

	// How often the queue is re-read while the screen is up (activities finish).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "It's History") float RefreshSeconds = 0.5f;

protected:
	virtual void NativeOnActivated() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void BuildCodeLayout(FIhLayoutBuilder& Build) override;

	// For a designer tree: the plan changed.
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History") void OnPlanShown(const FIhDayPlanVM& Plan);

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> QueueEmptyText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> AutopilotHintText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> AutopilotButton;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> CloseButton;

private:
	void Apply(const FIhDayPlanVM& Plan);
	void HandleQueueRow(int32 Index);
	void HandleActivityRow(int32 Index);
	void HandleHabitRow(int32 Index);
	void HandleDareRow(int32 Index);
	void HandleAutopilot();

	FIhDayPlanVM Shown;
	float Timer = 0.f;
	TArray<TWeakObjectPtr<UIhButton>> QueueRows;
	TArray<TWeakObjectPtr<UIhButton>> ActivityRows;
	TArray<TWeakObjectPtr<UIhButton>> HabitRows;
	TArray<TWeakObjectPtr<UTextBlock>> HabitReasons;
	TArray<TWeakObjectPtr<UIhButton>> DareRows;
	TArray<TWeakObjectPtr<UTextBlock>> DareReasons;
	TWeakObjectPtr<UTextBlock> DaresHeadingText;
	TWeakObjectPtr<UTextBlock> DaresHintText;
};
