using UnrealBuildTool;

// Gameplay for the vertical slice: game mode, camera, controller, town
// director, placeholder HUD and the shot director. Talks to the simulation
// only through ItsHistorySim's UE-side API (UIHSimSubsystem and view structs),
// never through ih:: directly.
public class ItsHistory : ModuleRules
{
	public ItsHistory(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "ItsHistorySim"
		});
	}
}
