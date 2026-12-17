#include "IHSimSubsystem.h"

#include <atomic>

#include "ItsHistorySim.h"
#include "IHSettings.h"
#include "IHDataAssets.h"

#include "Async/Async.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/Parse.h"
#include "Misc/ScopeLock.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Sound/SoundBase.h"

#include "Sim/IHSimInclude.h"
IH_SIM_BEGIN
#include "ItsHistory/Simulation.h"
IH_SIM_END

#define LOCTEXT_NAMESPACE "ItsHistory"

namespace
{
	// Proof-only: force the town upkeep the presentation reads (street lamps, windows), e.g.
	// -ExecCmds="ih.town.upkeep 0.2" for a run-down street. Below 0 = off. Never changes the sim.
	float GIHTownUpkeepOverride = -1.f;
	FAutoConsoleVariableRef CVarIHTownUpkeep(TEXT("ih.town.upkeep"), GIHTownUpkeepOverride,
		TEXT("Force GetTownUpkeep() for proof shots (0..1; below 0 = off). Presentation only."), ECVF_Cheat);
}

float UIHSimSubsystem::GetTownUpkeep() const
{
	return GIHTownUpkeepOverride >= 0.f ? FMath::Clamp(GIHTownUpkeepOverride, 0.f, 1.f) : TownUpkeep;
}

// ---------------------------------------------------------------------------
// The player's side of ih::PlayerAgent. The player acts in real time through
// DoVerb, so takeTurn does nothing; bonding and children follow two stances
// the player sets on the life card.
class FIHPlayerAgent : public ih::PlayerAgent
{
public:
	bool bOpenToRomance = true;
	bool bTryingForChild = false;

	// Rebirth choice. chooseBirth runs on the time-skip worker thread and waits for the game thread's answer.
	static constexpr int32 NoAnswer = MIN_int32;
	FCriticalSection ChoiceLock;
	TArray<FIHBirthChoiceView> Choices;
	std::atomic<bool> bAwaiting{ false };
	std::atomic<bool> bCancel{ false };
	std::atomic<int32> Answer{ NoAnswer };
	bool bAutoChoose = false; // shot script / headless: take the likeliest birth at once
	TFunction<void(const ih::World&, const std::vector<ih::PersonId>&, TArray<FIHBirthChoiceView>&)> Describe;

	virtual int chooseBirth(const ih::World& W, const std::vector<ih::PersonId>& Mothers) override
	{
		if (Mothers.empty() || bCancel) return -1;
		if (bAutoChoose) return 0;
		TArray<FIHBirthChoiceView> V;
		if (Describe) Describe(W, Mothers, V);
		{
			FScopeLock Lock(&ChoiceLock);
			Choices = MoveTemp(V);
		}
		Answer = NoAnswer;
		bAwaiting = true;
		while (!bCancel && Answer.load() == NoAnswer)
		{
			FPlatformProcess::Sleep(0.05f);
		}
		bAwaiting = false;
		const int32 A = Answer.load();
		return (bCancel || A == NoAnswer || A < 0 || A >= int32(Mothers.size())) ? -1 : A;
	}

	/** Release a waiting worker (new run, shutdown). */
	void Cancel() { bCancel = true; }
	void Rearm() { bCancel = false; Answer = NoAnswer; }

	virtual bool acceptsBond(const ih::World&, const ih::Person&, const ih::Person&) override { return bOpenToRomance; }
	virtual bool wantsChild(const ih::World&, const ih::Person& Self) override
	{
		return bTryingForChild && Self.partner != ih::kNone;
	}
};

namespace
{
	FString ToF(const std::string& S) { return UTF8_TO_TCHAR(S.c_str()); }
	std::string ToS(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }

	// Content rule: a suicide's method never reaches players. Sim writes deaths as
	// "<Name> died (<cause>) at N"; for anyone who died by suicide, show "died by suicide".
	// (Sim is asked to write it that way at the source; this guard stays either way.)
	std::string SafeS(const ih::World& W, std::string S)
	{
		if (S.find(" died (") == std::string::npos) return S;
		for (const ih::Person& P : W.people)
		{
			if (P.alive() || !(P.suicide || P.deathKind == ih::DeathKind::Suicide)) continue;
			const std::string From = P.fullName() + " died (" + P.causeOfDeath + ")";
			const std::string To = P.fullName() + " died by suicide";
			for (size_t At = S.find(From); At != std::string::npos; At = S.find(From, At + To.size()))
				S.replace(At, From.size(), To);
		}
		return S;
	}
	FString ToSafe(const ih::World& W, const std::string& S) { return ToF(SafeS(W, S)); }
	FString CauseText(const ih::Person& P)
	{
		return (P.suicide || P.deathKind == ih::DeathKind::Suicide) ? FString(TEXT("Suicide")) : ToF(P.causeOfDeath);
	}

	const TCHAR* FactKindName(ih::FactKind K)
	{
		static const TCHAR* Names[] = {
			TEXT("Birth"), TEXT("Death"), TEXT("Bond"), TEXT("Breakup"), TEXT("Wedding"), TEXT("Conception"),
			TEXT("Sabotage"), TEXT("Insult"), TEXT("Friendship"), TEXT("Feud"), TEXT("MovedIn"), TEXT("MovedOut"),
			TEXT("Building"), TEXT("Diary"), TEXT("Slip"), TEXT("Town"), TEXT("Achievement"), TEXT("Reincarnation"),
			TEXT("Killing"), TEXT("Omen"), TEXT("Resemblance"), TEXT("Adoption") };
		const int32 I = int32(K);
		return I >= 0 && I < int32(UE_ARRAY_COUNT(Names)) ? Names[I] : TEXT("Unknown");
	}

	const TCHAR* SourceName(ih::KnowledgeSource S)
	{
		switch (S)
		{
		case ih::KnowledgeSource::Lived: return TEXT("Lived");
		case ih::KnowledgeSource::Told: return TEXT("Told");
		case ih::KnowledgeSource::Read: return TEXT("Read");
		case ih::KnowledgeSource::PublicRecord: return TEXT("PublicRecord");
		}
		return TEXT("Lived");
	}

	const TCHAR* RecordKindLabel(ih::RecordKind K)
	{
		switch (K)
		{
		case ih::RecordKind::BirthRecord: return TEXT("Birth record");
		case ih::RecordKind::DeathRecord: return TEXT("Death record");
		case ih::RecordKind::MarriageRecord: return TEXT("Marriage record");
		case ih::RecordKind::Deed: return TEXT("Deed");
		case ih::RecordKind::Newspaper: return TEXT("Newspaper");
		case ih::RecordKind::Diary: return TEXT("Diary");
		case ih::RecordKind::Letter: return TEXT("Letter");
		case ih::RecordKind::DeadLetter: return TEXT("Sealed letter");
		case ih::RecordKind::Headstone: return TEXT("Headstone");
		case ih::RecordKind::Almanac: return TEXT("Almanac");
		case ih::RecordKind::Will: return TEXT("Will");
		case ih::RecordKind::AdoptionRecord: return TEXT("Adoption record");
		}
		return TEXT("Record");
	}

	// Stable 0..1 from an id (appearance variation that survives reloads).
	float Seed01(int32 Id, uint32 Salt)
	{
		uint32 H = uint32(Id) * 2654435761u ^ (Salt * 40503u);
		H ^= H >> 15; H *= 2246822519u; H ^= H >> 13;
		return float(H & 0xFFFFFF) / float(0xFFFFFF);
	}

	// The dangerous things a character can choose to do (TakeRisk; Fact holds the index).
	const TCHAR* const Risks[] = { TEXT("Swim the quarry"), TEXT("Climb the mill roof"), TEXT("Race the train to the crossing") };

	bool IsPastSelf(const ih::World& W, ih::PersonId P);

	/** Does P descend (up to five generations) from one of the player's past selves? */
	bool DescendsFromPastSelf(const ih::World& W, ih::PersonId P, int32 Depth = 0)
	{
		if (P == ih::kNone || Depth > 5 || P >= ih::PersonId(W.people.size())) return false;
		const ih::Person& X = W.person(P);
		for (ih::PersonId Parent : { X.mother, X.father })
		{
			if (Parent == ih::kNone) continue;
			if (IsPastSelf(W, Parent) || DescendsFromPastSelf(W, Parent, Depth + 1)) return true;
		}
		return false;
	}

	bool IsPastSelf(const ih::World& W, ih::PersonId P)
	{
		if (P == ih::kNone || W.playerSoul == ih::kNone) return false;
		const ih::Soul& S = W.soul(W.playerSoul);
		for (ih::PersonId Inc : S.incarnations)
			if (Inc == P && Inc != S.current) return true;
		return false;
	}

