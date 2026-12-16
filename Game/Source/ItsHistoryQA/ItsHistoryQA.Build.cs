using System.IO;
using UnrealBuildTool;

// ItsHistoryQA (QA studio): editor-only automation tests. Owned by QA; Slice
// registers it in ItsHistory.uproject and ItsHistoryEditor.Target.cs.
//
// It compiles the engine-independent QA harness (repo-root Tools/QA/Source,
// never copied here) and the studio's runner policies (Runner/Policies.cpp)
// through one-line wrappers under Private/Lib/, the same way ItsHistorySim
// compiles Sim/. The tests then play exactly the games qa_playtest plays on
// GCC and Clang, so MSVC must print the same State hash.
//
// Run: UnrealEditor-Cmd.exe ItsHistory.uproject -ExecCmds="Automation RunTests ItsHistory.QA; Quit"
//      -unattended -nullrhi -nosplash -log   (Tools/QA/Unreal/README.md)
public class ItsHistoryQA : ModuleRules
{
	public ItsHistoryQA(ReadOnlyTargetRules Target) : base(Target)
	{
		bUseUnity = false;
		PCHUsage = PCHUsageMode.NoPCHs;
		bEnableExceptions = false;
		bUseRTTI = false;
		FPSemantics = FPSemanticsMode.Precise;

		string RepoRoot = Path.GetFullPath(Path.Combine(ModuleDirectory, "..", "..", ".."));
		string QaDir = Path.Combine(RepoRoot, "Tools", "QA");
		string RunnerDir = Path.Combine(RepoRoot, "Runner");
		if (!Directory.Exists(QaDir))
		{
			throw new BuildException("ItsHistoryQA: QA harness not found at " + QaDir);
		}
		PrivateIncludePaths.Add(Path.Combine(QaDir, "Source"));
		PrivateIncludePaths.Add(RunnerDir);
		PrivateDefinitions.Add("IH_QA_DIR=\"" + QaDir.Replace('\\', '/') + "\"");

		PrivateDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "ItsHistorySim"
		});
	}
}
