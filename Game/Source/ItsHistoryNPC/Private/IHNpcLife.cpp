// It's History, a game by Apoth/TP. NPC life studio.
#include "IHNpcLife.h"

#include "DrawDebugHelpers.h"
#include "EngineUtils.h"
#include "IHCharacter.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "IHAtmosphere.h"
#include "IHSettings.h"
#include "IHSimSubsystem.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"

THIRD_PARTY_INCLUDES_START
#include "FromSim.h"
#include "ItsHistory/Simulation.h"
#include "ItsHistoryNPC/Behaviour.h"
#include "ItsHistoryNPC/Journeys.h"
#include "ItsHistoryNPC/Planner.h"
#include "ItsHistoryNPC/Speech.h"
#include "ItsHistoryNPC/Streets.h"
#include "ItsHistoryNPC/TownLayout.h"
#include "ItsHistoryNPC/Tuning.h"
#include "ItsHistoryNPC/Walkers.h"
THIRD_PARTY_INCLUDES_END

DEFINE_LOG_CATEGORY(LogItsHistoryNPC);

static_assert(FIHWhereabouts::LandmarkIdBase == ihnpc::kLandmarkIdBase, "landmark ids must agree with Libs/NPC");

const UIHNpcLife* UIHNpcLife::HooksOwner = nullptr;

// Everything from Libs/NPC lives here, out of the UHT-parsed header.
struct FIHNpcState
{
	ihnpc::Tuning Tuning = ihnpc::Tuning::defaults();
	ihnpc::TownLayout Layout;
	ihnpc::StreetGraph Streets;    // Data/Town/roads.json, metres
	// Street lengths between doors, kept day to day: a replan only routes pairs that
	// are new or whose doors moved (keyed by place-id pair, with both doors' x, y, z).
	// Cleared with the graph and tuning on load and reload.
	ihnpc::WalkCache WalkCache;
	ihnpc::Town Town;
	ihnpc::TownDay Day;
	TMap<int32, int32> PersonIndex;  // person id -> index in Town.people
	TMap<int32, int32> LandmarkIndex; // landmark id -> index in Town.places
	TMap<int32, int32> PlaceIndex;    // any place id -> index in Town.places
	TMap<uint64, float> StreetDetour; // (from, to) -> real street walk / planned walk (cleared on replan)
	std::vector<ihnpc::Journey> Journeys; // today's, for GetJourneys/GetWalkers (made on replan)
	ihnpc::JourneyIndex JourneysOf;       // each person's journeys, for drivers in GetWhereabouts
	ihnpc::WalkerCache Walkers;           // walkers' routes per journey (cleared on replan)
	FVector Eye = FVector::ZeroVector; // the camera, refreshed by the speech ticker
	bool bHasEye = false;
	// Per gathering: the members the director shows (infants are never spawned), sorted.
	TArray<TArray<int32>> Visible;
	ihnpc::TalkBank Talk;          // Data/Narrative/interactions.json talk lines
	ihnpc::NpcLines Lines;         // Data/Narrative/npc_lines.json: condolences, congratulations, greetings
	TMap<int32, FIHNpcSpeech> Speech; // who is saying what right now
	TSet<int32> OnScreen;             // people the director has spawned (refreshed by the speech ticker)
	FName Topics[size_t(ihnpc::Talk::Count)];
	// Anim ids point into Tuning's strings: cache their FNames (cleared on reload).
	TMap<const char*, FName> Names;
	FName Name(const char* S)
	{
		if (!S || !S[0]) return NAME_None;
		if (const FName* N = Names.Find(S)) return *N;
		return Names.Add(S, FName(UTF8_TO_TCHAR(S)));
	}
};

namespace
{
FString ReadData(const FString& Studio, const FString& File)
{
	// The editor reads the repo copy first so ih.npc.reload picks up edits without a
	// build; packaged games only have the staged copy.
	const FString Staged = FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data") / Studio / File;
	const FString Repo = FPaths::ProjectDir() / TEXT("../Data") / Studio / File;
#if WITH_EDITOR
	const FString Candidates[] = { Repo, Staged };
#else
	const FString Candidates[] = { Staged, Repo };
#endif
	for (const FString& C : Candidates)
	{
		FString Text;
		if (FPaths::FileExists(C) && FFileHelper::LoadFileToString(Text, *C)) return Text;
	}
	return FString();
}

std::string Utf8(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }

int32 ToPlace(ihnpc::Id Id) { return Id == ihnpc::kNone ? INDEX_NONE : int32(Id); }


TAutoConsoleVariable<int32> CVarSpeech(TEXT("ih.npc.speech"), 0,
	TEXT("1: draw what townsfolk say above their heads (debug; UI owns the real speech bubbles)."));


FAutoConsoleCommandWithWorldAndArgs GReloadCmd(
	TEXT("ih.npc.reload"), TEXT("Reload Data/NPC and Data/Town and replan the day."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (UGameInstance* GI = World ? World->GetGameInstance() : nullptr)
		{
			if (UIHNpcLife* Npc = GI->GetSubsystem<UIHNpcLife>()) Npc->Reload();
		}
	}));

FAutoConsoleCommandWithWorldAndArgs GWhereCmd(
	TEXT("ih.npc.where"), TEXT("ih.npc.where <person id>: what NPC life has them doing now."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		UIHNpcLife* Npc = GI ? GI->GetSubsystem<UIHNpcLife>() : nullptr;
		if (Npc && Args.Num() > 0) UE_LOG(LogItsHistoryNPC, Display, TEXT("%s"), *Npc->DescribePerson(FCString::Atoi(*Args[0])));
	}));
} // namespace

