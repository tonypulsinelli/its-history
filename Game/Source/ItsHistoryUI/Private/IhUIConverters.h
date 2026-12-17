// Conversions between Libs/UI (plain C++, UTF-8, ih::ui) and Unreal types.
// Private to the module: no Libs/UI or sim type appears in a public header.
//
// Always available: strings, colours, palettes, accessibility settings, the
// content filter, death and omen wording, the achievement catalog and the
// life-length presets (Libs/UI files that call no sim function, or only
// IH_API-exported ones: LifeLength calls ih::realSecondsPerSimDay).
// Only with IH_UI_USE_RAW_SIM: converters for the view models the Libs/UI
// builders make from the raw ih::Simulation.
#pragma once

#include "CoreMinimal.h"
#include "IhUITypes.h"
#include "Lib/IhUILibInclude.h"

IH_UI_LIB_BEGIN
#include "ItsHistoryUI/ContentSafety.h"
#include "ItsHistoryUI/LifeLength.h"
#include "ItsHistoryUI/Settings.h"
#include "ItsHistoryUI/Finds.h"
#include "ItsHistoryUI/Signs.h"
#include "ItsHistoryUI/Theme.h"
#include "ItsHistoryUI/UIText.h"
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

	// Death wording (Libs/UI ContentSafety): plain words, never a suicide's method.
	FText DeathKindLabel(EIHDeathKind Kind);
	FText DeathCause(EIHDeathKind Kind, const FString& RawCause, const FString& OtherName);
	// A death fact or record about a suicide with the method taken out.
	FString WithoutSuicideMethod(const FString& Text, const FString& FullName);
	// Only "<FullName> died (<Cause>)" (followed by " at <Age>" when Age >= 0)
	// is rewritten; other names, causes, ages and all other text stay as they are.
	FString WithoutSuicideMethodOf(const FString& Text, const FString& FullName, const FString& Cause, int32 Age);
	// For text known by id to be about FullName: any "<FullName> died (...)".
	FString WithoutSuicideMethodIfPresent(const FString& Text, const FString& FullName);
	FText SuicideCareNote();

	// Omens from the sim's text (contract path): a fact's toast, an Almanac's signs.
	FIhOmenToastVM MakeOmenToast(int32 FactId, const FString& FactText);
	// The same, with Gameplay's Signs applied: an unread sign shows only where it is written (UI-21).
	FIhOmenToastVM MakeGatedOmenToast(int32 FactId, const FString& FactText, const std::vector<ih::ui::SignInput>& Signs);
	TArray<FString> AlmanacSigns(const FString& AlmanacText);
	FText AlmanacPlace();
	FText AlmanacHint(bool bRead);

	// The sim's life-length presets (SimConfig::pacing), in EIHLifePreset order.
	TArray<FIhLifePresetVM> MakeLifePresets(const ih::SimConfig& Config);

	FIhRadialWedge MakeWedge(const FIhWheelVerbVM& Verb);
	FIhRadialWedge MakeWedge(const FIhWheelTopicVM& Topic);

#if IH_UI_USE_RAW_SIM
	FIhOmenVM Convert(const ih::ui::OmenVM& O);
	FIhOmenMeterVM Convert(const ih::ui::OmenMeterVM& M);
	FIhOmenToastVM Convert(const ih::ui::OmenToastVM& T);
	FIhPersonVM Convert(const ih::ui::PersonVM& V);
	FIhNotebookEntryVM Convert(const ih::ui::NotebookEntryVM& V, const ih::ui::Palette& P);
	FIhWheelTopicVM Convert(const ih::ui::WheelTopicVM& V, const ih::ui::Palette& P);
	FIhDeathVM Convert(const ih::ui::DeathVM& V);
	FIhTimeSkipVM Convert(const ih::ui::TimeSkipVM& V);
	FIhBirthCandidateVM Convert(const ih::ui::BirthCandidateVM& V);
	FIhRebirthVM Convert(const ih::ui::RebirthVM& V);
#endif
}