	// The Narrative studio's data (Data/Narrative/*.json) for Simulation::loadNarrative:
	// the staged copy under Content first, then the repo's own folder (same order as
	// IHStrings and Gameplay's beats.json). Returns the folder used, or empty if none.
	FString ReadNarrativeSources(ih::NarrativeSources& Out)
	{
		const FString Dirs[] = {
			FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data/Narrative"),
			FPaths::ProjectDir() / TEXT("../Data/Narrative"),
		};
		for (const FString& Dir : Dirs)
		{
			if (!FPaths::FileExists(Dir / TEXT("legacy_templates.json"))) continue;
			auto Slurp = [&Dir](const TCHAR* Name, std::string& Into)
			{
				FString Text;
				if (FFileHelper::LoadFileToString(Text, *(Dir / Name))) Into = ToS(Text);
				else UE_LOG(LogItsHistory, Warning, TEXT("IH_NARRATIVE missing %s in %s (that part stays plain)"), Name, *Dir);
			};
			Slurp(TEXT("legacy_templates.json"), Out.legacyTemplates);
			Slurp(TEXT("gossip.json"), Out.gossip);
			Slurp(TEXT("life_events.json"), Out.lifeEvents);
			Slurp(TEXT("achievements.json"), Out.achievements);
			Slurp(TEXT("town.json"), Out.town);
			return FPaths::ConvertRelativePathToFull(Dir);
		}
		return FString();
	}
}

// ---------------------------------------------------------------------------

UIHSimSubsystem::UIHSimSubsystem() = default;
UIHSimSubsystem::~UIHSimSubsystem()
{
	delete Sim;
	delete Agent;
}

UIHSimSubsystem* UIHSimSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UIHSimSubsystem>() : nullptr;
}

void UIHSimSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (!Agent) Agent = new FIHPlayerAgent();
	Agent->bAutoChoose = FParse::Param(FCommandLine::Get(), TEXT("ihshots")) || FParse::Param(FCommandLine::Get(), TEXT("ihautobirth"));
	Agent->Describe = [](const ih::World& W, const std::vector<ih::PersonId>& Mothers, TArray<FIHBirthChoiceView>& Out)
	{
		// Runs on the worker that owns the sim right now, so reading the world here is safe.
		const ih::Soul* Soul = W.playerSoul != ih::kNone ? &W.soul(W.playerSoul) : nullptr;
		for (ih::PersonId M : Mothers)
		{
			const ih::Person& Mom = W.person(M);
			FIHBirthChoiceView V;
			V.Mother = M;
			V.MotherName = ToF(Mom.fullName());
			const ih::PersonId Dad = Mom.partner;
			if (Dad != ih::kNone) V.FatherName = ToF(W.person(Dad).fullName());
			V.Family = ToF(Dad != ih::kNone ? W.person(Dad).lastName : Mom.lastName);
			V.Home = Mom.household != ih::kNone ? W.households[size_t(Mom.household)].home : -1;
			if (V.Home >= 0 && V.Home < int32(W.buildings.size())) V.HomeName = ToF(W.buildings[size_t(V.Home)].name);
			if (Soul)
				for (const ih::HomeRef& H : Soul->homes)
					if (H.building == V.Home && V.Home >= 0 && H.generation == W.buildings[size_t(V.Home)].generation) V.bPastLifeHome = true;
			V.bYourBlood = IsPastSelf(W, M) || DescendsFromPastSelf(W, M);
			V.DueInDays = Mom.pregnancyDue != ih::kNone ? int32(Mom.pregnancyDue - W.today) : 0;
			Out.Add(MoveTemp(V));
		}
	};
}

void UIHSimSubsystem::Deinitialize()
{
	if (Agent) Agent->Cancel();
	if (SkipFuture.IsValid()) SkipFuture.Wait();
	bWorkerBusy = false;
	delete Sim;
	Sim = nullptr;
	Super::Deinitialize();
}

TStatId UIHSimSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UIHSimSubsystem, STATGROUP_Tickables);
}

bool UIHSimSubsystem::IsTickable() const
{
	return !IsTemplate() && Sim != nullptr;
}

UWorld* UIHSimSubsystem::GetTickableGameObjectWorld() const
{
	return GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
}

ih::Simulation* UIHSimSubsystem::GetSimulation() const
{
	return IsSimReadable() ? Sim : nullptr;
}

// --- run -------------------------------------------------------------------

EIHLifePreset UIHSimSubsystem::GetLifePreset() const
{
	if (LifePresetOverride.IsSet()) return LifePresetOverride.GetValue();
	// -ihpreset=Brisk|Standard|Unhurried|Demo on the command line (GPL-06 demo runs) beats the settings.
	FString CmdPreset;
	if (FParse::Value(FCommandLine::Get(), TEXT("-ihpreset="), CmdPreset))
	{
		for (EIHLifePreset P : { EIHLifePreset::Brisk, EIHLifePreset::Standard, EIHLifePreset::Unhurried, EIHLifePreset::Demo })
		{
			if (CmdPreset.Equals(UIHSettings::PresetName(P), ESearchCase::IgnoreCase)) return P;
		}
	}
#if WITH_EDITOR
	return GetDefault<UIHSettings>()->LifePreset;
#else
	// Packaged games (the first playable) start at PackagedLifePreset (Demo by default);
	// the -ihshots smoke tour keeps the editor preset so its shots match.
	if (FParse::Param(FCommandLine::Get(), TEXT("ihshots"))) return GetDefault<UIHSettings>()->LifePreset;
	return GetDefault<UIHSettings>()->PackagedLifePreset;
#endif
}

void UIHSimSubsystem::SetLifePreset(EIHLifePreset Preset)
{
	LifePresetOverride = Preset;
	if (Sim) SecondsPerSimDay = FMath::Max(0.01, ih::realSecondsPerSimDay(Sim->world().cfg, ToS(UIHSettings::PresetName(Preset))));
}

void UIHSimSubsystem::SetRebornHold(float Seconds)
{
	const float Hold = FMath::Clamp(Seconds, 0.f, 60.f);
	if (Phase == EIHPhase::Reborn)
	{
		RebornHoldSeconds = Hold > 0.f ? PhaseTime + Hold : 0.f;
		bRebornHoldPending = false;
	}
	else
	{
		RebornHoldSeconds = Hold;
		bRebornHoldPending = Hold > 0.f;
	}
	UE_LOG(LogItsHistory, Log, TEXT("IH_REBORN_HOLD %.2f s (%s)"), Hold, Phase == EIHPhase::Reborn ? TEXT("now") : TEXT("next Reborn"));
}

void UIHSimSubsystem::SetPaceScale(float Scale)
{
	PaceScale = FMath::Clamp(double(Scale), 0.1, 16.0);
	UE_LOG(LogItsHistory, Log, TEXT("IH_PACE scale=%.2f (%.2f real s per sim day at Normal)"), PaceScale, SecondsPerSimDay / PaceScale);
}

void UIHSimSubsystem::StartNewRun(int32 Seed)
{
	if (Agent) Agent->Cancel();
	if (SkipFuture.IsValid()) SkipFuture.Wait();
	bWorkerBusy = false;
	if (Agent) Agent->Rearm();

	const UIHSettings* Settings = UIHSettings::Get();
	int32 CmdSeed = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("-ihseed="), CmdSeed) && CmdSeed != 0 && Seed == 0) Seed = CmdSeed;
	if (Seed == 0) Seed = Settings->Seed;
	if (Seed == 0) Seed = FMath::Max(1, int32(FDateTime::Now().GetTicks() % 2000000000));
	RunSeed = Seed;
	++RunNumber;
	CurrentLifeGap = 0;
	TownUpkeep = 1.f;

	ih::SimConfig Config;
	const FString TuningPath = FPaths::Combine(FPaths::ProjectContentDir(), Settings->SimTuningJson);
	FString Json;
	if (!Settings->SimTuningJson.IsEmpty() && FFileHelper::LoadFileToString(Json, *TuningPath))
	{
		std::string Error;
		if (!ih::applyConfigJson(ToS(Json), Config, Error))
		{
			UE_LOG(LogItsHistory, Error, TEXT("Sim tuning %s rejected: %s (using defaults)"), *TuningPath, *ToF(Error));
			Config = ih::SimConfig();
		}
		else
		{
			UE_LOG(LogItsHistory, Log, TEXT("Sim tuning loaded from %s"), *TuningPath);
		}
	}

	delete Sim;
	Sim = new ih::Simulation(Config, uint64(uint32(Seed)));
	SecondsPerSimDay = FMath::Max(0.01, ih::realSecondsPerSimDay(Config, ToS(UIHSettings::PresetName(GetLifePreset()))));
	ih::World& W = Sim->world();
	W.onFact = [this](const ih::Fact& F)
	{
		if (bWorkerBusy)
		{
			// Worker thread, time-skip: keep only what could make a headline.
			if (F.significance >= 0.45) SkipFacts.Add({ F.id, float(F.significance) });
			return;
		}
		FScopeLock Lock(&PendingLock);
		PendingFacts.Add(F.id);
	};
	W.onAchievement = [this](ih::SoulId, const std::string& Name)
	{
		FScopeLock Lock(&PendingLock);
		PendingAchievements.Add(ToF(Name));
	};

	{
		// Before the town is founded, like the runner: life events, gossip, legacy
		// text and achievement rules all come from these files.
		ih::NarrativeSources Sources;
		const FString Dir = ReadNarrativeSources(Sources);
		std::string Error;
		if (Dir.IsEmpty())
		{
			UE_LOG(LogItsHistory, Warning, TEXT("IH_NARRATIVE none found (Content/ItsHistory/Core/Data/Narrative or ../Data/Narrative): plain built-in text, no life events"));
		}
		else if (!Sim->loadNarrative(Sources, Error))
		{
			UE_LOG(LogItsHistory, Error, TEXT("IH_NARRATIVE rejected %s: %s (plain built-in text)"), *Dir, *ToF(Error));
		}
		else
		{
			UE_LOG(LogItsHistory, Display, TEXT("IH_NARRATIVE loaded %s: %d life events (%d waiting on the sim), %d achievement rules"),
				*Dir, Sim->lifeEventCount(), int32(Sim->lifeEventGaps().size()), Sim->achievementRuleCount());
		}
	}

	Sim->generateTown();
	const int32 TownPop = W.population();
	Sim->startRun(Agent);
	{
		// The founding and the wait for the first birth are not news.
		FScopeLock Lock(&PendingLock);
		PendingFacts.Reset();
		PendingAchievements.Reset();
	}

	UE_LOG(LogItsHistory, Log, TEXT("New run: seed %d, %s founded in %d with %d residents; first life born %d."),
		RunSeed, *Settings->TownName, W.cfg.town.startYear, TownPop, W.year());

	AnnounceFreshSim(TEXT("new run"));
}