void UIHNpcLife::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Sim = Collection.InitializeDependency<UIHSimSubsystem>();
	State = MakeShared<FIHNpcState>();
	LoadData();

	TWeakObjectPtr<UIHNpcLife> Weak(this);
	FIHWhereaboutsHooks::Provider = [Weak](const FIHPersonView& Person, const FIHDate& Date, float Hour, FIHWhereabouts& Out)
	{
		UIHNpcLife* Self = Weak.Get();
		return Self && Self->GetWhereabouts(Person, Date, Hour, Out);
	};
	FIHWhereaboutsHooks::ReactionProvider = [Weak](const FIHPersonView& Npc, float Distance, FIHReaction& Out)
	{
		UIHNpcLife* Self = Weak.Get();
		return Self && Self->GetReaction(Npc, Distance, Out);
	};
	FIHWhereaboutsHooks::RouteProvider = [Weak](const FVector& From, const FVector& To, TArray<FVector>& Out)
	{
		const UIHNpcLife* Self = Weak.Get();
		return Self && Self->GetRoute(From, To, Out);
	};
	FIHWhereaboutsHooks::PavementNear = [Weak](const FVector& Near, float ShiftCm, FVector& Out)
	{
		const UIHNpcLife* Self = Weak.Get();
		return Self && Self->GetPavementNear(Near, ShiftCm, Out);
	};
	HooksOwner = this;
	SpeechTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UIHNpcLife::DrawSpeech), 0.2f);
}

void UIHNpcLife::Deinitialize()
{
	if (HooksOwner == this)
	{
		FIHWhereaboutsHooks::Provider = nullptr;
		FIHWhereaboutsHooks::ReactionProvider = nullptr;
		FIHWhereaboutsHooks::RouteProvider = nullptr;
		FIHWhereaboutsHooks::PavementNear = nullptr;
		HooksOwner = nullptr;
	}
	FTSTicker::GetCoreTicker().RemoveTicker(SpeechTicker);
	State.Reset();
	Sim = nullptr;
	Super::Deinitialize();
}

void UIHNpcLife::LoadData()
{
	FIHNpcState& S = *State;
	S.Names.Reset();
	S.Tuning = ihnpc::Tuning::defaults();
	const FString TuningText = ReadData(TEXT("NPC"), TEXT("townsfolk.json"));
	std::string Err;
	if (TuningText.IsEmpty())
	{
		UE_LOG(LogItsHistoryNPC, Warning, TEXT("IH_NPC: Data/NPC/townsfolk.json not found; using built-in defaults."));
	}
	else if (!ihnpc::fromJson(Utf8(TuningText), S.Tuning, Err))
	{
		UE_LOG(LogItsHistoryNPC, Warning, TEXT("IH_NPC: townsfolk.json rejected (%s); using built-in defaults."), UTF8_TO_TCHAR(Err.c_str()));
		S.Tuning = ihnpc::Tuning::defaults();
	}

	S.Layout = ihnpc::TownLayout();
	const FString Lots = ReadData(TEXT("Town"), TEXT("lots.json"));
	const FString Plan = ReadData(TEXT("Town"), TEXT("town_plan.json"));
	const FString Levels = ReadData(TEXT("Town"), TEXT("levels.json"));
	if (Lots.IsEmpty() || Plan.IsEmpty() || Levels.IsEmpty())
	{
		UE_LOG(LogItsHistoryNPC, Warning, TEXT("IH_NPC: Data/Town not found; no landmarks (church, bar, the Falls), positions from the director only."));
	}
	else if (!ihnpc::loadTownLayout(Utf8(Lots), Utf8(Plan), Utf8(Levels), S.Tuning, S.Layout, Err))
	{
		UE_LOG(LogItsHistoryNPC, Warning, TEXT("IH_NPC: Data/Town unreadable (%s)."), UTF8_TO_TCHAR(Err.c_str()));
		S.Layout = ihnpc::TownLayout();
	}
	S.Streets = ihnpc::StreetGraph();
	S.WalkCache.clear(); // routed on the old graph and tuning
	S.StreetDetour.Reset();
	const FString Roads = ReadData(TEXT("Town"), TEXT("roads.json"));
	if (Roads.IsEmpty())
	{
		UE_LOG(LogItsHistoryNPC, Warning, TEXT("IH_NPC: Data/Town/roads.json not found; townsfolk walk the director's own routes."));
	}
	else if (!ihnpc::loadStreets(Utf8(Roads), S.Streets, Err))
	{
		UE_LOG(LogItsHistoryNPC, Warning, TEXT("IH_NPC: roads.json unreadable (%s); townsfolk walk the director's own routes."), UTF8_TO_TCHAR(Err.c_str()));
		S.Streets = ihnpc::StreetGraph();
	}
	S.Talk = ihnpc::TalkBank();
	S.Speech.Reset();
	for (size_t k = 0; k < size_t(ihnpc::Talk::Count); ++k) S.Topics[k] = FName(UTF8_TO_TCHAR(ihnpc::toString(ihnpc::Talk(k))));
	const FString Interactions = ReadData(TEXT("Narrative"), TEXT("interactions.json"));
	if (Interactions.IsEmpty() || !ihnpc::loadTalkBank(Utf8(Interactions), S.Talk, Err))
	{
		UE_LOG(LogItsHistoryNPC, Warning, TEXT("IH_NPC: no talk lines (%s); townsfolk talk without words."),
			Interactions.IsEmpty() ? TEXT("Data/Narrative/interactions.json not found") : UTF8_TO_TCHAR(Err.c_str()));
	}
	S.Lines = ihnpc::NpcLines();
	const FString NpcLinesText = ReadData(TEXT("Narrative"), TEXT("npc_lines.json"));
	if (NpcLinesText.IsEmpty() || !ihnpc::loadNpcLines(Utf8(NpcLinesText), S.Lines, Err))
	{
		UE_LOG(LogItsHistoryNPC, Warning, TEXT("IH_NPC: no townsfolk lines (%s); condolences and congratulations without words, greetings from talk lines."),
			NpcLinesText.IsEmpty() ? TEXT("Data/Narrative/npc_lines.json not found") : UTF8_TO_TCHAR(Err.c_str()));
		S.Lines = ihnpc::NpcLines();
	}
	int32 TalkLines = 0;
	for (size_t b = 0; b < size_t(ihnpc::Band::Count); ++b) TalkLines += int32(S.Talk.opener[b].size() + S.Talk.reply[b].size());
	UE_LOG(LogItsHistoryNPC, Log, TEXT("IH_NPC: tuning loaded (%d free-time choices, %d idles, %d chats), %d lots, %d landmarks, %d streets, %d talk lines."),
		int32(S.Tuning.free.size()), int32(S.Tuning.idles.size()), int32(S.Tuning.chats.size()), int32(S.Layout.byName.size()),
		int32(S.Layout.landmarks.size()), int32(S.Streets.edges.size()), TalkLines);
}

