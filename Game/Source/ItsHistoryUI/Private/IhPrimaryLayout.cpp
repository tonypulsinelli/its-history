#include "IhPrimaryLayout.h"

#include "Blueprint/WidgetTree.h"
#include "CommonActivatableWidget.h"
#include "Components/Overlay.h"
#include "Components/PanelWidget.h"
#include "Components/OverlaySlot.h"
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