void UIHSimSubsystem::AnnounceFreshSim(const TCHAR* Why)
{
	TrackedPerson = GetPlayerPerson();
	DayAccumulator = 0.f;
	Focus = FIHFocus();
	LastSkip = FIHTimeSkipView();
	LastLife = FIHLifeView();
	bBirthChoiceAnnounced = false;
	RefreshUpkeep();
	RefreshEchoes();
	OnSimReadyNative.Broadcast(*Sim);
	// Listeners always see a fresh run (or a loaded one) as (Living or Ended) from Boot, so they rebuild.
	Phase = EIHPhase::Boot;
	SetPhase(Sim->state() == ih::RunState::Alive ? EIHPhase::Living : EIHPhase::Ended);
	OnStepped.Broadcast();
	UE_LOG(LogItsHistory, Log, TEXT("IH_SIM_READY %s run=%d"), Why, RunNumber);
}

// --- save / load (SLC-17) ----------------------------------------------------

namespace
{
	bool ValidSlot(const FString& Slot)
	{
		if (Slot.IsEmpty() || Slot.Len() > 64) return false;
		for (const TCHAR Ch : Slot)
		{
			if (!FChar::IsAlnum(Ch) && Ch != TEXT('-') && Ch != TEXT('_')) return false;
		}
		return true;
	}
}

FString UIHSimSubsystem::SlotPath(const FString& Slot)
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SaveGames"), Slot + TEXT(".ihsave"));
}

bool UIHSimSubsystem::HasSaveInSlot(const FString& Slot) const
{
	return ValidSlot(Slot) && FPaths::FileExists(SlotPath(Slot));
}

bool UIHSimSubsystem::SaveToSlot(const FString& Slot, FText& OutError)
{
	if (!ValidSlot(Slot)) { OutError = LOCTEXT("SaveBadSlot", "That save name can't be used."); return false; }
	if (!IsSimReadable() || (Phase != EIHPhase::Living && Phase != EIHPhase::Ended))
	{
		OutError = LOCTEXT("SaveBusy", "You can save while a life is being lived, or after the run ends.");
		return false;
	}
	const std::string Bytes = Sim->save();
	TArray<uint8> Data;
	Data.Append(reinterpret_cast<const uint8*>(Bytes.data()), int32(Bytes.size()));
	// Write beside the slot first, then swap it in, so a crash mid-write never eats the old save.
	const FString Path = SlotPath(Slot);
	const FString Temp = Path + TEXT(".tmp");
	IFileManager& FM = IFileManager::Get();
	if (!FFileHelper::SaveArrayToFile(Data, *Temp) || !FM.Move(*Path, *Temp, true, true))
	{
		FM.Delete(*Temp, false, true, true);
		OutError = LOCTEXT("SaveWriteFailed", "The save couldn't be written to disk.");
		UE_LOG(LogItsHistory, Error, TEXT("IH_SAVE failed slot=%s path=%s"), *Slot, *Path);
		return false;
	}
	UE_LOG(LogItsHistory, Display, TEXT("IH_SAVE slot=%s bytes=%d day=%d hash=%016llx"),
		*Slot, Data.Num(), int32(Sim->world().today), (unsigned long long)Sim->stateHash());
	return true;
}

bool UIHSimSubsystem::LoadFromSlot(const FString& Slot, FText& OutError)
{
	if (!ValidSlot(Slot)) { OutError = LOCTEXT("LoadBadSlot", "That save name can't be used."); return false; }
	TArray<uint8> Data;
	if (!FFileHelper::LoadFileToArray(Data, *SlotPath(Slot), FILEREAD_Silent))
	{
		OutError = LOCTEXT("LoadMissing", "There's no save by that name.");
		return false;
	}
	// Stop any time-skip worker before touching the sim (as StartNewRun does).
	if (Agent) Agent->Cancel();
	if (SkipFuture.IsValid()) SkipFuture.Wait();
	bWorkerBusy = false;
	if (Agent) Agent->Rearm();
	if (!Sim) StartNewRun(0); // narrative, hooks and the agent come from a running game

	std::string Error;
	const std::string Bytes(reinterpret_cast<const char*>(Data.GetData()), size_t(Data.Num()));
	if (!Sim->load(Bytes, Error))
	{
		OutError = FText::Format(LOCTEXT("LoadRejected", "That save couldn't be read ({0})."), FText::FromString(ToF(Error)));
		UE_LOG(LogItsHistory, Error, TEXT("IH_LOAD rejected slot=%s: %s"), *Slot, *ToF(Error));
		return false;
	}
	{
		// Facts and achievements queued by the replaced world are not news any more.
		FScopeLock Lock(&PendingLock);
		PendingFacts.Reset();
		PendingAchievements.Reset();
	}
	++RunNumber; // caches keyed on the run (NPC day plans, vehicles, build, interiors, audio) rebuild
	const ih::World& W = Sim->world();
	SecondsPerSimDay = FMath::Max(0.01, ih::realSecondsPerSimDay(W.cfg, ToS(UIHSettings::PresetName(GetLifePreset()))));
	CurrentLifeGap = W.playerSoul != ih::kNone ? W.soul(W.playerSoul).lastGapYears : 0;
	UE_LOG(LogItsHistory, Display, TEXT("IH_LOAD slot=%s bytes=%d day=%d hash=%016llx run=%d"),
		*Slot, Data.Num(), int32(W.today), (unsigned long long)Sim->stateHash(), RunNumber);
	AnnounceFreshSim(TEXT("loaded"));
	return true;
}

void UIHSimSubsystem::SetPhase(EIHPhase NewPhase)
{
	if (NewPhase == Phase) return;
	const EIHPhase Old = Phase;
	Phase = NewPhase;
	PhaseTime = 0.f;
	// A hold set before Reborn starts counts from Reborn's first frame; leaving Reborn clears it.
	if (NewPhase == EIHPhase::Reborn) bRebornHoldPending = false;
	else if (Old == EIHPhase::Reborn) { RebornHoldSeconds = 0.f; bRebornHoldPending = false; }
	if (Old == EIHPhase::Boot || NewPhase == EIHPhase::Ended) { RebornHoldSeconds = 0.f; bRebornHoldPending = false; }
	const UEnum* Enum = StaticEnum<EIHPhase>();
	UE_LOG(LogItsHistory, Log, TEXT("Phase %s -> %s"), *Enum->GetNameStringByValue(int64(Old)), *Enum->GetNameStringByValue(int64(NewPhase)));
	PlayEventSound(FName(*(TEXT("Phase.") + Enum->GetNameStringByValue(int64(NewPhase)))));
	OnPhaseChanged.Broadcast(NewPhase, Old);
}

float UIHSimSubsystem::GetPhaseAlpha() const
{
	const UIHSettings* S = UIHSettings::Get();
	float Length = 1.f;
	switch (Phase)
	{
	case EIHPhase::Dying: Length = S->DyingSeconds; break;
	case EIHPhase::TimeSkip: Length = S->TimeSkipSeconds; break;
	case EIHPhase::Reborn: Length = FMath::Max(S->RebornSeconds, RebornHoldSeconds); break;
	default: return 0.f;
	}
	return FMath::Clamp(PhaseTime / FMath::Max(0.01f, Length), 0.f, 1.f);
}

// --- clock -----------------------------------------------------------------

void UIHSimSubsystem::SetSpeed(EIHSpeed NewSpeed)
{
	if (Speed == NewSpeed) return;
	Speed = NewSpeed;
	PlayEventSound(FName(*(TEXT("Speed.") + StaticEnum<EIHSpeed>()->GetNameStringByValue(int64(Speed)))));
	OnSpeedChanged.Broadcast(Speed);
}

void UIHSimSubsystem::TogglePause()
{
	if (Speed == EIHSpeed::Paused)
	{
		SetSpeed(ResumeSpeed);
	}
	else
	{
		ResumeSpeed = Speed;
		SetSpeed(EIHSpeed::Paused);
	}
}

EIHSpeed UIHSimSubsystem::GetEffectiveSpeed() const
{
	if (Speed == EIHSpeed::Paused) return Speed;
	const FIHLifeView Life = GetPlayerLife();
	const EIHSpeed Infancy = UIHSettings::Get()->InfancySpeed;
	if (Life.Person >= 0 && Life.Stage == EIHLifeStage::Infant && int32(Infancy) > int32(Speed)) return Infancy;
	return Speed;
}