void UIHNpcLife::Reload()
{
	if (!State) return;
	LoadData();
	PlannedDay = -1;
	LastHour = -1.f;
}

float UIHNpcLife::CurrentHour() const
{
	return Sim ? Sim->GetDate().Hour : 12.f;
}

bool UIHNpcLife::EnsurePlan(const FIHDate& Date)
{
	if (!Sim || !State) return false;
	if (Sim->GetPhase() == EIHPhase::TimeSkip) { PlannedDay = -1; State->Speech.Reset(); return false; }
	if (Date.DayIndex == PlannedDay && Sim->GetRunNumber() == PlannedRun) return true;
	ih::Simulation* Simulation = Sim->GetSimulation();
	if (!Simulation) return false;
	const double T0 = FPlatformTime::Seconds();
	const ih::World& W = Simulation->world();
	FIHNpcState& S = *State;
	// The sim owns the retire age.
	ihnpc::fromsim::syncTuning(S.Tuning, W);

	ihnpc::Calendar Cal;
	Cal.dayIndex = Date.DayIndex;
	Cal.weekday = Date.DayIndex % 7; // only read when the tuning turns weekdays on
	// One played day spans VisualDaySimDays sim days (364 since GPL-14: a year, the
	// seasons passing inside the day, spring at dawn, winter late at night).
	const int32 Cycle = FMath::Max(1, UIHSettings::Get()->VisualDaySimDays);
	ihnpc::fromsim::setPlayedDay(Cal, ih::Day(Date.DayIndex) * Cycle, Cycle);
	if (UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr)
	{
		for (TActorIterator<AIHAtmosphere> It(World); It; ++It)
		{
			Cal.weather.rain = FMath::Clamp(double(It->Wet), 0.0, 1.0);
			Cal.weather.snow = FMath::Clamp(double(It->Snow), 0.0, 1.0);
			break;
		}
	}
	// Events from the played day just lived: the Cycle sim days ending today, so
	// consecutive played days never share a day.
	S.Town = ihnpc::fromsim::town(W, S.Tuning, Cal, S.Layout.landmarks, W.today - Cycle + 1, W.today + 1);
	ihnpc::applyLayout(S.Town.places, S.Layout);
	// The director's real doors win over the plan's lots (they're what people walk between).
	int32 FromDirector = 0;
	if (FIHWhereaboutsHooks::DoorOf)
	{
		for (ihnpc::Place& P : S.Town.places)
		{
			if (P.id >= ihnpc::kLandmarkIdBase) continue;
			FVector Door;
			if (FIHWhereaboutsHooks::DoorOf(P.id, Door))
			{
				P.x = Door.X / 100.0;
				P.y = Door.Y / 100.0;
				P.z = Door.Z / 100.0;
				++FromDirector;
			}
		}
	}
	// Time walks by the real streets between those doors, so walkers keep a natural pace.
	// Only new pairs and moved doors are routed (S.WalkCache); the rest are looked up.
	ihnpc::fillWalkDistances(S.Town, S.Streets, S.Tuning, &S.WalkCache);
	S.Day = ihnpc::planDay(S.Town, S.Tuning);
	S.Speech.Reset(); // yesterday's words
	S.Journeys = ihnpc::journeys(S.Day, S.Town, S.Tuning);
	S.JourneysOf = ihnpc::indexJourneys(S.Journeys);
	S.Walkers.clear(); // doors and streets may have moved since the last plan

	S.PersonIndex.Reset();
	for (int32 i = 0; i < int32(S.Town.people.size()); ++i) S.PersonIndex.Add(S.Town.people[size_t(i)].id, i);
	S.LandmarkIndex.Reset();
	S.PlaceIndex.Reset();
	S.StreetDetour.Reset();
	for (int32 i = 0; i < int32(S.Town.places.size()); ++i) S.PlaceIndex.Add(S.Town.places[size_t(i)].id, i);
	for (int32 i = 0; i < int32(S.Town.places.size()); ++i)
	{
		if (S.Town.places[size_t(i)].id >= ihnpc::kLandmarkIdBase) S.LandmarkIndex.Add(S.Town.places[size_t(i)].id, i);
	}
	// The director never spawns infants or the player, so they get no slot in the ring.
	const int32 Player = Sim->GetPlayerPerson();
	S.Visible.SetNum(int32(S.Day.gatherings.size()));
	for (int32 g = 0; g < S.Visible.Num(); ++g)
	{
		S.Visible[g].Reset();
		for (ihnpc::Id M : S.Day.gatherings[size_t(g)].members)
		{
			const int32* Idx = S.PersonIndex.Find(M);
			if (Idx && M != Player && S.Town.people[size_t(*Idx)].stage != ihnpc::Stage::Infant) S.Visible[g].Add(M);
		}
	}

	PlannedDay = Date.DayIndex;
	PlannedRun = Sim->GetRunNumber();
	const std::string Bad = ihnpc::validate(S.Day);
	UE_LOG(LogItsHistoryNPC, Log, TEXT("IH_NPC planned day %d (%s): %d people, %d places (%d doors from the director), %d events, %d gatherings, %.2f ms%s%s"),
		Date.DayIndex, UTF8_TO_TCHAR(ihnpc::toString(Cal.season)), int32(S.Town.people.size()), int32(S.Town.places.size()), FromDirector,
		int32(S.Town.events.size()), int32(S.Day.gatherings.size()), (FPlatformTime::Seconds() - T0) * 1000.0,
		Bad.empty() ? TEXT("") : TEXT(", INVALID: "), UTF8_TO_TCHAR(Bad.c_str()));
	OnDayPlanned.Broadcast(PlannedDay, PlannedRun); // journeys and walkers for this day are ready
	return true;
}

