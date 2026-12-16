#include "IhAccessibilitySettings.h"

#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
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

// The player's accessibility choices as console variables (UI-11), so any
// module can honour them without depending on ItsHistoryUI:
//   IConsoleManager::Get().FindConsoleVariable(TEXT("ih.access.ReduceMotion"))
// (null when the UI module isn't loaded: use the default then). Read-only by
// intent: only Apply() writes them (UI subsystem start-up and Settings > Apply,
// ECVF_SetByCode). A console-typed value outranks SetByCode until restart.
namespace IhAccessCVars
{
	static TAutoConsoleVariable<bool> ReduceMotion(TEXT("ih.access.ReduceMotion"), false,
		TEXT("Player setting (It's History UI): less camera and screen movement. Set by the Settings screen."));
	static TAutoConsoleVariable<bool> FlashingOff(TEXT("ih.access.FlashingOff"), false,
		TEXT("Player setting (It's History UI): no flashes or strobes (lightning, fireworks, camera flashes). Set by the Settings screen."));
	static TAutoConsoleVariable<bool> Subtitles(TEXT("ih.access.Subtitles"), true,
		TEXT("Player setting (It's History UI): show words for speech and important sounds. Set by the Settings screen."));
	static TAutoConsoleVariable<bool> HighContrast(TEXT("ih.access.HighContrast"), false,
		TEXT("Player setting (It's History UI): high-contrast panels and text. Set by the Settings screen."));
	static TAutoConsoleVariable<bool> AutoPause(TEXT("ih.access.AutoPause"), true,
		TEXT("Player setting (It's History UI): stop time for omens, deaths, echoes and achievements. Set by the Settings screen."));
}

void UIhAccessibilitySettings::Apply() const
{
	const FIhAccessibility S = GetSettings();
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetApplicationScale(S.UIScale);
	}
	IhAccessCVars::ReduceMotion->Set(S.bReduceMotion, ECVF_SetByCode);
	IhAccessCVars::FlashingOff->Set(S.bFlashingOff, ECVF_SetByCode);
	IhAccessCVars::Subtitles->Set(S.bSubtitles, ECVF_SetByCode);
	IhAccessCVars::HighContrast->Set(S.bHighContrast, ECVF_SetByCode);
	IhAccessCVars::AutoPause->Set(S.bAutoPauseOnImportant, ECVF_SetByCode);
}

UIhAccessibilitySettings* UIhAccessibilitySettings::GetIhAccessibilitySettings()
{
	return GetMutableDefault<UIhAccessibilitySettings>();
}
