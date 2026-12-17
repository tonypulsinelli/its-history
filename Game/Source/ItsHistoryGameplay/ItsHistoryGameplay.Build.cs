using System.IO;
using UnrealBuildTool;

// ItsHistoryGameplay (Gameplay studio): the player's moment-to-moment loop in
// Unreal. Compiles the engine-independent rules in repo-root Libs/Gameplay/
// through one-line wrappers under Private/Lib/ (Gpl_<Name>.cpp, written here
// when the library gains a file; commit them), and runs them in
// UIHGameplaySubsystem on top of ItsHistorySim.
//
// Sim hooks that are agreed but may not have landed yet (SIM-10..13) and the
// Slice pace hook are detected by reading the headers, so this module builds
// against any main and switches each hook on by itself when it appears.
public class ItsHistoryGameplay : ModuleRules
{
	public ItsHistoryGameplay(ReadOnlyTargetRules Target) : base(Target)
	{
		bUseUnity = false;
		PCHUsage = PCHUsageMode.NoPCHs;
		bEnableExceptions = false;
		bUseRTTI = false;
		FPSemantics = FPSemanticsMode.Precise;

		string RepoRoot = Path.GetFullPath(Path.Combine(ModuleDirectory, "..", "..", ".."));
		string LibDir = Path.Combine(RepoRoot, "Libs", "Gameplay");
		if (!Directory.Exists(LibDir))
		{
			throw new BuildException("ItsHistoryGameplay: gameplay library not found at " + LibDir);
		}
		PublicIncludePaths.Add(Path.Combine(LibDir, "Public"));
		PrivateIncludePaths.Add(Path.Combine(LibDir, "Private"));
		WriteMissingLibWrappers(LibDir);

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "ItsHistorySim"
		});
		// Agreed sim hooks, switched on when their exact signature appears in
		// Sim/Public/ItsHistory/Simulation.h: 0 = not there yet, 1 = on PlayerApi,
		// 2 = on Simulation. The Slice pace hook is read from IHSimSubsystem.h.
		string SimApi = ReadOrEmpty(Path.Combine(RepoRoot, "Sim", "Public", "ItsHistory", "Simulation.h"));
		string SimSub = ReadOrEmpty(Path.Combine(RepoRoot, "Game", "Source", "ItsHistorySim", "Public", "IHSimSubsystem.h"));
		Define("IHG_SIM_LIFESTYLE", Where(SimApi, "setLifestyle(double"));                     // SIM-11
		Define("IHG_SIM_EDUCATION_EFFORT", Where(SimApi, "setEducationEffort(double"));        // SIM-12
		Define("IHG_SIM_WORK_PERFORMANCE", Where(SimApi, "setWorkPerformance(double"));        // SIM-12 (asked)
		Define("IHG_SIM_UNBORN", Where(SimApi, "std::vector<UnbornChild> unbornChildren() const")); // SIM-13
		Define("IHG_SIM_CAREER_LEVEL", Where(SimApi, "int careerLevel() const"));               // SIM-12
		Define("IHG_SIM_RISK_COOLDOWN", Where(SimApi, "int riskCooldownDaysLeft() const"));   // SIM-10 + Tony's cooldown
		Define("IHG_SIM_KEEP_TO_SELF", Where(SimApi, "void keepToYourself(bool"));             // SIM-22 (habit keep_to_self)
		Define("IHG_SIM_APPLY_JOB", Where(SimApi, "bool applyForJob(BuildingId"));             // SIM-23 (GPL-12: Autopilot looks for work)
		string SimTypes = ReadOrEmpty(Path.Combine(RepoRoot, "Game", "Source", "ItsHistorySim", "Public", "IHTypes.h"));
		Define("IHG_SLICE_VERB_DANGER", SimTypes.Contains("float Danger") ? 1 : 0);              // FIHVerbOption::Danger for TakeRisk
		Define("IHG_SLICE_VERB_PLACE", SimTypes.Contains("FName Place") ? 1 : 0);                // FIHVerbOption::Place (deathPlace, Came Up Laughing)
		Define("IHG_SLICE_PACE_SCALE", SimSub.Contains("void SetPaceScale(float") ? 1 : 0);   // normalScale
		// The preset's pace, for brief cards at the Demo preset (GPL-04): GetSecondsPerSimDay() is
		// the preset's pace divided by GetPaceScale().
		Define("IHG_SLICE_SECONDS_PER_DAY", SimSub.Contains("float GetSecondsPerSimDay() const") ? 1 : 0);
		Define("IHG_SLICE_PACE_READ", SimSub.Contains("float GetPaceScale() const") ? 1 : 0);
		// GPL-05 Signs: an explicit per-omen "read in the Almanac" flag (asked of Sim). Without it
		// SimSigns.h reads it from the Almanac record's facts the player's self knows.
		string SimModel = ReadOrEmpty(Path.Combine(RepoRoot, "Sim", "Public", "ItsHistory", "Model.h"));
		Define("IHG_SIM_OMEN_READ", SimModel.Contains("bool readInAlmanac") ? 1 : 0);
		// SIM-26 makes Fate.cpp's livesInPastHome public; SimSigns.h calls it then, else keeps its copy.
		Define("IHG_SIM_PAST_HOME", SimApi.Contains("bool livesInPastHome(const World&") ? 1 : 0);
		// NPC-13 (QA-27): who is at a building right now, indoors or out, from NPC life's plan.
		// Autopilot's familyHome/companyNearby read it; without it they stay clock stubs.
		string NpcLife = ReadOrEmpty(Path.Combine(RepoRoot, "Game", "Source", "ItsHistoryNPC", "Public", "IHNpcLife.h"));
		bool bWhoIsHere = NpcLife.Contains("void GetPeopleAt(int32 BuildingId, TArray<int32>& Out)");
		Define("IHG_NPC_WHO_IS_HERE", bWhoIsHere ? 1 : 0);
		if (bWhoIsHere) PrivateDependencyModuleNames.Add("ItsHistoryNPC");
	}

	// Which class a signature sits in: 1 PlayerApi, 2 Simulation, 0 absent.
	static int Where(string Api, string Signature)
	{
		int At = Api.IndexOf(Signature);
		if (At < 0) return 0;
		int Player = Api.IndexOf("class IH_API PlayerApi");
		int Sim = Api.IndexOf("class IH_API Simulation");
		bool bInPlayer = Player >= 0 && At > Player && (Sim < Player || At < Sim);
		return bInPlayer ? 1 : 2;
	}

	void Define(string Name, int Value)
	{
		PrivateDefinitions.Add(Name + "=" + Value);
	}

	static string ReadOrEmpty(string File)
	{
		return System.IO.File.Exists(File) ? System.IO.File.ReadAllText(File) : "";
	}

	void WriteMissingLibWrappers(string LibDir)
	{
		string WrapperDir = Path.Combine(ModuleDirectory, "Private", "Lib");
		Directory.CreateDirectory(WrapperDir);
		foreach (string Source in Directory.GetFiles(Path.Combine(LibDir, "Private"), "*.cpp"))
		{
			string Name = Path.GetFileNameWithoutExtension(Source);
			string Wrapper = Path.Combine(WrapperDir, "Gpl_" + Name + ".cpp");
			if (File.Exists(Wrapper)) continue;
			File.WriteAllText(Wrapper,
				"// Generated by ItsHistoryGameplay.Build.cs: compiles Libs/Gameplay/Private/" + Name + ".cpp into this module.\n" +
				"#include \"IHGplInclude.h\"\n" +
				"IH_GPL_BEGIN\n" +
				"#include \"" + Name + ".cpp\"\n" +
				"IH_GPL_END\n");
		}
	}
}