bool UIHNpcLife::GetWhereabouts(const FIHPersonView& Person, const FIHDate& Date, float Hour, FIHWhereabouts& Out)
{
	if (!EnsurePlan(Date)) return false;
	FIHNpcState& S = *State;
	if (!S.PersonIndex.Contains(Person.Id)) return false; // arrived after the plan: the director's agenda
	LastHour = Hour; // reactions use the same clock (the director may override it for shots)
	const int Minute = S.Tuning.planMinute(double(Hour));
	const ihnpc::Whereabouts W = ihnpc::whereabouts(S.Day, S.Town, S.Tuning, Person.Id, Minute);
	if (!W.planned) return false;

	Out = FIHWhereabouts();
	Out.bOutdoors = W.outdoors;
	// A driver is in the household car (Vehicles draws it), not on the pavement; before
	// BoardHour (seen setting off) they walk back to the car and get in there (below).
	const ihnpc::Journey* J = W.act == ihnpc::Activity::Travel ? ihnpc::journeyAt(S.Journeys, S.JourneysOf, Person.Id, Minute) : nullptr;
	if (J && ihnpc::inCar(*J, Minute)) Out.bOutdoors = false;
	Out.Place = ToPlace(W.place);
	Out.bTravelling = W.act == ihnpc::Activity::Travel;
	Out.FromPlace = ToPlace(W.from);
	Out.TravelAlpha = float(W.travelAlpha);
	Out.WalkSpeedMul = float(W.walkSpeedMul);
	if (Out.bTravelling && !S.Streets.empty())
	{
		// The plan times walks by the real streets (fillWalkDistances), else as `detour` x
		// the straight line. Where the real route is longer than the plan's walk, walk that
		// much faster so people still arrive when the plan says (and never vanish at a door
		// half way down the street). With the street table filled this is ~1.
		const uint64 Key = (uint64(uint32(W.from)) << 32) | uint64(uint32(W.place));
		float* Ratio = S.StreetDetour.Find(Key);
		if (!Ratio)
		{
			float R = 1.f;
			const int32* A = S.PlaceIndex.Find(int32(W.from));
			const int32* B = S.PlaceIndex.Find(int32(W.place));
			if (A && B)
			{
				const ihnpc::Place& PA = S.Town.places[size_t(*A)];
				const ihnpc::Place& PB = S.Town.places[size_t(*B)];
				const ihnpc::Pt From{ PA.x, PA.y, PA.z }, To{ PB.x, PB.y, PB.z };
				const double Planned = ihnpc::walkMetres(S.Town, S.Tuning, W.from, W.place);
				const double Real = ihnpc::routeLength(ihnpc::walkRoute(S.Streets, S.Tuning, From, To));
				if (Planned > 1.0) R = float(FMath::Clamp(Real / Planned, 1.0, FMath::Max(1.0, S.Tuning.streetSpeedCap)));
			}
			Ratio = &S.StreetDetour.Add(Key, R);
		}
		Out.WalkSpeedMul *= *Ratio;
	}
	if (Out.bTravelling)
	{
		// Going in at the end of the walk, or staying out (the park, a porch, the street)?
		if (W.blockEnd < ihnpc::kMinutesPerDay)
		{
			const ihnpc::Whereabouts Next = ihnpc::whereabouts(S.Day, S.Town, S.Tuning, Person.Id, W.blockEnd);
			Out.bEntersPlace = !Next.outdoors;
		}
		else
		{
			// A walk that runs to the end of the day ends at a door (home for the night).
			Out.bEntersPlace = Out.Place != INDEX_NONE && Out.Place < FIHWhereabouts::LandmarkIdBase;
		}
	}
	else if (W.gathering >= 0 && S.Visible.IsValidIndex(W.gathering))
	{
		const TArray<int32>& Members = S.Visible[W.gathering];
		const int32 Slot = Members.IndexOfByKey(Person.Id);
		// Street gatherings have no shared spot (the director centres each on their own
		// home), so only gatherings at a place form a ring.
		if (Slot != INDEX_NONE && Members.Num() > 1 && Out.Place != INDEX_NONE)
		{
			Out.GatheringId = W.gathering;
			Out.GatheringSlot = Slot;
			Out.GatheringSize = Members.Num();
		}
	}
	Out.AnimId = S.Name(W.anim);
	Out.FaceAnimId = S.Name(S.Tuning.faceFor(W.mood));
	if (const int32* L = S.LandmarkIndex.Find(Out.Place))
	{
		const ihnpc::Place& P = S.Town.places[size_t(*L)];
		Out.LandmarkLocation = FVector(P.x * 100.0, P.y * 100.0, P.z * 100.0);
	}
	if (Out.bTravelling)
	{
		if (const int32* L = S.LandmarkIndex.Find(Out.FromPlace))
		{
			const ihnpc::Place& P = S.Town.places[size_t(*L)];
			Out.FromLandmarkLocation = FVector(P.x * 100.0, P.y * 100.0, P.z * 100.0);
		}
	}
	if (J && ihnpc::boarding(*J, Minute) && J->carAt != ihnpc::kNone)
	{
		// Walk to the car's door and go in there: the director removes them on arrival
		// (as anyone going indoors), right where Vehicles' car pulls out at BoardHour.
		Out.Place = ToPlace(J->carAt);
		Out.TravelAlpha = float(double(Minute - J->departMinute) / double(FMath::Max(1, J->boardMinute - J->departMinute)));
		Out.bEntersPlace = J->carAt < ihnpc::kLandmarkIdBase;
		Out.WalkSpeedMul = 1.f;
		Out.LandmarkLocation = FVector::ZeroVector;
		if (const int32* L = S.LandmarkIndex.Find(Out.Place))
		{
			const ihnpc::Place& P = S.Town.places[size_t(*L)];
			Out.LandmarkLocation = FVector(P.x * 100.0, P.y * 100.0, P.z * 100.0);
		}
	}
	if (J && ihnpc::alighting(*J, Minute))
	{
		// Got out of the car by the kerb near where they'll stay outdoors (the park, a
		// porch, a yard): walk the last bit to the spot, from AlightHour, where
		// Vehicles' car stops by ToName. Nobody pops into view on arrival.
		Out.bOutdoors = true;
		Out.FromPlace = Out.Place;
		Out.FromLandmarkLocation = FVector::ZeroVector;
		Out.TravelAlpha = float(double(Minute - J->alightMinute) / double(FMath::Max(1, J->arriveMinute - J->alightMinute)));
		Out.bEntersPlace = false;
		Out.WalkSpeedMul = 1.f;
	}
	const bool bEvent = W.act == ihnpc::Activity::Funeral || W.act == ihnpc::Activity::Wedding;
	Out.Priority = (bEvent ? S.Tuning.priorityEvent : 0) + (W.mood == ihnpc::Mood::Grieving ? S.Tuning.priorityGrieving : 0) +
		(Out.GatheringSize > 0 ? S.Tuning.priorityGathering : 0);
	// The crowd follows the camera: people near it win the director's few slots, so the
	// street the player is on stays busy wherever in town that is.
	if (S.bHasEye && S.Tuning.priorityNear > 0 && S.Tuning.priorityNearMetres > 0.0)
	{
		const int32* To = S.PlaceIndex.Find(int32(W.place));
		const int32* From = Out.bTravelling ? S.PlaceIndex.Find(int32(W.from)) : nullptr;
		if (To)
		{
			const ihnpc::Place& B = S.Town.places[size_t(*To)];
			double X = B.x, Y = B.y;
			if (From)
			{
				const ihnpc::Place& A = S.Town.places[size_t(*From)];
				X = A.x + (B.x - A.x) * W.travelAlpha;
				Y = A.y + (B.y - A.y) * W.travelAlpha;
			}
			const double D = FMath::Sqrt(FMath::Square(X - S.Eye.X / 100.0) + FMath::Square(Y - S.Eye.Y / 100.0));
			const double Near = FMath::Max(0.0, 1.0 - D / S.Tuning.priorityNearMetres);
			Out.Priority += int32(FMath::RoundToInt(S.Tuning.priorityNear * Near));
		}
	}

	// Their turn in the group's conversation. The words are made only for people
	// on screen (or when someone asks GetSpeech), never for the whole town.
	if (W.speaking && W.talk != ihnpc::Talk::None)
	{
		const int64 Key = (int64(W.gathering) << 16) | int64(W.chatTurn & 0xFFFF);
		const FIHNpcSpeech* Now = S.Speech.Find(Person.Id);
		if (!Now || Now->Key != Key)
		{
			FIHNpcSpeech Sp;
			Sp.Key = Key;
			Sp.Gathering = W.gathering;
			Sp.Turn = W.chatTurn;
			Sp.ToPerson = int32(W.talkingTo);
			Sp.Topic = S.Topics[size_t(W.talk)];
			if (S.OnScreen.Contains(Person.Id)) MakeWords(Sp);
			Say(Person.Id, Sp);
		}
	}
	else if (const FIHNpcSpeech* Now = S.Speech.Find(Person.Id))
	{
		if (Now->Until <= 0.0) S.Speech.Remove(Person.Id); // their turn is over (greetings time out on their own)
	}
	return true;
}

