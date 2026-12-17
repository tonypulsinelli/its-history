#include "IhDayScreen.h"

#include "Blueprint/WidgetTree.h"
#include "CommonButtonBase.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/HorizontalBox.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "IhButton.h"
#include "IhUIStyle.h"
#include "IhUISubsystem.h"

#define LOCTEXT_NAMESPACE "ItsHistoryUI"

namespace IhDayScreenImpl
{
	static void SetLine(UTextBlock* Block, const FText& Value)
	{
		if (Block)
		{
			Block->SetText(Value);
			Block->SetVisibility(Value.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		}
	}

	static FText HintWithTag(const FIhDayRowVM& Row)
	{
		if (Row.Tag.IsEmpty())
		{
			return Row.Hint;
		}
		if (Row.Hint.IsEmpty())
		{
			return Row.Tag;
		}
		return FText::Format(LOCTEXT("DayHintTag", "{0} · {1}"), Row.Hint, Row.Tag);
	}

	// Fills a pool of row buttons; hidden past the end of Rows.
	static void FillRows(const TArray<TWeakObjectPtr<UIhButton>>& Pool, const TArray<FIhDayRowVM>& Rows, bool bShowOn)
	{
		for (int32 i = 0; i < Pool.Num(); ++i)
		{
			UIhButton* B = Pool[i].Get();
			if (!B)
			{
				continue;
			}
			const bool bShow = Rows.IsValidIndex(i);
			B->SetVisibility(bShow ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
			if (!bShow)
			{
				continue;
			}
			const FIhDayRowVM& R = Rows[i];
			B->SetLabel(R.Label);
			B->SetHint(HintWithTag(R));
			B->SetActive(bShowOn && R.bOn);
			B->SetDimmed(!R.bEnabled);
		}
	}
}

UIhDayScreen::UIhDayScreen(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InputMode = EIhScreenInputMode::Menu;
	bIsBackHandler = true;
}

void UIhDayScreen::NativeOnActivated()
{
	Super::NativeOnActivated();
	Timer = 0.f;
	Refresh();
	if (AutopilotButton)
	{
		AutopilotButton->OnClicked().RemoveAll(this);
		AutopilotButton->OnClicked().AddUObject(this, &UIhDayScreen::HandleAutopilot);
	}
	if (CloseButton)
	{
		CloseButton->OnClicked().RemoveAll(this);
		CloseButton->OnClicked().AddWeakLambda(this, [this]() { DeactivateWidget(); });
	}
}

void UIhDayScreen::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	Timer += InDeltaTime;
	if (Timer >= RefreshSeconds)
	{
		Timer = 0.f;
		Refresh();
	}
}

void UIhDayScreen::Refresh()
{
	if (UIhUISubsystem* UI = GetUISubsystem())
	{
		Apply(UI->GetDayPlan());
	}
}

void UIhDayScreen::Apply(const FIhDayPlanVM& Plan)
{
	using namespace IhDayScreenImpl;
	Shown = Plan;
	SetLine(QueueEmptyText, Plan.Queue.Num() == 0 ? (Plan.bAvailable ? Plan.QueueEmpty
		: LOCTEXT("DayUnavailable", "Your day can be planned while you are living a life.")) : FText::GetEmpty());
	SetLine(AutopilotHintText, Plan.AutopilotHint);
	if (UIhButton* Auto = Cast<UIhButton>(AutopilotButton.Get()))
	{
		Auto->SetLabel(Plan.AutopilotLabel.IsEmpty() ? LOCTEXT("DayAutopilot", "Autopilot") : Plan.AutopilotLabel);
		Auto->SetActive(Plan.bAutopilot);
		Auto->SetDimmed(!Plan.bAvailable);
	}
	FillRows(QueueRows, Plan.Queue, false);
	FillRows(ActivityRows, Plan.Activities, false);
	FillRows(HabitRows, Plan.Habits, true);
	for (int32 i = 0; i < HabitReasons.Num(); ++i)
	{
		const bool bWhy = Plan.Habits.IsValidIndex(i) && !Plan.Habits[i].bEnabled;
		SetLine(HabitReasons[i].Get(), bWhy ? Plan.Habits[i].Reason : FText::GetEmpty());
	}
	// Dares: the heading shows only when there is a dare to show.
	FillRows(DareRows, Plan.Dares, false);
	SetLine(DaresHeadingText.Get(), Plan.Dares.Num() > 0 ? Plan.DaresHeading : FText::GetEmpty());
	SetLine(DaresHintText.Get(), Plan.Dares.Num() > 0 ? Plan.DaresHint : FText::GetEmpty());
	for (int32 i = 0; i < DareReasons.Num(); ++i)
	{
		const bool bWhy = Plan.Dares.IsValidIndex(i) && !Plan.Dares[i].bEnabled;
		SetLine(DareReasons[i].Get(), bWhy ? Plan.Dares[i].Reason : FText::GetEmpty());
	}
	OnPlanShown(Plan);
}

void UIhDayScreen::HandleQueueRow(int32 Index)
{
	UIhUISubsystem* UI = GetUISubsystem();
	if (!UI || !Shown.Queue.IsValidIndex(Index))
	{
		return;
	}
	// The queue may have moved since the last refresh (the front item started):
	// cancel only if the row still holds what the player clicked.
	const FIhDayPlanVM Now = UI->GetDayPlan();
	if (Now.Queue.IsValidIndex(Index) && Now.Queue[Index].Id == Shown.Queue[Index].Id)
	{
		UI->CancelPlanned(Index);
	}
	Refresh();
}

void UIhDayScreen::HandleActivityRow(int32 Index)
{
	UIhUISubsystem* UI = GetUISubsystem();
	if (UI && Shown.Activities.IsValidIndex(Index) && Shown.Activities[Index].bEnabled)
	{
		UI->PlanActivity(Shown.Activities[Index].Id);
		Refresh();
	}
}

void UIhDayScreen::HandleHabitRow(int32 Index)
{
	UIhUISubsystem* UI = GetUISubsystem();
	if (UI && Shown.Habits.IsValidIndex(Index) && Shown.Habits[Index].bEnabled)
	{
		UI->SetHabit(Shown.Habits[Index].Id, !Shown.Habits[Index].bOn);
		Refresh();
	}
}

void UIhDayScreen::HandleDareRow(int32 Index)
{
	// Never takes the dare: it opens the dare card (odds, cooldown, "Not today"
	// focused first), and only its "Do it" asks Gameplay, whose sim rolls.
	UIhUISubsystem* UI = GetUISubsystem();
	if (UI && Shown.Dares.IsValidIndex(Index) && Shown.Dares[Index].bEnabled
		&& UI->OpenDareConfirm(Shown.Dares[Index].Id))
	{
		// The card is the answer now: close the plan so it has the player's focus.
		DeactivateWidget();
	}
}

void UIhDayScreen::HandleAutopilot()
{
	UIhUISubsystem* UI = GetUISubsystem();
	if (UI && Shown.bAvailable)
	{
		UI->SetAutopilot(!Shown.bAutopilot);
		Refresh();
	}
}

void UIhDayScreen::BuildCodeLayout(FIhLayoutBuilder& Build)
{
	UCanvasPanel* Root = Build.Canvas(TEXT("Root"));
	Build.Tree.RootWidget = Root;

	// A side panel on the left: the town and the character stay in view.
	UBorder* Panel = Build.Panel(FMargin(24.f, 20.f), 16.f, TEXT("DayPanel"));
	Panel->SetVisibility(ESlateVisibility::Visible);
	UVerticalBox* Box = Build.VBox();

	UHorizontalBox* Header = Build.HBox();
	IhSlot::H(Header, Build.Text(LOCTEXT("DayTitle", "Your day"), EIhFontRole::Title, 38.f, IhStyle::Black, EIhTone::PanelText),
		FMargin(0.f), VAlign_Bottom, 1.f);
	UIhButton* Close = Build.Button(LOCTEXT("DayClose", "Close"), EIhButtonLook::Pill, LOCTEXT("KeyEsc", "Esc"), TEXT("CloseButton"));
	IhSlot::H(Header, Close, FMargin(0.f), VAlign_Center);
	CloseButton = Close;
	IhSlot::V(Box, Header, FMargin(0.f, 0.f, 0.f, 10.f));

	// Autopilot.
	UIhButton* Auto = Build.Button(LOCTEXT("DayAutopilot", "Autopilot"), EIhButtonLook::Pill, FText::GetEmpty(), TEXT("AutopilotButton"));
	IhSlot::V(Box, Auto, FMargin(0.f), HAlign_Left);
	AutopilotButton = Auto;
	AutopilotHintText = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 12.f, IhStyle::Regular, EIhTone::Muted, 1.f, TEXT("AutopilotHintText"));
	IhSlot::V(Box, AutopilotHintText, FMargin(2.f, 4.f, 0.f, 0.f));

