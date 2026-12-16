using UnrealBuildTool;

// ItsHistoryTown (Town studio): reads the town plan the Town studio generates
// (repo-root Data/Town/lots.json, roads.json, levels.json) and answers where every
// sim building stands. No game-module dependency: Slice's AIHTownDirector calls
// UIHTownLayout::FindLot and falls back to its own rows when an address is missing.
public class ItsHistoryTown : ModuleRules
{
	public ItsHistoryTown(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "Landscape" });
		PrivateDependencyModuleNames.AddRange(new string[] { "Json" });
		// UIHTownEditorLibrary builds the valley Landscape in the editor (TWN-05).
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.Add("UnrealEd");
		}
	}
}
