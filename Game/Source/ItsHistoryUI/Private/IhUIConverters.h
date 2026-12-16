// Conversions between Libs/UI (plain C++, UTF-8, ih::ui) and Unreal types.
// Private to the module: no Libs/UI or sim type appears in a public header.
//
// Always available: strings, colours, palettes, accessibility settings, the
// content filter and the achievement catalog (sim-free Libs/UI files).
// Only with IH_UI_USE_RAW_SIM: converters for the view models the Libs/UI
// builders make from the raw ih::Simulation.
#pragma once

#include "CoreMinimal.h"
#include "IhUITypes.h"
#include "Lib/IhUILibInclude.h"

IH_UI_LIB_BEGIN
#include "ItsHistoryUI/ContentSafety.h"
#include "ItsHistoryUI/Settings.h"
#include "ItsHistoryUI/Theme.h"
#include "ItsHistoryUI/ViewModels.h" // types only; builders are called only when IH_UI_USE_RAW_SIM
IH_UI_LIB_END

#include <string>

namespace IhUI
{
	FString ToFString(const std::string& Utf8);
	FText ToText(const std::string& Utf8);
	std::string ToUtf8(const FString& Str);
	// sRGB token -> linear colour for UMG/Slate.
	FLinearColor ToLinear(const ih::ui::Rgba& C);

	// The content rule (Libs/UI ContentSafety): returns Text unchanged when it
	// is clean, else a neutral fallback. Every sim string shown passes here.
	FString SafeString(const FString& Text);
	FText SafeText(const FString& Text);
	bool IsIntimate(const FString& Text);

	FIhPalette Convert(const ih::ui::Palette& P);
	FIhAccessibility Convert(const ih::ui::AccessibilitySettings& S);
	ih::ui::AccessibilitySettings ToCore(const FIhAccessibility& S);

	// Achievement catalog (sim-free): one VM for an id the sim granted.
	FIhAchievementVM MakeAchievement(const FString& Id, bool bEarned);
	// Catalog order, then anything else earned. Mirrors ih::ui::buildAchievements.
	TArray<FIhAchievementVM> MakeAchievements(const TArray<FString>& Earned);

	FIhRadialWedge MakeWedge(const FIhWheelVerbVM& Verb);
	FIhRadialWedge MakeWedge(const FIhWheelTopicVM& Topic);

#if IH_UI_USE_RAW_SIM
	FIhOmenVM Convert(const ih::ui::OmenVM& O);
	ih::ui::OmenInput ToCore(const FIhOmenVM& O);
	FIhPersonVM Convert(const ih::ui::PersonVM& V);
	FIhNotebookEntryVM Convert(const ih::ui::NotebookEntryVM& V, const ih::ui::Palette& P);
	FIhWheelTopicVM Convert(const ih::ui::WheelTopicVM& V, const ih::ui::Palette& P);
	FIhDeathVM Convert(const ih::ui::DeathVM& V);
	FIhTimeSkipVM Convert(const ih::ui::TimeSkipVM& V);
	FIhBirthCandidateVM Convert(const ih::ui::BirthCandidateVM& V);
	FIhRebirthVM Convert(const ih::ui::RebirthVM& V);
#endif
}
