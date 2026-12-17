// IT'S HISTORY - a game by Apoth/TP. Gameplay studio (GPL-03).
#include "IHGameplaySubsystem.h"

#include "IHSimSubsystem.h"
#include "IHSettings.h"
#include "ItsHistorySim.h"
#include "Engine/GameInstance.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#if IHG_NPC_WHO_IS_HERE
#include "IHNpcLife.h"
#endif

THIRD_PARTY_INCLUDES_START
#include "ItsHistoryGameplay/Gameplay.h"
#include "ItsHistory/Simulation.h"
#include "ItsHistoryGameplay/SimSigns.h" // after the sim's headers; reads them (GPL-05)
#include "ItsHistoryGameplay/SimJobs.h"  // same pattern: picks a workplace to ask at (GPL-12)
THIRD_PARTY_INCLUDES_END

#include <string>
#include <vector>

#ifndef IHG_SIM_LIFESTYLE
#define IHG_SIM_LIFESTYLE 0
#endif
#ifndef IHG_SIM_EDUCATION_EFFORT
#define IHG_SIM_EDUCATION_EFFORT 0
#endif
#ifndef IHG_SIM_WORK_PERFORMANCE
#define IHG_SIM_WORK_PERFORMANCE 0
#endif
#ifndef IHG_SIM_UNBORN
#define IHG_SIM_UNBORN 0
#endif
#ifndef IHG_SIM_CAREER_LEVEL
#define IHG_SIM_CAREER_LEVEL 0
#endif
#ifndef IHG_SIM_RISK_COOLDOWN
#define IHG_SIM_RISK_COOLDOWN 0
#endif
#ifndef IHG_SIM_KEEP_TO_SELF
#define IHG_SIM_KEEP_TO_SELF 0
#endif
#ifndef IHG_SIM_APPLY_JOB
#define IHG_SIM_APPLY_JOB 0
#endif
#ifndef IHG_SLICE_VERB_PLACE
#define IHG_SLICE_VERB_PLACE 0
#endif
#ifndef IHG_SLICE_VERB_DANGER
#define IHG_SLICE_VERB_DANGER 0
#endif
// A dare can carry its own danger once the sim takes one (SIM-10) and the
// TakeRisk verb passes it (Slice: FIHVerbOption::Danger). Until then Reckless
// stays off and Deadly is the plain takeRisk.
#define IHG_DARE_DANGER (IHG_SIM_RISK_COOLDOWN == 1 && IHG_SLICE_VERB_DANGER)
#ifndef IHG_SLICE_PACE_SCALE
#define IHG_SLICE_PACE_SCALE 0
#endif
#ifndef IHG_SLICE_SECONDS_PER_DAY
#define IHG_SLICE_SECONDS_PER_DAY 0
#endif
#ifndef IHG_SLICE_PACE_READ
#define IHG_SLICE_PACE_READ 0
#endif
// IHG_SIM_OMEN_READ (asked of Sim: OmenState::readInAlmanac) defaults to 0 in SimSigns.h.

// Everything from Libs/Gameplay, kept out of the header.
struct FIHGameplayState
{
	ihg::GameplayConfig Cfg = ihg::defaultGameplayConfig();
	// Cfg.pacing as it applies at the current pace preset: ihg::paceFor (brief cards at Demo).
	ihg::PacingConfig Pace = Cfg.pacing;
	bool bBrief = false;
	ihg::Needs Needs;
	ihg::ActionQueue Queue;
	ihg::HealthState Health;
	ihg::CareerState Career;
	const ihg::ActivityDef* Act = nullptr;
	double ActLeft = 0.0;
	bool bActAuto = false;
	ihg::Stance Stance = ihg::Stance::HeadDown;
	bool bStanceChosen = false;
	bool bHadObligation = false;
	double DoorMod = 0.0;
	double Beat = 0.0;
	ihg::Obligation Ob;
	std::vector<int64_t> DueDays;
	uint64_t Seed = 0;
	ihg::Stage Stage = ihg::Stage::Infant;
	double Age = 0.0;
	bool bEnrolled = false;
	bool bEmployed = false;
	std::string Workplace;
	int32 SimDay = 0;
	// Narrative's cards (kept across lives) and this life's deal history.
	ihg::BeatBook Book;
	// Narrative's Sign hint lines (rare_events.json almanacOmens hints; kept across lives).
	ihg::SignHintBank Hints;
	ihg::BeatHistory Dealt;
	const ihg::BeatCard* Card = nullptr;
	int32 LifeNumber = 1;
	std::vector<std::string> FiredOnce; // first_* milestones already shown this life
	// Quiet seasons (QA-05): the played day of the last beat (any moment, a Sign band,
	// a chapter), this life's last school or work deck and level, and today's try.
	int32 LastBeatPlayedDay = -1;
	std::string LastDeck;
	int32 LastLevel = 1;
	bool bQuietAsked = false;
};

namespace
{
	FString ToF(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
	std::string ToS(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
	FName ToN(const std::string& S) { return FName(*ToF(S)); }

	ihg::Activity ToKind(EIHActivityKind K) { return ihg::Activity(uint8(K)); }

	// Clock-face hour reached `Hours` after `From`, on 0..24.
	float AddHours(float From, double Hours)
	{
		double H = FMath::Fmod(double(From) + Hours, 24.0); // Fmod keeps the sign: wrap negatives
		if (H < 0.0) H += 24.0;
		return float(H);
	}

	// Played hours from clock hour A forward to B (0..24).
	double HoursForward(float A, float B)
	{
		double D = double(B) - double(A);
		while (D < 0.0) D += 24.0;
		return D;
	}
}

UIHGameplaySubsystem::UIHGameplaySubsystem() = default;
UIHGameplaySubsystem::~UIHGameplaySubsystem()
{
	delete State;
	State = nullptr;
}

void UIHGameplaySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	SimSub = Collection.InitializeDependency<UIHSimSubsystem>();
	delete State;
	State = new FIHGameplayState();
	LoadConfig();
	LoadBeats();
	LoadSignHints();
	if (SimSub)
	{
		SimSub->OnPhaseChanged.AddDynamic(this, &UIHGameplaySubsystem::HandlePhaseChanged);
		SimSub->OnSpeedChanged.AddDynamic(this, &UIHGameplaySubsystem::HandleSpeedChanged);
		FactHandle = SimSub->OnFactNative.AddWeakLambda(this, [this](const ih::Fact& F) { HandleFactId(int32(F.id)); });
	}
}

void UIHGameplaySubsystem::Deinitialize()
{
	if (SimSub)
	{
		SimSub->OnPhaseChanged.RemoveDynamic(this, &UIHGameplaySubsystem::HandlePhaseChanged);
		SimSub->OnSpeedChanged.RemoveDynamic(this, &UIHGameplaySubsystem::HandleSpeedChanged);
		SimSub->OnFactNative.Remove(FactHandle);
	}
	delete State;
	State = nullptr;
	Super::Deinitialize();
}

TStatId UIHGameplaySubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UIHGameplaySubsystem, STATGROUP_Tickables);
}

bool UIHGameplaySubsystem::IsTickable() const
{
	return State && SimSub && !IsTemplate();
}

void UIHGameplaySubsystem::LoadConfig()
{
	const FString Candidates[] = {
		FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data/Gameplay/gameplay.json"),
		FPaths::ProjectDir() / TEXT("../Data/Gameplay/gameplay.json"),
	};
	for (const FString& C : Candidates)
	{
		FString Json;
		if (!FPaths::FileExists(C) || !FFileHelper::LoadFileToString(Json, *C)) continue;
		ihg::GameplayConfig Cfg = ihg::defaultGameplayConfig();
		std::string Err;
		if (!ihg::applyGameplayJson(ToS(Json), Cfg, Err))
		{
			UE_LOG(LogItsHistory, Error, TEXT("gameplay.json at %s rejected: %s (using defaults)"), *C, *ToF(Err));
			return;
		}
		const std::string Bad = ihg::validate(Cfg);
		if (!Bad.empty())
		{
			UE_LOG(LogItsHistory, Error, TEXT("gameplay.json at %s is invalid: %s (using defaults)"), *C, *ToF(Bad));
			return;
		}
		State->Cfg = Cfg;
		ConfigPath = FPaths::ConvertRelativePathToFull(C);
		UE_LOG(LogItsHistory, Log, TEXT("Gameplay tuning loaded from %s"), *ConfigPath);
		return;
	}
	UE_LOG(LogItsHistory, Warning, TEXT("gameplay.json not found; using built-in gameplay defaults."));
}