double UIHNpcLife::WorldTime() const
{
	const UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	return World ? World->GetTimeSeconds() : 0.0;
}

void UIHNpcLife::Say(int32 PersonId, FIHNpcSpeech& Speech)
{
	if (!State) return;
	Speech.StartedAt = WorldTime();
	State->Speech.Add(PersonId, Speech);
	if (!Speech.Line.IsEmpty()) OnSpeech.Broadcast(PersonId, Speech);
}

void UIHNpcLife::MakeWords(FIHNpcSpeech& Speech)
{
	FIHNpcState& S = *State;
	// Never while the time-skip runs the sim on its worker thread, nor without today's plan.
	if (!Sim || Sim->GetPhase() == EIHPhase::TimeSkip || PlannedDay < 0) return;
	ih::Simulation* Simulation = Sim->GetSimulation();
	if (!Simulation || !S.Day.gatherings.size() || Speech.Gathering < 0 || size_t(Speech.Gathering) >= S.Day.gatherings.size()) return;
	const ihnpc::Gathering& G = S.Day.gatherings[size_t(Speech.Gathering)];
	if (Speech.Turn < 0 || size_t(Speech.Turn) >= G.chat.size()) return;
	const std::string Line = ihnpc::fromsim::chatLine(*Simulation, S.Town, S.Day, S.Tuning, S.Talk, S.Lines, Speech.Gathering,
		G.chat[size_t(Speech.Turn)], S.Tuning.gossipSimDays);
	Speech.Line = UTF8_TO_TCHAR(Line.c_str());
}

