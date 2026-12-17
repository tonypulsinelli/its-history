using System.IO;
using UnrealBuildTool;

// ItsHistoryUI (UI studio): HUD, Notebook, interaction wheel, life overview,
// death / time-skip / rebirth screens, achievements and accessibility, on
// CommonUI + MVVM. Reads the town through ItsHistorySim's UE contract
// (UIHSimSubsystem and the IHTypes.h views) and acts through
// AIHPlayerController::ChooseVerb (module ItsHistory). See Docs/Studios/UI.md.
//
// The UI studio's engine-independent view-model library lives in Libs/UI
// (never copied here). Its sources are compiled through one tiny wrapper per
// file under Private/Lib/ (UILib_<Name>.cpp, which #includes
// Libs/UI/Private/<Name>.cpp), the same way ItsHistorySim compiles Sim/.
// When Libs/UI gains a .cpp, this rules file writes the missing wrapper on the
// next build; commit it.
//
// The build and buy panels (Libs/UI BuildPanels.cpp) read the Build studio's
// rules library, Libs/Build (namespace ihb, never copied here). This module
// compiles it the same way, through BuildLib_<Name>.cpp wrappers under
// Private/Lib/ (written by this file when Libs/Build gains a .cpp; commit
// them), unless IH_UI_COMPILE_BUILD_LIB is 0. Libs/Build exports nothing, so
// in a modular (editor) build every module that calls it keeps its own copy:
// that is safe across DLLs (no globals, identical types). In a monolithic
// build two copies would be duplicate symbols, so when Slice's
// Game/Source/ItsHistoryBuild (BLD-03) also compiles Libs/Build, this module
// leaves it to that module there and links against it instead (see
// ShouldCompileBuildLib and Docs/Studios/UI.md, "Build and buy panels").
//
// IH_UI_USE_RAW_SIM (default 0): the Libs/UI builders read the raw
// ih::Simulation. Sim/ now exports every function they call with IH_API, and
// ItsHistorySim defines IH_API=ITSHISTORYSIM_API (Slice's branch), so the raw
// path can link; see Docs/Studios/UI.md section 5 for the symbol list. It
// stays 0 until the first PC build: then flip bUseRawSim below (or set the
// environment variable IH_UI_USE_RAW_SIM=1). At 0 only the files below are
// compiled and every screen is fed from the IHTypes.h views.
public class ItsHistoryUI : ModuleRules
{
	// Libs/UI/Private files that call nothing in the sim, or only IH_API-exported
	// free functions (LifeLength: ih::realSecondsPerSimDay). Checked with nm on
	// the standalone build. Always compiled.
	static readonly string[] SimFreeLibSources = {
		"AchievementCatalog", "BuildPanels", "ContentSafety", "DayPlan", "GameplayCards", "HouseKit", "LifeLength", "Settings", "SettingsMenu", "Signs", "Finds", "SkipOverlay", "SpeechBubbles", "Theme", "UIText"
	};

	const bool bUseRawSim = false;