FIHDate UIHSimSubsystem::GetDate() const
{
	FIHDate D;
	if (!IsSimReadable()) return D;
	const ih::World& W = Sim->world();
	D.SimDay = W.today;
	D.Year = W.year();
	D.YearLabel = ToF(W.yearLabel());
	D.Week = (W.today % ih::kDaysPerYear) / ih::kDaysPerWeek;
	D.SimDayAlpha = FMath::Clamp(float(DayAccumulator / SecondsPerSimDay), 0.f, 0.999f);
	const int32 Cycle = FMath::Max(1, UIHSettings::Get()->VisualDaySimDays);
	D.DayIndex = W.today / Cycle;
	D.DayAlpha = (float(W.today % Cycle) + D.SimDayAlpha) / float(Cycle);
	D.Hour = FMath::Fmod(5.f + D.DayAlpha * 24.f, 24.f);
	return D;
}

void UIHSimSubsystem::Tick(float DeltaTime)
{
	PhaseTime += DeltaTime;
	const UIHSettings* S = UIHSettings::Get();

	switch (Phase)
	{
	case EIHPhase::Living:
	{
		const float Mult = S->GetSpeedMultiplier(GetEffectiveSpeed());
		DayAccumulator += DeltaTime * Mult * PaceScale;
		const float Spd = float(SecondsPerSimDay);
		int32 Steps = 0;
		while (DayAccumulator >= Spd && Steps < S->MaxDaysPerFrame && Phase == EIHPhase::Living)
		{
			DayAccumulator -= Spd;
			StepOneDay();
			++Steps;
		}
		if (Steps >= S->MaxDaysPerFrame) DayAccumulator = FMath::Min(DayAccumulator, Spd);
		if (Steps > 0) AfterSteps();
		break;
	}
	case EIHPhase::Dying:
		if (PhaseTime >= S->DyingSeconds) BeginTimeSkip();
		break;
	case EIHPhase::TimeSkip:
		if (bWorkerBusy && SkipFuture.IsValid() && SkipFuture.IsReady())
		{
			FinishTimeSkip();
			PhaseTime = 0.f; // the card (years, headlines) plays in full from here, however long the worker took
			bBirthChoiceAnnounced = false;
		}
		else if (IsAwaitingBirthChoice() && !bBirthChoiceAnnounced)
		{
			bBirthChoiceAnnounced = true;
			if (bUIOwnsHud && !OnBirthChoiceRequested.IsBound())
			{
				UE_LOG(LogItsHistory, Warning, TEXT("Rebirth choice unlocked but no UI listens to OnBirthChoiceRequested; leaving it to fate."));
				ChooseBirth(-1);
			}
			else
			{
				OnBirthChoiceRequested.Broadcast(GetBirthChoices());
			}
		}
		else if (!bWorkerBusy && PhaseTime >= S->TimeSkipSeconds)
		{
			SetPhase(LastSkip.bReborn ? EIHPhase::Reborn : EIHPhase::Ended);
		}
		break;
	case EIHPhase::Reborn:
		if (PhaseTime >= FMath::Max(S->RebornSeconds, RebornHoldSeconds)) SetPhase(EIHPhase::Living);
		break;
	default:
		break;
	}
}

void UIHSimSubsystem::StepOneDay()
{
	Sim->stepDay();
	DetectLifeChange();
}

void UIHSimSubsystem::StepToWeekEnd()
{
	Sim->step();
	DetectLifeChange();
}

void UIHSimSubsystem::RefreshUpkeep()
{
	if (!IsSimReadable()) return;
	const ih::World& W = Sim->world();
	double Sum = 0.0;
	int32 N = 0;
	for (const ih::Building& B : W.buildings)
	{
		Sum += B.condition;
		++N;
	}
	TownUpkeep = N > 0 ? FMath::Clamp(float(Sum / N) / 100.f, 0.f, 1.f) : 1.f;
}

void UIHSimSubsystem::AfterSteps()
{
	RefreshUpkeep();
	RefreshEchoes();
	FlushPendingFacts();
	OnStepped.Broadcast();
}

void UIHSimSubsystem::AdvanceWeeks(int32 Weeks)
{
	if (!IsSimReadable() || Phase != EIHPhase::Living) return;
	for (int32 i = 0; i < Weeks && Phase == EIHPhase::Living; ++i)
	{
		StepToWeekEnd();
		if (i % 52 == 51) FlushPendingFacts(); // keep the queue small on long jumps
	}
	AfterSteps();
}

void UIHSimSubsystem::AdvanceToAge(float Years)
{
	if (!IsSimReadable()) return;
	for (int32 Guard = 0; Guard < 52 * 120 && Phase == EIHPhase::Living; ++Guard)
	{
		const FIHLifeView Life = GetPlayerLife();
		if (Life.Person < 0 || Life.AgeYears >= Years) break;
		StepToWeekEnd();
		if (Guard % 52 == 51) FlushPendingFacts();
	}
	AfterSteps();
}

void UIHSimSubsystem::DetectLifeChange()
{
	const ih::World& W = Sim->world();
	const ih::Soul& Soul = W.soul(W.playerSoul);
	const bool bTrackedAlive = TrackedPerson != ih::kNone && W.person(TrackedPerson).alive();
	if (bTrackedAlive && Soul.current == TrackedPerson && W.runState == ih::RunState::Alive) return;

	// The life we were following is over.
	const int32 Died = TrackedPerson;
	LastLife = FIHLifeView();
	if (Died != ih::kNone)
	{
		const ih::Person& P = W.person(Died);
		LastLife.Person = Died;
		LastLife.Name = ToF(P.fullName());
		LastLife.AgeYears = float(P.ageYears(P.deathDay != ih::kNone ? P.deathDay : W.today));
		LastLife.BirthYear = W.yearOf(P.birthDay);
		LastLife.CauseOfDeath = P.emigrated ? TEXT("Left town") : CauseText(P);
		LastLife.DeathKind = EIHDeathKind(uint8(P.deathKind));
		LastLife.BirthYearLabel = ToF(W.yearLabel(P.birthDay));
		LastLife.DeathYearLabel = ToF(W.yearLabel(P.deathDay != ih::kNone ? P.deathDay : W.today));
		LastLife.Children = int32(P.children.size());
		for (int32 i = 0; i < int32(Soul.incarnations.size()); ++i)
			if (Soul.incarnations[size_t(i)] == Died) LastLife.LifeNumber = i + 1;
		for (const std::string& A : Soul.achievements) LastLife.Achievements.Add(ToF(A));
		LastLife.Population = W.population();
		UE_LOG(LogItsHistory, Log, TEXT("Life %d ends: %s, %.1f years (%s), %d."), LastLife.LifeNumber, *LastLife.Name,
			LastLife.AgeYears, *LastLife.CauseOfDeath, W.year());
	}

	LastSkip = FIHTimeSkipView();
	LastSkip.FromYear = W.year();
	LastSkip.YearPrefix = ToF(W.cfg.town.yearPrefix);
	LastSkip.PopulationBefore = W.population();
	if (W.runState == ih::RunState::Alive && Soul.current != Died)
	{
		// A causal loop: reborn the same day, no gap.
		LastSkip.ToYear = W.year();
		LastSkip.CausalRule = ToF(Soul.lastCausalRule);
		LastSkip.bReborn = true;
		LastSkip.PopulationAfter = W.population();
		const ih::Person& New = W.person(Soul.current);
		LastSkip.NewName = ToF(New.fullName());
		LastSkip.NewFamily = ToF(New.lastName);
	}
	TrackedPerson = Soul.current;
	Focus = FIHFocus();
	OnFocusChanged.Broadcast(Focus);
	SetPhase(EIHPhase::Dying);
}

void UIHSimSubsystem::BeginTimeSkip()
{
	const ih::World& W = Sim->world();
	if (W.runState != ih::RunState::Afterlife)
	{
		// A causal loop (already reborn) or the run has ended: no years to simulate.
		LastSkip.bReborn = W.runState == ih::RunState::Alive;
		SetPhase(EIHPhase::TimeSkip);
		OnTimeSkipResolved.Broadcast(LastSkip);
		return;
	}

	for (const ih::Building& B : W.buildings) LastSkip.ConditionBefore.Add(B.id, float(B.condition));
	SkipFromDay = W.today;
	LastSkip.Births = W.stats.births;
	LastSkip.Deaths = W.stats.deaths;
	SkipFacts.Reset();
	FlushPendingFacts();

	bWorkerBusy = true;
	ih::Simulation* SimPtr = Sim;
	// A dedicated thread: it may wait a long time for the player's rebirth choice.
	SkipFuture = Async(EAsyncExecution::Thread, [SimPtr]() { return SimPtr->resolveAfterlife(); });
	SetPhase(EIHPhase::TimeSkip);
}

