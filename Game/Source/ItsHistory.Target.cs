using UnrealBuildTool;

public class ItsHistoryTarget : TargetRules
{
	public ItsHistoryTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "ItsHistorySim", "ItsHistoryCharacters", "ItsHistoryTown", "ItsHistoryGameplay", "ItsHistoryNPC", "ItsHistoryAnimation", "ItsHistory", "ItsHistoryBuild", "ItsHistoryUI", "ItsHistoryCinematics", "ItsHistoryVFX", "ItsHistoryLighting", "ItsHistoryAudio", "ItsHistoryVehicles", "ItsHistoryInteriors", "ItsHistoryWorld" });
	}
}