	public ItsHistoryUI(ReadOnlyTargetRules Target) : base(Target)
	{
		// Each Libs/UI file is its own translation unit (anonymous-namespace
		// helpers may share names), like ItsHistorySim's Sim/ wrappers.
		bUseUnity = false;
		// No shared PCH, as in ItsHistorySim: the Libs/UI wrappers then see
		// only HAL/Platform.h, never engine macros. UE files include what they use.
		PCHUsage = PCHUsageMode.NoPCHs;
		// Libs/UI follows the sim's rules: no exceptions, no RTTI.
		bEnableExceptions = false;
		bUseRTTI = false;

		string RepoRoot = Path.GetFullPath(Path.Combine(ModuleDirectory, "..", "..", ".."));
		string LibDir = Path.Combine(RepoRoot, "Libs", "UI");
		if (!Directory.Exists(LibDir))
		{
			throw new BuildException("ItsHistoryUI: UI view-model library not found at " + LibDir);
		}
		PublicIncludePaths.Add(Path.Combine(LibDir, "Public"));
		PrivateIncludePaths.Add(Path.Combine(LibDir, "Private"));

		// The Build studio's ihb:: library (BuildPanels.cpp needs it).
		string BuildLibDir = Path.Combine(RepoRoot, "Libs", "Build");
		if (!Directory.Exists(BuildLibDir))
		{
			throw new BuildException("ItsHistoryUI: build and buy library not found at " + BuildLibDir);
		}
		PublicIncludePaths.Add(Path.Combine(BuildLibDir, "Public"));
		// Wrappers include "Build/Private/<Name>.cpp" from the Libs folder.
		PrivateIncludePaths.Add(Path.Combine(RepoRoot, "Libs"));
		bool bCompileBuildLib = ShouldCompileBuildLib(Target, RepoRoot);
		PublicDefinitions.Add("IH_UI_COMPILE_BUILD_LIB=" + (bCompileBuildLib ? "1" : "0"));
		// UIHBuildSubsystem (Build studio): build mode opens the build-buy screen
		// and prices house kits (UI-13, Private/IhBuildBridge). When this module
		// compiles its own Libs/Build copy (modular builds) the two copies are
		// separate DLL-private symbols; GetBuildContext fills our ihb::Plan from
		// the same headers. Monolithic: only ItsHistoryBuild's copy is compiled.
		PrivateDependencyModuleNames.Add("ItsHistoryBuild");
		WriteMissingBuildLibWrappers(BuildLibDir);

		// The Localization studio's formatter and string-table reader (UI-28): the
		// UI's text lives in Libs/UI/Strings/UI_<Area>.csv and renders through
		// ih::loc::format. Only the four files Libs/UI needs are compiled, through
		// LocLib_<Name>.cpp wrappers under Private/Lib/ (committed). No other
		// module compiles Libs/Localization yet; if one does, the monolithic
		// duplicate-symbol rule of Libs/Build above applies here too.
		string LocLibDir = Path.Combine(RepoRoot, "Libs", "Localization");
		if (!Directory.Exists(LocLibDir))
		{
			throw new BuildException("ItsHistoryUI: localization library not found at " + LocLibDir);
		}
		PublicIncludePaths.Add(Path.Combine(LocLibDir, "Public"));
		// (Its Private/ headers are found next to the .cpp files; not on the path.)
		// The English tables: UIhUISubsystem reads Content/ItsHistory/Core/Data/UI/
		// (packaged, NonUFS like the studios' Data/) or else the repo's Libs/UI/Strings.
		string StringsDir = Path.Combine(LibDir, "Strings");
		if (Directory.Exists(StringsDir))
		{
			foreach (string Csv in Directory.GetFiles(StringsDir, "*.csv"))
			{
				RuntimeDependencies.Add("$(ProjectDir)/Content/ItsHistory/Core/Data/UI/" + Path.GetFileName(Csv), Csv, StagedFileType.NonUFS);
			}
		}
		// Narrative's achievement and UI-copy text (Localization's generated tables,
		// read-only here; ih::ui::uiSharedTextTables()).
		foreach (string Shared in new string[] { "Narrative_Achievements", "Narrative_UiStrings" })
		{
			string SharedCsv = Path.Combine(RepoRoot, "Data", "Localization", "StringTables", Shared + ".csv");
			if (File.Exists(SharedCsv))
			{
				RuntimeDependencies.Add("$(ProjectDir)/Content/ItsHistory/Core/Data/Localization/StringTables/" + Shared + ".csv", SharedCsv, StagedFileType.NonUFS);
			}
		}

		bool bRaw = bUseRawSim || System.Environment.GetEnvironmentVariable("IH_UI_USE_RAW_SIM") == "1";
		PublicDefinitions.Add("IH_UI_USE_RAW_SIM=" + (bRaw ? "1" : "0"));

		WriteMissingLibWrappers(LibDir);

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "Slate", "SlateCore", "UMG",
			"CommonUI", "CommonInput", "EnhancedInput", "ModelViewViewModel", "FieldNotification",
			"DeveloperSettings", "ItsHistorySim"
		});
		// AIHPlayerController::ChooseVerb (Slice's gameplay module).
		PrivateDependencyModuleNames.Add("ItsHistory");
		// UIHGameplaySubsystem (Gameplay studio): stance, beats, dawn cards, mood, pacing (UI-07).
		PrivateDependencyModuleNames.Add("ItsHistoryGameplay");
		// UIHNpcLife (NPC life studio): townsfolk speech for the HUD's bubbles (UI-15).
		PrivateDependencyModuleNames.Add("ItsHistoryNPC");
		// QA-27: Nearby counts people inside nearby buildings once NPC life answers
		// "who is in this building" (NPC-13, UIHNpcLife::GetPeopleAt).
		string NpcHeader = Path.Combine(RepoRoot, "Game", "Source", "ItsHistoryNPC", "Public", "IHNpcLife.h");
		string NpcApi = File.Exists(NpcHeader) ? File.ReadAllText(NpcHeader) : "";
		ExternalDependencies.Add(NpcHeader);
		// UI-26: the records this life has read (Slice SLC-25, UIHSimSubsystem::GetReadRecords).
		string SimViewsHeader = Path.Combine(RepoRoot, "Game", "Source", "ItsHistorySim", "Public", "IHSimSubsystem.h");
		string SimViewsApi = File.Exists(SimViewsHeader) ? File.ReadAllText(SimViewsHeader) : "";
		ExternalDependencies.Add(SimViewsHeader);
		PrivateDefinitions.Add("IH_UI_SIM_READ_RECORDS=" + (HasDeclaration(SimViewsApi, "TArray<FIHRecordView> GetReadRecords() const") ? "1" : "0"));
		PrivateDefinitions.Add("IH_UI_NPC_PEOPLE_AT=" + (HasDeclaration(NpcApi, "void GetPeopleAt(int32 BuildingId") ? "1" : "0"));
		// UIHCinematicsSubsystem (Cinematics studio): the time-skip sequence the
		// time-skip screen dresses (UI-10). Cinematics depends only on ItsHistorySim.
		PrivateDependencyModuleNames.Add("ItsHistoryCinematics");
		// The wheel's "Take a risk" confirm shows the sim's chance and cooldown once
		// Gameplay publishes them (asked 16 Dec); switched on when the signatures appear.
		string GplHeader = Path.Combine(RepoRoot, "Game", "Source", "ItsHistoryGameplay", "Public", "IHGameplaySubsystem.h");
		string GplApi = File.Exists(GplHeader) ? File.ReadAllText(GplHeader) : "";
		// Re-run these rules when Gameplay's header changes.
		ExternalDependencies.Add(GplHeader);
		PrivateDefinitions.Add("IH_UI_GPL_RISK_CHANCE=" + (HasDeclaration(GplApi, "float GetRiskChance(float") ? "1" : "0"));
		PrivateDefinitions.Add("IH_UI_GPL_RISK_COOLDOWN=" + (HasDeclaration(GplApi, "int32 GetRiskCooldownSeasons(") ? "1" : "0"));
		// QA-28: Gameplay flags the season a life was born (or a save loaded) in (#214).
		string GplTypesHeader = Path.Combine(RepoRoot, "Game", "Source", "ItsHistoryGameplay", "Public", "IHGameplayTypes.h");
		string GplTypes = File.Exists(GplTypesHeader) ? File.ReadAllText(GplTypesHeader) : "";
		ExternalDependencies.Add(GplTypesHeader);
		// Beat cards: the deck's own header from Narrative ("In retirement"), Gameplay #266.
		PrivateDefinitions.Add("IH_UI_GPL_BEAT_KICKER=" + (HasDeclaration(GplTypes, "FText Kicker") ? "1" : "0"));
		PrivateDefinitions.Add("IH_UI_GPL_SEASON_PARTIAL=" + (HasDeclaration(GplTypes, "bool bPartial") ? "1" : "0"));
	}

	// A declaration on a line that is not a comment.
	static bool HasDeclaration(string Header, string Signature)
	{
		foreach (string Line in Header.Split('\n'))
		{
			string T = Line.Trim();
			if (!T.StartsWith("//") && T.Contains(Signature))
			{
				return true;
			}
		}
		return false;
	}

	// Whether this module compiles its own copy of Libs/Build. Environment
	// variable IH_UI_COMPILE_BUILD_LIB=0/1 overrides. Otherwise: always in a
	// modular build; in a monolithic build unless an ItsHistoryBuild module
	// compiles Libs/Build itself (its Build.cs names the Libs/Build folder).
	// This module always depends on ItsHistoryBuild (UI-13), so ItsHistoryBuild
	// must never depend on ItsHistoryUI: that would be a module cycle, and the
	// rules below refuse it.
	static bool ShouldCompileBuildLib(ReadOnlyTargetRules Target, string RepoRoot)
	{
		string Env = System.Environment.GetEnvironmentVariable("IH_UI_COMPILE_BUILD_LIB");
		if (Env == "0") return false;
		if (Env == "1") return true;
		if (Target.LinkType != TargetLinkType.Monolithic) return true;
		string Rules = Path.Combine(RepoRoot, "Game", "Source", "ItsHistoryBuild", "ItsHistoryBuild.Build.cs");
		if (!File.Exists(Rules)) return true;
		string Text = File.ReadAllText(Rules);
		bool bTheirs = (Text.Contains("\"Libs\"") && Text.Contains("\"Build\"")) || Text.Contains("Libs/Build");
		if (Text.Contains("\"ItsHistoryUI\""))
		{
			throw new BuildException("ItsHistoryUI: ItsHistoryBuild must not depend on ItsHistoryUI (UI depends on Build since UI-13).");
		}
		return !bTheirs;
	}

	void WriteMissingBuildLibWrappers(string BuildLibDir)
	{
		string WrapperDir = Path.Combine(ModuleDirectory, "Private", "Lib");
		Directory.CreateDirectory(WrapperDir);
		foreach (string Source in Directory.GetFiles(Path.Combine(BuildLibDir, "Private"), "*.cpp"))
		{
			string Name = Path.GetFileNameWithoutExtension(Source);
			string Wrapper = Path.Combine(WrapperDir, "BuildLib_" + Name + ".cpp");
			if (File.Exists(Wrapper)) continue;
			File.WriteAllText(Wrapper,
				"// Generated by ItsHistoryUI.Build.cs: compiles Libs/Build/Private/" + Name + ".cpp into this module\n" +
				"// (unless another module owns Libs/Build in a monolithic build: IH_UI_COMPILE_BUILD_LIB).\n" +
				"#include \"IhUILibInclude.h\"\n" +
				"#if IH_UI_COMPILE_BUILD_LIB\n" +
				"IH_UI_LIB_BEGIN\n" +
				"#include \"Build/Private/" + Name + ".cpp\"\n" +
				"IH_UI_LIB_END\n" +
				"#endif\n");
		}
	}

	void WriteMissingLibWrappers(string LibDir)
	{
		string WrapperDir = Path.Combine(ModuleDirectory, "Private", "Lib");
		Directory.CreateDirectory(WrapperDir);
		foreach (string Source in Directory.GetFiles(Path.Combine(LibDir, "Private"), "*.cpp"))
		{
			string Name = Path.GetFileNameWithoutExtension(Source);
			string Wrapper = Path.Combine(WrapperDir, "UILib_" + Name + ".cpp");
			if (File.Exists(Wrapper)) continue;
			bool bSimFree = System.Array.IndexOf(SimFreeLibSources, Name) >= 0;
			File.WriteAllText(Wrapper,
				"// Generated by ItsHistoryUI.Build.cs: compiles Libs/UI/Private/" + Name + ".cpp into this module.\n" +
				(bSimFree ? "// Sim-free: always compiled.\n" : "// Reads the raw sim: compiled only when IH_UI_USE_RAW_SIM is 1.\n") +
				"#include \"IhUILibInclude.h\"\n" +
				(bSimFree ? "" : "#if IH_UI_USE_RAW_SIM\n") +
				"IH_UI_LIB_BEGIN\n" +
				"#include \"" + Name + ".cpp\"\n" +
				"IH_UI_LIB_END\n" +
				(bSimFree ? "" : "#endif\n"));
		}
	}
}