void UIHSimSubsystem::FinishTimeSkip()
{
	const bool bReborn = SkipFuture.Get();
	SkipFuture = TFuture<bool>();
	bWorkerBusy = false;

	const ih::World& W = Sim->world();
	const ih::Soul& Soul = W.soul(W.playerSoul);
	LastSkip.bReborn = bReborn && W.runState == ih::RunState::Alive;
	LastSkip.ToYear = W.year();
	LastSkip.GapYears = (W.today - SkipFromDay) / ih::kDaysPerYear;
	LastSkip.PopulationAfter = W.population();
	LastSkip.Births = W.stats.births - LastSkip.Births;
	LastSkip.Deaths = W.stats.deaths - LastSkip.Deaths;
	LastSkip.CausalRule = LastSkip.bReborn ? ToF(Soul.lastCausalRule) : FString();
	if (LastSkip.bReborn) CurrentLifeGap = LastSkip.GapYears;
	RefreshUpkeep();
	if (LastSkip.bReborn && Soul.current != ih::kNone)
	{
		const ih::Person& New = W.person(Soul.current);
		LastSkip.NewName = ToF(New.fullName());
		LastSkip.NewFamily = ToF(New.lastName);
	}

	// Headlines: the eight biggest things that happened, in order.
	SkipFacts.Sort([](const FSkipFact& A, const FSkipFact& B) { return A.Significance > B.Significance || (A.Significance == B.Significance && A.Id < B.Id); });
	if (SkipFacts.Num() > 8) SkipFacts.SetNum(8);
	SkipFacts.Sort([](const FSkipFact& A, const FSkipFact& B) { return A.Id < B.Id; });
	for (const FSkipFact& F : SkipFacts) LastSkip.Headlines.Add(MakeFactView(W.fact(F.Id)));
	SkipFacts.Reset();

	TrackedPerson = Soul.current;
	{
		// Facts of the gap were summarised; only achievements are still news.
		FScopeLock Lock(&PendingLock);
		PendingFacts.Reset();
	}
	RefreshEchoes();
	UE_LOG(LogItsHistory, Log, TEXT("Time-skip %d -> %d (%d years), population %d -> %d, %s."), LastSkip.FromYear, LastSkip.ToYear,
		LastSkip.GapYears, LastSkip.PopulationBefore, LastSkip.PopulationAfter,
		LastSkip.bReborn ? *FString::Printf(TEXT("reborn as %s"), *LastSkip.NewName) : TEXT("the run is over"));
	FlushPendingFacts();
	OnTimeSkipResolved.Broadcast(LastSkip);
	OnStepped.Broadcast();
}

void UIHSimSubsystem::FlushPendingFacts()
{
	TArray<int32> Facts;
	TArray<FString> Achievements;
	{
		FScopeLock Lock(&PendingLock);
		Swap(Facts, PendingFacts);
		Swap(Achievements, PendingAchievements);
	}
	if (!IsSimReadable()) return;
	const ih::World& W = Sim->world();
	for (int32 Id : Facts)
	{
		if (Id < 0 || Id >= int32(W.facts.size())) continue;
		const ih::Fact& F = W.fact(Id);
		OnFactNative.Broadcast(F);
		const FIHFactView View = MakeFactView(F);
		if (View.bInvolvesPlayer || View.Significance >= 0.5f) PlayEventSound(FName(*(TEXT("Fact.") + View.KindName.ToString())));
		OnFact.Broadcast(View);
	}
	for (const FString& A : Achievements)
	{
		UE_LOG(LogItsHistory, Log, TEXT("Achievement: %s"), *A);
		PlayEventSound(TEXT("Achievement"));
		OnAchievement.Broadcast(A);
	}
}

void UIHSimSubsystem::RefreshEchoes()
{
	EchoPeople.Reset();
	EchoDescendants.Reset();
	EchoBuildings.Reset();
	EchoRecords.Reset();
	if (!IsSimReadable() || Sim->playerSoul() == ih::kNone) return;
	const ih::Echoes E = Sim->player().echoes();
	for (const auto& R : E.rememberers) EchoPeople.Add(R.who);
	for (ih::PersonId P : E.livingDescendants) EchoDescendants.Add(P);
	for (ih::BuildingId B : E.homes) EchoBuildings.Add(B);
	for (ih::RecordId R : E.records) EchoRecords.Add(R);
	for (ih::RecordId R : E.headstones) EchoRecords.Add(R);
}

// --- views -----------------------------------------------------------------

bool UIHSimSubsystem::IsAwaitingBirthChoice() const
{
	return Agent && Agent->bAwaiting.load();
}

TArray<FIHBirthChoiceView> UIHSimSubsystem::GetBirthChoices() const
{
	if (!IsAwaitingBirthChoice()) return {};
	FScopeLock Lock(&Agent->ChoiceLock);
	return Agent->Choices;
}

void UIHSimSubsystem::ChooseBirth(int32 Index)
{
	if (!IsAwaitingBirthChoice()) return;
	Agent->Answer = Index < 0 ? -1 : Index;
	PlayEventSound(TEXT("RebirthChosen"));
}

int32 UIHSimSubsystem::GetPlayerPerson() const
{
	if (!IsSimReadable()) return -1;
	const ih::World& W = Sim->world();
	if (W.playerSoul == ih::kNone) return -1;
	return W.soul(W.playerSoul).current;
}

FIHLifeView UIHSimSubsystem::GetPlayerLife() const
{
	FIHLifeView L;
	if (!IsSimReadable()) return L;
	const ih::World& W = Sim->world();
	if (W.playerSoul == ih::kNone) return L;
	const ih::Soul& Soul = W.soul(W.playerSoul);
	for (const std::string& A : Soul.achievements) L.Achievements.Add(ToF(A));
	L.Population = W.population();
	L.bOpenToRomance = Agent->bOpenToRomance;
	L.bTryingForChild = Agent->bTryingForChild;
	if (Soul.current == ih::kNone) return L;
	const ih::Person& P = W.person(Soul.current);
	L.Person = P.id;
	L.Name = ToF(P.fullName());
	L.AgeYears = float(P.ageYears(W.today));
	L.Stage = EIHLifeStage(uint8(W.stageOf(P)));
	L.BirthYear = W.yearOf(P.birthDay);
	L.ActionsLeft = Sim->player().actionsLeft();
	L.Partner = P.partner;
	L.Children = int32(P.children.size());
	L.Home = P.household != ih::kNone ? W.households[size_t(P.household)].home : -1;
	L.LifeNumber = int32(Soul.incarnations.size());
	L.CauseOfDeath = CauseText(P);
	L.DeathKind = EIHDeathKind(uint8(P.deathKind));
	L.BirthYearLabel = ToF(W.yearLabel(P.birthDay));
	L.bOnMedicine = P.medicineUntil != ih::kNone && P.medicineUntil >= W.today;
	return L;
}

bool UIHSimSubsystem::GetPerson(int32 Id, FIHPersonView& Out) const
{
	if (!IsSimReadable()) return false;
	const ih::World& W = Sim->world();
	if (Id < 0 || Id >= int32(W.people.size())) return false;
	const ih::Person& P = W.person(Id);
	Out = FIHPersonView();
	Out.Id = Id;
	Out.FirstName = ToF(P.firstName);
	Out.LastName = ToF(P.lastName);
	Out.Sex = P.sex == ih::Sex::Male ? EIHSex::Male : EIHSex::Female;
	Out.Stage = EIHLifeStage(uint8(W.stageOf(P)));
	Out.AgeYears = float(P.ageYears(P.deathDay != ih::kNone ? P.deathDay : W.today));
	Out.bAlive = P.alive();
	Out.Seed = int64(P.seed);
	Out.Mother = P.mother;
	Out.Father = P.father;
	Out.DeathKind = EIHDeathKind(uint8(P.deathKind));
	Out.KilledBy = P.killedBy;
	Out.Partner = P.partner;
	Out.bPregnant = P.pregnancyDue != ih::kNone;
	Out.Home = P.household != ih::kNone ? W.households[size_t(P.household)].home : -1;
	Out.Workplace = P.workplace;
	const int32 Age = int32(Out.AgeYears);
	if (Out.Workplace == ih::kNone && Age >= W.cfg.population.schoolStartAge && Age < W.cfg.population.schoolEndAge)
		Out.Workplace = W.school;
	Out.AppearanceSeed = Seed01(Id, 7);
	Out.bRemembersPastSelf = EchoPeople.Contains(Id);
	Out.bDescendantOfPastSelf = EchoDescendants.Contains(Id);
	const int32 Me = GetPlayerPerson();
	Out.bIsPlayer = Me == Id;
	if (Me >= 0 && Me != Id)
	{
		if (const ih::Opinion* From = W.opinion(Me, Id))
		{
			Out.AffinityFromPlayer = float(From->affinity);
			Out.Familiarity = float(From->familiarity);
		}
		if (const ih::Opinion* To = W.opinion(Id, Me))
		{
			Out.AffinityToPlayer = float(To->affinity);
			Out.RomanceToPlayer = float(To->romance);
		}
	}
	return true;
}

TArray<int32> UIHSimSubsystem::GetLivingPeople() const
{
	TArray<int32> Out;
	if (!IsSimReadable()) return Out;
	for (ih::PersonId Id : Sim->world().living) Out.Add(Id);
	return Out;
}

bool UIHSimSubsystem::GetBuilding(int32 Id, FIHBuildingView& Out) const
{
	if (!IsSimReadable()) return false;
	const ih::World& W = Sim->world();
	if (Id < 0 || Id >= int32(W.buildings.size())) return false;
	const ih::Building& B = W.building(Id);
	Out = FIHBuildingView();
	Out.Id = Id;
	Out.Kind = EIHBuildingKind(uint8(B.kind));
	Out.Name = ToF(B.name);
	Out.Condition = float(B.condition);
	Out.Wear = FMath::Clamp(1.f - Out.Condition / 100.f, 0.f, 1.f);
	Out.Stage = EIHBuildingStage(uint8(B.stage(W.cfg.buildings.ruinBelow, W.cfg.buildings.emptyLotBelow)));
	Out.Generation = B.generation;
	Out.bOpen = B.open;
	Out.AppearanceSeed = Seed01(Id, 13);
	Out.bPastLifeHome = EchoBuildings.Contains(Id);
	if (B.occupant != ih::kNone)
	{
		const ih::Household& H = W.households[size_t(B.occupant)];
		if (!H.dissolved)
		{
			Out.OccupantFamily = ToF(H.familyName);
			for (ih::PersonId M : H.members)
				if (W.person(M).alive()) ++Out.Residents;
		}
	}
	const FIHLifeView Life = GetPlayerLife();
	Out.bPlayerHome = Life.Home == Id;
	for (const ih::Record& R : W.records)
	{
		if (R.location != Id || R.destroyed || R.condition < W.cfg.knowledge.recordLegibleBelowCondition) continue;
		if (R.kind == ih::RecordKind::Headstone) ++Out.Headstones;
		else ++Out.Records;
	}
	return true;
}

