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
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FItsHistoryGameModule, ItsHistory, "ItsHistory");
