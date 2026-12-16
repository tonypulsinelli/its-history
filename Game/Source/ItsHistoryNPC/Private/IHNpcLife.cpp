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

THIRD_PARTY_INCLUDES_START
#include "FromSim.h"
#include "ItsHistory/Simulation.h"
#include "ItsHistoryNPC/Behaviour.h"
#include "ItsHistoryNPC/Planner.h"
#include "ItsHistoryNPC/Speech.h"
#include "ItsHistoryNPC/TownLayout.h"
#include "ItsHistoryNPC/Tuning.h"
THIRD_PARTY_INCLUDES_END

DEFINE_LOG_CATEGORY(LogItsHistoryNPC);

static_assert(FIHWhereabouts::LandmarkIdBase == ihnpc::kLandmarkIdBase, "landmark ids must agree with Libs/NPC");

const UIHNpcLife* UIHNpcLife::HooksOwner = nullptr;

// Everything from Libs/NPC lives here, out of the UHT-parsed header.
struct FIHNpcState
{
	ihnpc::Tuning Tuning = ihnpc::Tuning::defaults();
	ihnpc::TownLayout Layout;
	ihnpc::Town Town;
	ihnpc::TownDay Day;
	TMap<int32, int32> PersonIndex;  // person id -> index in Town.people
	TMap<int32, int32> LandmarkIndex; // landmark id -> index in Town.places
	// Per gathering: the members the director shows (infants are never spawned), sorted.
	TArray<TArray<int32>> Visible;
	ihnpc::TalkBank Talk;          // Data/Narrative/interactions.json talk lines
	TMap<int32, FIHNpcSpeech> Speech; // who is saying what right now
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

FName TopicName(ihnpc::Talk T) { return FName(UTF8_TO_TCHAR(ihnpc::toString(T))); }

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
	HooksOwner = this;
	SpeechTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UIHNpcLife::DrawSpeech), 0.2f);
}

