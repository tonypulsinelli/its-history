using UnrealBuildTool;

public class ItsHistoryEditorTarget : TargetRules
{
	public ItsHistoryEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "ItsHistorySim", "ItsHistoryCharacters", "ItsHistoryTown", "ItsHistoryGameplay", "ItsHistoryNPC", "ItsHistoryAnimation", "ItsHistory", "ItsHistoryBuild", "ItsHistoryUI", "ItsHistoryCinematics", "ItsHistoryVFX", "ItsHistoryLighting", "ItsHistoryAudio", "ItsHistoryVehicles", "ItsHistoryInteriors", "ItsHistoryWorld", "ItsHistoryQA" });
	}
}