void UIHGameplaySubsystem::LoadBeats()
{
	// Narrative owns the file (Data/Narrative/beats.json); staged copy first.
	const FString Candidates[] = {
		FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data/Narrative/beats.json"),
		FPaths::ProjectDir() / TEXT("../Data/Narrative/beats.json"),
	};
	for (const FString& C : Candidates)
	{
		FString Json;
		if (!FPaths::FileExists(C) || !FFileHelper::LoadFileToString(Json, *C)) continue;
		ihg::BeatBook Book;
		std::string Problem;
		if (!ihg::parseBeatBook(ToS(Json), Book, Problem))
		{
			UE_LOG(LogItsHistory, Error, TEXT("beats.json at %s rejected: %s (no beat cards)"), *C, *ToF(Problem));
			return;
		}
		State->Book = Book;
		BeatsPath = FPaths::ConvertRelativePathToFull(C);
		UE_LOG(LogItsHistory, Log, TEXT("Beat cards loaded from %s"), *BeatsPath);
		return;
	}
	UE_LOG(LogItsHistory, Warning, TEXT("beats.json not found; school and work beats have no cards."));
}

void UIHGameplaySubsystem::LoadSignHints()
{
	// Narrative owns the file (Data/Narrative/rare_events.json, almanacOmens.<omen>.hints); staged copy first.
	const FString Candidates[] = {
		FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data/Narrative/rare_events.json"),
		FPaths::ProjectDir() / TEXT("../Data/Narrative/rare_events.json"),
	};
	for (const FString& C : Candidates)
	{
		FString Json;
		if (!FPaths::FileExists(C) || !FFileHelper::LoadFileToString(Json, *C)) continue;
		ihg::SignHintBank Hints;
		std::string Problem;
		if (!ihg::parseSignHints(ToS(Json), Hints, Problem))
		{
			UE_LOG(LogItsHistory, Error, TEXT("rare_events.json at %s rejected: %s (no Sign hints)"), *C, *ToF(Problem));
			return;
		}
		State->Hints = Hints;
		UE_LOG(LogItsHistory, Log, TEXT("Sign hints for %d omens loaded from %s"), int32(Hints.omens.size()),
		       *FPaths::ConvertRelativePathToFull(C));
		return;
	}
	UE_LOG(LogItsHistory, Warning, TEXT("rare_events.json not found; Signs have no hint lines."));
}

// --- the loop --------------------------------------------------------------------

void UIHGameplaySubsystem::ResetForLife(int32 Person)
{
	const ihg::GameplayConfig Cfg = State->Cfg;
	const ihg::BeatBook Book = State->Book;
	const ihg::SignHintBank Hints = State->Hints;
	*State = FIHGameplayState();
	State->Cfg = Cfg;
	State->Book = Book;
	State->Hints = Hints;
	Beat = FIHBeatView();
	LifePerson = Person;
	LastSimTime = -1.0;
	LastPlayedDay = -1;
	BirthPlayedDay = -1;
	LastAge = 0.f;
	bPlayerOverride = false;
	bMoment = bMomentPauses = bStancePending = bBeatAsked = bSkipping = false;
	bSkipToMilestone = false;
	CalmHours = 0.0;
	DaresToday = 0;
	bMilestoneMoment = false;
	MomentHeldSeconds = 0.f;
	Current = FIHActivityView();
	LastSeason = FIHSeasonSummary();
	SignBands.Reset();
	SignIds.Reset();
	RefreshSigns(false); // this life's starting bands: the first close fires only on a real crossing
	PaceSecondsPerSimDay = -1.0;
	RefreshPace();
	// The visual day and the played day must be the same length (GPL-14: 364 =
	// one year), or the clock face and school/work hours cycle out of step with
	// Gameplay's day counters.
	const int32 VisualDay = UIHSettings::Get()->VisualDaySimDays;
	if (VisualDay != State->Cfg.clock.simDaysPerPlayedDay)
		UE_LOG(LogItsHistory, Warning, TEXT("IHG: UIHSettings::VisualDaySimDays %d != gameplay clock.simDaysPerPlayedDay %d"),
		       VisualDay, State->Cfg.clock.simDaysPerPlayedDay);
}

double UIHGameplaySubsystem::PresetSecondsPerSimDay() const
{
	// Slice reports the preset's pace already divided by our pace scale; undo that.
	double Sec = 0.0;
#if IHG_SLICE_SECONDS_PER_DAY
	if (SimSub) Sec = double(SimSub->GetSecondsPerSimDay());
#if IHG_SLICE_PACE_READ
	if (SimSub) Sec *= double(SimSub->GetPaceScale());
#endif
#endif
	return Sec;
}

void UIHGameplaySubsystem::RefreshPace()
{
	FIHGameplayState& S = *State;
	const double Sec = PresetSecondsPerSimDay();
	if (PaceSecondsPerSimDay >= 0.0 && FMath::Abs(Sec - PaceSecondsPerSimDay) <= 1e-4 * FMath::Max(Sec, 1e-3)) return;
	PaceSecondsPerSimDay = Sec;
	// Unknown pace (no Slice hook): the normal presets' pacing, never brief.
	S.Pace = Sec > 0.0 ? ihg::paceFor(S.Cfg.pacing, Sec, S.Cfg.clock.simDaysPerPlayedDay) : S.Cfg.pacing;
	S.bBrief = Sec > 0.0 && ihg::briefCards(S.Cfg.pacing, Sec);
	Pacing.bBriefCards = S.bBrief;
	Pacing.MilestoneSeconds = float(S.Pace.milestoneSeconds);
	Pacing.PresetHoursPerLife = Sec > 0.0 ? float(ihg::presetHoursPerLife(S.Cfg.pacing, Sec)) : 0.f;
#if IHG_SLICE_PACE_SCALE
	// normalScale slows the clock (2 = a played hour takes twice the preset's real time);
	// Slice's SetPaceScale speeds sim time up by its argument, so pass the inverse.
	if (SimSub) SimSub->SetPaceScale(float(1.0 / S.Pace.normalScale));
#endif
	UE_LOG(LogItsHistory, Log, TEXT("IHG pace: %.3f real s per sim day (%.2f h a life), brief cards %s, normalScale %.2f"),
	       Sec, double(Pacing.PresetHoursPerLife), S.bBrief ? TEXT("on") : TEXT("off"), S.Pace.normalScale);
}

void UIHGameplaySubsystem::RefreshLife()
{
	const FIHLifeView Life = SimSub->GetPlayerLife();
	FIHGameplayState& S = *State;
	if (S.Stage != ihg::Stage(uint8(Life.Stage)) && LastPlayedDay >= 0) S.LastBeatPlayedDay = LastPlayedDay; // UI's chapter card
	S.Stage = ihg::Stage(uint8(Life.Stage));
	S.Age = Life.AgeYears;
	S.LifeNumber = FMath::Max(1, Life.LifeNumber);
	FIHPersonView P;
	S.bEnrolled = S.bEmployed = false;
	S.Workplace.clear();
	if (SimSub->GetPerson(Life.Person, P))
	{
		S.Seed = uint64(P.Seed);
		// Pupils have no workplace in the sim: it teaches everyone of school age
		// while the school is open (weeklyEconomy). The school is only a teacher's job.
		if (const ih::Simulation* Sim = SimSub->GetSimulation())
		{
			const ih::World& W = Sim->world();
			const bool bSchoolOpen = W.school != ih::kNone && W.building(W.school).open;
			S.bEnrolled = bSchoolOpen && S.Age >= double(W.cfg.population.schoolStartAge) &&
			              S.Age < double(W.cfg.population.schoolEndAge);
		}
		if (!S.bEnrolled && P.Workplace >= 0)
		{
			S.bEmployed = true;
			FIHBuildingView B;
			if (S.bEmployed && SimSub->GetBuilding(P.Workplace, B)) S.Workplace = ToS(B.Name);
		}
	}
	if (S.bEmployed && S.Career.workplace != S.Workplace)
	{
		S.Career = ihg::CareerState();
		S.Career.workplace = S.Workplace;
		FireMilestone(TEXT("first_job"), S.SimDay, -1, -1); // once a life; later jobs just change the title
	}
	S.Ob = ihg::obligationFor(S.Cfg, S.Stage, S.bEnrolled, S.bEmployed);
}

