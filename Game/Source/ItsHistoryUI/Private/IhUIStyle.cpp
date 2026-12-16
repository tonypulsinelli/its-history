#include "IhUIStyle.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "IhActivatableScreen.h"
#include "IhUISubsystem.h"
#include "IhUITheme.h"

namespace IhStyle
{
	const FName Regular(TEXT("Regular"));
	const FName Medium(TEXT("Medium"));
	const FName SemiBold(TEXT("SemiBold"));
	const FName Bold(TEXT("Bold"));
	const FName ExtraBold(TEXT("ExtraBold"));
	const FName Black(TEXT("Black"));

	UIhUITheme* Theme(const UObject* Context)
	{
		const UWorld* World = Context ? Context->GetWorld() : nullptr;
		const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		if (const UIhUISubsystem* UI = GI ? GI->GetSubsystem<UIhUISubsystem>() : nullptr)
		{
			if (UI->Theme)
			{
				return UI->Theme;
			}
		}
		return GetMutableDefault<UIhUITheme>();
	}

	FIhPalette Palette(const UObject* Context)
	{
		return Theme(Context)->GetActivePalette();
	}

	FLinearColor Tone(const FIhPalette& P, EIhTone T, float Alpha)
	{
		FLinearColor C = UIhUITheme::ToneColor(P, T);
		C.A *= Alpha;
		return C;
	}

	FLinearColor Tone(const UObject* Context, EIhTone T, float Alpha)
	{
		return Tone(Palette(Context), T, Alpha);
	}

	FSlateFontInfo Font(const UObject* Context, EIhFontRole Role, float Size, FName Weight)
	{
		return Theme(Context)->MakeFont(Role, Size, Weight);
	}

	FSlateBrush Rounded(const FLinearColor& Fill, float Radius, const FLinearColor& Outline, float OutlineWidth)
	{
		FSlateBrush Brush = OutlineWidth > 0.f
			? FSlateRoundedBoxBrush(Fill, FMath::Max(Radius, 0.f), Outline, OutlineWidth)
			: FSlateRoundedBoxBrush(Fill, FMath::Max(Radius, 0.f));
		if (Radius < 0.f)
		{
			Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
		}
		return Brush;
	}
}

// --- slots -------------------------------------------------------------------------

namespace IhSlot
{
	UCanvasPanelSlot* Pin(UCanvasPanel* Canvas, UWidget* Child, const FAnchors& Anchors, const FVector2D& Alignment, const FVector2D& Position, const FVector2D& Size)
	{
		UCanvasPanelSlot* S = Canvas->AddChildToCanvas(Child);
		S->SetAnchors(Anchors);
		S->SetAlignment(Alignment);
		S->SetPosition(Position);
		const bool bAuto = Size.X <= 0.f && Size.Y <= 0.f;
		S->SetAutoSize(bAuto);
		if (!bAuto)
		{
			S->SetSize(Size);
		}
		return S;
	}

	UCanvasPanelSlot* Fill(UCanvasPanel* Canvas, UWidget* Child, const FMargin& Inset)
	{
		UCanvasPanelSlot* S = Canvas->AddChildToCanvas(Child);
		S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		S->SetAlignment(FVector2D::ZeroVector);
		S->SetAutoSize(false);
		// With stretched anchors the offsets are insets: left, top, right, bottom.
		S->SetOffsets(Inset);
		return S;
	}

	UVerticalBoxSlot* V(UVerticalBox* Box, UWidget* Child, const FMargin& Padding, EHorizontalAlignment H, float FillWeight)
	{
		UVerticalBoxSlot* S = Box->AddChildToVerticalBox(Child);
		S->SetPadding(Padding);
		S->SetHorizontalAlignment(H);
		S->SetVerticalAlignment(VAlign_Fill);
		if (FillWeight > 0.f)
		{
			FSlateChildSize Size(ESlateSizeRule::Fill);
			Size.Value = FillWeight;
			S->SetSize(Size);
		}
		return S;
	}