	UScrollBox* Scroll = Build.Scroll();
	UVerticalBox* Rows = Build.VBox();
	Scroll->AddChild(Rows);
	auto Row = [&](UVerticalBox* Into) -> UIhButton*
	{
		UIhButton* B = Build.Button(FText::GetEmpty(), EIhButtonLook::Menu, FText::GetEmpty());
		B->SetFixedWidth(400.f);
		B->SetVisibility(ESlateVisibility::Collapsed);
		IhSlot::V(Into, B, FMargin(0.f, 4.f, 0.f, 0.f), HAlign_Left);
		return B;
	};

	// Next up: click a planned activity to take it off.
	IhSlot::V(Rows, Build.Label(LOCTEXT("DayQueue", "Next up"), EIhTone::InkOnDark), FMargin(0.f, 14.f, 0.f, 2.f));
	QueueEmptyText = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 13.f, IhStyle::Regular, EIhTone::Muted, 1.f, TEXT("QueueEmptyText"));
	IhSlot::V(Rows, QueueEmptyText, FMargin(0.f, 2.f, 0.f, 0.f));
	for (int32 i = 0; i < MaxQueueRows; ++i)
	{
		UIhButton* B = Row(Rows);
		B->OnClicked().AddUObject(this, &UIhDayScreen::HandleQueueRow, i);
		QueueRows.Add(B);
	}

	// Add to your day.
	IhSlot::V(Rows, Build.Label(LOCTEXT("DayAdd", "Add to your day"), EIhTone::InkOnDark), FMargin(0.f, 16.f, 0.f, 2.f));
	for (int32 i = 0; i < MaxActivityRows; ++i)
	{
		UIhButton* B = Row(Rows);
		B->OnClicked().AddUObject(this, &UIhDayScreen::HandleActivityRow, i);
		ActivityRows.Add(B);
	}

	// Habits: on or off, greyed with a reason when too young.
	IhSlot::V(Rows, Build.Label(LOCTEXT("DayHabits", "Habits"), EIhTone::InkOnDark), FMargin(0.f, 16.f, 0.f, 2.f));
	IhSlot::V(Rows, Build.Para(LOCTEXT("DayHabitsHint", "Habits change your health a little every season."),
		EIhFontRole::UI, 12.f, IhStyle::Regular, EIhTone::Muted), FMargin(0.f, 0.f, 0.f, 2.f));
	for (int32 i = 0; i < MaxHabitRows; ++i)
	{
		UIhButton* B = Row(Rows);
		B->OnClicked().AddUObject(this, &UIhDayScreen::HandleHabitRow, i);
		HabitRows.Add(B);
		UTextBlock* Why = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 12.f, IhStyle::Regular, EIhTone::Muted);
		Why->SetVisibility(ESlateVisibility::Collapsed);
		IhSlot::V(Rows, Why, FMargin(14.f, 2.f, 0.f, 0.f), HAlign_Left);
		HabitReasons.Add(Why);
	}

	// Dares (UI-23): each opens the dare card; greyed with Gameplay's reason or the cooldown.
	UTextBlock* DaresHeading = Build.Label(LOCTEXT("DayDares", "Dares"), EIhTone::InkOnDark);
	DaresHeading->SetVisibility(ESlateVisibility::Collapsed);
	IhSlot::V(Rows, DaresHeading, FMargin(0.f, 16.f, 0.f, 2.f));
	DaresHeadingText = DaresHeading;
	UTextBlock* DaresHint = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 12.f, IhStyle::Regular, EIhTone::Muted);
	DaresHint->SetVisibility(ESlateVisibility::Collapsed);
	IhSlot::V(Rows, DaresHint, FMargin(0.f, 0.f, 0.f, 2.f));
	DaresHintText = DaresHint;
	for (int32 i = 0; i < MaxDareRows; ++i)
	{
		UIhButton* B = Row(Rows);
		B->OnClicked().AddUObject(this, &UIhDayScreen::HandleDareRow, i);
		DareRows.Add(B);
		UTextBlock* Why = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 12.f, IhStyle::Regular, EIhTone::Muted);
		Why->SetVisibility(ESlateVisibility::Collapsed);
		IhSlot::V(Rows, Why, FMargin(14.f, 2.f, 0.f, 0.f), HAlign_Left);
		DareReasons.Add(Why);
	}
	IhSlot::V(Box, Scroll, FMargin(0.f, 6.f, 0.f, 0.f), HAlign_Fill, 1.f);

	Panel->SetContent(Box);
	// Under the HUD's name card and above its needs panel (both on the left), so
	// nothing overlaps: at 1080 layout units the name card ends near 155 and the
	// needs panel starts near 780. The lists scroll inside.
	IhSlot::Pin(Root, Build.Sized(Panel, 460.f, 590.f), FAnchors(0.f, 0.f), FVector2D(0.f, 0.f), FVector2D(24.f, 172.f));
}

#undef LOCTEXT_NAMESPACE