void UIHGameplaySubsystem::Tick(float DeltaTime)
{
	if (!SimSub || SimSub->GetPhase() != EIHPhase::Living) return;
	const FIHLifeView Life = SimSub->GetPlayerLife();
	if (Life.Person < 0) return;
	if (Life.Person != LifePerson) ResetForLife(Life.Person);

	FIHGameplayState& S = *State;
	RefreshPace(); // the preset can change mid-life (settings); cheap when it hasn't
	// Brief cards: a milestone card holds the clock only for its seconds.
	if (bMoment && bMomentPauses && bMilestoneMoment && S.bBrief)
	{
		MomentHeldSeconds += DeltaTime;
		if (MomentHeldSeconds >= float(S.Pace.milestoneSeconds)) EndMoment();
	}
	const ihg::SeasonClock Clock(S.Cfg.clock);
	const FIHDate D = SimSub->GetDate();
	S.SimDay = D.SimDay;
	const double Now = double(D.SimDay) + double(D.SimDayAlpha);
	const int32 PlayedDay = int32(Clock.playedDayOf(D.SimDay));
	RefreshLife();

	if (LastPlayedDay >= 0 && PlayedDay != LastPlayedDay) CloseSeason(LastPlayedDay);
	if (PlayedDay != LastPlayedDay) RefreshLoopDay(D.SimDay);
	if (LastPlayedDay < 0)
	{
		BirthPlayedDay = PlayedDay;
		if (S.LastBeatPlayedDay < 0) S.LastBeatPlayedDay = PlayedDay; // birth
	}
	LastPlayedDay = PlayedDay;

	// Age milestones crossed since the last tick.
	if (LastAge > 0.f)
	{
		for (const ihg::MilestoneDef* M : ihg::ageMilestonesCrossed(S.Cfg, LastAge, Life.AgeYears))
			FireMilestone(ToN(M->id), S.SimDay, -1, -1);
	}
	LastAge = Life.AgeYears;

	if (LastSimTime < 0.0) LastSimTime = Now;
	const double Days = Now - LastSimTime;
	LastSimTime = Now;
	if (Days > 0.0)
	{
		double Hours = Days / Clock.simDaysPerPlayedHour();
		float Hour = AddHours(D.Hour, -Hours);
		if (bSkipping) SkipHoursLeft -= Hours;
		while (Hours > 1e-6 && !(bMoment && bMomentPauses))
		{
			const double Step = FMath::Min(Hours, 0.25);
			StepPlayed(Step, Hour);
			Hour = AddHours(Hour, Step);
			Hours -= Step;
		}
	}
	Pacing.ClockHour = D.Hour;
	Pacing.PlayedDay = PlayedDay;

	if (bSkipping && SkipHoursLeft <= 0.0) // reached (or passed) the target, however big the frame
	{
		bSkipping = false;
		CalmHours = 0.0;
	}
	RunDirector();
}

void UIHGameplaySubsystem::StepPlayed(double Hours, float ClockHour)
{
	FIHGameplayState& S = *State;
	const ihg::GameplayConfig& Cfg = S.Cfg;

	if (S.Ob.covers(ClockHour))
	{
		S.bHadObligation = true;
		if (!S.bStanceChosen)
		{
			if (!bStancePending)
			{
				bStancePending = true;
				// Brief cards and the demo's skip to the next milestone don't stop for the picker.
				const bool bAsk = !(S.bBrief && S.Cfg.pacing.brief.skipStance) && !bSkipToMilestone;
				if (bAsk && OnStanceRequested.IsBound())
				{
					BeginMoment(TEXT("stance"), true);
					OnStanceRequested.Broadcast(GetObligation());
					return;
				}
				// Nobody asks (or brief cards): keep last season's stance so the game never waits.
				S.bStanceChosen = true;
				S.DoorMod = S.Needs.modifier(Cfg);
				bStancePending = false;
			}
			else
			{
				return;
			}
		}
		const ihg::StanceDef* St = Cfg.stance(S.Stance);
		if (S.Stance != ihg::Stance::Skip && St)
		{
			const float BeatAt = float(S.Ob.startClock + (S.Ob.hours() * 0.45));
			if (!bBeatAsked && ClockHour >= BeatAt && ((S.bBrief && S.Cfg.pacing.brief.skipBeats) || bSkipToMilestone))
			{
				bBeatAsked = true; // brief cards, or skipping to a milestone: no beat this season
			}
			if (!bBeatAsked && ClockHour >= BeatAt)
			{
				bBeatAsked = true;
				DealBeat();
				if (OnBeatRequested.IsBound())
				{
					BeginMoment(TEXT("beat"), true);
					OnBeatRequested.Broadcast(GetObligation(), Beat);
					return;
				}
			}
			ihg::DrainScale Drain;
			Drain.scale[size_t(ihg::Need::Energy)] = St->energyDrain;
			Drain.scale[size_t(ihg::Need::Fun)] = St->funDrain;
			Drain.scale[size_t(ihg::Need::Social)] = ihg::habitSocialDrain(Cfg, S.Health);
			ihg::ActivityDef At; // the block itself: company and a little purpose
			At.id = S.Ob.kind == ihg::ObligationKind::School ? "school" : "work";
			At.social = St->social;
			At.purpose = 0.04;
			S.Needs.tick(Cfg, S.Stage, Hours, &At, &Drain);
			S.Act = nullptr;
			S.ActLeft = 0.0;
			const bool bChanged = Current.Kind != EIHActivityKind::Working;
			Current.Id = ToN(At.id);
			if (S.Ob.kind == ihg::ObligationKind::School)
			{
				Current.Label = NSLOCTEXT("ItsHistoryGameplay", "AtSchool", "At school");
			}
			else
			{
				// Both args go to both patterns, so a translation can use either.
				// The values are data (gameplay.json ladders, the sim's workplace names).
				const std::string Title = ihg::jobTitle(Cfg, S.Workplace, S.Career.level);
				FFormatNamedArguments Args;
				Args.Add(TEXT("Workplace"), FText::FromString(ToF(S.Workplace)));
				Args.Add(TEXT("JobTitle"), FText::FromString(ToF(Title)));
				Current.Label = Title.empty()
					? FText::Format(NSLOCTEXT("ItsHistoryGameplay", "AtWorkplace", "At work, {Workplace}"), Args)
					: FText::Format(NSLOCTEXT("ItsHistoryGameplay", "AtWorkAs", "At work, {JobTitle}"), Args);
			}
			Current.Place = S.Ob.kind == ihg::ObligationKind::School ? FName(TEXT("school")) : FName(TEXT("work"));
			Current.Kind = EIHActivityKind::Working;
			Current.bFromAutopilot = false;
			Current.HoursLeft = float(HoursForward(ClockHour, float(S.Ob.endClock)));
			CalmHours = 0.0;
			if (bChanged) OnActivityChanged.Broadcast(Current);
			return;
		}
	}

	// Quiet seasons (QA-05): a day without school or work deals a beat card once
	// nothing has reached the player for pacing.quiet.afterPlayedDays played days.
	if (!S.bQuietAsked && S.Ob.kind == ihg::ObligationKind::None &&
	    HoursForward(float(S.Cfg.clock.dawnHour), ClockHour) >= HoursForward(float(S.Cfg.clock.dawnHour), float(S.Pace.quiet.atHour)))
	{
		S.bQuietAsked = true;
		if (!(S.bBrief && S.Cfg.pacing.brief.skipBeats) && !bSkipToMilestone && DealQuietBeat() && OnBeatRequested.IsBound())
		{
			BeginMoment(TEXT("beat"), true);
			OnBeatRequested.Broadcast(GetObligation(), Beat);
			return;
		}
	}

	if (!S.Act || S.ActLeft <= 0.0) StartNextActivity(ClockHour);
	ihg::DrainScale Ways; // ways of living (Keep to yourself drains Social faster)
	Ways.scale[size_t(ihg::Need::Social)] = ihg::habitSocialDrain(Cfg, S.Health);
	S.Needs.tick(Cfg, S.Stage, Hours, S.Act, &Ways);
	S.ActLeft -= Hours;
	Current.HoursLeft = float(FMath::Max(0.0, S.ActLeft));
	CalmHours = (Current.Kind == EIHActivityKind::Awake && (S.bActAuto || !S.Act)) ? CalmHours + Hours : 0.0;
}

void UIHGameplaySubsystem::StartNextActivity(float ClockHour)
{
	FIHGameplayState& S = *State;
	const ihg::GameplayConfig& Cfg = S.Cfg;
	const ihg::SeasonClock Clock(Cfg.clock);
	S.Act = nullptr;
	S.bActAuto = false;
	S.ActLeft = 0.5;

	if (const ihg::QueuedAction* Q = S.Queue.front())
	{
		if (const ihg::ActivityDef* A = Cfg.activity(Q->id))
		{
			S.Act = A;
			S.ActLeft = A->hours;
			if (!A->moodlet.empty()) S.Needs.addMoodlet(Cfg, A->moodlet);
		}
		S.Queue.popFront();
	}
	else if (bAutopilot)
	{
		ihg::AutopilotContext Ctx;
		Ctx.stage = S.Stage;
		Ctx.clockHour = ClockHour;
		// Without NPC life's plan (NPC-13): evenings have company, dinner time has family.
		Ctx.companyNearby = ClockHour >= 16.f && ClockHour < 22.f;
		Ctx.familyHome = ClockHour >= 17.f && ClockHour < 20.f;
		ReadWhoIsHome(Ctx.familyHome, Ctx.companyNearby);
		Ctx.hasYoungChildren = SimSub->GetPlayerLife().Children > 0;
		Ctx.avoidCompany = ihg::habitsAvoidCompany(Cfg, S.Health);
		if (const ihg::ActivityDef* A = ihg::autopilotPick(Cfg, Clock, S.Needs, Ctx))
		{
			S.Act = A;
			S.bActAuto = true;
			S.ActLeft = (A->sleep && Clock.isNight(S.Stage, ClockHour)) ? Clock.hoursUntilWake(S.Stage, ClockHour) : A->hours;
			if (!A->moodlet.empty()) S.Needs.addMoodlet(Cfg, A->moodlet);
		}
	}

	Current = FIHActivityView();
	Current.bFromAutopilot = S.bActAuto;
	Current.HoursLeft = float(S.ActLeft);
	if (S.Act)
	{
		Current.Id = ToN(S.Act->id);
		Current.Label = FText::FromString(ToF(S.Act->label));
		Current.Place = ToN(S.Act->place);
		Current.Kind = S.Act->sleep ? EIHActivityKind::Asleep : EIHActivityKind::Awake;
	}
	else
	{
		Current.Id = TEXT("idle");
		Current.Label = NSLOCTEXT("ItsHistoryGameplay", "Idle", "Looking around");
		Current.Place = TEXT("anywhere");
	}
	OnActivityChanged.Broadcast(Current);
}