TArray<FIHBuildingView> UIHSimSubsystem::GetBuildings() const
{
	TArray<FIHBuildingView> Out;
	if (!IsSimReadable()) return Out;
	const int32 N = int32(Sim->world().buildings.size());
	Out.Reserve(N);
	for (int32 i = 0; i < N; ++i)
	{
		FIHBuildingView V;
		if (GetBuilding(i, V)) Out.Add(V);
	}
	return Out;
}

FIHRecordView UIHSimSubsystem::MakeRecordView(int32 Id) const
{
	const ih::World& W = Sim->world();
	const ih::Record& R = W.records[size_t(Id)];
	FIHRecordView V;
	V.Id = Id;
	V.Kind = EIHRecordKind(uint8(R.kind));
	V.Location = R.location;
	V.Subject = R.subject;
	V.Author = R.author;
	V.YearWritten = W.yearOf(R.writtenOn);
	V.Text = ToSafe(W, R.text);
	V.Condition = float(R.condition);
	V.bEcho = EchoRecords.Contains(Id);
	const FString About = R.subject != ih::kNone ? ToF(W.nameOf(R.subject)) : FString();
	V.Title = About.IsEmpty() ? FString::Printf(TEXT("%s, %d"), RecordKindLabel(R.kind), V.YearWritten)
	                          : FString::Printf(TEXT("%s: %s, %d"), RecordKindLabel(R.kind), *About, V.YearWritten);
	return V;
}

bool UIHSimSubsystem::GetRecord(int32 Id, FIHRecordView& Out) const
{
	if (!IsSimReadable() || Id < 0 || Id >= int32(Sim->world().records.size())) return false;
	Out = MakeRecordView(Id);
	return true;
}

TArray<FIHRecordView> UIHSimSubsystem::GetRecordsAt(int32 Building) const
{
	TArray<FIHRecordView> Out;
	if (!IsSimReadable()) return Out;
	const ih::World& W = Sim->world();
	for (const ih::Record& R : W.records)
	{
		if (R.location != Building || R.destroyed || R.condition < W.cfg.knowledge.recordLegibleBelowCondition) continue;
		Out.Add(MakeRecordView(R.id));
	}
	// Echoes first, then newest first.
	Out.StableSort([](const FIHRecordView& A, const FIHRecordView& B) { return A.bEcho != B.bEcho ? A.bEcho : A.Id > B.Id; });
	return Out;
}

FIHFactView UIHSimSubsystem::MakeFactView(const ih::Fact& F) const
{
	const ih::World& W = Sim->world();
	FIHFactView V;
	V.Id = F.id;
	V.Kind = uint8(F.kind);
	V.KindName = FactKindName(F.kind);
	V.Year = W.yearOf(F.day);
	V.Significance = float(F.significance);
	V.Text = ToSafe(W, F.text);
	V.bCausedByPlayer = W.playerSoul != ih::kNone && F.causedBySoul == W.playerSoul;
	const ih::PersonId Me = W.playerSoul != ih::kNone ? W.soul(W.playerSoul).current : ih::kNone;
	for (ih::PersonId A : F.actors)
		if (A == Me) V.bInvolvesPlayer = true;
	return V;
}

TArray<FIHRecordView> UIHSimSubsystem::GetReadRecords() const
{
	TArray<FIHRecordView> Out;
	const int32 Me = GetPlayerPerson();
	if (Me < 0) return Out;
	const ih::World& W = Sim->world();
	TMap<int32, int64> ReadOn; // fact -> latest day the player read it
	for (const ih::KnownFact& K : W.person(ih::PersonId(Me)).knowledge)
	{
		if (K.source != ih::KnowledgeSource::Read && K.source != ih::KnowledgeSource::PublicRecord) continue;
		int64& D = ReadOn.FindOrAdd(int32(K.fact), int64(K.learnedOn));
		D = FMath::Max(D, int64(K.learnedOn));
	}
	if (ReadOn.Num() == 0) return Out;
	struct FHit { int32 Record; int64 Day; };
	TArray<FHit> Hits;
	for (int32 i = int32(W.records.size()) - 1; i >= 0; --i) // newest written first (tie order)
	{
		const ih::Record& R = W.records[size_t(i)];
		if (R.destroyed || R.condition < W.cfg.knowledge.recordLegibleBelowCondition) continue;
		int64 Best = -1;
		for (const ih::FactId F : R.facts)
		{
			if (const int64* D = ReadOn.Find(int32(F))) Best = FMath::Max(Best, *D);
		}
		if (Best >= 0) Hits.Add({i, Best});
	}
	// Newest read first; records read the same day keep newest-written first.
	Hits.StableSort([](const FHit& A, const FHit& B) { return A.Day > B.Day; });
	for (const FHit& H : Hits) Out.Add(MakeRecordView(W.records[size_t(H.Record)].id));
	return Out;
}

TArray<FIHNotebookEntryView> UIHSimSubsystem::GetNotebook() const
{
	TArray<FIHNotebookEntryView> Out;
	if (!IsSimReadable() || Sim->playerSoul() == ih::kNone) return Out;
	for (const ih::NotebookEntry& E : Sim->player().notebook())
	{
		FIHNotebookEntryView V;
		V.Fact = E.fact;
		V.bInk = E.ink;
		V.Source = SourceName(E.source);
		V.Text = ToSafe(Sim->world(), E.text);
		Out.Add(V);
	}
	return Out;
}

TArray<FIHFactView> UIHSimSubsystem::GetRecentFacts(int32 Max, bool bOnlyPlayerRelated) const
{
	TArray<FIHFactView> Out;
	if (!IsSimReadable()) return Out;
	const ih::World& W = Sim->world();
	for (int32 i = int32(W.facts.size()) - 1; i >= 0 && Out.Num() < Max; --i)
	{
		const FIHFactView V = MakeFactView(W.fact(i));
		if (bOnlyPlayerRelated && !V.bInvolvesPlayer && !V.bCausedByPlayer) continue;
		if (!bOnlyPlayerRelated && V.Significance < 0.3f && !V.bInvolvesPlayer) continue;
		Out.Insert(V, 0);
	}
	return Out;
}

int32 UIHSimSubsystem::GetSchool() const { return IsSimReadable() ? Sim->world().school : -1; }
int32 UIHSimSubsystem::GetTownHall() const { return IsSimReadable() ? Sim->world().townHall : -1; }
int32 UIHSimSubsystem::GetCemetery() const { return IsSimReadable() ? Sim->world().cemetery : -1; }
bool UIHSimSubsystem::IsStorming() const { return IsSimReadable() && Sim->stormingNow(); }
bool UIHSimSubsystem::IsFlooded() const { return IsSimReadable() && Sim->floodedNow(); }
int32 UIHSimSubsystem::StormDaysLeft() const { return IsSimReadable() ? int32(Sim->stormDaysLeft()) : 0; }
int32 UIHSimSubsystem::FloodDaysLeft() const { return IsSimReadable() ? int32(Sim->floodDaysLeft()) : 0; }

// --- focus and verbs ------------------------------------------------------

void UIHSimSubsystem::SetFocus(const FIHFocus& NewFocus)
{
	if (Focus == NewFocus) return;
	Focus = NewFocus;
	if (Focus.IsSet()) PlayEventSound(TEXT("UI.Focus"));
	OnFocusChanged.Broadcast(Focus);
}

void UIHSimSubsystem::SetOpenToRomance(bool bOpen) { Agent->bOpenToRomance = bOpen; }
void UIHSimSubsystem::SetTryingForChild(bool bTrying) { Agent->bTryingForChild = bTrying; }

bool UIHSimSubsystem::PlayerCanAct(FText& OutReason) const
{
	if (!IsSimReadable() || Phase != EIHPhase::Living)
	{
		OutReason = LOCTEXT("NotNow", "Not now");
		return false;
	}
	const FIHLifeView Life = GetPlayerLife();
	if (Life.Person < 0)
	{
		OutReason = LOCTEXT("NoLife", "No life to live");
		return false;
	}
	if (Life.Stage == EIHLifeStage::Infant)
	{
		OutReason = LOCTEXT("TooYoung", "Too young");
		return false;
	}
	if (Life.ActionsLeft <= 0)
	{
		OutReason = LOCTEXT("NoTime", "No time left this week");
		return false;
	}
	return true;
}