	UHorizontalBoxSlot* H(UHorizontalBox* Box, UWidget* Child, const FMargin& Padding, EVerticalAlignment V, float FillWeight)
	{
		UHorizontalBoxSlot* S = Box->AddChildToHorizontalBox(Child);
		S->SetPadding(Padding);
		S->SetVerticalAlignment(V);
		S->SetHorizontalAlignment(HAlign_Fill);
		if (FillWeight > 0.f)
		{
			FSlateChildSize Size(ESlateSizeRule::Fill);
			Size.Value = FillWeight;
			S->SetSize(Size);
		}
		return S;
	}

	UOverlaySlot* O(UOverlay* Overlay, UWidget* Child, EHorizontalAlignment H, EVerticalAlignment V, const FMargin& Padding)
	{
		UOverlaySlot* S = Overlay->AddChildToOverlay(Child);
		S->SetHorizontalAlignment(H);
		S->SetVerticalAlignment(V);
		S->SetPadding(Padding);
		return S;
	}

	void SetBar(const FIhBar& Bar, float Value01)
	{
		const float V = FMath::Clamp(Value01, 0.f, 1.f);
		UBorder* Fill = Bar.Fill.Get();
		UBorder* Rest = Bar.Rest.Get();
		if (!Fill || !Rest)
		{
			return;
		}
		if (UHorizontalBoxSlot* S = Cast<UHorizontalBoxSlot>(Fill->Slot))
		{
			FSlateChildSize Size(ESlateSizeRule::Fill);
			Size.Value = V;
			S->SetSize(Size);
		}
		if (UHorizontalBoxSlot* S = Cast<UHorizontalBoxSlot>(Rest->Slot))
		{
			FSlateChildSize Size(ESlateSizeRule::Fill);
			Size.Value = 1.f - V;
			S->SetSize(Size);
		}
		Fill->SetVisibility(V > 0.001f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

// --- builder -------------------------------------------------------------------------

UCanvasPanel* FIhLayoutBuilder::Canvas(FName Name)
{
	UCanvasPanel* C = New<UCanvasPanel>(Name);
	C->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	return C;
}

UVerticalBox* FIhLayoutBuilder::VBox(FName Name)
{
	UVerticalBox* B = New<UVerticalBox>(Name);
	B->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	return B;
}

UHorizontalBox* FIhLayoutBuilder::HBox(FName Name)
{
	UHorizontalBox* B = New<UHorizontalBox>(Name);
	B->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	return B;
}

UOverlay* FIhLayoutBuilder::Overlay(FName Name)
{
	UOverlay* O = New<UOverlay>(Name);
	O->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	return O;
}

UScrollBox* FIhLayoutBuilder::Scroll(FName Name)
{
	UScrollBox* S = New<UScrollBox>(Name);
	// The engine scrollbar would clash with the panels; the wheel and keys still scroll.
	S->SetScrollBarVisibility(ESlateVisibility::Collapsed);
	return S;
}

UTextBlock* FIhLayoutBuilder::Text(const FText& Value, EIhFontRole Role, float Size, FName Weight, EIhTone Tone, float Alpha, FName Name)
{
	UTextBlock* T = New<UTextBlock>(Name);
	T->SetText(Value);
	T->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (Screen)
	{
		Screen->RegisterText(T, Role, Size, Weight, Tone, Alpha);
	}
	else
	{
		T->SetFont(IhStyle::Font(&Tree, Role, Size, Weight));
		T->SetColorAndOpacity(FSlateColor(IhStyle::Tone(&Tree, Tone, Alpha)));
	}
	return T;
}

UTextBlock* FIhLayoutBuilder::Para(const FText& Value, EIhFontRole Role, float Size, FName Weight, EIhTone Tone, float Alpha, FName Name)
{
	UTextBlock* T = Text(Value, Role, Size, Weight, Tone, Alpha, Name);
	T->SetAutoWrapText(true);
	return T;
}

UTextBlock* FIhLayoutBuilder::Label(const FText& Value, EIhTone Tone, FName Name)
{
	UTextBlock* T = Text(Value, EIhFontRole::Record, 11.f, IhStyle::Medium, Tone, 1.f, Name);
	T->SetTextTransformPolicy(ETextTransformPolicy::ToUpper);
	return T;
}

UBorder* FIhLayoutBuilder::Box(EIhTone Fill, float Radius, const FMargin& Padding, float Alpha, EIhTone Outline, float OutlineWidth, FName Name)
{
	UBorder* B = New<UBorder>(Name);
	B->SetPadding(Padding);
	// Panels don't take clicks: the town under them still can.
	B->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	if (Screen)
	{
		Screen->RegisterBox(B, Fill, Radius, Alpha, Outline, OutlineWidth);
	}
	else
	{
		B->SetBrush(IhStyle::Rounded(IhStyle::Tone(&Tree, Fill, Alpha), Radius, IhStyle::Tone(&Tree, Outline), OutlineWidth));
	}
	return B;
}

UBorder* FIhLayoutBuilder::Panel(const FMargin& Padding, float Radius, FName Name)
{
	return Box(EIhTone::Panel, Radius, Padding, 1.f, EIhTone::Clear, 0.f, Name);
}

UBorder* FIhLayoutBuilder::Disc(EIhTone Fill, float Diameter, UWidget* Content, float Alpha)
{
	UBorder* B = Box(Fill, Diameter * 0.5f, FMargin(0.f), Alpha);
	B->SetHorizontalAlignment(HAlign_Center);
	B->SetVerticalAlignment(VAlign_Center);
	USizeBox* S = New<USizeBox>();
	S->SetWidthOverride(Diameter);
	S->SetHeightOverride(Diameter);
	B->SetContent(S);
	if (Content)
	{
		S->SetContent(Content);
		if (USizeBoxSlot* Slot = Cast<USizeBoxSlot>(Content->Slot))
		{
			Slot->SetHorizontalAlignment(HAlign_Center);
			Slot->SetVerticalAlignment(VAlign_Center);
		}
	}
	return B;
}

USizeBox* FIhLayoutBuilder::Sized(UWidget* Child, float Width, float Height)
{
	USizeBox* S = New<USizeBox>();
	if (Width > 0.f)
	{
		S->SetWidthOverride(Width);
	}
	if (Height > 0.f)
	{
		S->SetHeightOverride(Height);
	}
	if (Child)
	{
		S->SetContent(Child);
	}
	return S;
}

USpacer* FIhLayoutBuilder::Space(float Width, float Height)
{
	USpacer* S = New<USpacer>();
	S->SetSize(FVector2D(Width, Height));
	return S;
}

UBorder* FIhLayoutBuilder::Rule(float Width, float Height, EIhTone Tone)
{
	UBorder* B = Box(Tone, 0.f, FMargin(0.f));
	USizeBox* S = New<USizeBox>();
	S->SetHeightOverride(Height);
	if (Width > 0.f)
	{
		S->SetWidthOverride(Width);
	}
	B->SetContent(S);
	return B;
}

FIhBar FIhLayoutBuilder::Bar(EIhTone FillTone, float Width, float Height)
{
	FIhBar Bar;
	UBorder* Track = Box(EIhTone::Track, Height * 0.5f, FMargin(0.f));
	UHorizontalBox* Row = HBox();
	UBorder* Fill = Box(FillTone, Height * 0.5f, FMargin(0.f));
	Fill->SetContent(Sized(nullptr, 0.f, Height));
	USpacer* RestSpace = Space(0.f, Height);
	UBorder* Rest = Box(EIhTone::Clear, 0.f, FMargin(0.f));
	Rest->SetContent(RestSpace);
	IhSlot::H(Row, Fill, FMargin(0.f), VAlign_Fill, 0.5f);
	IhSlot::H(Row, Rest, FMargin(0.f), VAlign_Fill, 0.5f);
	Track->SetContent(Row);
	Bar.Box = Row;
	Bar.Fill = Fill;
	Bar.Rest = Rest;
	Bar.Root = Sized(Track, Width, Height);
	return Bar;
}

UIhButton* FIhLayoutBuilder::Button(const FText& LabelText, EIhButtonLook Look, const FText& Hint, FName Name)
{
	UIhButton* B = Tree.ConstructWidget<UIhButton>(UIhButton::StaticClass(), Name);
	B->Setup(LabelText, Look, Hint);
	if (Screen)
	{
		Screen->RegisterButton(B);
	}
	return B;
}
