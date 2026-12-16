#include "IhGameplayCardScreen.h"

#include "Blueprint/WidgetTree.h"
#include "CommonButtonBase.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "IhButton.h"
#include "IhUIStyle.h"

#define LOCTEXT_NAMESPACE "ItsHistoryUI"

namespace IhGameplayCardImpl
{
	static void SetLine(UTextBlock* Block, const FText& Value)
	{
		if (Block)
		{
			Block->SetText(Value);
			Block->SetVisibility(Value.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		}
	}
}

UIhGameplayCardScreen::UIhGameplayCardScreen(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// A card is a decision: the season waits for it. Gameplay's director holds
	// the clock (BeginMoment), not the UI's pause stack: a UI SetSpeed would
	// count as the player's own speed and switch the director off.
	InputMode = EIhScreenInputMode::Menu;
	bPausesGame = false;
	bIsBackHandler = true;
}

void UIhGameplayCardScreen::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (ContinueButton)
	{
		ContinueButton->OnClicked().AddUObject(this, &UIhGameplayCardScreen::HandleContinue);
	}
	for (int32 i = 0; i < ChoiceButtons.Num(); ++i)
	{
		if (UIhButton* B = ChoiceButtons[i].Get())
		{
			B->OnClicked().AddUObject(this, &UIhGameplayCardScreen::HandleChoice, i);
		}
	}
}

void UIhGameplayCardScreen::BuildCodeLayout(FIhLayoutBuilder& Build)
{
	UCanvasPanel* Root = Build.Canvas(TEXT("Root"));
	Build.Tree.RootWidget = Root;
	// The town stays visible behind a light veil: a card is a moment in the day.
	UBorder* Veil = Build.Box(EIhTone::Scrim, 0.f, FMargin(0.f), 0.55f);
	Veil->SetVisibility(ESlateVisibility::Visible); // swallows clicks on the town
	IhSlot::Fill(Root, Veil);

	UBorder* Card = Build.Panel(FMargin(30.f, 26.f), 18.f, TEXT("CardPanel"));
	UVerticalBox* Box = Build.VBox();
	KickerText = Build.Label(FText::GetEmpty(), EIhTone::Muted, TEXT("KickerText"));
	IhSlot::V(Box, KickerText);
	TitleText = Build.Text(FText::GetEmpty(), EIhFontRole::Title, 34.f, IhStyle::Black, EIhTone::PanelText, 1.f, TEXT("TitleText"));
	IhSlot::V(Box, TitleText, FMargin(0.f, 4.f, 0.f, 0.f));
	BodyText = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 17.f, IhStyle::Regular, EIhTone::PanelText, 1.f, TEXT("BodyText"));
	IhSlot::V(Box, BodyText, FMargin(0.f, 10.f, 0.f, 0.f));
	LinesText = Build.Para(FText::GetEmpty(), EIhFontRole::Record, 15.f, IhStyle::Medium, EIhTone::PanelText, 1.f, TEXT("LinesText"));
	IhSlot::V(Box, LinesText, FMargin(0.f, 12.f, 0.f, 0.f));

	UVerticalBox* Choices = Build.VBox(TEXT("Choices"));
	for (int32 i = 0; i < MaxChoices; ++i)
	{
		UIhButton* Choice = Build.Button(FText::GetEmpty(), EIhButtonLook::Menu, FText::GetEmpty());
		Choice->SetFixedWidth(480.f);
		Choice->SetVisibility(ESlateVisibility::Collapsed);
		IhSlot::V(Choices, Choice, FMargin(0.f, 6.f, 0.f, 0.f), HAlign_Left);
		UTextBlock* Why = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 12.f, IhStyle::Regular, EIhTone::Muted);
		Why->SetVisibility(ESlateVisibility::Collapsed);
		IhSlot::V(Choices, Why, FMargin(14.f, 2.f, 0.f, 0.f), HAlign_Left);
		ChoiceButtons.Add(Choice);
		ChoiceReasons.Add(Why);
	}
	IhSlot::V(Box, Choices, FMargin(0.f, 14.f, 0.f, 0.f));

	UIhButton* Continue = Build.Button(LOCTEXT("CardCarryOn", "Carry on"), EIhButtonLook::Primary, FText::GetEmpty(), TEXT("ContinueButton"));
	IhSlot::V(Box, Continue, FMargin(0.f, 20.f, 0.f, 0.f), HAlign_Left);
	ContinueButton = Continue;

	Card->SetContent(Build.Sized(Box, 540.f, 0.f));
	IhSlot::Pin(Root, Card, FAnchors(0.5f, 0.5f), FVector2D(0.5f, 0.5f), FVector2D::ZeroVector);
	CardPanel = Card;
}

