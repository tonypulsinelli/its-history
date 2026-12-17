#include "ItsHistory.h"
#include "Modules/ModuleManager.h"
#include "Internationalization/StringTableRegistry.h"

// Game module. Registers Localization's string tables (Data/Localization/StringTables, staged to
// Content/ItsHistory/Core/Data/Localization/StringTables by Build.cs) so FText lookups and the
// localization gather see them. One literal line per table: the gatherer reads the macro arguments.
class FItsHistoryGameModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		LOCTABLE_FROMFILE_GAME("ItsHistory.Narrative_Achievements", "ItsHistory.Narrative_Achievements", "ItsHistory/Core/Data/Localization/StringTables/Narrative_Achievements.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.Narrative_Beats", "ItsHistory.Narrative_Beats", "ItsHistory/Core/Data/Localization/StringTables/Narrative_Beats.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.Narrative_CausalLoops", "ItsHistory.Narrative_CausalLoops", "ItsHistory/Core/Data/Localization/StringTables/Narrative_CausalLoops.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.Narrative_Gossip", "ItsHistory.Narrative_Gossip", "ItsHistory/Core/Data/Localization/StringTables/Narrative_Gossip.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.Narrative_Interactions", "ItsHistory.Narrative_Interactions", "ItsHistory/Core/Data/Localization/StringTables/Narrative_Interactions.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.Narrative_KnowledgeGating", "ItsHistory.Narrative_KnowledgeGating", "ItsHistory/Core/Data/Localization/StringTables/Narrative_KnowledgeGating.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.Narrative_LegacyTemplates", "ItsHistory.Narrative_LegacyTemplates", "ItsHistory/Core/Data/Localization/StringTables/Narrative_LegacyTemplates.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.Narrative_LifeEvents", "ItsHistory.Narrative_LifeEvents", "ItsHistory/Core/Data/Localization/StringTables/Narrative_LifeEvents.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.Narrative_NpcLines", "ItsHistory.Narrative_NpcLines", "ItsHistory/Core/Data/Localization/StringTables/Narrative_NpcLines.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.Narrative_RareEvents", "ItsHistory.Narrative_RareEvents", "ItsHistory/Core/Data/Localization/StringTables/Narrative_RareEvents.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.Narrative_SimFallbacks", "ItsHistory.Narrative_SimFallbacks", "ItsHistory/Core/Data/Localization/StringTables/Narrative_SimFallbacks.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.Narrative_Town", "ItsHistory.Narrative_Town", "ItsHistory/Core/Data/Localization/StringTables/Narrative_Town.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.Narrative_UiStrings", "ItsHistory.Narrative_UiStrings", "ItsHistory/Core/Data/Localization/StringTables/Narrative_UiStrings.csv");
		// UI tables (Localization #298, UI-28). IhUI's own loader reads the CSVs for Libs/UI and registers nothing.
		LOCTABLE_FROMFILE_GAME("ItsHistory.UI_Common", "ItsHistory.UI_Common", "ItsHistory/Core/Data/Localization/StringTables/UI_Common.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.UI_DayPlan", "ItsHistory.UI_DayPlan", "ItsHistory/Core/Data/Localization/StringTables/UI_DayPlan.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.UI_DeathRebirth", "ItsHistory.UI_DeathRebirth", "ItsHistory/Core/Data/Localization/StringTables/UI_DeathRebirth.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.UI_Echo", "ItsHistory.UI_Echo", "ItsHistory/Core/Data/Localization/StringTables/UI_Echo.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.UI_HouseKit", "ItsHistory.UI_HouseKit", "ItsHistory/Core/Data/Localization/StringTables/UI_HouseKit.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.UI_Hud", "ItsHistory.UI_Hud", "ItsHistory/Core/Data/Localization/StringTables/UI_Hud.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.UI_LifeLength", "ItsHistory.UI_LifeLength", "ItsHistory/Core/Data/Localization/StringTables/UI_LifeLength.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.UI_Notebook", "ItsHistory.UI_Notebook", "ItsHistory/Core/Data/Localization/StringTables/UI_Notebook.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.UI_Omen", "ItsHistory.UI_Omen", "ItsHistory/Core/Data/Localization/StringTables/UI_Omen.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.UI_Safety", "ItsHistory.UI_Safety", "ItsHistory/Core/Data/Localization/StringTables/UI_Safety.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.UI_SettingsMenu", "ItsHistory.UI_SettingsMenu", "ItsHistory/Core/Data/Localization/StringTables/UI_SettingsMenu.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.UI_SkipOverlay", "ItsHistory.UI_SkipOverlay", "ItsHistory/Core/Data/Localization/StringTables/UI_SkipOverlay.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.UI_TimeSkip", "ItsHistory.UI_TimeSkip", "ItsHistory/Core/Data/Localization/StringTables/UI_TimeSkip.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.UI_Wheel", "ItsHistory.UI_Wheel", "ItsHistory/Core/Data/Localization/StringTables/UI_Wheel.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.UI_GameplayCards", "ItsHistory.UI_GameplayCards", "ItsHistory/Core/Data/Localization/StringTables/UI_GameplayCards.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.UI_Build", "ItsHistory.UI_Build", "ItsHistory/Core/Data/Localization/StringTables/UI_Build.csv");
		LOCTABLE_FROMFILE_GAME("ItsHistory.UI_Achievements", "ItsHistory.UI_Achievements", "ItsHistory/Core/Data/Localization/StringTables/UI_Achievements.csv");
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FItsHistoryGameModule, ItsHistory, "ItsHistory");
