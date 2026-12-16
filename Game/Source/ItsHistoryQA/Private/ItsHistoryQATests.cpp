// QA studio automation tests for It's History (a game by Apoth/TP).
//
//   ItsHistory.QA.Sim.HashStable        the no-player town hashes the same twice (ih.hashcheck)
//   ItsHistory.QA.Sim.Playthrough.<p>   one seeded playthrough per QA player policy, with
//                                       world invariants; the hash must match the GCC/Clang
//                                       value in Tools/QA/Expected/runs-seed1.csv
//   ItsHistory.QA.Sim.Probes            the player-API exploit probes (known bugs fail here
//                                       until the sim fixes them)
#include "Modules/ModuleManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include "IHSimSubsystem.h"

#include "Lib/IHQaInclude.h"
IH_QA_BEGIN
#include "Playthrough.h"
#include "Probes.h"
#include "QaPolicies.h"
IH_QA_END

IMPLEMENT_MODULE(FDefaultModuleImpl, ItsHistoryQA)

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags QaFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	// Same settings as the committed expectations (see Tools/QA/README.md).
	qa::PlayOptions ExpectedRunOptions()
	{
		qa::PlayOptions O;
		O.lives = 3;
		O.maxYears = 300;
		O.checkEvery = 13;
		return O;
	}

	// policy -> hash from Tools/QA/Expected/runs-seed1.csv (column 9 of runs.csv).
	TMap<FString, FString> LoadExpectedHashes()
	{
		TMap<FString, FString> Out;
		TArray<FString> Lines;
		const FString Path = FString(TEXT(IH_QA_DIR)) / TEXT("Expected/runs-seed1.csv");
		if (!FFileHelper::LoadFileToStringArray(Lines, *Path)) return Out;
		for (int32 i = 1; i < Lines.Num(); ++i)
		{
			TArray<FString> Cols;
			Lines[i].ParseIntoArray(Cols, TEXT(","), false);
			if (Cols.Num() > 8 && Cols[1] == TEXT("1")) Out.Add(Cols[0], Cols[8]);
		}
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIHQaHashStable, "ItsHistory.QA.Sim.HashStable", QaFlags)
bool FIHQaHashStable::RunTest(const FString& Parameters)
{
	const FString A = UIHSimSubsystem::RunHashCheck(1, 100);
	const FString B = UIHSimSubsystem::RunHashCheck(1, 100);
	AddInfo(FString::Printf(TEXT("IH_QA_HASHCHECK seed=1 years=100 hash=%s (Sim CI prints the GCC/Clang value)"), *A));
	TestEqual(TEXT("Two identical no-player towns hash the same"), A, B);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FIHQaPlaythrough, "ItsHistory.QA.Sim.Playthrough", QaFlags)
void FIHQaPlaythrough::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	for (const std::string& Policy : qa::allPolicies())
	{
		OutBeautifiedNames.Add(UTF8_TO_TCHAR(Policy.c_str()));
		OutTestCommands.Add(UTF8_TO_TCHAR(Policy.c_str()));
	}
}

bool FIHQaPlaythrough::RunTest(const FString& Parameters)
{
	const std::string Policy = TCHAR_TO_UTF8(*Parameters);
	std::vector<qa::LifeRow> Lives;
	qa::Violations V;
	const qa::RunRow Row = qa::playRun(ih::SimConfig{}, Policy, 1, ExpectedRunOptions(), Lives, V);
	const FString Hash = FString::Printf(TEXT("%016llx"), (unsigned long long)Row.hash);
	AddInfo(FString::Printf(TEXT("IH_QA_RUN policy=%s seed=1 lives=%d years=%d end=%s hash=%s wall=%.2fs"),
		*Parameters, Row.lives, Row.years, UTF8_TO_TCHAR(Row.end.c_str()), *Hash, Row.wallSec));

	for (const auto& KV : V.byRule)
	{
		FString Example = KV.second.examples.empty() ? FString() : UTF8_TO_TCHAR(KV.second.examples[0].c_str());
		AddError(FString::Printf(TEXT("Invariant %s broken %d time(s), e.g. %s"), UTF8_TO_TCHAR(KV.first.c_str()), KV.second.count, *Example));
	}
	if (Row.stuck) AddError(FString::Printf(TEXT("Soft-lock: %s"), UTF8_TO_TCHAR(Row.stuckWhy.c_str())));

	const TMap<FString, FString> Expected = LoadExpectedHashes();
	if (const FString* Want = Expected.Find(Parameters))
	{
		// A mismatch is a determinism bug on this compiler, unless Sim/ changed after
		// Tools/QA/Expected was regenerated: then regenerate it (README) and rerun.
		TestEqual(TEXT("Hash matches GCC/Clang (Tools/QA/Expected/runs-seed1.csv)"), Hash, *Want);
	}
	else
	{
		AddWarning(FString::Printf(TEXT("No expected hash for %s in Tools/QA/Expected/runs-seed1.csv"), *Parameters));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIHQaProbes, "ItsHistory.QA.Sim.Probes", QaFlags)
bool FIHQaProbes::RunTest(const FString& Parameters)
{
	for (const qa::ProbeResult& P : qa::runProbes(ih::SimConfig{}))
	{
		const FString Line = FString::Printf(TEXT("[%s] %s (%s): %s"), UTF8_TO_TCHAR(P.severity.c_str()),
			UTF8_TO_TCHAR(P.title.c_str()), UTF8_TO_TCHAR(P.id.c_str()), UTF8_TO_TCHAR(P.detail.c_str()));
		if (P.status == "FAIL") AddError(Line);
		else AddInfo(Line);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
