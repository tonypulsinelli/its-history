#include "IhUISettings.h"

#include "IhActivatableScreen.h"
#include "IhPrimaryLayout.h"
#include "IhUITheme.h"

namespace IhUISettingsImpl
{
	// "/Game/ItsHistory/UI/<Folder>/<Name>.<Name>_C"
	static FSoftObjectPath WidgetClassPath(const TCHAR* Folder, const TCHAR* Name)
	{
		return FSoftObjectPath(FString::Printf(TEXT("/Game/ItsHistory/UI/%s/%s.%s_C"), Folder, Name, Name));
	}
}

UIhUISettings::UIhUISettings()
{
	using namespace IhUISettingsImpl;
	PrimaryLayoutClass = TSoftClassPtr<UIhPrimaryLayout>(WidgetClassPath(TEXT("Layout"), TEXT("WBP_PrimaryLayout")));
	HudScreenClass = TSoftClassPtr<UIhActivatableScreen>(WidgetClassPath(TEXT("Screens"), TEXT("WBP_Hud")));
	WheelScreenClass = TSoftClassPtr<UIhActivatableScreen>(WidgetClassPath(TEXT("Screens"), TEXT("WBP_Wheel")));
	NotebookScreenClass = TSoftClassPtr<UIhActivatableScreen>(WidgetClassPath(TEXT("Screens"), TEXT("WBP_Notebook")));
	LifeOverviewScreenClass = TSoftClassPtr<UIhActivatableScreen>(WidgetClassPath(TEXT("Screens"), TEXT("WBP_People")));
	DeathScreenClass = TSoftClassPtr<UIhActivatableScreen>(WidgetClassPath(TEXT("Screens"), TEXT("WBP_Death")));
	TimeSkipScreenClass = TSoftClassPtr<UIhActivatableScreen>(WidgetClassPath(TEXT("Screens"), TEXT("WBP_TimeSkip")));
	RebirthScreenClass = TSoftClassPtr<UIhActivatableScreen>(WidgetClassPath(TEXT("Screens"), TEXT("WBP_Rebirth")));
	AchievementsScreenClass = TSoftClassPtr<UIhActivatableScreen>(WidgetClassPath(TEXT("Screens"), TEXT("WBP_Achievements")));
	SettingsScreenClass = TSoftClassPtr<UIhActivatableScreen>(WidgetClassPath(TEXT("Screens"), TEXT("WBP_Settings")));
	TitleScreenClass = TSoftClassPtr<UIhActivatableScreen>(WidgetClassPath(TEXT("Screens"), TEXT("WBP_Title")));
	NewRunScreenClass = TSoftClassPtr<UIhActivatableScreen>(WidgetClassPath(TEXT("Screens"), TEXT("WBP_NewRun")));
	BuildBuyScreenClass = TSoftClassPtr<UIhActivatableScreen>(WidgetClassPath(TEXT("Screens"), TEXT("WBP_BuildBuy")));
	GameplayCardScreenClass = TSoftClassPtr<UIhActivatableScreen>(WidgetClassPath(TEXT("Screens"), TEXT("WBP_GameplayCard")));
	DayScreenClass = TSoftClassPtr<UIhActivatableScreen>(WidgetClassPath(TEXT("Screens"), TEXT("WBP_Day")));
	// Game/Scripts/ith_ui_widgets.py makes this one.
	Theme = TSoftObjectPtr<UIhUITheme>(FSoftObjectPath(TEXT("/Game/ItsHistory/UI/Theme/DA_IH_UITheme.DA_IH_UITheme")));
}