// NPC-13 (QA-27): who NPC life places at the player's home right now, asleep or awake,
// with or without an actor. Narrows the clock stubs: no family dinner with nobody home,
// no chat at home alone. No-op (keeps the stubs) without NPC life or a home.
void UIHGameplaySubsystem::ReadWhoIsHome(bool& bFamilyHome, bool& bCompanyNearby)
{
#if IHG_NPC_WHO_IS_HERE
	const ih::Simulation* Sim = SimSub ? SimSub->GetSimulation() : nullptr;
	UGameInstance* GI = GetGameInstance();
	UIHNpcLife* Npc = GI ? GI->GetSubsystem<UIHNpcLife>() : nullptr;
	if (!Sim || !Npc || LifePerson < 0) return;
	const ih::World& W = Sim->world();
	if (LifePerson >= int32(W.people.size())) return;
	const ih::HouseholdId H = W.person(LifePerson).household;
	if (H == ih::kNone || size_t(H) >= W.households.size()) return;
	const ih::BuildingId Home = W.household(H).home;
	if (Home == ih::kNone || Home < 0) return;
	// Where the player was for the activity that just ended (Current still shows it).
	// "anywhere" and idle count as home: Autopilot's day starts and ends there.
	const bool bAtHome = Current.Place.IsNone() || Current.Place == FName(TEXT("home")) || Current.Place == FName(TEXT("anywhere"));
	// NPC life answers by its director's clock (and may plan the day first); close enough here.
	TArray<int32> Here;
	Npc->GetPeopleAt(int32(Home), Here);
	// Babies don't make a dinner or a chat: count people past infancy (Gameplay's toddler age).
	bool bFamily = false;
	int32 Talkers = 0;
	for (const int32 Id : Here)
	{
		if (Id < 0 || Id >= int32(W.people.size())) continue;
		if (W.person(Id).ageYears(W.today) < 3.0) continue;
		++Talkers;
		if (W.person(Id).household == H) bFamily = true;
	}
	// The clock windows stay (dinner is at dinner time, chats when people are up);
	// the plan says whether anybody is actually there. GetPeopleAt counts sleepers too.
	bFamilyHome = bFamilyHome && bFamily;
	if (bAtHome) bCompanyNearby = bCompanyNearby && Talkers > 0;
#else
	(void)bFamilyHome;
	(void)bCompanyNearby;
#endif
}

void UIHGameplaySubsystem::CloseSeason(int32 PlayedDay)
{
	FIHGameplayState& S = *State;
	const ihg::GameplayConfig& Cfg = S.Cfg;
	FIHSeasonSummary Sum;
	Sum.PlayedDay = PlayedDay;
	Sum.MiserableShare = float(S.Needs.miserableShare());
	Sum.bBrief = S.bBrief && Cfg.pacing.brief.skipDawnCards;
	// QA-28: the season the life was born in (or the save was loaded in) was only
	// partly lived and nothing is behind you yet: UI shows no dawn card for it.
	Sum.bPartial = PlayedDay == BirthPlayedDay;
	ih::Simulation* Sim = SimSub->GetSimulation();
	(void)Sim;

	if (S.bHadObligation && S.Ob.kind != ihg::ObligationKind::None)
	{
		ihg::SeasonInput In;
		In.stance = S.Stance;
		In.moodModifier = S.DoorMod;
		In.beat = S.Beat;
		In.habits = ihg::habitPerformance(Cfg, S.Health);
		In.personSeed = S.Seed;
		In.seasonIndex = PlayedDay;
		const double Perf = ihg::seasonPerformance(Cfg, In);
		Sum.Performance = float(Perf);
		if (S.Ob.kind == ihg::ObligationKind::School)
		{
			Sum.Obligation = EIHObligation::School;
			Sum.Grade = FString::Chr(TCHAR(ihg::grade(Cfg.career, Perf)));
			Sum.EducationMultiplier = float(ihg::educationMultiplier(Cfg.career, Perf));
#if IHG_SIM_EDUCATION_EFFORT == 1
			if (Sim) { Sim->player().setEducationEffort(Sum.EducationMultiplier); Sum.bSimAppliedEducation = true; }
#elif IHG_SIM_EDUCATION_EFFORT == 2
			if (Sim) { Sim->setEducationEffort(Sum.EducationMultiplier); Sum.bSimAppliedEducation = true; }
#endif
		}
		else
		{
			Sum.Obligation = EIHObligation::Work;
#if IHG_SIM_WORK_PERFORMANCE
			// The sim decides promotions (SIM-12): give it the effort and show its result.
#if IHG_SIM_WORK_PERFORMANCE == 1
			if (Sim) Sim->player().setWorkPerformance(Perf);
#else
			if (Sim) Sim->setWorkPerformance(Perf);
#endif
			Sum.CareerOutcome = TEXT("sim");
#else
			// Shown only until the sim takes work performance (SIM-12).
			Sum.CareerOutcome = ToN(ihg::toString(ihg::applySeason(Cfg.career, S.Career, Perf)));
#endif
			Sum.JobTitle = ToF(ihg::jobTitle(Cfg, S.Workplace, S.Career.level));
		}
	}

	// Looking for work (GPL-12): on Autopilot, an unemployed adult of working age
	// who isn't in school asks the sim for a job once a season (jobHunt in
	// gameplay.json) at the place SimJobs.h picks. The sim decides (SIM-23);
	// RefreshLife picks up the new workplace (and first_job) next tick.
#if IHG_SIM_APPLY_JOB
	if (Sim && bAutopilot && Sim->player().alive() && Sim->player().actionsLeft() > 0 &&
	    ihg::applyThisSeason(Cfg.jobHunt.autopilotChance, S.Seed, int64_t(PlayedDay)))
	{
		const ih::PersonId Me = Sim->player().self().id;
		const ih::BuildingId At = ihg::simPickWorkplace(Sim->world(), Me, Cfg.jobHunt.outdoWeakest);
		if (At != ih::kNone)
		{
#if IHG_SIM_APPLY_JOB == 1
			const bool bHired = Sim->player().applyForJob(At);
#else
			const bool bHired = Sim->applyForJob(At);
#endif
			if (bHired)
				UE_LOG(LogItsHistory, Log, TEXT("IHG autopilot: hired at %s (age %.1f)"),
				       *ToF(Sim->world().building(At).name), S.Age);
		}
	}
#endif

	const double Before = S.Health.score;
	ihg::applyHealthSeason(Cfg, S.Health, S.Needs.miserableShare());
	for (const std::string& M : ihg::habitSeasonMoodlets(Cfg, S.Health)) S.Needs.addMoodlet(Cfg, M); // e.g. Lonely
	SyncSimLevers();
	Sum.HealthDelta = float(S.Health.score - Before);
	Sum.HealthScore = float(S.Health.score);
	Sum.IllnessMultiplier = float(ihg::illnessMultiplier(Cfg.health, S.Health.score));
	{
		const double Range = Cfg.health.scoreMax - Cfg.health.scoreMin;
		const double Healthy01 = Range > 0 ? (S.Health.score - Cfg.health.scoreMin) / Range : 0.5; // 1 = healthiest
		(void)Healthy01;
#if IHG_SIM_LIFESTYLE == 1
		if (Sim) { Sim->player().setLifestyle(Healthy01); Sum.bSimAppliedHealth = true; }
#elif IHG_SIM_LIFESTYLE == 2
		if (Sim) { Sim->setLifestyle(Healthy01); Sum.bSimAppliedHealth = true; }
#endif
	}

	S.Needs.resetSeasonStats();
	S.bStanceChosen = false;
	S.bHadObligation = false;
	S.Beat = 0.0;
	S.Card = nullptr;
	Beat = FIHBeatView();
	bStancePending = bBeatAsked = false;
	S.bQuietAsked = false;
	DaresToday = 0;
	LastSeason = Sum;
	OnSeasonEnded.Broadcast(Sum);
	RefreshSigns(true);
}

// --- Signs (GPL-05) ------------------------------------------------------------------------

