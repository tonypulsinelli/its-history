#include "IhButton.h"

#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "IhUIStyle.h"
#include "IhUITheme.h"

// --- style --------------------------------------------------------------------------------

TSubclassOf<UCommonButtonStyle> UIhButtonStyle::GetConfigured()
{
	static bool bConfigured = false;
	if (!bConfigured)
	{
		bConfigured = true;
		UIhButtonStyle* Style = GetMutableDefault<UIhButtonStyle>();
		const FSlateNoResource None;
		Style->NormalBase = None;
		Style->NormalHovered = None;
		Style->NormalPressed = None;
		Style->SelectedBase = None;
		Style->SelectedHovered = None;
		Style->SelectedPressed = None;
		Style->Disabled = None;
		Style->ButtonPadding = FMargin(0.f);
		Style->MinWidth = 0;
		Style->MinHeight = 0;
	}
	return UIhButtonStyle::StaticClass();
}

// --- button -------------------------------------------------------------------------------

UIhButton::UIhButton(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

bool UIhButton::Initialize()
{
	// A native UIhButton has no designer tree: build one before
	// UCommonButtonBase::Initialize wraps the root in its internal button.
	// (A Widget Blueprint subclass gets its tree from the blueprint instead.)
	const bool bNative = Cast<UWidgetBlueprintGeneratedClass>(GetClass()) == nullptr;
	if (bNative && !HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		if (!WidgetTree)
		{
			WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
		}
		if (!WidgetTree->RootWidget)
		{
			BuildContent();
		}
	}
	const bool bResult = Super::Initialize();
	if (bResult && bNative)
	{
		SetStyle(UIhButtonStyle::GetConfigured());
		Restyle();
	}
	return bResult;
}

void UIhButton::BuildContent()
{
	SizeRoot = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeRoot"));
	Background = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Background"));
	Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Row"));
	KeyCap = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("KeyCap"));
	KeyText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("KeyText"));
	Lines = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Lines"));
	LabelText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("LabelText"));
	HintText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HintText"));

	SizeRoot->SetContent(Background);
	Background->SetContent(Row);
	KeyCap->SetContent(KeyText);
	KeyCap->SetPadding(FMargin(6.f, 1.f));
	KeyCap->SetHorizontalAlignment(HAlign_Center);
	KeyCap->SetVerticalAlignment(VAlign_Center);
	UHorizontalBoxSlot* KeySlot = Row->AddChildToHorizontalBox(KeyCap);
	KeySlot->SetVerticalAlignment(VAlign_Center);
	KeySlot->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f));
	UHorizontalBoxSlot* LinesSlot = Row->AddChildToHorizontalBox(Lines);
	LinesSlot->SetVerticalAlignment(VAlign_Center);
	FSlateChildSize Fill(ESlateSizeRule::Fill);
	LinesSlot->SetSize(Fill);
	Lines->AddChildToVerticalBox(LabelText);
	UVerticalBoxSlot* HintSlot = Lines->AddChildToVerticalBox(HintText);
	HintSlot->SetPadding(FMargin(0.f, 3.f, 0.f, 0.f));

	for (UWidget* W : {static_cast<UWidget*>(Row), static_cast<UWidget*>(Lines)})
	{
		W->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	for (UWidget* W : {static_cast<UWidget*>(KeyText), static_cast<UWidget*>(LabelText), static_cast<UWidget*>(HintText)})
	{
		W->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	Background->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	KeyCap->SetVisibility(ESlateVisibility::Collapsed);
	WidgetTree->RootWidget = SizeRoot;
}

void UIhButton::Setup(const FText& InLabel, EIhButtonLook InLook, const FText& InHint)
{
	Label = InLabel;
	Hint = InHint;
	Look = InLook;
	Restyle();
}

void UIhButton::SetLabel(const FText& InLabel)
{
	if (!Label.EqualTo(InLabel))
	{
		Label = InLabel;
		if (LabelText)
		{
			LabelText->SetText(Label);
		}
		Restyle(); // the label's visibility depends on it being empty
	}
}

void UIhButton::SetHint(const FText& InHint)
{
	if (!Hint.EqualTo(InHint))
	{
		Hint = InHint;
		Restyle();
	}
}

void UIhButton::SetActive(bool bInActive)
{
	if (bActive != bInActive)
	{
		bActive = bInActive;
		Restyle();
	}
}

void UIhButton::SetDimmed(bool bInDimmed)
{
	if (bDimmed != bInDimmed)
	{
		bDimmed = bInDimmed;
		SetIsInteractionEnabled(!bDimmed);
		Restyle();
	}
}

void UIhButton::SetGreyed(bool bInGreyed)
{
	if (bGreyed != bInGreyed)
	{
		bGreyed = bInGreyed;
		Restyle();
	}
}

void UIhButton::SetEchoAccent(bool bInEcho)
{
	if (bEcho != bInEcho)
	{
		bEcho = bInEcho;
		Restyle();
	}
}

void UIhButton::SetFixedWidth(float Width)
{
	FixedWidth = Width;
	Restyle();
}

void UIhButton::NativeOnHovered()
{
	Super::NativeOnHovered();
	bHoveredNow = true;
	Restyle();
}

void UIhButton::NativeOnUnhovered()
{
	Super::NativeOnUnhovered();
	bHoveredNow = false;
	Restyle();
}

void UIhButton::Restyle()
{
	if (!Background || !LabelText || !HintText || !KeyCap)
	{
		return; // a Widget Blueprint subclass styles itself
	}
	using namespace IhStyle;
	const FIhPalette P = Palette(this);
	const bool bHot = bHoveredNow && !bDimmed;

	// Defaults (Pill).
	EIhTone Fill = EIhTone::PanelRaised;
	float FillAlpha = 1.f;
	EIhTone Outline = EIhTone::Clear;
	float OutlineWidth = 0.f;
	float Radius = -1.f; // pill
	FMargin BgPadding(14.f, 7.f);
	EIhFontRole LabelRole = EIhFontRole::UI;
	float LabelSize = 13.f;
	FName LabelWeight = SemiBold;
	EIhTone LabelTone = EIhTone::PanelText;
	EIhFontRole HintRole = EIhFontRole::UI;
	float HintSize = 12.f;
	FName HintWeight = Regular;
	EIhTone HintTone = EIhTone::Muted;
	float MinW = 0.f;
	float MinH = 0.f;
	EHorizontalAlignment Align = HAlign_Left;
	bool bWrapHint = false;
	bool bKeyCap = false;

	switch (Look)
	{
	case EIhButtonLook::Menu:
		Fill = (bHot || bActive) ? EIhTone::PanelRaised : EIhTone::Clear;
		Radius = 10.f;
		BgPadding = FMargin(16.f, 11.f);
		LabelSize = 17.f;
		LabelWeight = (bActive || bHot) ? Bold : SemiBold;
		HintRole = EIhFontRole::Record;
		HintSize = 11.f;
		HintTone = EIhTone::InkOnDark;
		break;
	case EIhButtonLook::Primary:
		Fill = bDimmed ? EIhTone::Track : (bHot ? EIhTone::InkOnDark : EIhTone::InkOnPaper);
		Radius = 16.f;
		BgPadding = FMargin(30.f, 14.f);
		LabelRole = EIhFontRole::Title;
		LabelSize = 34.f;
		LabelWeight = Black;
		LabelTone = EIhTone::White;
		HintSize = 14.f;
		HintWeight = SemiBold;
		HintTone = EIhTone::White;
		break;
	case EIhButtonLook::Pill:
		Fill = bActive ? EIhTone::PanelText : (bHot ? EIhTone::Track : EIhTone::PanelRaised);
		LabelTone = bActive ? EIhTone::PaperText : EIhTone::PanelText;
		HintTone = bActive ? EIhTone::PaperText : EIhTone::Muted;
		break;
	case EIhButtonLook::Speed:
		Fill = bActive ? EIhTone::PanelText : (bHot ? EIhTone::PanelRaised : EIhTone::Clear);
		Radius = 10.f;
		BgPadding = FMargin(4.f, 4.f);
		LabelRole = EIhFontRole::Title;
		LabelSize = 17.f;
		LabelWeight = Black;
		LabelTone = bActive ? EIhTone::PaperText : EIhTone::PanelText;
		HintRole = EIhFontRole::Record;
		HintSize = 10.f;
		HintTone = bActive ? EIhTone::PaperText : EIhTone::Muted;
		MinW = 44.f;
		MinH = 50.f;
		Align = HAlign_Center;
		break;
	case EIhButtonLook::Tab:
		Fill = bActive ? EIhTone::Paper : (bHot ? EIhTone::Paper : EIhTone::PaperDeep);
		FillAlpha = (bActive || bHot) ? 1.f : 0.96f;
		Radius = 10.f;
		BgPadding = FMargin(18.f, 10.f);
		LabelSize = 14.f;
		LabelWeight = bActive ? Bold : SemiBold;
		LabelTone = EIhTone::PaperText;
		HintRole = EIhFontRole::Record;
		HintSize = 10.f;
		HintTone = EIhTone::PencilOnPaper;
		break;
	case EIhButtonLook::Card:
		Fill = bHot ? EIhTone::Track : EIhTone::PanelRaised;
		FillAlpha = 0.96f;
		Outline = bEcho ? EIhTone::Echo : (bActive ? EIhTone::InkOnDark : EIhTone::Clear);
		OutlineWidth = (bEcho || bActive) ? 2.f : 0.f;
		Radius = 14.f;
		BgPadding = FMargin(22.f, 18.f);
		LabelRole = EIhFontRole::Title;
		LabelSize = 32.f;
		LabelWeight = Black;
		HintSize = 14.f;
		HintTone = EIhTone::Muted;
		bWrapHint = true;
		break;
	case EIhButtonLook::Entry:
		Fill = bHot ? EIhTone::Track : EIhTone::PanelRaised;
		FillAlpha = 0.96f;
		Outline = bActive ? EIhTone::InkOnDark : EIhTone::Clear;
		OutlineWidth = bActive ? 2.f : 0.f;
		Radius = 10.f;
		BgPadding = FMargin(0.f);
		break;
	case EIhButtonLook::Chip:
		Fill = bHot ? EIhTone::PanelRaised : EIhTone::Clear;
		BgPadding = FMargin(6.f, 4.f, 10.f, 4.f);
		LabelSize = 13.f;
		LabelWeight = Medium;
		LabelTone = bHot ? EIhTone::PanelText : EIhTone::Muted;
		bKeyCap = true;
		break;
	}
	if ((bDimmed || bGreyed) && Look != EIhButtonLook::Primary)
	{
		LabelTone = EIhTone::Muted;
		FillAlpha *= 0.6f;
	}

	Background->SetBrush(Rounded(Tone(P, Fill, FillAlpha), Radius, Tone(P, Outline), OutlineWidth));
	Background->SetPadding(BgPadding);
	Background->SetHorizontalAlignment(HAlign_Fill);
	Background->SetVerticalAlignment(VAlign_Center);

	LabelText->SetText(Label);
	LabelText->SetFont(Font(this, LabelRole, LabelSize, LabelWeight));
	LabelText->SetColorAndOpacity(FSlateColor(Tone(P, LabelTone)));
	LabelText->SetJustification(Align == HAlign_Center ? ETextJustify::Center : ETextJustify::Left);
	// An Entry card's content is laid over it; an empty label takes no room.
	LabelText->SetVisibility(Look == EIhButtonLook::Entry && Label.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);

	const bool bHint = !bKeyCap && !Hint.IsEmpty();
	HintText->SetText(bHint ? Hint : FText::GetEmpty());
	HintText->SetVisibility(bHint ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	HintText->SetFont(Font(this, HintRole, HintSize, HintWeight));
	HintText->SetColorAndOpacity(FSlateColor(Tone(P, HintTone, Look == EIhButtonLook::Primary ? 0.85f : 1.f)));
	HintText->SetAutoWrapText(bWrapHint);
	HintText->SetJustification(Align == HAlign_Center ? ETextJustify::Center : ETextJustify::Left);
	if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(LabelText->Slot))
	{
		S->SetHorizontalAlignment(Align);
	}
	if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(HintText->Slot))
	{
		S->SetHorizontalAlignment(Align);
	}

	KeyCap->SetVisibility(bKeyCap && !Hint.IsEmpty() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	KeyCap->SetBrush(Rounded(Tone(P, EIhTone::PanelText), 5.f));
	KeyText->SetText(Hint);
	KeyText->SetFont(Font(this, EIhFontRole::Record, 11.f, Medium));
	KeyText->SetColorAndOpacity(FSlateColor(Tone(P, EIhTone::PaperText)));

	SizeRoot->ClearMinDesiredWidth();
	SizeRoot->ClearMinDesiredHeight();
	SizeRoot->ClearWidthOverride();
	if (MinW > 0.f)
	{
		SizeRoot->SetMinDesiredWidth(MinW);
	}
	if (MinH > 0.f)
	{
		SizeRoot->SetMinDesiredHeight(MinH);
	}
	if (FixedWidth > 0.f)
	{
		SizeRoot->SetWidthOverride(FixedWidth);
	}
}
