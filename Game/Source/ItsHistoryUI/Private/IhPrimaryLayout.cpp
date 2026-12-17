#include "IhPrimaryLayout.h"

#include "Blueprint/WidgetTree.h"
#include "CommonActivatableWidget.h"
#include "Components/Overlay.h"
#include "Components/PanelWidget.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "IhUIStyle.h"
#include "IhUISubsystem.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

void UIhPrimaryLayout::NativeOnInitialized()
{
	// Code-first: no designer tree (the native class, or an empty WBP_PrimaryLayout).
	if (WidgetTree && !IsDesignTime())
	{
		// An empty root panel (a new WBP's default canvas) counts as no tree.
		const UPanelWidget* RootPanel = Cast<UPanelWidget>(WidgetTree->RootWidget);
		if (RootPanel && RootPanel->GetChildrenCount() == 0)
		{
			WidgetTree->RootWidget = nullptr;
		}
	}
	if (WidgetTree && !WidgetTree->RootWidget && !IsDesignTime())
	{
		UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("LayerRoot"));
		Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		auto AddStack = [this, Root](FName Name) -> UCommonActivatableWidgetStack*
		{
			UCommonActivatableWidgetStack* Stack = WidgetTree->ConstructWidget<UCommonActivatableWidgetStack>(UCommonActivatableWidgetStack::StaticClass(), Name);
			UOverlaySlot* LayerSlot = Root->AddChildToOverlay(Stack);
			LayerSlot->SetHorizontalAlignment(HAlign_Fill);
			LayerSlot->SetVerticalAlignment(VAlign_Fill);
			return Stack;
		};
		GameLayer = AddStack(TEXT("GameLayer"));
		GameMenuLayer = AddStack(TEXT("GameMenuLayer"));
		// Cinematics' letterbox bars (UI-20): over the game, under the menus, never hit-testable.
		{
			FIhLayoutBuilder Build(*WidgetTree);
			SceneBars = Build.Overlay(TEXT("SceneBars"));
			SceneBars->SetVisibility(ESlateVisibility::Collapsed);
			UBorder* Top = Build.Box(EIhTone::Scrim, 0.f, FMargin(0.f), 1.f);
			UBorder* Bottom = Build.Box(EIhTone::Scrim, 0.f, FMargin(24.f, 0.f), 1.f);
			Top->SetBrushColor(FLinearColor::Black);
			Bottom->SetBrushColor(FLinearColor::Black);
			Bottom->SetVerticalAlignment(VAlign_Center);
			Bottom->SetHorizontalAlignment(HAlign_Center);
			SceneLine = Build.Text(FText::GetEmpty(), EIhFontRole::Record, 20.f, IhStyle::Medium, EIhTone::PanelText, 1.f, TEXT("SceneLine"));
			SceneLine->SetJustification(ETextJustify::Center);
			SceneLine->SetVisibility(ESlateVisibility::Collapsed);
			Bottom->SetContent(SceneLine);
			SceneBarTop = Build.Sized(Top, 0.f, 0.f);
			SceneBarBottom = Build.Sized(Bottom, 0.f, 0.f);
			IhSlot::O(SceneBars, SceneBarTop, HAlign_Fill, VAlign_Top);
			IhSlot::O(SceneBars, SceneBarBottom, HAlign_Fill, VAlign_Bottom);
			UOverlaySlot* BarsSlot = Root->AddChildToOverlay(SceneBars);
			BarsSlot->SetHorizontalAlignment(HAlign_Fill);
			BarsSlot->SetVerticalAlignment(VAlign_Fill);
		}
		MenuLayer = AddStack(TEXT("MenuLayer"));
		ModalLayer = AddStack(TEXT("ModalLayer"));
		WidgetTree->RootWidget = Root;
	}
	Super::NativeOnInitialized();
}

UCommonActivatableWidget* UIhPrimaryLayout::PushScreen(EIhUILayer Layer, TSubclassOf<UCommonActivatableWidget> ScreenClass)
{
	UCommonActivatableWidgetStack* Stack = GetLayer(Layer);
	if (!Stack || !ScreenClass)
	{
		return nullptr;
	}
	return Stack->AddWidget<UCommonActivatableWidget>(ScreenClass);
}

void UIhPrimaryLayout::PopScreen(UCommonActivatableWidget* Screen)
{
	// Containers remove a widget when it deactivates.
	if (Screen && Screen->IsActivated())
	{
		Screen->DeactivateWidget();
	}
}

void UIhPrimaryLayout::ClearLayer(EIhUILayer Layer)
{
	if (UCommonActivatableWidgetStack* Stack = GetLayer(Layer))
	{
		Stack->ClearWidgets();
	}
}

UCommonActivatableWidgetStack* UIhPrimaryLayout::GetLayer(EIhUILayer Layer) const
{
	switch (Layer)
	{
	case EIhUILayer::Game: return GameLayer;
	case EIhUILayer::GameMenu: return GameMenuLayer;
	case EIhUILayer::Menu: return MenuLayer;
	case EIhUILayer::Modal: return ModalLayer;
	}
	return nullptr;
}

void UIhPrimaryLayout::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const UGameInstance* GI = GetGameInstance();
	UIhUISubsystem* UI = GI ? GI->GetSubsystem<UIhUISubsystem>() : nullptr;
	float Weight = 0.f;
	FText Line;
	const bool bScene = UI && UI->GetSceneBars(Weight, Line);
	if (UI)
	{
		// A death, birth or milestone scene is the whole picture: the HUD, panels
		// and cards step aside (held until it ends) like under a menu.
		UI->SetSceneCover(bScene);
	}
	ApplySceneBars(Weight, Line);
}

void UIhPrimaryLayout::ApplySceneBars(float Weight, const FText& Line)
{
	if (!SceneBars || !SceneBarTop || !SceneBarBottom)
	{
		return; // a WBP_PrimaryLayout with its own tree draws no bars
	}
	const float ScreenHeight = GetCachedGeometry().GetLocalSize().Y;
	const float BarHeight = Weight * SceneBarScreenFraction * ScreenHeight;
	if (!(BarHeight >= 0.5f))
	{
		SceneBars->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	SceneBars->SetVisibility(ESlateVisibility::HitTestInvisible);
	SceneBarTop->SetHeightOverride(BarHeight);
	SceneBarBottom->SetHeightOverride(BarHeight);
	if (SceneLine)
	{
		if (!Line.EqualTo(ShownSceneLine))
		{
			ShownSceneLine = Line;
			SceneLine->SetText(Line);
		}
		// The line rides in the lower bar once the bars are mostly in.
		const float LineAlpha = FMath::Clamp((Weight - 0.5f) * 2.f, 0.f, 1.f);
		SceneLine->SetVisibility(!Line.IsEmpty() && LineAlpha > 0.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		SceneLine->SetRenderOpacity(LineAlpha);
	}
}