TArray<FIHSignView> UIHGameplaySubsystem::GetSigns() const
{
	TArray<FIHSignView> Out;
	const ih::Simulation* Sim = SimSub ? SimSub->GetSimulation() : nullptr; // null during a time skip
	if (!Sim || !State) return Out;
	const ih::World& W = Sim->world();
	const auto& Pool = W.cfg.rebirthChoice.omenPool;
	for (const ihg::SimSign& G : ihg::simSigns(W, State->Cfg.signs))
	{
		FIHSignView V;
		V.Id = ToN(G.id);
		V.Kind = ToN(G.kind);
		V.Param = G.param;
		V.Progress = float(G.reading.progress);
		V.Intensity = float(G.reading.intensity);
		V.Band = EIHSignBand(uint8(G.reading.band));
		V.bMet = G.met;
		V.bRead = G.read;
		// Only what the Almanac told this self: the one way to learn a Sign.
		if (G.read && G.def >= 0 && G.def < int(Pool.size())) V.AlmanacText = FText::FromString(ToF(Pool[size_t(G.def)].text));
		// Narrative's hint line for this band (from age signs.hintsFromAge, read or not); empty
		// when the bank has none for this omen and band.
		const double Age = (LifePerson >= 0 && LifePerson < int32(W.people.size())) ? W.person(LifePerson).ageYears(W.today) : State->Age;
		if (const ihg::SignHintLine* H = ihg::pickSignHint(State->Hints, State->Cfg.signs, G.id, G.reading.band, Age, State->Seed, G.index))
		{
			V.HintText = FText::FromString(ToF(H->text));
			V.HintChannel = H->channel.empty() ? NAME_None : ToN(H->channel);
		}
		Out.Add(V);
	}
	return Out;
}

void UIHGameplaySubsystem::RefreshSigns(bool bBroadcast)
{
	const TArray<FIHSignView> Signs = GetSigns();
	TArray<uint8> Bands;
	TArray<FName> Ids;
	for (const FIHSignView& V : Signs)
	{
		Bands.Add(uint8(V.Band));
		Ids.Add(V.Id);
	}
	bool bChanged = false;
	if (Ids != SignIds)
	{
		// A new set of omens (a new life, or the first read after a time skip): count from None.
		for (const uint8 B : Bands) bChanged = bChanged || B != uint8(EIHSignBand::None);
	}
	else
	{
		bChanged = Bands != SignBands;
	}
	SignBands = MoveTemp(Bands);
	SignIds = MoveTemp(Ids);
	if (bBroadcast && bChanged)
	{
		OnSignsChanged.Broadcast(Signs);
		if (LastPlayedDay >= 0) State->LastBeatPlayedDay = LastPlayedDay; // quiet seasons (QA-05)
	}
}

void UIHGameplaySubsystem::RefreshLoopDay(int32 SimDay)
{
	FIHGameplayState& S = *State;
	S.DueDays.clear();
#if IHG_SIM_UNBORN
	if (ih::Simulation* Sim = SimSub->GetSimulation())
	{
#if IHG_SIM_UNBORN == 1
		const auto Unborn = Sim->player().unbornChildren();
#else
		const auto Unborn = Sim->unbornChildren();
#endif
		for (const auto& U : Unborn)
		{
			if (U.dueDay >= 0 && (U.father == LifePerson || U.mother == LifePerson)) S.DueDays.push_back(int64_t(U.dueDay));
		}
	}
#endif
	const ihg::SeasonClock Clock(S.Cfg.clock);
	const bool bWas = Pacing.bLoopDay;
	Pacing.bLoopDay = ihg::isMarkedPlayedDay(Clock, SimDay, S.DueDays, S.Cfg.signs.markDaysBefore);
	if (Pacing.bLoopDay && !bWas)
	{
		S.Needs.addMoodlet(S.Cfg, "stillness");
		BroadcastMoment(TEXT("loop_day"), NSLOCTEXT("ItsHistoryGameplay", "LoopDay", "Something about today feels familiar."));
	}
}

// --- pacing --------------------------------------------------------------------------

EIHSpeed UIHGameplaySubsystem::ToEngineSpeed(uint8 GameplaySpeed) const
{
	// Gameplay Normal / Fast (x3) / Ultra (x10) onto the slice's Normal / Fast / Faster.
	switch (ihg::Speed(GameplaySpeed))
	{
	case ihg::Speed::Paused: return EIHSpeed::Paused;
	case ihg::Speed::Fast: return EIHSpeed::Fast;
	case ihg::Speed::Ultra: return EIHSpeed::Faster;
	default: return EIHSpeed::Normal;
	}
}

void UIHGameplaySubsystem::ApplySpeed(EIHSpeed NewSpeed)
{
	if (!SimSub || SimSub->GetSpeed() == NewSpeed) return;
	bSettingSpeed = true;
	SimSub->SetSpeed(NewSpeed);
	bSettingSpeed = false;
}

void UIHGameplaySubsystem::RunDirector()
{
	FIHGameplayState& S = *State;
	ihg::PacingInput In;
	In.stage = S.Stage;
	In.activity = ToKind(Current.Kind);
	In.queueEmpty = S.Queue.empty();
	In.beatPending = bMoment && bMomentPauses;
	In.mood = S.Needs.band(S.Cfg);
	In.notableNearby = false; // NPC life will publish who is near
	In.calmHours = CalmHours;
	In.moment = bMoment;
	In.momentPauses = bMomentPauses;
	In.markedDay = Pacing.bLoopDay;
	In.playerOverride = bPlayerOverride;
	switch (SimSub->GetSpeed())
	{
	case EIHSpeed::Paused: In.playerSpeed = ihg::Speed::Paused; break;
	case EIHSpeed::Fast: In.playerSpeed = ihg::Speed::Fast; break;
	case EIHSpeed::Faster:
	case EIHSpeed::Ultra: In.playerSpeed = ihg::Speed::Ultra; break;
	default: In.playerSpeed = ihg::Speed::Normal; break;
	}
	const ihg::PacingOutput Out = ihg::direct(S.Pace, In);

	Pacing.DirectorSpeed = Out.pause ? EIHSpeed::Paused : ToEngineSpeed(uint8(Out.speed));
	Pacing.bPlayerOverride = bPlayerOverride;
	Pacing.bOfferSkip = Out.offerSkip && !bSkipping && !bSkipToMilestone;
	Pacing.bOfferLiveOut = Out.offerLiveOut;
	Pacing.bSkipping = bSkipping || bSkipToMilestone;
	Pacing.bSkippingToMilestone = bSkipToMilestone;

	// The demo's skip to the next milestone (GPL-06) runs until a milestone moment
	// begins (FireMilestone ends it); other moments and loop days don't stop it.
	// This is the one path that runs a causal-loop day faster than Normal (demo only).
	if (bSkipToMilestone && !(bMoment && bMomentPauses)) { ApplySpeed(EIHSpeed::Ultra); return; }
	if (bSkipping && (bMoment || Pacing.bLoopDay)) bSkipping = false;
	if (bSkipping) { ApplySpeed(EIHSpeed::Ultra); return; }
	if (!bPlayerOverride || bMoment || Pacing.bLoopDay) ApplySpeed(Pacing.DirectorSpeed);
}

void UIHGameplaySubsystem::SetPlayerSpeed(EIHSpeed NewSpeed)
{
	bPlayerOverride = true;
	bSkipping = false;
	bSkipToMilestone = false;
	if (Pacing.bLoopDay && NewSpeed != EIHSpeed::Paused && int32(NewSpeed) > int32(EIHSpeed::Normal)) NewSpeed = EIHSpeed::Normal;
	ApplySpeed(NewSpeed);
}

void UIHGameplaySubsystem::ReturnToDirector()
{
	bPlayerOverride = false;
	RunDirector();
}

bool UIHGameplaySubsystem::SkipAhead()
{
	if (!Pacing.bOfferSkip) return false;
	const FIHGameplayState& S = *State;
	const float Now = Pacing.ClockHour;
	struct FTarget { float Hour; FText Why; };
	TArray<FTarget> Targets;
	if (S.Ob.kind != ihg::ObligationKind::None)
		Targets.Add({ float(S.Ob.startClock), S.Ob.kind == ihg::ObligationKind::School ? NSLOCTEXT("ItsHistoryGameplay", "ToSchool", "School") : NSLOCTEXT("ItsHistoryGameplay", "ToWork", "Work") });
	Targets.Add({ 17.f, NSLOCTEXT("ItsHistoryGameplay", "ToEvening", "Evening") });
	Targets.Add({ float(S.Cfg.clock.bedtimeHour.at(S.Stage)), NSLOCTEXT("ItsHistoryGameplay", "ToBed", "Bedtime") });
	int32 Best = INDEX_NONE;
	double BestHours = 25.0;
	for (int32 i = 0; i < Targets.Num(); ++i)
	{
		const double H = HoursForward(Now, Targets[i].Hour);
		if (H > 0.1 && H < BestHours) { BestHours = H; Best = i; }
	}
	if (Best == INDEX_NONE) return false;
	SkipHoursLeft = BestHours;
	Pacing.SkipTo = Targets[Best].Why;
	bSkipping = true;
	bPlayerOverride = false;
	RunDirector();
	return true;
}

