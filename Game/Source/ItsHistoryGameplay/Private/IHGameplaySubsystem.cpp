// IT'S HISTORY - a game by Apoth/TP. Gameplay studio (GPL-03).
#include "IHGameplaySubsystem.h"

#include "IHSimSubsystem.h"
#include "ItsHistorySim.h"
#include "Engine/GameInstance.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

THIRD_PARTY_INCLUDES_START
#include "ItsHistoryGameplay/Gameplay.h"
#include "ItsHistory/Simulation.h"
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
#ifndef IHG_SIM_RISK_COOLDOWN
#define IHG_SIM_RISK_COOLDOWN 0
#endif
#ifndef IHG_SLICE_PACE_SCALE
#define IHG_SLICE_PACE_SCALE 0
#endif

// Everything from Libs/Gameplay, kept out of the header.
struct FIHGameplayState
{
	ihg::GameplayConfig Cfg = ihg::defaultGameplayConfig();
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
	if (SimSub)
	{
		SimSub->OnPhaseChanged.AddDynamic(this, &UIHGameplaySubsystem::HandlePhaseChanged);
		SimSub->OnSpeedChanged.AddDynamic(this, &UIHGameplaySubsystem::HandleSpeedChanged);
		SimSub->OnFact.AddDynamic(this, &UIHGameplaySubsystem::HandleFact);
	}
}

