// Module-private helpers for the code-built layouts: palette and theme
// lookup, rounded brushes, and a small builder for widget trees.
#pragma once

#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "CoreMinimal.h"
#include "IhActivatableScreen.h"
#include "IhButton.h"
#include "IhUITypes.h"
#include "Styling/SlateBrush.h"
#include "Blueprint/WidgetTree.h"
#include "Widgets/Layout/Anchors.h"

class UIhActivatableScreen;
class UIhUITheme;

namespace IhStyle
{
	// The UI subsystem's theme (DA_IH_UITheme, or a code-default one), or the
	// class default when there is no game instance (editor previews).
	UIhUITheme* Theme(const UObject* Context);
	FIhPalette Palette(const UObject* Context);
	FLinearColor Tone(const UObject* Context, EIhTone Tone, float Alpha = 1.f);
	FLinearColor Tone(const FIhPalette& Palette, EIhTone Tone, float Alpha = 1.f);
	FSlateFontInfo Font(const UObject* Context, EIhFontRole Role, float Size, FName Weight);

	// A rounded box (radius in slate units; Radius < 0 = pill, half the height).
	FSlateBrush Rounded(const FLinearColor& Fill, float Radius, const FLinearColor& Outline = FLinearColor::Transparent, float OutlineWidth = 0.f);

	// Weights.
	extern const FName Regular;
	extern const FName Medium;
	extern const FName SemiBold;
	extern const FName Bold;
	extern const FName ExtraBold;
	extern const FName Black;
}

namespace IhSlot
{
	UCanvasPanelSlot* Pin(UCanvasPanel* Canvas, UWidget* Child, const FAnchors& Anchors, const FVector2D& Alignment, const FVector2D& Position,
		const FVector2D& Size = FVector2D::ZeroVector);
	UCanvasPanelSlot* Fill(UCanvasPanel* Canvas, UWidget* Child, const FMargin& Inset = FMargin(0.f));
	UVerticalBoxSlot* V(UVerticalBox* Box, UWidget* Child, const FMargin& Padding = FMargin(0.f), EHorizontalAlignment H = HAlign_Fill, float Fill = 0.f);
	UHorizontalBoxSlot* H(UHorizontalBox* Box, UWidget* Child, const FMargin& Padding = FMargin(0.f), EVerticalAlignment V = VAlign_Center, float Fill = 0.f);
	UOverlaySlot* O(UOverlay* Overlay, UWidget* Child, EHorizontalAlignment H = HAlign_Fill, EVerticalAlignment V = VAlign_Fill, const FMargin& Padding = FMargin(0.f));
	void SetBar(const FIhBar& Bar, float Value01);
}

// Builds widgets into a screen's WidgetTree and registers their fonts and
// colours with the screen, so palette and text-scale changes restyle them.
class FIhLayoutBuilder
{
public:
	FIhLayoutBuilder(UIhActivatableScreen& InScreen, UWidgetTree& InTree)
		: Screen(&InScreen), Tree(InTree) {}
	// For widgets that don't restyle (the primary layout).
	explicit FIhLayoutBuilder(UWidgetTree& InTree)
		: Screen(nullptr), Tree(InTree) {}

	template <typename T>
	T* New(FName Name = NAME_None)
	{
		return Tree.ConstructWidget<T>(T::StaticClass(), Name);
	}

	UCanvasPanel* Canvas(FName Name = NAME_None);
	UVerticalBox* VBox(FName Name = NAME_None);
	UHorizontalBox* HBox(FName Name = NAME_None);
	UOverlay* Overlay(FName Name = NAME_None);
	UScrollBox* Scroll(FName Name = NAME_None);

	UTextBlock* Text(const FText& Value, EIhFontRole Role, float Size, FName Weight, EIhTone Tone, float Alpha = 1.f, FName Name = NAME_None);
	// Wrapping text (paragraphs, notes).
	UTextBlock* Para(const FText& Value, EIhFontRole Role, float Size, FName Weight, EIhTone Tone, float Alpha = 1.f, FName Name = NAME_None);
	// A small mono caps label ("NEARBY", "OMEN").
	UTextBlock* Label(const FText& Value, EIhTone Tone = EIhTone::Muted, FName Name = NAME_None);

	UBorder* Box(EIhTone Fill, float Radius, const FMargin& Padding, float Alpha = 1.f, EIhTone Outline = EIhTone::Clear, float OutlineWidth = 0.f, FName Name = NAME_None);
	// The standard dark HUD / menu panel: rgba(29,27,24,0.88), radius 14.
	UBorder* Panel(const FMargin& Padding = FMargin(18.f, 14.f), float Radius = 14.f, FName Name = NAME_None);
	// A filled circle (radius = D / 2) with optional centred content.
	UBorder* Disc(EIhTone Fill, float Diameter, UWidget* Content = nullptr, float Alpha = 1.f);
	USizeBox* Sized(UWidget* Child, float Width, float Height);
	USpacer* Space(float Width, float Height);
	UBorder* Rule(float Width = 0.f, float Height = 1.f, EIhTone Tone = EIhTone::Track);
	FIhBar Bar(EIhTone Fill, float Width, float Height);
	UIhButton* Button(const FText& Label, EIhButtonLook Look, const FText& Hint = FText::GetEmpty(), FName Name = NAME_None);

	UIhActivatableScreen* Screen;
	UWidgetTree& Tree;
};

// Pooled list rows, built the same way at layout time and on demand.
// (Defined in IhScreenLayouts.cpp.)
struct FIhPersonRow;
struct FIhNoteRow;
struct FIhCardRow;
struct FIhPersonVM;

namespace IhRows
{
	// A person: initial disc, name, relation line, closeness bar, echo line.
	FIhPersonRow MakePerson(FIhLayoutBuilder& Build, bool bCompact);
	void FillPerson(UIhActivatableScreen& Screen, FIhPersonRow& Row, const FIhPersonVM& Person, bool bCompact);
	// A Notebook line: stamp, handwritten text, hint (ink or pencil colours).
	FIhNoteRow MakeNote(FIhLayoutBuilder& Build, bool bInk);
	// A small card (achievements).
	FIhCardRow MakeCard(FIhLayoutBuilder& Build);
}