void UIHGameplaySubsystem::LiveOutTheYears()
{
	if (!Pacing.bOfferLiveOut) return;
	SetPlayerSpeed(EIHSpeed::Faster);
}

void UIHGameplaySubsystem::SetAutopilotForced(bool bOn)
{
	if (!State) return;
	SetAutopilot(bOn);
	// On: an idle character (nothing queued, no activity) lets Autopilot pick at once.
	if (bOn && !State->Act && State->Queue.empty()) State->ActLeft = 0.0;
	UE_LOG(LogItsHistory, Log, TEXT("IHG demo: Autopilot forced %s"), bOn ? TEXT("on") : TEXT("off"));
}

bool UIHGameplaySubsystem::SkipToNextMilestone()
{
	if (!State || !SimSub || SimSub->GetPhase() != EIHPhase::Living || LifePerson < 0) return false;
	const FIHGameplayState& S = *State;
	// The next age milestone is the one we can name ahead; an event milestone
	// (a wedding, a birth) may come first, and ends the skip the same way.
	const ihg::MilestoneDef* Next = nullptr;
	for (const ihg::MilestoneDef& M : S.Cfg.milestones)
		if (M.kind == "age" && M.age > S.Age && (!Next || M.age < Next->age)) Next = &M;
	if (bMoment && !bMomentPauses) EndMoment(); // a moment that doesn't hold the clock: move on
	bSkipToMilestone = true;
	bSkipping = false;
	bPlayerOverride = false;
	Pacing.SkipTo = NSLOCTEXT("ItsHistoryGameplay", "ToNextMilestone", "The next milestone");
	UE_LOG(LogItsHistory, Log, TEXT("IHG demo: skipping to the next milestone (age %.1f; next age milestone %s)"), S.Age,
	       Next ? *FString::Printf(TEXT("%s at %.0f"), *ToF(Next->id), Next->age) : TEXT("none left"));
	RunDirector();
	return true;
}

void UIHGameplaySubsystem::BeginMoment(FName Id, bool bPause)
{
	bMoment = true;
	OpenMomentId = Id;
	bMomentPauses = bPause && State && State->Pace.pauseOnMoments;
	bMilestoneMoment = false; // FireMilestone sets it after this
	if (State && LastPlayedDay >= 0) State->LastBeatPlayedDay = LastPlayedDay; // quiet seasons (QA-05)
	MomentHeldSeconds = 0.f;
	bPlayerOverride = false;
	bSkipping = false;
	if (State) RunDirector();
}

void UIHGameplaySubsystem::EndMoment()
{
	bMoment = false;
	OpenMomentId = NAME_None;
	bMomentPauses = false;
	bMilestoneMoment = false;
	if (State) RunDirector();
}

void UIHGameplaySubsystem::HandlePhaseChanged(EIHPhase NewPhase, EIHPhase OldPhase)
{
	// A new life begins (or a run starts or ends): the next Living phase starts fresh even
	// if the sim hands the player the same person id (a new run's first life).
	if (NewPhase == EIHPhase::Reborn || NewPhase == EIHPhase::Ended || NewPhase == EIHPhase::Boot)
		LifePerson = -1;
	if (NewPhase != EIHPhase::Living)
	{
		bSkipping = false;
		bSkipToMilestone = false;
		bMoment = bMomentPauses = false;
	}
	if (NewPhase == EIHPhase::Dying)
	{
		const FIHMoodView M = GetMood();
		(void)M;
		BroadcastMoment(TEXT("deathbed"), NSLOCTEXT("ItsHistoryGameplay", "Deathbed", "The last day"));
	}
}

void UIHGameplaySubsystem::HandleSpeedChanged(EIHSpeed NewSpeed)
{
	if (bSettingSpeed) return;
	// Someone else changed the speed (the player's keys or a UI button).
	bPlayerOverride = true;
	bSkipping = false;
	bSkipToMilestone = false;
}

void UIHGameplaySubsystem::HandleFactId(int32 FactId)
{
	if (!State || LifePerson < 0 || !SimSub) return;
	ih::Simulation* Sim = SimSub->GetSimulation();
	if (!Sim) return;
	const ih::World& W = Sim->world();
	if (FactId < 0 || FactId >= int32(W.facts.size()) || LifePerson >= int32(W.people.size())) return;
	const ih::Fact& F = W.fact(FactId);
	const std::string Kind = ih::toString(F.kind);
	// The sim's "every sign has come to pass" fact shows all_omens_met, never omen_met.
	// ihg::factEventName is the one place that tells it apart (by its text until Sim
	// gives it a kind or flag: a TODO there).
	const ihg::MilestoneDef* M = ihg::milestoneForEvent(State->Cfg, ihg::factEventName(Kind, F.text));
	if (!M) return;

	// Who counts as family for "loss": parents, siblings, partner, children.
	const ih::Person& Me = W.person(LifePerson);
	ihg::PlayerTies Ties;
	Ties.self = LifePerson;
	auto AddTie = [&Ties](int64_t Id) { if (Id >= 0) Ties.family.push_back(Id); };
	AddTie(Me.mother);
	AddTie(Me.father);
	AddTie(Me.partner);
	AddTie(Me.latePartner); // the sim clears partner at a death, before this fact reaches us
	for (const ih::PersonId C : Me.children) AddTie(C);
	for (const ih::PersonId Parent : {Me.mother, Me.father})
	{
		if (Parent < 0 || Parent >= ih::PersonId(W.people.size())) continue;
		for (const ih::PersonId Sib : W.person(Parent).children)
			if (Sib != LifePerson) AddTie(Sib);
	}
	std::vector<int64_t> Actors;
	for (const ih::PersonId A : F.actors) Actors.push_back(A);
	const ihg::FactMilestone Hit = ihg::factMilestone(Kind, Actors, Ties);
	if (!Hit.fires) return;
	if (Kind == "Omen") State->Needs.addMoodlet(State->Cfg, "omen_met");
	FireMilestone(ToN(M->id), int32(F.day), int32(Hit.other), int32(Hit.child), int32(Hit.with));
}

void UIHGameplaySubsystem::BroadcastMoment(FName Id, const FText& Label, int32 OtherPersonId)
{
	OnMoment.Broadcast(Id, Label);
	OnMomentWith.Broadcast(Id, Label, OtherPersonId);
}

void UIHGameplaySubsystem::FireMilestone(FName Id, int32 SimDay, int32 Other, int32 Child, int32 With)
{
	FIHGameplayState& S = *State;
	const std::string MId = ToS(Id.ToString());
	const ihg::MilestoneDef* M = nullptr;
	for (const ihg::MilestoneDef& D : S.Cfg.milestones)
		if (D.id == MId) M = &D;
	if (!M) return;
	// "First friend", "first love", "first job": once a life.
	if (MId.rfind("first_", 0) == 0)
	{
		for (const std::string& Done : S.FiredOnce)
			if (Done == MId) return;
		S.FiredOnce.push_back(MId);
	}
	std::string First, OtherFirst, ChildFirst;
	if (const ih::Simulation* Sim = SimSub ? SimSub->GetSimulation() : nullptr)
	{
		const ih::World& W = Sim->world();
		const auto NameOf = [&W](int32 P) { return P >= 0 && P < int32(W.people.size()) ? W.person(P).firstName : std::string(); };
		First = NameOf(LifePerson);
		OtherFirst = NameOf(Other);
		ChildFirst = NameOf(Child);
	}
	const std::string Scene = ihg::milestoneText(S.Book, MId, S.Seed, SimDay, First, OtherFirst, ChildFirst);
	if (bSkipToMilestone)
	{
		bSkipToMilestone = false; // the demo's skip ends here; the moment takes the clock
		UE_LOG(LogItsHistory, Log, TEXT("IHG demo: reached milestone %s"), *Id.ToString());
	}
	BroadcastMoment(Id, FText::FromString(ToF(Scene.empty() ? M->label : Scene)), With);
	BeginMoment(Id, M->pause);
	bMilestoneMoment = true;
}

// --- player choices --------------------------------------------------------------------

bool UIHGameplaySubsystem::QueueActivity(FName Id)
{
	FIHGameplayState& S = *State;
	const ihg::ActivityDef* A = S.Cfg.activity(ToS(Id.ToString()));
	if (!A || A->simAction || !ihg::stageAllows(*A, S.Stage)) return false; // sim actions go through DoVerb
	ihg::QueuedAction Q;
	Q.kind = ihg::ActionKind::Activity;
	Q.id = A->id;
	if (!S.Queue.push(Q)) return false;
	if (S.bActAuto) S.ActLeft = 0.0; // the plan beats Autopilot
	CalmHours = 0.0;
	return true;
}

bool UIHGameplaySubsystem::CancelQueued(int32 Index) { return State->Queue.cancel(Index); }
bool UIHGameplaySubsystem::MoveQueued(int32 From, int32 To) { return State->Queue.move(From, To); }

void UIHGameplaySubsystem::SetAutopilot(bool bOn)
{
	bAutopilot = bOn;
	if (!bOn) State->Queue.clearAutopilot();
}