void UIHGameplaySubsystem::Deinitialize()
{
	if (SimSub)
	{
		SimSub->OnPhaseChanged.RemoveDynamic(this, &UIHGameplaySubsystem::HandlePhaseChanged);
		SimSub->OnSpeedChanged.RemoveDynamic(this, &UIHGameplaySubsystem::HandleSpeedChanged);
		SimSub->OnFact.RemoveDynamic(this, &UIHGameplaySubsystem::HandleFact);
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

// --- the loop --------------------------------------------------------------------

void UIHGameplaySubsystem::ResetForLife(int32 Person)
{
	const ihg::GameplayConfig Cfg = State->Cfg;
	*State = FIHGameplayState();
	State->Cfg = Cfg;
	LifePerson = Person;
	LastSimTime = -1.0;
	LastPlayedDay = -1;
	LastAge = 0.f;
	bPlayerOverride = false;
	bMoment = bMomentPauses = bStancePending = bBeatAsked = bSkipping = false;
	CalmHours = 0.0;
	DaresToday = 0;
	Current = FIHActivityView();
	LastSeason = FIHSeasonSummary();
#if IHG_SLICE_PACE_SCALE
	if (SimSub) SimSub->SetPaceScale(float(State->Cfg.pacing.normalScale));
#endif
}

void UIHGameplaySubsystem::RefreshLife()
{
	const FIHLifeView Life = SimSub->GetPlayerLife();
	FIHGameplayState& S = *State;
	S.Stage = ihg::Stage(uint8(Life.Stage));
	S.Age = Life.AgeYears;
	FIHPersonView P;
	S.bEnrolled = S.bEmployed = false;
	S.Workplace.clear();
	if (SimSub->GetPerson(Life.Person, P))
	{
		S.Seed = uint64(P.Seed);
		if (P.Workplace >= 0)
		{
			// The school is a pupil's "workplace" and a teacher's job.
			const bool bPupilAge = S.Stage == ihg::Stage::Child || S.Stage == ihg::Stage::Adolescent;
			S.bEnrolled = bPupilAge && P.Workplace == SimSub->GetSchool();
			S.bEmployed = !S.bEnrolled;
			FIHBuildingView B;
			if (S.bEmployed && SimSub->GetBuilding(P.Workplace, B)) S.Workplace = ToS(B.Name);
		}
	}
	if (S.bEmployed && S.Career.workplace != S.Workplace)
	{
		S.Career = ihg::CareerState();
		S.Career.workplace = S.Workplace;
		OnMoment.Broadcast(TEXT("first_job"), FText::FromString(ToF(ihg::jobTitle(S.Cfg, S.Workplace, 1))));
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
	const ihg::SeasonClock Clock(S.Cfg.clock);
	const FIHDate D = SimSub->GetDate();
	S.SimDay = D.SimDay;
	const double Now = double(D.SimDay) + double(D.SimDayAlpha);
	const int32 PlayedDay = int32(Clock.playedDayOf(D.SimDay));
	RefreshLife();

	if (LastPlayedDay >= 0 && PlayedDay != LastPlayedDay) CloseSeason(LastPlayedDay);
	if (PlayedDay != LastPlayedDay) RefreshLoopDay(D.SimDay);
	LastPlayedDay = PlayedDay;

	// Age milestones crossed since the last tick.
	if (LastAge > 0.f)
	{
		for (const ihg::MilestoneDef* M : ihg::ageMilestonesCrossed(S.Cfg, LastAge, Life.AgeYears))
		{
			OnMoment.Broadcast(ToN(M->id), FText::FromString(ToF(M->label)));
			BeginMoment(ToN(M->id), M->pause);
		}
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
				if (OnStanceRequested.IsBound())
				{
					BeginMoment(TEXT("stance"), true);
					OnStanceRequested.Broadcast(GetObligation());
					return;
				}
				// Nobody asks: keep last season's stance so the game never waits.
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
			if (!bBeatAsked && ClockHour >= BeatAt)
			{
				bBeatAsked = true;
				if (OnBeatRequested.IsBound())
				{
					BeginMoment(TEXT("beat"), true);
					OnBeatRequested.Broadcast(GetObligation());
					return;
				}
			}
			ihg::DrainScale Drain;
			Drain.scale[size_t(ihg::Need::Energy)] = St->energyDrain;
			Drain.scale[size_t(ihg::Need::Fun)] = St->funDrain;
			ihg::ActivityDef At; // the block itself: company and a little purpose
			At.id = S.Ob.kind == ihg::ObligationKind::School ? "school" : "work";
			At.social = St->social;
			At.purpose = 0.04;
			S.Needs.tick(Cfg, S.Stage, Hours, &At, &Drain);
			S.Act = nullptr;
			S.ActLeft = 0.0;
			const bool bChanged = Current.Kind != EIHActivityKind::Working;
			Current.Id = ToN(At.id);
			Current.Label = FText::FromString(S.Ob.kind == ihg::ObligationKind::School
				? TEXT("At school")
				: FString::Printf(TEXT("At work, %s"), *ToF(ihg::jobTitle(Cfg, S.Workplace, S.Career.level))));
			Current.Place = S.Ob.kind == ihg::ObligationKind::School ? FName(TEXT("school")) : FName(TEXT("work"));
			Current.Kind = EIHActivityKind::Working;
			Current.bFromAutopilot = false;
			Current.HoursLeft = float(HoursForward(ClockHour, float(S.Ob.endClock)));
			CalmHours = 0.0;
			if (bChanged) OnActivityChanged.Broadcast(Current);
			return;
		}
	}

	if (!S.Act || S.ActLeft <= 0.0) StartNextActivity(ClockHour);
	S.Needs.tick(Cfg, S.Stage, Hours, S.Act);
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
		// Until NPC life publishes who is where: evenings have company, dinner time has family.
		Ctx.companyNearby = ClockHour >= 16.f && ClockHour < 22.f;
		Ctx.familyHome = ClockHour >= 17.f && ClockHour < 20.f;
		Ctx.hasYoungChildren = SimSub->GetPlayerLife().Children > 0;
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

void UIHGameplaySubsystem::CloseSeason(int32 PlayedDay)
{
	FIHGameplayState& S = *State;
	const ihg::GameplayConfig& Cfg = S.Cfg;
	FIHSeasonSummary Sum;
	Sum.PlayedDay = PlayedDay;
	Sum.MiserableShare = float(S.Needs.miserableShare());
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

	const double Before = S.Health.score;
	ihg::applyHealthSeason(Cfg, S.Health, S.Needs.miserableShare());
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
	bStancePending = bBeatAsked = false;
	DaresToday = 0;
	LastSeason = Sum;
	OnSeasonEnded.Broadcast(Sum);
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
		OnMoment.Broadcast(TEXT("loop_day"), NSLOCTEXT("ItsHistoryGameplay", "LoopDay", "Something about today feels familiar."));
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
	const ihg::PacingOutput Out = ihg::direct(S.Cfg.pacing, In);

	Pacing.DirectorSpeed = Out.pause ? EIHSpeed::Paused : ToEngineSpeed(uint8(Out.speed));
	Pacing.bPlayerOverride = bPlayerOverride;
	Pacing.bOfferSkip = Out.offerSkip && !bSkipping;
	Pacing.bOfferLiveOut = Out.offerLiveOut;
	Pacing.bSkipping = bSkipping;

	if (bSkipping && (bMoment || Pacing.bLoopDay)) bSkipping = false;
	if (bSkipping) { ApplySpeed(EIHSpeed::Ultra); return; }
	if (!bPlayerOverride || bMoment || Pacing.bLoopDay) ApplySpeed(Pacing.DirectorSpeed);
}

void UIHGameplaySubsystem::SetPlayerSpeed(EIHSpeed NewSpeed)
{
	bPlayerOverride = true;
	bSkipping = false;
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

void UIHGameplaySubsystem::BeginMoment(FName Id, bool bPause)
{
	bMoment = true;
	bMomentPauses = bPause && State && State->Cfg.pacing.pauseOnMoments;
	bPlayerOverride = false;
	bSkipping = false;
	if (State) RunDirector();
}

void UIHGameplaySubsystem::EndMoment()
{
	bMoment = false;
	bMomentPauses = false;
	if (State) RunDirector();
}

void UIHGameplaySubsystem::HandlePhaseChanged(EIHPhase NewPhase, EIHPhase OldPhase)
{
	if (NewPhase != EIHPhase::Living)
	{
		bSkipping = false;
		bMoment = bMomentPauses = false;
	}
	if (NewPhase == EIHPhase::Dying)
	{
		const FIHMoodView M = GetMood();
		(void)M;
		OnMoment.Broadcast(TEXT("deathbed"), NSLOCTEXT("ItsHistoryGameplay", "Deathbed", "The last day"));
	}
}

void UIHGameplaySubsystem::HandleSpeedChanged(EIHSpeed NewSpeed)
{
	if (bSettingSpeed) return;
	// Someone else changed the speed (the player's keys or a UI button).
	bPlayerOverride = true;
	bSkipping = false;
}

void UIHGameplaySubsystem::HandleFact(const FIHFactView& Fact)
{
	if (!State || !Fact.bInvolvesPlayer) return;
	const std::string Event = "Fact." + ToS(Fact.KindName.ToString());
	if (const ihg::MilestoneDef* M = ihg::milestoneForEvent(State->Cfg, Event))
	{
		OnMoment.Broadcast(ToN(M->id), FText::FromString(ToF(M->label)));
		BeginMoment(ToN(M->id), M->pause);
	}
	if (Fact.KindName == FName(TEXT("Omen"))) State->Needs.addMoodlet(State->Cfg, "omen_met");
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
	const double Deadly = SimRiskChance();
	const ihg::DareCheck Check = ihg::checkDare(S.Cfg, *Dare, S.Age, DaresToday, Deadly, false);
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
		OnMoment.Broadcast(TEXT("dare"), FText::FromString(ToF(Dare->label)));
		return true;
	}
	// Deadly: the sim's own TakeRisk verb rolls, and the subsystem plays any death.
	FIHVerbOption Verb;
	Verb.Verb = EIHVerb::TakeRisk;
	Verb.Label = FText::FromString(ToF(Dare->label));
	Verb.Target = LifePerson;
	Verb.Fact = 0;
	const FIHVerbResult Result = SimSub->DoVerb(Verb);
	if (Result.bSuccess)
	{
		S.Needs.addMoodlet(S.Cfg, "thrilled");
		S.Needs.addMoodlet(S.Cfg, "proud");
	}
	OnMoment.Broadcast(TEXT("dare"), FText::FromString(ToF(Dare->label)));
	return true;
}

bool UIHGameplaySubsystem::SimTakesRisk() const
{
	ih::Simulation* Sim = SimSub ? SimSub->GetSimulation() : nullptr;
	if (!Sim || SimSub->GetPhase() != EIHPhase::Living || SimSub->GetPlayerLife().ActionsLeft <= 0) return false;
	return SimRiskCooldownDays() <= 0;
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

bool UIHGameplaySubsystem::SetHabit(FName Id, bool bOn)
{
	FIHGameplayState& S = *State;
	return ihg::setHabit(S.Cfg, S.Health, ToS(Id.ToString()), bOn, S.Age);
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

TArray<FIHDareView> UIHGameplaySubsystem::GetDares() const
{
	TArray<FIHDareView> Out;
	if (!State || !SimSub) return Out;
	const FIHGameplayState& S = *State;
	const double Deadly = SimRiskChance();
	for (const ihg::DareDef& D : S.Cfg.dares)
	{
		const ihg::DareCheck C = ihg::checkDare(S.Cfg, D, S.Age, DaresToday, Deadly, false);
		FIHDareView V;
		V.Id = ToN(D.id);
		V.Label = FText::FromString(ToF(D.label));
		V.Place = ToN(D.place);
		V.Tier = EIHDareTier(uint8(C.tier));
		const bool bSimRefuses = C.allowed && C.callsSim && !SimTakesRisk();
		V.bAvailable = C.allowed && !bSimRefuses;
		V.CooldownDaysLeft = C.callsSim ? SimRiskCooldownDays() : 0;
		const int32 VisualDay = FMath::Max(1, int32(S.Cfg.clock.simDaysPerPlayedDay));
		V.CooldownSeasonsLeft = (V.CooldownDaysLeft + VisualDay - 1) / VisualDay;
		if (bSimRefuses && V.CooldownSeasonsLeft > 1)
			V.Reason = FText::Format(NSLOCTEXT("ItsHistoryGameplay", "RiskSeasons", "Ready in {0} seasons"), V.CooldownSeasonsLeft);
		else if (bSimRefuses && V.CooldownDaysLeft > 0)
			V.Reason = NSLOCTEXT("ItsHistoryGameplay", "RiskNextSeason", "Ready next season");
		else if (bSimRefuses)
			V.Reason = NSLOCTEXT("ItsHistoryGameplay", "RiskNotNow", "Not now");
		else
			V.Reason = FText::FromString(ToF(C.reason));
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
	if (State)
		if (const ihg::ChapterDef* C = State->Cfg.chapter(ihg::Stage(uint8(Stage)))) return FText::FromString(ToF(C->title));
	return FText::GetEmpty();
}
