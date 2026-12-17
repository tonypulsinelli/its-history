using System.IO;
using System.Collections.Generic;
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
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "ItsHistorySim", "ItsHistoryTown", "ItsHistoryGameplay"
		});
		// Street lamps read the Lighting studio's sodium colour and candela (LGT-04).
		PrivateDependencyModuleNames.Add("ItsHistoryLighting");

		// Packaged builds read the studios' runtime JSON from Content/ItsHistory/Core/Data/<Studio>/
		// (DefaultGame.ini stages that folder as NonUFS). UBT copies Data/<Studio>/*.json there on
		// every build, editor builds included, so loaders that check Content first stay current;
		// the copies are gitignored. Edits made between builds (ih.town.reload) need a rebuild or
		// a fresh copy, and new JSON files need UBT to re-run.
		string RepoData = Path.GetFullPath(Path.Combine(ModuleDirectory, "..", "..", "..", "Data"));
		// Studios whose own module stages its folder (Animation, NPC, Vehicles, Lighting; Build stages World/kit*.json) are left out here.
		foreach (string Studio in new string[] { "Narrative", "Town", "Gameplay", "Build", "Cinematics", "Audio", "Characters", "Interiors", "VFX", "Localization", "World" })
		{
			string Dir = Path.Combine(RepoData, Studio);
			if (!Directory.Exists(Dir)) continue;
			var Files = new List<string>(Directory.GetFiles(Dir, "*.json", SearchOption.AllDirectories));
			Files.AddRange(Directory.GetFiles(Dir, "*.csv", SearchOption.AllDirectories));
			// Plain-text runtime tables too (World's dressing_town.txt: without it a packaged
			// game had no street props, Tony's rerun 17 Dec).
			Files.AddRange(Directory.GetFiles(Dir, "*.txt", SearchOption.AllDirectories));
			foreach (string File in Files)
			{
				string Rel = File.Substring(Dir.Length + 1).Replace('\\', '/');
				RuntimeDependencies.Add("$(ProjectDir)/Content/ItsHistory/Core/Data/" + Studio + "/" + Rel, File, StagedFileType.NonUFS);
			}
		}
	}
}