void UIhGameplayCardScreen::ShowCard(const FIhGameplayCardVM& Card)
{
	using namespace IhGameplayCardImpl;
	Shown = Card;
	SetLine(KickerText, Card.Kicker);
	SetLine(TitleText, Card.Title);
	SetLine(BodyText, Card.Body);
	SetLine(LinesText, FText::Join(FText::FromString(TEXT("\n")), Card.Lines));
	if (KickerText)
	{
		SetTextTone(KickerText, Card.bWarning ? EIhTone::Danger : EIhTone::Muted);
	}
	if (UBorder* Panel = Cast<UBorder>(CardPanel.Get()))
	{
		SetBoxTone(Panel, EIhTone::Panel, 0.96f, Card.bWarning ? EIhTone::Danger : EIhTone::Clear, Card.bWarning ? 1.5f : 0.f);
	}

	UWidget* Focus = nullptr;
	for (int32 i = 0; i < ChoiceButtons.Num(); ++i)
	{
		UIhButton* B = ChoiceButtons[i].Get();
		UTextBlock* Why = ChoiceReasons.IsValidIndex(i) ? ChoiceReasons[i].Get() : nullptr;
		if (!B)
		{
			continue;
		}
		const bool bShow = Card.Choices.IsValidIndex(i);
		B->SetVisibility(bShow ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		if (!bShow)
		{
			SetLine(Why, FText::GetEmpty());
			continue;
		}
		const FIhGameplayChoiceVM& C = Card.Choices[i];
		B->SetLabel(C.Label);
		B->SetHint(C.Hint);
		B->SetActive(C.bRecommended);
		B->SetDimmed(!C.bEnabled);
		SetLine(Why, C.bEnabled ? FText::GetEmpty() : C.Reason);
		if (!Focus && C.bEnabled)
		{
			Focus = B;
		}
	}
	// Continue shows when there is nothing to choose, or when the card can be put
	// off, or when a designer tree has no choice buttons (Continue then answers).
	const bool bContinue = Card.Choices.Num() == 0 || Card.bDismissable || ChoiceButtons.Num() == 0;
	if (ContinueButton)
	{
		ContinueButton->SetVisibility(bContinue ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		if (UIhButton* B = Cast<UIhButton>(ContinueButton.Get()))
		{
			B->SetLabel(Card.ContinueLabel.IsEmpty() ? LOCTEXT("CardCarryOn", "Carry on") : Card.ContinueLabel);
			// With choices on the card, Continue is the quiet way out.
			B->SetDimmed(false);
		}
	}
	SetDefaultFocus(Card.Choices.Num() == 0 ? ContinueButton.Get() : Focus);
	OnCardShown(Card, ShouldReduceMotion());
}

void UIhGameplayCardScreen::HandleChoice(int32 Index)
{
	if (!Shown.Choices.IsValidIndex(Index) || !Shown.Choices[Index].bEnabled)
	{
		return;
	}
	if (OnChoiceChosen)
	{
		// The bridge may show a follow-up (a beat's result) on this same card.
		OnChoiceChosen(Index);
	}
	else
	{
		DeactivateWidget();
	}
}

int32 UIhGameplayCardScreen::FallbackChoice() const
{
	// A designer tree without choice buttons can't show a card that must be
	// answered: Continue takes the recommended (or first) enabled choice.
	if (ChoiceButtons.Num() > 0 || Shown.bDismissable)
	{
		return INDEX_NONE;
	}
	int32 First = INDEX_NONE;
	for (int32 i = 0; i < Shown.Choices.Num(); ++i)
	{
		if (!Shown.Choices[i].bEnabled)
		{
			continue;
		}
		if (Shown.Choices[i].bRecommended)
		{
			return i;
		}
		if (First == INDEX_NONE)
		{
			First = i;
		}
	}
	return First;
}

void UIhGameplayCardScreen::HandleContinue()
{
	const int32 Fallback = FallbackChoice();
	if (Fallback != INDEX_NONE)
	{
		HandleChoice(Fallback);
		return;
	}
	if (OnContinued)
	{
		// The bridge shows the next card on this screen, or closes it when none is left.
		OnContinued();
		return;
	}
	DeactivateWidget();
}

void UIhGameplayCardScreen::NativeOnDeactivated()
{
	Super::NativeOnDeactivated();
	// Closed by something else (ih.ui.close all, a layer reset): tell the bridge,
	// so Gameplay never waits on a card that is gone.
	if (OnClosed)
	{
		OnClosed();
	}
}

bool UIhGameplayCardScreen::NativeOnHandleBackAction()
{
	// A card that must be answered (a beat) ignores back; others close as Continue.
	if (!Shown.bDismissable && Shown.Choices.Num() > 0 && ChoiceButtons.Num() > 0)
	{
		return true;
	}
	HandleContinue();
	return true;
}

#undef LOCTEXT_NAMESPACE