bool UIHNpcLife::GetSpeech(int32 PersonId, FIHNpcSpeech& Out)
{
	if (!State) return false;
	FIHNpcSpeech* Sp = State->Speech.Find(PersonId);
	if (!Sp) return false;
	if (Sp->Until > 0.0 && WorldTime() > Sp->Until) return false;
	if (Sp->Line.IsEmpty() && Sp->Gathering != INDEX_NONE)
	{
		if (!Sim || Sim->GetPhase() == EIHPhase::TimeSkip || PlannedDay < 0) return false;
		MakeWords(*Sp);
		Sp->Gathering = INDEX_NONE; // made once, even if nothing fits
		Out = *Sp; // copy first: a handler may change the speech map
		if (!Out.Line.IsEmpty()) OnSpeech.Broadcast(PersonId, Out);
		return !Out.Line.IsEmpty();
	}
	if (Sp->Line.IsEmpty()) return false;
	Out = *Sp;
	return true;
}

bool UIHNpcLife::DrawSpeech(float DeltaSeconds)
{
	(void)DeltaSeconds;
	if (!State) return true;
	FIHNpcState& S = *State;
	if (!Sim || Sim->GetPhase() == EIHPhase::TimeSkip || PlannedDay < 0)
	{
		S.Speech.Reset(); // the sim runs on the time-skip thread: hands off the world
		S.OnScreen.Reset();
		return true;
	}
	const double Now = WorldTime();
	// Greetings end on their own clock.
	for (auto It = S.Speech.CreateIterator(); It; ++It)
	{
		if (It->Value.Until > 0.0 && Now > It->Value.Until) It.RemoveCurrent();
	}
	// Who is on screen: their turns get words (and an OnSpeech) as they start.
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	S.OnScreen.Reset();
	S.bHasEye = false;
	if (!World) return true;
	if (const APlayerController* PC = World->GetFirstPlayerController())
	{
		if (PC->PlayerCameraManager)
		{
			S.Eye = PC->PlayerCameraManager->GetCameraLocation();
			S.bHasEye = true;
		}
	}
	for (TActorIterator<AIHCharacter> It(World); It; ++It)
	{
		const int32 Id = It->GetPersonView().Id;
		S.OnScreen.Add(Id);
		FIHNpcSpeech Unused;
		GetSpeech(Id, Unused); // makes the words of a turn that began off screen
	}
#if ENABLE_DRAW_DEBUG
	if (CVarSpeech.GetValueOnGameThread() == 0) return true;
	for (TActorIterator<AIHCharacter> It(World); It; ++It)
	{
		const FIHNpcSpeech* Sp = S.Speech.Find(It->GetPersonView().Id);
		if (!Sp || Sp->Line.IsEmpty()) continue;
		const FName Gossip = S.Topics[size_t(ihnpc::Talk::Gossip)];
		const bool bSolemn = Sp->Topic == S.Topics[size_t(ihnpc::Talk::Remember)] || Sp->Topic == S.Topics[size_t(ihnpc::Talk::Condole)];
		const FColor Color = Sp->Topic == Gossip ? FColor(255, 214, 140) : bSolemn ? FColor(170, 190, 230) : FColor::White;
		DrawDebugString(World, It->GetActorLocation() + FVector(0.f, 0.f, 120.f), Sp->Line, nullptr, Color, 0.25f, true, 1.1f);
	}
#endif
	return true;
}

bool UIHNpcLife::GetReaction(const FIHPersonView& Npc, float DistanceToPlayerCm, FIHReaction& Out)
{
	if (!Sim || !State || PlannedDay < 0) return false;
	FIHNpcState& S = *State;
	const int32* Idx = S.PersonIndex.Find(Npc.Id);
	if (!Idx) return false;
	const ihnpc::Person& P = S.Town.people[size_t(*Idx)];
	const ihnpc::DayPlan* Plan = S.Day.planOf(Npc.Id);
	const ihnpc::Mood Mood = Plan ? Plan->mood : ihnpc::Mood::Neutral;
	const int Minute = S.Tuning.planMinute(double(LastHour >= 0.f ? LastHour : CurrentHour()));
	const ihnpc::Whereabouts W = ihnpc::whereabouts(S.Day, S.Town, S.Tuning, Npc.Id, Minute);

	ihnpc::PlayerTie Tie;
	Tie.affinity = Npc.AffinityToPlayer;
	Tie.familiarity = 0.0; // the NPC's familiarity with the player (the view holds the player's), read below
	Tie.romance = Npc.RomanceToPlayer;
	Tie.remembersPastSelf = Npc.bRemembersPastSelf;
	const int32 Me = Sim->GetPlayerPerson();
	if (ih::Simulation* Simulation = Sim->GetSimulation())
	{
		const ih::World& World = Simulation->world();
		if (Me >= 0 && Me < int32(World.people.size()) && Npc.Id >= 0 && Npc.Id < int32(World.people.size()))
		{
			Tie.kin = World.closeKin(Me, Npc.Id);
			Tie.feud = World.feuds.count(ih::World::pairKey(Me, Npc.Id)) > 0;
			Tie.uncanny = World.person(Me).uncanny;
			if (const ih::Opinion* O = World.opinion(Npc.Id, Me)) Tie.familiarity = O->familiarity;
			Tie.partner = ihnpc::fromsim::partnered(World, Npc.Id, Me);
		}
	}
	// Free = not on the way to or in the middle of something that can't wait.
	using ihnpc::Activity;
	const bool bFree = W.act == Activity::Stroll || W.act == Activity::Play || W.act == Activity::Porch ||
		W.act == Activity::Yard || W.act == Activity::Socialise || W.act == Activity::AtHome;
	const uint64 Encounter = uint64(uint32(PlannedDay)) * 64u + uint64(Minute / 30);
	const ihnpc::Reaction R = ihnpc::reactToPlayer(S.Tuning, P, Mood, Tie, bFree, Encounter, W.act);
	if (!R.rule || R.rule->kind == "Ignore") return false;
	Out = FIHReaction();
	Out.AnimId = S.Name(R.anim);
	Out.FaceAnimId = S.Name(R.face);
	Out.LookSeconds = float(R.lookSeconds);
	Out.bApproach = R.approach;
	Out.KeepAwayCm = float(R.keepAway * 100.0);
	(void)DistanceToPlayerCm;

	// What they say to the player: Narrative's greetings by feeling, or at the
	// player's family funeral / own wedding their condolences / congratulations.
	if (R.say != ihnpc::Talk::None && !(W.speaking && W.talk != ihnpc::Talk::None))
	{
		ih::Simulation* Simulation = Sim->GetSimulation();
		if (Simulation)
		{
			const ih::World& World = Simulation->world();
			const uint64 Salt = Encounter ^ uint64(P.seed);
			std::string Line;
			if (R.say == ihnpc::Talk::Greet)
			{
				const int ClockMinute = (Minute + int(S.Tuning.dayStartHour * 60.0 + 0.5)) % 1440;
				Line = ihnpc::fromsim::greetLine(World, S.Tuning, S.Talk, S.Lines, R.band, Npc.Id, Me, ClockMinute, ihnpc::seasonAt(S.Town.cal, Minute), Salt);
			}
			else if (R.say == ihnpc::Talk::Condole || R.say == ihnpc::Talk::Congratulate)
			{
				Line = ihnpc::fromsim::honourLine(World, S.Tuning, S.Lines, S.Town, S.Day, W.gathering, R.say, Npc.Id, Me, Salt);
			}
			FIHNpcSpeech Sp;
			Sp.Key = -int64(Encounter) - 1;
			Sp.ToPerson = Me;
			Sp.Topic = S.Topics[size_t(R.say)];
			Sp.Line = UTF8_TO_TCHAR(Line.c_str());
			Sp.Until = WorldTime() + FMath::Max(2.5, double(Out.LookSeconds) + 1.5);
			if (!Sp.Line.IsEmpty()) Say(Npc.Id, Sp);
		}
	}
	return true;
}