TArray<FIHVerbOption> UIHSimSubsystem::GetVerbsFor(const FIHFocus& Target) const
{
	TArray<FIHVerbOption> Out;
	if (!IsSimReadable() || !Target.IsSet()) return Out;
	const ih::World& W = Sim->world();
	const int32 Me = GetPlayerPerson();
	if (Me < 0) return Out;
	FText Reason;
	const bool bCanAct = PlayerCanAct(Reason);
	auto Add = [&](EIHVerb Verb, const FText& Label, auto&& Fill, bool bExtraOk = true, const FText& ExtraReason = FText())
	{
		FIHVerbOption O;
		O.Verb = Verb;
		O.Label = Label;
		Fill(O);
		O.bAvailable = bCanAct && bExtraOk;
		O.Reason = !bCanAct ? Reason : (bExtraOk ? FText() : ExtraReason);
		Out.Add(O);
	};

	if (Target.Kind == EIHFocusKind::Person)
	{
		const int32 T = Target.Id;
		if (T < 0 || T >= int32(W.people.size()) || !W.person(T).alive()) return Out;
		if (T == Me)
		{
			// Yourself: health and risk.
			const ih::Person& Self = W.person(Me);
			const bool bOnMeds = Self.medicineUntil != ih::kNone && Self.medicineUntil >= W.today;
			Add(EIHVerb::TakeMedicine, LOCTEXT("Medicine", "Take your medicine"), [](FIHVerbOption&) {}, !bOnMeds, LOCTEXT("OnMeds", "Already taking it"));
			const bool bOld = W.stageOf(Self) >= ih::LifeStage::Child;
			const bool bRiskToday = W.playerRiskDay != W.today;
			for (int32 i = 0; i < int32(UE_ARRAY_COUNT(Risks)); ++i)
			{
				Add(EIHVerb::TakeRisk, FText::FromString(Risks[i]), [i](FIHVerbOption& O) { O.Fact = i; }, bOld && bRiskToday,
					bOld ? LOCTEXT("RiskToday", "Once is enough for today") : LOCTEXT("RiskYoung", "Too young"));
			}
			return Out;
		}
		const ih::Person& P = W.person(T);
		const ih::Person& Self = W.person(Me);
		const ih::LifeStage MyStage = W.stageOf(Self);
		const ih::LifeStage TheirStage = W.stageOf(P);
		auto ForT = [T](FIHVerbOption& O) { O.Target = T; };

		Add(EIHVerb::Befriend, LOCTEXT("Befriend", "Be friendly"), ForT);
		Add(EIHVerb::HearStory, LOCTEXT("HearStory", "Ask for a story"), ForT);
		// Content rule: romance only between adults, never close kin.
		const bool bBothAdults = MyStage >= ih::LifeStage::Adult && TheirStage >= ih::LifeStage::Adult;
		Add(EIHVerb::Flirt, LOCTEXT("Flirt", "Flirt"), ForT, bBothAdults && !W.closeKin(Me, T) && Self.partner != T, LOCTEXT("NotFlirt", "Not now"));
		Add(EIHVerb::Insult, LOCTEXT("Insult", "Insult"), ForT);

		// Sabotage: their partner, or whoever they are courting.
		ih::PersonId Other = P.partner;
		if (Other == ih::kNone)
		{
			for (const auto& Pair : W.courtships)
			{
				const ih::PersonId A = ih::PersonId(Pair.first >> 32);
				const ih::PersonId B = ih::PersonId(Pair.first & 0xffffffffu);
				if (A == T || B == T)
				{
					Other = A == T ? B : A;
					break;
				}
			}
		}
		if (Other != ih::kNone && Other != Me)
		{
			Add(EIHVerb::Sabotage, FText::Format(LOCTEXT("Sabotage", "Spread rumours about {0} and {1}"),
				FText::FromString(ToF(P.firstName)), FText::FromString(ToF(W.person(Other).firstName))),
				[T, Other](FIHVerbOption& O) { O.Target = T; O.Target2 = Other; });
		}

		// Talk about things: the newest facts this life knows (ink), then
		// one thing only a past self knew (pencil: a slip).
		int32 InkCount = 0;
		for (int32 i = int32(Self.knowledge.size()) - 1; i >= 0 && InkCount < 3; --i)
		{
			const ih::FactId F = Self.knowledge[size_t(i)].fact;
			const ih::Fact& Fact = W.fact(F);
			if (Fact.significance < 0.3 || W.knows(T, F)) continue;
			++InkCount;
			Add(EIHVerb::TellFact, FText::Format(LOCTEXT("Tell", "Mention: {0}"), FText::FromString(ToSafe(W, Fact.text))),
				[T, F](FIHVerbOption& O) { O.Target = T; O.Fact = F; });
		}
		const ih::Soul& Soul = W.soul(W.playerSoul);
		for (int32 i = int32(Soul.pastLifeFacts.size()) - 1; i >= 0; --i)
		{
			const ih::FactId F = Soul.pastLifeFacts[size_t(i)];
			if (W.knows(Me, F) || W.fact(F).significance < 0.4) continue;
			Add(EIHVerb::TellFact, FText::Format(LOCTEXT("Slip", "Say what you shouldn't know: {0}"), FText::FromString(ToSafe(W, W.fact(F).text))),
				[T, F](FIHVerbOption& O) { O.Target = T; O.Fact = F; O.bPastLife = true; });
			break;
		}
	}
	else if (Target.Kind == EIHFocusKind::Building)
	{
		const int32 Bld = Target.Id;
		if (Bld < 0 || Bld >= int32(W.buildings.size())) return Out;
		const FIHLifeView Life = GetPlayerLife();
		auto AtB = [Bld](FIHVerbOption& O) { O.Building = Bld; };
		if (Life.Home == Bld)
		{
			const bool bCanWrite = Life.Stage >= EIHLifeStage::Child;
			Add(EIHVerb::WriteDiary, LOCTEXT("Diary", "Write in your diary"), AtB, bCanWrite, LOCTEXT("CantWrite", "Can't write yet"));
		}
		if (Bld == W.townHall)
		{
			Add(EIHVerb::WriteDeadLetter, LOCTEXT("DeadLetter", "Seal a letter for the future"), AtB,
				Life.Stage >= EIHLifeStage::Adolescent, LOCTEXT("TooYoungLetter", "Too young"));
		}
		int32 Shown = 0;
		for (const FIHRecordView& R : GetRecordsAt(Bld))
		{
			if (Shown >= 6) break;
			++Shown;
			const bool bHeadstone = R.Kind == EIHRecordKind::Headstone;
			const FText Label = bHeadstone ? FText::Format(LOCTEXT("Visit", "Visit: {0}"), FText::FromString(R.Title))
			                               : FText::Format(LOCTEXT("Read", "Read: {0}"), FText::FromString(R.Title));
			Add(bHeadstone ? EIHVerb::VisitHeadstone : EIHVerb::ReadRecord, Label,
				[Bld, Id = R.Id, bEcho = R.bEcho](FIHVerbOption& O) { O.Building = Bld; O.Record = Id; O.bPastLife = bEcho; });
		}
	}
	else if (Target.Kind == EIHFocusKind::Record)
	{
		FIHRecordView R;
		if (!GetRecord(Target.Id, R)) return Out;
		const bool bHeadstone = R.Kind == EIHRecordKind::Headstone;
		Add(bHeadstone ? EIHVerb::VisitHeadstone : EIHVerb::ReadRecord,
			FText::FromString(R.Title), [R](FIHVerbOption& O) { O.Building = R.Location; O.Record = R.Id; O.bPastLife = R.bEcho; });
	}
	return Out;
}