void UIHGameplaySubsystem::ChooseStance(EIHStance NewStance)
{
	FIHGameplayState& S = *State;
	S.Stance = ihg::Stance(uint8(NewStance));
	S.bStanceChosen = true;
	S.DoorMod = S.Needs.modifier(S.Cfg);
	if (S.Stance == ihg::Stance::Skip) S.Needs.addMoodlet(S.Cfg, "truant");
	bStancePending = false;
	EndMoment();
}

int32 UIHGameplaySubsystem::CareerLevel() const
{
#if IHG_SIM_CAREER_LEVEL == 1
	if (ih::Simulation* Sim = SimSub ? SimSub->GetSimulation() : nullptr) return int32(Sim->player().careerLevel());
#endif
	return State->Career.level;
}

void UIHGameplaySubsystem::DealBeat()
{
	FIHGameplayState& S = *State;
	Beat = FIHBeatView();
	S.Card = nullptr;
	ihg::BeatAsk Ask;
	Ask.deck = S.Ob.kind == ihg::ObligationKind::School ? std::string("School") : S.Workplace;
	Ask.stage = S.Stage;
	Ask.careerLevel = CareerLevel();
	Ask.lifeNumber = S.LifeNumber;
	Ask.personSeed = S.Seed;
	Ask.playedDay = LastPlayedDay;
	S.LastDeck = Ask.deck; // a quiet season's fallback deck (QA-05)
	S.LastLevel = Ask.careerLevel;
	S.Card = ihg::dealBeat(S.Book, Ask, S.Dealt, S.Cfg.career.beatNoRepeatPlayedDays);
	FillBeatView(ToF(Ask.deck));
}

bool UIHGameplaySubsystem::DealQuietBeat()
{
	FIHGameplayState& S = *State;
	Beat = FIHBeatView();
	S.Card = nullptr;
	ihg::QuietAsk When;
	When.ageYears = S.Age;
	When.obligation = S.Ob.kind != ihg::ObligationKind::None;
	When.playedDay = LastPlayedDay;
	When.lastBeatPlayedDay = S.LastBeatPlayedDay;
	ihg::BeatAsk Ask;
	Ask.stage = S.Stage;
	Ask.careerLevel = S.LastLevel;
	Ask.lifeNumber = S.LifeNumber;
	Ask.personSeed = S.Seed;
	const ihg::QuietDeal Deal =
		ihg::dealQuietBeat(S.Book, S.Pace.quiet, When, Ask, S.LastDeck, S.Dealt, S.Cfg.career.beatNoRepeatPlayedDays);
	S.Card = Deal.card;
	FillBeatView(ToF(Deal.deck));
	return S.Card != nullptr;
}

void UIHGameplaySubsystem::FillBeatView(const FString& Deck)
{
	FIHGameplayState& S = *State;
	if (!S.Card) return;
	S.Dealt.add(S.Card->id, LastPlayedDay);
	Beat.bValid = true;
	Beat.Id = ToN(S.Card->id);
	Beat.Deck = Deck;
	const ihg::BeatDeck* D = S.Book.deck(ToS(Deck));
	Beat.Kicker = (D && !D->kicker.empty()) ? FText::FromString(ToF(D->kicker)) : FText::GetEmpty();
	Beat.Text = FText::FromString(ToF(S.Card->text));
	for (const ihg::BeatChoice& C : S.Card->choices)
	{
		FIHBeatChoiceView V;
		V.Label = FText::FromString(ToF(C.label));
		V.Result = FText::FromString(ToF(C.result));
		V.Performance = float(C.performance);
		V.Moodlet = C.moodlet.empty() ? NAME_None : ToN(C.moodlet);
		Beat.Choices.Add(V);
	}
}

FText UIHGameplaySubsystem::AnswerBeatChoice(int32 Choice)
{
	FIHGameplayState& S = *State;
	if (!S.Card || Choice < 0 || Choice >= int32(S.Card->choices.size()))
	{
		EndMoment();
		return FText::GetEmpty();
	}
	const ihg::BeatChoice& C = S.Card->choices[size_t(Choice)];
	S.Beat = FMath::Clamp(C.performance, -0.5, 0.5);
	if (!C.moodlet.empty()) S.Needs.addMoodlet(S.Cfg, C.moodlet);
	EndMoment();
	return FText::FromString(ToF(C.result));
}

void UIHGameplaySubsystem::AnswerBeat(float PerformanceDelta, FName Moodlet)
{
	FIHGameplayState& S = *State;
	S.Beat = FMath::Clamp(double(PerformanceDelta), -0.5, 0.5);
	if (!Moodlet.IsNone()) S.Needs.addMoodlet(S.Cfg, ToS(Moodlet.ToString()));
	EndMoment();
}

bool UIHGameplaySubsystem::TryDare(FName Id)
{
	FIHGameplayState& S = *State;
	const ihg::DareDef* Dare = S.Cfg.dareDef(ToS(Id.ToString()));
	if (!Dare) return false;
	const ihg::DareCheck Check = ihg::checkDare(S.Cfg, *Dare, S.Age, DaresToday, DareChance(Dare->danger), bool(IHG_DARE_DANGER));
	if (!Check.allowed) return false;
	// The sim refuses TakeRisk once a day or with no actions left: check before spending the dare.
	if (Check.callsSim && !SimTakesRisk()) return false;
	++DaresToday;
	S.Needs.set(ihg::Need::Fun, S.Needs.get(ihg::Need::Fun) + Dare->fun);
	CalmHours = 0.0;
	if (!Check.callsSim)
	{
		const bool bHurt = ihg::thrillHurts(S.Cfg, S.Seed, S.SimDay, Dare->id);
		S.Needs.addMoodlet(S.Cfg, bHurt ? "hurt" : "thrilled");
		BroadcastMoment(TEXT("dare"), FText::FromString(ToF(ihg::dareLabel(S.Book, Dare->place, Dare->label))));
		return true;
	}
	// Reckless and Deadly: the sim's own TakeRisk verb rolls, and the sim subsystem plays any death.
	FIHVerbOption Verb;
	Verb.Verb = EIHVerb::TakeRisk;
	Verb.Label = FText::FromString(ToF(ihg::dareLabel(S.Book, Dare->place, Dare->label)));
	Verb.Target = LifePerson;
	Verb.Fact = 0;
#if IHG_DARE_DANGER
	Verb.Danger = float(Dare->danger);
#endif
#if IHG_SLICE_VERB_PLACE
	Verb.Place = ToN(Dare->place); // the sim records where it happened (and who dared)
#endif
	const FIHVerbResult Result = SimSub->DoVerb(Verb);
	if (Result.bSuccess)
	{
		S.Needs.addMoodlet(S.Cfg, "thrilled");
		S.Needs.addMoodlet(S.Cfg, "proud");
	}
	BroadcastMoment(TEXT("dare"), FText::FromString(ToF(ihg::dareLabel(S.Book, Dare->place, Dare->label))));
	return true;
}

bool UIHGameplaySubsystem::SimTakesRisk() const
{
	ih::Simulation* Sim = SimSub ? SimSub->GetSimulation() : nullptr;
	if (!Sim || SimSub->GetPhase() != EIHPhase::Living || SimSub->GetPlayerLife().ActionsLeft <= 0) return false;
	return SimRiskCooldownDays() <= 0;
}

// The chance this dare kills, as the sim will roll it.
double UIHGameplaySubsystem::DareChance(double Danger) const
{
#if IHG_DARE_DANGER
	if (ih::Simulation* Sim = SimSub ? SimSub->GetSimulation() : nullptr) return Sim->player().riskDeathChance(Danger);
	return 0.0;
#else
	(void)Danger;
	return SimRiskChance();
#endif
}

// The chance the plain TakeRisk verb kills, as the sim will roll it.
double UIHGameplaySubsystem::SimRiskChance() const
{
	ih::Simulation* Sim = SimSub ? SimSub->GetSimulation() : nullptr;
	if (!Sim) return 0.0;
#if IHG_SIM_RISK_COOLDOWN == 1
	return Sim->player().riskDeathChance(Sim->world().cfg.health.plainRiskDanger);
#else
	return Sim->world().cfg.health.playerRiskDeathChance;
#endif
}

// Days until the sim takes another risk (0 = ready). Before the cooldown landed: once a day.
int32 UIHGameplaySubsystem::SimRiskCooldownDays() const
{
	ih::Simulation* Sim = SimSub ? SimSub->GetSimulation() : nullptr;
	if (!Sim) return 0;
#if IHG_SIM_RISK_COOLDOWN == 1
	return int32(Sim->player().riskCooldownDaysLeft());
#else
	const ih::World& W = Sim->world();
	return W.playerRiskDay == W.today ? 1 : 0;
#endif
}

float UIHGameplaySubsystem::GetRiskChance(float Danger) const
{
	return float(Danger > 0.f ? DareChance(double(Danger)) : SimRiskChance());
}