void UIHNpcLife::Deinitialize()
{
	if (HooksOwner == this)
	{
		FIHWhereaboutsHooks::Provider = nullptr;
		FIHWhereaboutsHooks::ReactionProvider = nullptr;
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
	S.Talk = ihnpc::TalkBank();
	S.Speech.Reset();
	const FString Interactions = ReadData(TEXT("Narrative"), TEXT("interactions.json"));
	if (Interactions.IsEmpty() || !ihnpc::loadTalkBank(Utf8(Interactions), S.Talk, Err))
	{
		UE_LOG(LogItsHistoryNPC, Warning, TEXT("IH_NPC: no talk lines (%s); townsfolk talk without words."),
			Interactions.IsEmpty() ? TEXT("Data/Narrative/interactions.json not found") : UTF8_TO_TCHAR(Err.c_str()));
	}
	int32 TalkLines = 0;
	for (size_t b = 0; b < size_t(ihnpc::Band::Count); ++b) TalkLines += int32(S.Talk.opener[b].size() + S.Talk.reply[b].size());
	UE_LOG(LogItsHistoryNPC, Log, TEXT("IH_NPC: tuning loaded (%d free-time choices, %d idles, %d chats), %d lots, %d landmarks, %d talk lines."),
		int32(S.Tuning.free.size()), int32(S.Tuning.idles.size()), int32(S.Tuning.chats.size()), int32(S.Layout.byName.size()),
		int32(S.Layout.landmarks.size()), TalkLines);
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
	if (Sim->GetPhase() == EIHPhase::TimeSkip) { PlannedDay = -1; return false; }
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
	Cal.season = ihnpc::fromsim::seasonOfWeek(Date.Week);
	if (UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr)
	{
		for (TActorIterator<AIHAtmosphere> It(World); It; ++It)
		{
			Cal.weather.rain = FMath::Clamp(double(It->Wet), 0.0, 1.0);
			Cal.weather.snow = FMath::Clamp(double(It->Snow), 0.0, 1.0);
			break;
		}
	}
	// Events from the season just lived (one played day spans VisualDaySimDays sim days):
	// the Cycle days ending today, so consecutive played days never share a day.
	const int32 Cycle = FMath::Max(1, UIHSettings::Get()->VisualDaySimDays);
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
	S.Day = ihnpc::planDay(S.Town, S.Tuning);

	S.PersonIndex.Reset();
	for (int32 i = 0; i < int32(S.Town.people.size()); ++i) S.PersonIndex.Add(S.Town.people[size_t(i)].id, i);
	S.LandmarkIndex.Reset();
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
	Out.Place = ToPlace(W.place);
	Out.bTravelling = W.act == ihnpc::Activity::Travel;
	Out.FromPlace = ToPlace(W.from);
	Out.TravelAlpha = float(W.travelAlpha);
	Out.WalkSpeedMul = float(W.walkSpeedMul);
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
	const bool bEvent = W.act == ihnpc::Activity::Funeral || W.act == ihnpc::Activity::Wedding;
	Out.Priority = (bEvent ? S.Tuning.priorityEvent : 0) + (W.mood == ihnpc::Mood::Grieving ? S.Tuning.priorityGrieving : 0) +
		(Out.GatheringSize > 0 ? S.Tuning.priorityGathering : 0);

	// Their turn in the group's conversation: one line per turn.
	if (W.speaking && W.talk != ihnpc::Talk::None)
	{
		const int64 Key = (int64(PlannedDay) << 32) | (int64(W.gathering) << 12) | int64(W.chatTurn & 0xFFF);
		const FIHNpcSpeech* Now = S.Speech.Find(Person.Id);
		if (!Now || Now->Key != Key)
		{
			FIHNpcSpeech Sp;
			Sp.Key = Key;
			Sp.ToPerson = int32(W.talkingTo);
			Sp.Topic = TopicName(W.talk);
			Sp.Line = ChatLine(W.gathering, W.chatTurn, Person.Id, int32(W.talkingTo), uint8(W.talk), Minute);
			Say(Person.Id, Sp);
		}
	}
	else if (const FIHNpcSpeech* Now = S.Speech.Find(Person.Id))
	{
		if (Now->Until <= 0.f) S.Speech.Remove(Person.Id); // their turn is over (greetings time out on their own)
	}
	return true;
}

float UIHNpcLife::WorldTime() const
{
	const UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	return World ? World->GetTimeSeconds() : 0.f;
}

void UIHNpcLife::Say(int32 PersonId, const FIHNpcSpeech& Speech)
{
	if (!State) return;
	FIHNpcSpeech Sp = Speech;
	Sp.StartedAt = WorldTime();
	State->Speech.Add(PersonId, Sp);
	if (!Sp.Line.IsEmpty()) OnSpeech.Broadcast(PersonId, Sp);
}

FString UIHNpcLife::ChatLine(int32 Gathering, int32 Turn, int32 Speaker, int32 Listener, uint8 Topic, int32 Minute)
{
	FIHNpcState& S = *State;
	ih::Simulation* Simulation = Sim ? Sim->GetSimulation() : nullptr;
	if (!Simulation) return FString();
	const ih::World& World = Simulation->world();
	const int32 N = int32(World.people.size());
	if (Speaker < 0 || Speaker >= N || Listener < 0 || Listener >= N) return FString();
	const uint64 Salt = (uint64(uint32(PlannedDay)) << 32) ^ (uint64(uint32(Gathering)) << 12) ^ uint64(uint32(Turn));
	ihnpc::Talk T = ihnpc::Talk(Topic);
	std::string Line;
	if (T == ihnpc::Talk::Gossip)
	{
		const int32 Cycle = FMath::Max(1, UIHSettings::Get()->VisualDaySimDays);
		const ih::FactId F = ihnpc::fromsim::gossipFact(World, Speaker, Listener, 4 * Cycle, Salt);
		if (F != ih::kNone) Line = Simulation->gossipLine(F, Speaker);
		if (Line.empty()) T = ihnpc::Talk::SmallTalk; // nothing worth telling (or no gossip bank loaded)
	}
	else if (T == ihnpc::Talk::Remember && S.Day.gatherings.size() > size_t(Gathering))
	{
		// A memory of whoever this funeral is for.
		const ihnpc::Gathering& G = S.Day.gatherings[size_t(Gathering)];
		for (const ihnpc::TownEvent& E : S.Town.events)
		{
			if (E.kind != ihnpc::EventKind::Funeral || E.place != G.place || E.subject == ihnpc::kNone) continue;
			if (E.startMin >= G.end || G.start >= E.startMin + E.durationMin) continue;
			const ih::FactId F = ihnpc::fromsim::deathFactOf(World, ih::PersonId(E.subject));
			if (F != ih::kNone) Line = Simulation->gossipLine(F, Speaker);
			break;
		}
	}
	if (T == ihnpc::Talk::SmallTalk || T == ihnpc::Talk::Congratulate)
	{
		// Congratulations use small talk until Narrative writes their own lines.
		const ih::Opinion* O = World.opinion(Speaker, Listener);
		const ihnpc::Band B = ihnpc::bandOf(S.Tuning, O ? O->affinity : 0.0, O ? O->familiarity : 0.0,
			World.person(Speaker).partner == Listener, World.closeKin(Speaker, Listener));
		const std::map<std::string, std::string> Tokens = {
			{"first", World.person(Speaker).firstName}, {"other_first", World.person(Listener).firstName}};
		// Answering whoever just spoke to them: a reply line.
		const ihnpc::ChatTurn Cur = ihnpc::chatAt(S.Day, S.Town, S.Tuning, Gathering, Minute);
		const ihnpc::ChatTurn Prev = Turn > 0 && Cur.turn == Turn ? ihnpc::chatAt(S.Day, S.Town, S.Tuning, Gathering, Cur.start - 1) : ihnpc::ChatTurn();
		const bool bReply = Prev.topic != ihnpc::Talk::None && Prev.turn == Turn - 1 && Prev.listener == Speaker;
		Line = ihnpc::pickLine(S.Talk, B, bReply, Tokens, Salt);
	}
	return FString(UTF8_TO_TCHAR(Line.c_str()));
}

bool UIHNpcLife::GetSpeech(int32 PersonId, FIHNpcSpeech& Out) const
{
	if (!State) return false;
	const FIHNpcSpeech* Sp = State->Speech.Find(PersonId);
	if (!Sp || Sp->Line.IsEmpty()) return false;
	if (Sp->Until > 0.f && WorldTime() > Sp->Until) return false;
	Out = *Sp;
	return true;
}

bool UIHNpcLife::DrawSpeech(float DeltaSeconds)
{
	(void)DeltaSeconds;
	if (!State) return true;
	const float Now = WorldTime();
	// Greetings end on their own clock.
	for (auto It = State->Speech.CreateIterator(); It; ++It)
	{
		if (It->Value.Until > 0.f && Now > It->Value.Until) It.RemoveCurrent();
	}
#if ENABLE_DRAW_DEBUG
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (CVarSpeech.GetValueOnGameThread() == 0 || !World) return true;
	for (TActorIterator<AIHCharacter> It(World); It; ++It)
	{
		const FIHNpcSpeech* Sp = State->Speech.Find(It->GetPersonView().Id);
		if (!Sp || Sp->Line.IsEmpty()) continue;
		const FColor Color = Sp->Topic == TopicName(ihnpc::Talk::Gossip) ? FColor(255, 214, 140)
			: Sp->Topic == TopicName(ihnpc::Talk::Remember) || Sp->Topic == TopicName(ihnpc::Talk::Condole) ? FColor(170, 190, 230)
			: FColor::White;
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
			Tie.partner = World.person(Npc.Id).partner == Me;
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

	// What they say to the player. Greetings use Narrative's talk lines by band;
	// condolences and congratulations wait for Narrative's own banks (anim only for now).
	if (R.say == ihnpc::Talk::Greet && !(W.speaking && W.talk != ihnpc::Talk::None))
	{
		ih::Simulation* Simulation = Sim->GetSimulation();
		if (Simulation && Me >= 0 && Me < int32(Simulation->world().people.size()))
		{
			const ih::World& World = Simulation->world();
			const std::map<std::string, std::string> Tokens = {
				{"first", World.person(Npc.Id).firstName}, {"other_first", World.person(Me).firstName}};
			FIHNpcSpeech Sp;
			Sp.Key = -int64(Encounter) - 1;
			Sp.ToPerson = Me;
			Sp.Topic = TopicName(R.say);
			Sp.Line = UTF8_TO_TCHAR(ihnpc::pickLine(S.Talk, R.band, false, Tokens, Encounter ^ uint64(P.seed)).c_str());
			Sp.Until = WorldTime() + FMath::Max(2.5f, Out.LookSeconds + 1.5f);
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