FString UIHNpcLife::DescribePerson(int32 PersonId)
{
	if (!Sim || !State || PlannedDay < 0) return TEXT("no plan yet");
	FIHNpcState& S = *State;
	const int Minute = S.Tuning.planMinute(double(CurrentHour()));
	const ihnpc::Whereabouts W = ihnpc::whereabouts(S.Day, S.Town, S.Tuning, PersonId, Minute);
	if (!W.planned) return FString::Printf(TEXT("%d: not in today's plan"), PersonId);
	FString Where = TEXT("the street");
	for (const ihnpc::Place& P : S.Town.places)
	{
		if (P.id == W.place) { Where = UTF8_TO_TCHAR(P.name.c_str()); break; }
	}
	return FString::Printf(TEXT("%d: %s at %s (%s, %s), %d min left%s%s"), PersonId, UTF8_TO_TCHAR(ihnpc::toString(W.act)), *Where,
		UTF8_TO_TCHAR(ihnpc::toString(W.mood)), W.outdoors ? TEXT("outdoors") : TEXT("indoors"), W.minutesLeft,
		W.gathering >= 0 ? TEXT(", in a group: ") : TEXT(""), W.gathering >= 0 ? *FString::FromInt(W.gathering) : TEXT(""));
}

// --- walking on the streets --------------------------------------------------

namespace
{
ihnpc::Pt ToPt(const FVector& V) { return ihnpc::Pt{ V.X / 100.0, V.Y / 100.0, V.Z / 100.0 }; }
FVector ToVector(const ihnpc::Pt& P) { return FVector(P.x * 100.0, P.y * 100.0, P.z * 100.0); }
} // namespace

bool UIHNpcLife::GetRoute(const FVector& From, const FVector& To, TArray<FVector>& Out) const
{
	if (!State || State->Streets.empty()) return false;
	const std::vector<ihnpc::Pt> Route = ihnpc::walkRoute(State->Streets, State->Tuning, ToPt(From), ToPt(To));
	Out.Reset(int32(Route.size()));
	for (const ihnpc::Pt& P : Route) Out.Add(ToVector(P));
	// The ends are exactly the caller's (doors sit on the lot, not the street). Heights
	// run evenly from one end to the other, as the director's own routes did, so a
	// spawn part-way never lands at the road's centre-line height.
	if (Out.Num() > 0)
	{
		Out[0] = From;
		Out.Last() = To;
		float Total = 0.f;
		for (int32 i = 1; i < Out.Num(); ++i) Total += FVector::Dist2D(Out[i - 1], Out[i]);
		float Run = 0.f;
		for (int32 i = 1; i + 1 < Out.Num(); ++i)
		{
			Run += FVector::Dist2D(Out[i - 1], Out[i]);
			Out[i].Z = FMath::Lerp(From.Z, To.Z, Total > 0.f ? Run / Total : 1.f);
		}
	}
	return Out.Num() > 0;
}

bool UIHNpcLife::GetPavementNear(const FVector& Near, float ShiftCm, FVector& Out) const
{
	if (!State || State->Streets.empty()) return false;
	ihnpc::Pt P;
	if (!ihnpc::pavementNear(State->Streets, State->Tuning, ToPt(Near), ShiftCm / 100.0, P)) return false;
	Out = ToVector(P);
	Out.Z = Near.Z; // the director stands people at the place's height, as before
	return true;
}

// --- journeys (for Vehicles) -------------------------------------------------

