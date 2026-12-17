using System.IO;
using UnrealBuildTool;

// ItsHistoryInteriors (Interiors studio, INT-03): dresses house interiors in the live game.
// It's History, a game by Apoth/TP.
//
// Compiles the engine-independent dresser in repo-root Libs/Interiors/ through
// one-line wrappers under Private/Lib/ (Int_<Name>.cpp, written here when the
// library gains a file; commit them), fills ihi::House for every house from the
// sim (Private/IHInteriorsSimBridge.cpp, reading the const ih::World), and shows
// each result as an AIHInteriorActor of instanced meshes (UIHInteriorsSubsystem).
//
// Build mode's furniture (BLD-03) blocks the slots under it when the Build
// module's read API is there: detected by reading its public header, so this
// module builds against any main and switches the hook on by itself. Room light
// from Lighting (INT-07, IHI_LIGHTING) is detected the same way; the environment
// variable IHI_NO_LIGHTING=1 forces it off (Slice tests the no-Lighting build with it).
// INT-08 adds IHI_WINDOW_GLOW (World glass glow through AIHBuildingActor::SetWindowGlow),
// IHI_HOUSE_WINDOWS (porch lights from Lighting's EvaluateHouseWindows) and IHI_NIGHT_LIGHTS (the
// hand-off with Lighting's UIHNightLightsSubsystem), detected the same way; the last two need
// IHI_LIGHTING, so IHI_NO_LIGHTING=1 turns them off too.
public class ItsHistoryInteriors : ModuleRules
{
	public ItsHistoryInteriors(ReadOnlyTargetRules Target) : base(Target)
	{
		// Library files keep their own anonymous-namespace helpers: no unity merging.
		bUseUnity = false;
		PCHUsage = PCHUsageMode.NoPCHs;
		bEnableExceptions = false;
		bUseRTTI = false;
		// Same rounding as GCC/Clang, so MSVC dresses the same rooms (Interior hash).
		FPSemantics = FPSemanticsMode.Precise;

		string RepoRoot = Path.GetFullPath(Path.Combine(ModuleDirectory, "..", "..", ".."));
		string LibDir = Path.Combine(RepoRoot, "Libs", "Interiors");
		if (!Directory.Exists(LibDir))
		{
			throw new BuildException("ItsHistoryInteriors: interiors library not found at " + LibDir);
		}
		PublicIncludePaths.Add(Path.Combine(LibDir, "Public"));
		PrivateIncludePaths.Add(Path.Combine(LibDir, "Private"));
		WriteMissingLibWrappers(LibDir);
		// IHInteriorsSimBridge.h brackets the sim and library headers as third-party code in Unreal.
		PrivateDefinitions.Add("IHI_UNREAL=1");

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "ItsHistorySim"
		});
		// The -ihintproof run (AIHInteriorProof) waits for shader jobs (ShaderCompiler.h), as Lighting's proof does.
		PrivateDependencyModuleNames.Add("RenderCore");

		// Build mode's placed furniture (UIHBuildSubsystem::FindPlan / GetPieces / GetLotCells).
		string BuildApi = ReadOrEmpty(Path.Combine(RepoRoot, "Game", "Source", "ItsHistoryBuild", "Public", "IHBuildSubsystem.h"));
		bool bBuildPieces = BuildApi.Contains("TArray<FIHBuildPieceView> GetPieces(int32 BuildingId) const")
			&& BuildApi.Contains("const ihb::Plan* FindPlan(int32 BuildingId) const")
			&& BuildApi.Contains("FIntPoint GetLotCells(int32 BuildingId) const");
		if (bBuildPieces)
		{
			PrivateDependencyModuleNames.Add("ItsHistoryBuild");
		}
		PrivateDefinitions.Add("IHI_BUILD_PIECES=" + (bBuildPieces ? "1" : "0"));

		// INT-07: room light from the Lighting studio's model (AIHLightingAtmosphere::Get and
		// EvaluateRoomLight, LGT-08), the same way: only when that module and its API are there.
		// Without it the lamps keep INT-03's fixed candela and the windows get no light.
		// Environment switch for Slice's runner: IHI_NO_LIGHTING=1 builds this module as if Lighting
		// weren't there (IHI_LIGHTING=0), to test that build without renaming files. Anything else, or
		// unset: detected as above. UBT caches the makefile, so after changing it rebuild with
		// -NoUBTMakefiles (or touch this file) for the switch to take effect.
		string LightingDir = Path.Combine(RepoRoot, "Game", "Source", "ItsHistoryLighting");
		string LightingApi = ReadOrEmpty(Path.Combine(LightingDir, "Public", "IHLightingAtmosphere.h"));
		bool bLighting = Directory.Exists(LightingDir)
			&& LightingApi.Contains("static AIHLightingAtmosphere* Get(const UObject* WorldContext);")
			&& LightingApi.Contains("FIHRoomLight EvaluateRoomLight(FName RoomKind, bool bOccupied, bool bAsleep, float WindowAzimuthDeg,");
		if (System.Environment.GetEnvironmentVariable("IHI_NO_LIGHTING") == "1")
		{
			bLighting = false;
			System.Console.WriteLine("ItsHistoryInteriors: IHI_NO_LIGHTING=1, building with IHI_LIGHTING=0");
		}
		if (bLighting)
		{
			PrivateDependencyModuleNames.Add("ItsHistoryLighting");
		}
		PrivateDefinitions.Add("IHI_LIGHTING=" + (bLighting ? "1" : "0"));

		// INT-08: windows glow from the street, porch lights, and the hand-off with Lighting's night
		// lights. Each detected by header text like the above, so this builds against any main.
		// IHI_WINDOW_GLOW: Slice's AIHBuildingActor::SetWindowGlow (ItsHistorySim, already a dependency).
		string BuildingApi = ReadOrEmpty(Path.Combine(RepoRoot, "Game", "Source", "ItsHistorySim", "Public", "IHBuildingActor.h"));
		bool bWindowGlow = BuildingApi.Contains("bool SetWindowGlow(FVector LocalPos, float Glow, FLinearColor Color, float MaxDistCm");
		PrivateDefinitions.Add("IHI_WINDOW_GLOW=" + (bWindowGlow ? "1" : "0"));
		// IHI_HOUSE_WINDOWS: Lighting's AIHLightingAtmosphere::EvaluateHouseWindows and FIHHouseWindows'
		// porch (LGT-06), for the porch lights. Without it: no porch lights.
		string LightingTypes = ReadOrEmpty(Path.Combine(LightingDir, "Public", "IHLightingTypes.h"));
		bool bHouseWindows = bLighting
			&& LightingApi.Contains("FIHHouseWindows EvaluateHouseWindows(int32 HouseId, bool bOccupied, bool bAsleep, float FrontAzimuthDeg, float Upkeep) const;")
			&& LightingTypes.Contains("float PorchCandela")
			&& LightingTypes.Contains("FLinearColor PorchColor");
		PrivateDefinitions.Add("IHI_HOUSE_WINDOWS=" + (bHouseWindows ? "1" : "0"));
		// IHI_NIGHT_LIGHTS: Lighting's UIHNightLightsSubsystem::SetHouseLitByInteriors (LGT-17, PR #284):
		// we tell it which houses we light, so it leaves their windows and porch to us.
		string NightLightsApi = ReadOrEmpty(Path.Combine(LightingDir, "Public", "IHNightLightsSubsystem.h"));
		bool bNightLights = bLighting
			&& NightLightsApi.Contains("static UIHNightLightsSubsystem* Get(const UObject* WorldContext);")
			&& NightLightsApi.Contains("void SetHouseLitByInteriors(int32 HouseId, bool");
		PrivateDefinitions.Add("IHI_NIGHT_LIGHTS=" + (bNightLights ? "1" : "0"));
		System.Console.WriteLine("ItsHistoryInteriors: IHI_LIGHTING=" + (bLighting ? 1 : 0) + " IHI_BUILD_PIECES=" + (bBuildPieces ? 1 : 0)
			+ " IHI_WINDOW_GLOW=" + (bWindowGlow ? 1 : 0) + " IHI_HOUSE_WINDOWS=" + (bHouseWindows ? 1 : 0) + " IHI_NIGHT_LIGHTS=" + (bNightLights ? 1 : 0));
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
			string Wrapper = Path.Combine(WrapperDir, "Int_" + Name + ".cpp");
			if (File.Exists(Wrapper)) continue;
			File.WriteAllText(Wrapper,
				"// Generated by ItsHistoryInteriors.Build.cs: compiles Libs/Interiors/Private/" + Name + ".cpp into this module.\n" +
				"#include \"IHIntInclude.h\"\n" +
				"IH_INT_BEGIN\n" +
				"#include \"" + Name + ".cpp\"\n" +
				"IH_INT_END\n");
		}
	}
}
