#include "IhAccessibilitySettings.h"

#include "Framework/Application/SlateApplication.h"
#include "IhUIConverters.h"
#include "ItsHistoryUI/Settings.h"

FIhAccessibility UIhAccessibilitySettings::GetSettings() const
{
	ih::ui::AccessibilitySettings S;
	if (!Serialized.IsEmpty())
	{
		ih::ui::parse(IhUI::ToUtf8(Serialized), S); // bad values keep defaults; result is clamped
	}
	return IhUI::Convert(S);
}

void UIhAccessibilitySettings::SetSettings(const FIhAccessibility& NewSettings)
{
	Serialized = IhUI::ToFString(ih::ui::serialise(IhUI::ToCore(NewSettings)));
	SaveConfig();
	Apply();
	OnChanged.Broadcast();
}

void UIhAccessibilitySettings::Apply() const
{
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetApplicationScale(GetSettings().UIScale);
	}
}

UIhAccessibilitySettings* UIhAccessibilitySettings::GetIhAccessibilitySettings()
{
	return GetMutableDefault<UIhAccessibilitySettings>();
}