int32 UIHGameplaySubsystem::GetRiskCooldownSeasons() const
{
	const int32 Days = SimRiskCooldownDays();
	if (Days <= 0) return 0;
	// Seasons of the sim year (91 days), not played days: since GPL-14 a played
	// day is a whole year and seasons pass inside it.
	constexpr int32 SeasonDays = 91;
	return (Days + SeasonDays - 1) / SeasonDays;
}

bool UIHGameplaySubsystem::SetHabit(FName Id, bool bOn)
{
	FIHGameplayState& S = *State;
	const bool bOk = ihg::setHabit(S.Cfg, S.Health, ToS(Id.ToString()), bOn, S.Age);
	if (bOk) SyncSimLevers(); // free and immediate, like the toggle in the panel
	return bOk;
}

void UIHGameplaySubsystem::SyncSimLevers()
{
#if IHG_SIM_KEEP_TO_SELF == 1
	ih::Simulation* Sim = SimSub ? SimSub->GetSimulation() : nullptr;
	if (!State || !Sim || !Sim->player().alive()) return;
	const bool bOn = ihg::habitLeverOn(State->Cfg, State->Health, "keepToYourself");
	if (Sim->player().keepsToSelf() != bOn) Sim->player().keepToYourself(bOn);
#endif
}

// --- views ---------------------------------------------------------------------------------

FIHMoodView UIHGameplaySubsystem::GetMood() const
{
	FIHMoodView V;
	if (!State) return V;
	const FIHGameplayState& S = *State;
	for (int32 i = 0; i < ihg::kNeedCount; ++i)
	{
		V.Needs.Add(float(S.Needs.get(ihg::Need(i))));
		V.Critical.Add(S.Needs.critical(S.Cfg, ihg::Need(i)));
	}
	V.Mood = float(S.Needs.mood(S.Cfg));
	V.Band = EIHMoodBand(uint8(S.Needs.band(S.Cfg)));
	V.Modifier = float(S.Needs.modifier(S.Cfg));
	V.MostUrgent = EIHGplNeed(uint8(S.Needs.mostUrgent(S.Cfg)));
	for (const ihg::ActiveMoodlet& M : S.Needs.moodlets())
	{
		FIHMoodletView L;
		L.Id = ToN(M.id);
		const ihg::MoodletDef* D = S.Cfg.moodlet(M.id);
		L.Label = FText::FromString(ToF(D ? D->label : M.id));
		L.Value = float(M.value);
		L.HoursLeft = float(M.hoursLeft);
		V.Moodlets.Add(L);
	}
	return V;
}

TArray<FIHActivityView> UIHGameplaySubsystem::GetQueue() const
{
	TArray<FIHActivityView> Out;
	if (!State) return Out;
	for (const ihg::QueuedAction& Q : State->Queue.items())
	{
		FIHActivityView V;
		V.Id = ToN(Q.id);
		if (const ihg::ActivityDef* A = State->Cfg.activity(Q.id))
		{
			V.Label = FText::FromString(ToF(A->label));
			V.Place = ToN(A->place);
			V.HoursLeft = float(A->hours);
		}
		V.bFromAutopilot = Q.fromAutopilot;
		Out.Add(V);
	}
	return Out;
}

TArray<FIHActivityView> UIHGameplaySubsystem::GetActivities() const
{
	TArray<FIHActivityView> Out;
	if (!State) return Out;
	for (const ihg::ActivityDef& A : State->Cfg.activities)
	{
		if (A.simAction || !ihg::stageAllows(A, State->Stage)) continue;
		FIHActivityView V;
		V.Id = ToN(A.id);
		V.Label = FText::FromString(ToF(A.label));
		V.Place = ToN(A.place);
		V.Kind = A.sleep ? EIHActivityKind::Asleep : EIHActivityKind::Awake;
		V.HoursLeft = float(A.hours);
		Out.Add(V);
	}
	return Out;
}

FIHObligationView UIHGameplaySubsystem::GetObligation() const
{
	FIHObligationView V;
	if (!State) return V;
	const FIHGameplayState& S = *State;
	V.Kind = EIHObligation(uint8(S.Ob.kind));
	V.StartHour = float(S.Ob.startClock);
	V.EndHour = float(S.Ob.endClock);
	V.bStanceChosen = S.bStanceChosen;
	V.Stance = EIHStance(uint8(S.Stance));
	V.Level = S.Career.level;
	V.JobTitle = ToF(ihg::jobTitle(S.Cfg, S.Workplace, S.Career.level));
	return V;
}

// Libs/Gameplay's checkDare gives short English codes; the player sees these sentences.
static FText DareReasonText(const std::string& Code)
{
	if (Code.empty()) return FText::GetEmpty();
	if (Code == "too young") return NSLOCTEXT("ItsHistoryGameplay", "DareTooYoung", "You're too young for this.");
	if (Code == "enough for one day") return NSLOCTEXT("ItsHistoryGameplay", "DareEnoughToday", "That's enough for one day.");
	if (Code == "not in this build") return NSLOCTEXT("ItsHistoryGameplay", "DareNotInBuild", "Not available yet.");
	return NSLOCTEXT("ItsHistoryGameplay", "DareNotNow", "Not right now.");
}

TArray<FIHDareView> UIHGameplaySubsystem::GetDares() const
{
	TArray<FIHDareView> Out;
	if (!State || !SimSub) return Out;
	const FIHGameplayState& S = *State;
	for (const ihg::DareDef& D : S.Cfg.dares)
	{
		const ihg::DareCheck C = ihg::checkDare(S.Cfg, D, S.Age, DaresToday, DareChance(D.danger), bool(IHG_DARE_DANGER));
		FIHDareView V;
		V.Id = ToN(D.id);
		V.Label = FText::FromString(ToF(ihg::dareLabel(S.Book, D.place, D.label)));
		V.Place = ToN(D.place);
		V.Tier = EIHDareTier(uint8(C.tier));
		const bool bSimRefuses = C.allowed && C.callsSim && !SimTakesRisk();
		V.bAvailable = C.allowed && !bSimRefuses;
		V.CooldownDaysLeft = C.callsSim ? SimRiskCooldownDays() : 0;
		constexpr int32 SeasonDays = 91; // seasons of the sim year (GPL-14: a played day is a year)
		V.CooldownSeasonsLeft = (V.CooldownDaysLeft + SeasonDays - 1) / SeasonDays;
		if (bSimRefuses && V.CooldownSeasonsLeft > 1)
			V.Reason = FText::Format(NSLOCTEXT("ItsHistoryGameplay", "RiskSeasons", "Ready in {0} seasons"), V.CooldownSeasonsLeft);
		else if (bSimRefuses && V.CooldownDaysLeft > 0)
			V.Reason = NSLOCTEXT("ItsHistoryGameplay", "RiskNextSeason", "Ready next season");
		else if (bSimRefuses)
			V.Reason = NSLOCTEXT("ItsHistoryGameplay", "RiskNotNow", "Not now");
		else
			V.Reason = DareReasonText(C.reason);
		V.DeathChance = float(C.deathChance);
		Out.Add(V);
	}
	return Out;
}

TArray<FIHHabitView> UIHGameplaySubsystem::GetHabits() const
{
	TArray<FIHHabitView> Out;
	if (!State) return Out;
	for (const ihg::HabitDef& H : State->Cfg.habits)
	{
		FIHHabitView V;
		V.Id = ToN(H.id);
		V.Label = FText::FromString(ToF(H.label));
		V.bOn = State->Health.has(H.id);
		V.bAllowed = State->Age >= double(H.minAge);
		V.HealthPerSeason = float(H.healthPerSeason);
		Out.Add(V);
	}
	return Out;
}

FText UIHGameplaySubsystem::GetChapterTitle(EIHLifeStage Stage) const
{
	if (!State) return FText::GetEmpty();
	const ihg::Stage St = ihg::Stage(uint8(Stage));
	// A localized pattern around the chapter's own name; a title the data gives
	// only whole (not "Chapter N: Name") is shown as it is.
	const auto Card = [St](const std::string& Name, const std::string& Title) {
		const std::string Own = ihg::chapterName(Name, Title);
		if (Own.empty()) return FText::FromString(ToF(Title));
		FFormatNamedArguments Args;
		Args.Add(TEXT("Number"), FText::AsNumber(ihg::chapterNumber(St)));
		Args.Add(TEXT("Name"), FText::FromString(ToF(Own)));
		return FText::Format(NSLOCTEXT("ItsHistoryGameplay", "ChapterTitle", "Chapter {Number}: {Name}"), Args);
	};
	if (const ihg::ChapterCard* N = State->Book.chapter(St)) return Card(N->name, N->title);
	if (const ihg::ChapterDef* C = State->Cfg.chapter(St)) return Card(C->name, C->title);
	return FText::GetEmpty();
}

FText UIHGameplaySubsystem::GetChapterSubtitle(EIHLifeStage Stage) const
{
	if (State)
		if (const ihg::ChapterCard* N = State->Book.chapter(ihg::Stage(uint8(Stage)))) return FText::FromString(ToF(N->subtitle));
	return FText::GetEmpty();
}