void UIHNpcLife::GetJourneys(TArray<FIHNpcJourney>& Out)
{
	Out.Reset();
	if (!Sim || !EnsurePlan(Sim->GetDate())) return; // today's plan, even if nobody asked for whereabouts yet
	FIHNpcState& S = *State;
	const std::vector<ihnpc::Journey>& Js = S.Journeys; // made with the plan
	Out.Reserve(int32(Js.size()));
	for (const ihnpc::Journey& J : Js)
	{
		FIHNpcJourney& O = Out.AddDefaulted_GetRef();
		O.PersonId = int32(J.person);
		O.From = ToPlace(J.from);
		O.To = ToPlace(J.to);
		O.FromName = UTF8_TO_TCHAR(J.fromName.c_str());
		O.ToName = UTF8_TO_TCHAR(J.toName.c_str());
		O.DepartHour = float(J.departHour);
		O.BoardHour = float(J.boardHour);
		O.CarAt = ToPlace(J.carAt);
		O.CarAtName = UTF8_TO_TCHAR(J.carAtName.c_str());
		O.AlightHour = float(J.alightHour);
		O.ArriveHour = float(FMath::Fmod(J.departHour + double(J.arriveMinute - J.departMinute) / 60.0, 24.0));
		O.Mode = S.Name(ihnpc::toString(J.mode));
		O.Purpose = S.Name(ihnpc::toString(J.purpose));
	}
}

// --- walkers (for Vehicles: cars yield to them) ----------------------------------

void UIHNpcLife::GetWalkers(float Hour, TArray<FIHNpcWalker>& Out)
{
	Out.Reset();
	if (!Sim || !EnsurePlan(Sim->GetDate())) return; // today's plan, even if nobody asked for whereabouts yet
	FIHNpcState& S = *State;
	const int Minute = S.Tuning.planMinute(double(Hour));
	const std::vector<ihnpc::Walker> Ws = ihnpc::walkersAt(S.Day, S.Town, S.Streets, S.Tuning, S.Journeys, Minute, &S.Walkers);
	Out.Reserve(int32(Ws.size()));
	for (const ihnpc::Walker& W : Ws)
	{
		FIHNpcWalker& O = Out.AddDefaulted_GetRef();
		O.PersonId = int32(W.person);
		// Metres to world cm, as GetRoute / GetPavementNear hand the director its streets.
		O.Location = ToVector(ihnpc::Pt{ W.x, W.y, W.z });
		O.Heading = FVector(W.headingX, W.headingY, 0.0);
		O.Mode = S.Name(ihnpc::toString(W.mode));
		O.bOnRoad = W.onRoad;
	}
}

// --- who is where (for UI's Nearby and Gameplay's Autopilot) ---------------------

void UIHNpcLife::GetPeopleAt(int32 BuildingId, TArray<int32>& Out)
{
	Out.Reset();
	if (BuildingId == INDEX_NONE || !Sim || !EnsurePlan(Sim->GetDate())) return;
	FIHNpcState& S = *State;
	const int Minute = S.Tuning.planMinute(double(LastHour >= 0.f ? LastHour : CurrentHour())); // the director's clock
	const std::vector<ihnpc::Id> Here = ihnpc::peopleAt(S.Day, S.Town, S.Tuning, ihnpc::Id(BuildingId), Minute);
	Out.Reserve(int32(Here.size()));
	for (ihnpc::Id Id : Here) Out.Add(int32(Id));
}

int32 UIHNpcLife::GetPlaceOf(int32 PersonId)
{
	if (PersonId == INDEX_NONE || !Sim || !EnsurePlan(Sim->GetDate())) return INDEX_NONE;
	FIHNpcState& S = *State;
	const int Minute = S.Tuning.planMinute(double(LastHour >= 0.f ? LastHour : CurrentHour())); // the director's clock
	return ToPlace(ihnpc::placeOf(S.Day, S.Town, S.Tuning, ihnpc::Id(PersonId), Minute));
}

// --- night and rain (NPC-15) --------------------------------------------------------

void UIHNpcLife::GetHouseStates(TArray<FIHNpcHouseState>& Out)
{
	Out.Reset();
	if (!Sim || !EnsurePlan(Sim->GetDate())) return;
	FIHNpcState& S = *State;
	const int Minute = S.Tuning.planMinute(double(LastHour >= 0.f ? LastHour : CurrentHour())); // the director's clock
	const std::vector<ihnpc::HouseState> Hs = ihnpc::houseStates(S.Day, S.Town, S.Tuning, Minute);
	Out.Reserve(int32(Hs.size()));
	for (const ihnpc::HouseState& H : Hs)
	{
		FIHNpcHouseState& O = Out.AddDefaulted_GetRef();
		O.HouseId = ToPlace(H.house);
		O.Occupants = H.occupants;
		O.bOccupied = H.occupied();
		O.bAsleep = H.allAsleep();
	}
}

bool UIHNpcLife::GetHouseState(int32 HouseId, bool& bOccupied, bool& bAsleep)
{
	bOccupied = false;
	bAsleep = false;
	if (HouseId == INDEX_NONE) return false;
	TArray<FIHNpcHouseState> All;
	GetHouseStates(All);
	for (const FIHNpcHouseState& H : All)
	{
		if (H.HouseId != HouseId) continue;
		bOccupied = H.bOccupied;
		bAsleep = H.bAsleep;
		return true;
	}
	return false;
}

FName UIHNpcLife::GetPropOf(int32 PersonId)
{
	if (PersonId == INDEX_NONE || !Sim || !EnsurePlan(Sim->GetDate())) return NAME_None;
	FIHNpcState& S = *State;
	const int Minute = S.Tuning.planMinute(double(LastHour >= 0.f ? LastHour : CurrentHour()));
	const ihnpc::Whereabouts W = ihnpc::whereabouts(S.Day, S.Town, S.Tuning, ihnpc::Id(PersonId), Minute);
	return W.planned && W.prop[0] ? S.Name(W.prop) : NAME_None;
}