FIHVerbResult UIHSimSubsystem::DoVerb(const FIHVerbOption& Verb)
{
	FIHVerbResult Result;
	FText Reason;
	// Visiting a headstone and reading cost no action in the sim; the rest do.
	const bool bFree = Verb.Verb == EIHVerb::VisitHeadstone;
	if (!PlayerCanAct(Reason) && !(bFree && IsSimReadable() && Phase == EIHPhase::Living && GetPlayerPerson() >= 0))
	{
		Result.Message = Reason;
		PlayEventSound(TEXT("Verb.Failed"));
		OnVerbDone.Broadcast(Verb, Result);
		return Result;
	}

	ih::PlayerApi& Api = Sim->player();
	ih::World& W = Sim->world();
	const FString Them = Verb.Target >= 0 && Verb.Target < int32(W.people.size()) ? ToF(W.person(Verb.Target).firstName) : FString();
	switch (Verb.Verb)
	{
	case EIHVerb::Befriend:
		Result.bSuccess = Api.befriend(Verb.Target);
		Result.Message = FText::Format(LOCTEXT("BefriendDone", "You spend time with {0}."), FText::FromString(Them));
		break;
	case EIHVerb::Insult:
		Result.bSuccess = Api.insult(Verb.Target);
		Result.Message = FText::Format(LOCTEXT("InsultDone", "You say something cruel to {0}."), FText::FromString(Them));
		break;
	case EIHVerb::Flirt:
		Result.bSuccess = Api.flirt(Verb.Target);
		Result.Message = FText::Format(LOCTEXT("FlirtDone", "You flirt with {0}."), FText::FromString(Them));
		break;
	case EIHVerb::Sabotage:
		Result.bSuccess = Api.sabotage(Verb.Target, Verb.Target2);
		Result.Message = Result.bSuccess ? LOCTEXT("SabotageDone", "The rumour is out.") : LOCTEXT("SabotageFail", "Nobody listens.");
		break;
	case EIHVerb::HearStory:
	{
		const ih::Story Story = Api.hearStoryFrom(Verb.Target);
		Result.bSuccess = Story.exists;
		Result.StoryText = ToSafe(W, Story.text);
		Result.bStoryIsWrong = Story.wrong;
		Result.Message = Story.exists ? FText::FromString(Result.StoryText)
		                              : FText::Format(LOCTEXT("NoStory", "{0} has no story to tell you."), FText::FromString(Them));
		break;
	}
	case EIHVerb::TellFact:
		if (Verb.bPastLife)
		{
			std::vector<ih::PersonId> Witnesses;
			if (Verb.Target >= 0) Witnesses.push_back(Verb.Target);
			Result.bSuccess = Api.actOnPastLife(Verb.Fact, Witnesses);
			Result.Message = FText::Format(LOCTEXT("SlipDone", "{0} gives you a strange look. How could you know that?"), FText::FromString(Them));
		}
		else
		{
			Result.bSuccess = Api.tellFact(Verb.Target, Verb.Fact);
			Result.Message = Result.bSuccess ? FText::Format(LOCTEXT("TellDone", "You tell {0}."), FText::FromString(Them))
			                                 : LOCTEXT("TellFail", "You can't explain how you know that.");
		}
		break;
	case EIHVerb::WriteDiary:
	{
		const ih::Person& Self = Api.self();
		std::string Text = "Dear diary, " + std::to_string(W.year()) + ". ";
		for (int32 i = int32(Self.knowledge.size()) - 1; i >= 0; --i)
		{
			const ih::Fact& F = W.fact(Self.knowledge[size_t(i)].fact);
			if (F.significance >= 0.3) { Text += SafeS(W, F.text); break; }
		}
		Result.bSuccess = Api.writeDiary(Text) != ih::kNone;
		Result.Message = LOCTEXT("DiaryDone", "You write it down, so it won't be lost.");
		break;
	}
	case EIHVerb::WriteDeadLetter:
	{
		const int32 Deliver = W.year() + 40;
		const std::string Text = "To whoever I am next: I was " + Api.self().fullName() + ". Remember Wren Street.";
		Result.bSuccess = Api.writeDeadLetter(Text, Deliver) != ih::kNone;
		Result.Message = FText::Format(LOCTEXT("LetterDone", "The clerk seals it: not to be opened before {0}."), FText::AsNumber(Deliver, &FNumberFormattingOptions::DefaultNoGrouping()));
		break;
	}
	case EIHVerb::ReadRecord:
		Result.bSuccess = Api.readRecord(Verb.Record);
		Result.StoryText = Verb.Record >= 0 && Verb.Record < int32(W.records.size()) ? ToSafe(W, W.record(Verb.Record).text) : FString();
		Result.Message = Result.bSuccess ? FText::FromString(Result.StoryText) : LOCTEXT("ReadFail", "You can't make it out, or it isn't yours to read.");
		break;
	case EIHVerb::TakeMedicine:
	{
		const ih::Person& Self = W.person(ih::PersonId(GetPlayerPerson()));
		const bool bOnCourse = Self.medicineUntil != ih::kNone && Self.medicineUntil >= W.today;
		Result.bSuccess = Api.takeMedicine();
		Result.Message = Result.bSuccess ? LOCTEXT("MedicineDone", "You take your medicine. It might buy you some years.")
			: bOnCourse ? LOCTEXT("MedicineOnCourse", "You're still on your last course.")
			: FText::Format(LOCTEXT("MedicineCost", "The household can't spare ${0} for it."), FText::AsNumber(FMath::CeilToInt(Api.medicineCost())));
	}
		break;
	case EIHVerb::TakeRisk:
	{
		const int32 Index = FMath::Clamp(Verb.Fact, 0, int32(UE_ARRAY_COUNT(Risks)) - 1);
		const bool bKilled = Verb.Danger > 0.f
			? Api.takeRisk(ToS(Risks[Index]), double(FMath::Min(Verb.Danger, 1.f)), Verb.Place.IsNone() ? std::string() : ToS(Verb.Place.ToString()))
			: Api.takeRisk(ToS(Risks[Index]));
		Result.bSuccess = !bKilled;
		Result.Message = bKilled ? LOCTEXT("RiskDied", "It goes wrong.") : LOCTEXT("RiskLived", "Your heart pounds. You get away with it.");
		if (bKilled)
		{
			// The sim killed the character (an accident). Play the death beat.
			PlayEventSound(TEXT("Verb.TakeRisk"));
			OnVerbDone.Broadcast(Verb, Result);
			DetectLifeChange();
			AfterSteps();
			return Result;
		}
		break;
	}
	case EIHVerb::VisitHeadstone:
		Api.visitHeadstone(Verb.Record);
		Result.bSuccess = true;
		Result.StoryText = Verb.Record >= 0 && Verb.Record < int32(W.records.size()) ? ToSafe(W, W.record(Verb.Record).text) : FString();
		Result.Message = FText::FromString(Result.StoryText);
		break;
	}

	PlayEventSound(Result.bSuccess ? FName(*(TEXT("Verb.") + StaticEnum<EIHVerb>()->GetNameStringByValue(int64(Verb.Verb)))) : FName(TEXT("Verb.Failed")));
	RefreshEchoes();
	FlushPendingFacts();
	OnVerbDone.Broadcast(Verb, Result);
	OnStepped.Broadcast(); // views changed
	return Result;
}

void UIHSimSubsystem::DebugDie(const FString& Cause)
{
	if (!IsSimReadable() || Phase != EIHPhase::Living) return;
	Sim->player().die(ToS(Cause), false);
	DetectLifeChange();
	AfterSteps();
}

// --- audio -----------------------------------------------------------------

void UIHSimSubsystem::PlayEventSound(FName Event) const
{
	const UIHSettings* S = UIHSettings::Get();
	if (S->AudioSet.IsNull()) return;
	const UIHAudioSet* Set = S->AudioSet.LoadSynchronous();
	if (!Set) return;
	const TSoftObjectPtr<USoundBase>* Sound = Set->Events.Find(Event);
	if (!Sound || Sound->IsNull()) return;
	if (USoundBase* Loaded = Sound->LoadSynchronous())
	{
		UGameplayStatics::PlaySound2D(GetGameInstance()->GetWorld(), Loaded);
	}
}

// --- determinism check -----------------------------------------------------

FString UIHSimSubsystem::RunHashCheck(int32 Seed, int32 Years)
{
	ih::Simulation Check{ ih::SimConfig{}, uint64(uint32(Seed)) };
	Check.generateTown();
	Check.stepYears(Years);
	return FString::Printf(TEXT("%016llx"), (unsigned long long)Check.stateHash());
}

// --- console commands (also used by the shot director) ---------------------

namespace
{
	UIHSimSubsystem* SubsystemFor(UWorld* World) { return World ? UIHSimSubsystem::Get(World) : nullptr; }

	FAutoConsoleCommandWithWorldAndArgs CmdSpeed(TEXT("ih.speed"), TEXT("ih.speed 0-4: pause, normal, fast, faster, ultra"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UIHSimSubsystem* S = SubsystemFor(World))
				if (Args.Num() > 0) S->SetSpeed(EIHSpeed(FMath::Clamp(FCString::Atoi(*Args[0]), 0, 4)));
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdWeeks(TEXT("ih.weeks"), TEXT("ih.weeks N: step N weeks now"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UIHSimSubsystem* S = SubsystemFor(World))
				S->AdvanceWeeks(Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 1);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdAge(TEXT("ih.age"), TEXT("ih.age N: step until the player's character is N years old"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UIHSimSubsystem* S = SubsystemFor(World))
				if (Args.Num() > 0) S->AdvanceToAge(FCString::Atof(*Args[0]));
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdDie(TEXT("ih.die"), TEXT("ih.die: end the current life now"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UIHSimSubsystem* S = SubsystemFor(World)) S->DebugDie(TEXT("Heart failure"));
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdNewRun(TEXT("ih.newrun"), TEXT("ih.newrun [seed]: start a new run"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UIHSimSubsystem* S = SubsystemFor(World)) S->StartNewRun(Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdSave(TEXT("ih.save"), TEXT("ih.save [slot]: save the run (default slot quick)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			FText Error;
			if (UIHSimSubsystem* S = SubsystemFor(World))
				if (!S->SaveToSlot(Args.Num() > 0 ? Args[0] : FString(TEXT("quick")), Error))
					UE_LOG(LogItsHistory, Warning, TEXT("IH_SAVE refused: %s"), *Error.ToString());
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdLoad(TEXT("ih.load"), TEXT("ih.load [slot]: load a saved run (default slot quick)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			FText Error;
			if (UIHSimSubsystem* S = SubsystemFor(World))
				if (!S->LoadFromSlot(Args.Num() > 0 ? Args[0] : FString(TEXT("quick")), Error))
					UE_LOG(LogItsHistory, Warning, TEXT("IH_LOAD refused: %s"), *Error.ToString());
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdHash(TEXT("ih.hashcheck"),
		TEXT("ih.hashcheck [seed] [years]: build a town with no player, run it, log the State hash (compare with Runner/hashcheck)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			const int32 Seed = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 1;
			const int32 Years = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 100;
			UE_LOG(LogItsHistory, Display, TEXT("IH_HASHCHECK seed=%d years=%d hash=%s"), Seed, Years, *UIHSimSubsystem::RunHashCheck(Seed, Years));
		}));
}

#undef LOCTEXT_NAMESPACE
