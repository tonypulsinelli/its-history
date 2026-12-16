#include "IhPrimaryLayout.h"

#include "CommonActivatableWidget.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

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
