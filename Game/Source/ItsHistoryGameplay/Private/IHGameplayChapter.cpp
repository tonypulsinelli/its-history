// One life chapter on Wren Street for Slice's smoke run (Gameplay studio, GPL-06).
// IT'S HISTORY - a game by Apoth/TP.
//
//   ih.gpl.chapter          play the chapter: a school season, a work season, then a dare
//   ih.gpl.chapter stop     stop it early
//
// The chapter drives the live game through the same calls the UI makes, so the smoke
// run proves the real paths:
//   1. school  ih.age 8 (Slice's AdvanceToAge), then Ultra until a season closes with
//              Obligation School and a grade
//   2. work    AdvanceToAge 22, then Ultra until a season closes with Obligation Work
//              (Autopilot looks for work, GPL-12; the sim's yearly job market hires too)
//   3. dare    the first available Thrill dare (no death roll), else any available one,
//              through TryDare
// Cards that come up on the way (stance picker, beat card, milestone) are answered as a
// player would: Head down, the first choice, Continue. Each step logs one line:
//
//   IH_GPL_CHAPTER start age=... preset=...
//   IH_GPL_CHAPTER school pass grade=B season=... cards=N
//   IH_GPL_CHAPTER work pass job="..." season=... cards=N
//   IH_GPL_CHAPTER dare pass id=creek_jump tier=Thrill
//   IH_GPL_CHAPTER done pass=1 seconds=...
//
// A step that times out logs "IH_GPL_CHAPTER <step> FAIL reason=..." and the chapter
// ends with "done pass=0". Check it with SourceArt/Gameplay/Smoke/check_chapter.py.
// Needs a Development build (console commands); the player must be Living.
#include "IHGameplaySubsystem.h"
#include "IHSimSubsystem.h"
#include "ItsHistorySim.h"

#include "Containers/Ticker.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

namespace
{
	enum class EStep : uint8 { Idle, School, Work, Dare, Done };

	struct FChapter
	{
		TWeakObjectPtr<UGameInstance> GI;
		FTSTicker::FDelegateHandle Handle;
		EStep Step = EStep::Idle;
		bool bAged = false;
		bool bPass = true;
		int32 SeasonsSeen = 0;
		int32 LastSeasonDay = -1;
		int32 Cards = 0;
		FName LastBeat;         // the beat card already answered (its view stays valid all season)
		double StepStart = 0.0;
		double Start = 0.0;
	};

	FChapter GChapter;

	// Real-time limits per step: generous, so a slow PC at Ultra still makes it.
	constexpr double kStepSeconds = 240.0;
	constexpr int32 kMaxSeasonsPerStep = 12;

	const TCHAR* StepName(EStep S)
	{
		switch (S)
		{
		case EStep::School: return TEXT("school");
		case EStep::Work: return TEXT("work");
		case EStep::Dare: return TEXT("dare");
		default: return TEXT("chapter");
		}
	}

	UIHGameplaySubsystem* Gameplay() { return GChapter.GI.IsValid() ? GChapter.GI->GetSubsystem<UIHGameplaySubsystem>() : nullptr; }
	UIHSimSubsystem* Sim() { return GChapter.GI.IsValid() ? GChapter.GI->GetSubsystem<UIHSimSubsystem>() : nullptr; }

	void Finish()
	{
		UIHSimSubsystem* S = Sim();
		if (UIHGameplaySubsystem* G = Gameplay())
		{
			G->SetAutopilotForced(false);
			// Not over a death card or a time skip: only a living life gets the director back.
			if (S && S->GetPhase() == EIHPhase::Living) G->ReturnToDirector();
		}
		UE_LOG(LogItsHistory, Display, TEXT("IH_GPL_CHAPTER done pass=%d seconds=%.0f"), GChapter.bPass ? 1 : 0,
			FPlatformTime::Seconds() - GChapter.Start);
		GChapter.Step = EStep::Done;
		if (GChapter.Handle.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(GChapter.Handle);
			GChapter.Handle.Reset();
		}
	}

	void Fail(const TCHAR* Reason)
	{
		UE_LOG(LogItsHistory, Warning, TEXT("IH_GPL_CHAPTER %s FAIL reason=%s"), StepName(GChapter.Step), Reason);
		GChapter.bPass = false;
		Finish();
	}

	void Enter(EStep Next)
	{
		GChapter.Step = Next;
		GChapter.bAged = false;
		GChapter.SeasonsSeen = 0;
		GChapter.Cards = 0;
		GChapter.StepStart = FPlatformTime::Seconds();
		if (UIHGameplaySubsystem* G = Gameplay())
		{
			GChapter.LastSeasonDay = G->GetLastSeason().PlayedDay;
			// Hold the clock until the step has aged the character, so no part of the
			// last step's season leaks into this one.
			if (Next == EStep::School || Next == EStep::Work) G->SetPlayerSpeed(EIHSpeed::Paused);
		}
	}

	// Answer whatever card holds the clock, the way a player would.
	void AnswerCards(UIHGameplaySubsystem& G)
	{
		if (!G.IsMomentOpen()) return;
		++GChapter.Cards;
		const FIHObligationView Ob = G.GetObligation();
		if (Ob.Kind != EIHObligation::None && !Ob.bStanceChosen)
			G.ChooseStance(EIHStance::HeadDown);
		else if (G.GetBeat().bValid && G.GetBeat().Id != GChapter.LastBeat)
		{
			GChapter.LastBeat = G.GetBeat().Id;
			G.AnswerBeatChoice(0);
		}
		else
			G.EndMoment();
	}

	// One season step: age up once, run at Ultra, pass on a closed season with the obligation.
	void SeasonStep(UIHGameplaySubsystem& G, UIHSimSubsystem& S, float Age, EIHObligation Want, EStep Next)
	{
		if (!GChapter.bAged)
		{
			GChapter.bAged = true;
			if (S.GetPlayerLife().AgeYears < Age) S.AdvanceToAge(Age);
			GChapter.LastSeasonDay = G.GetLastSeason().PlayedDay;
			return;
		}
		AnswerCards(G);
		if (S.GetSpeed() != EIHSpeed::Ultra) G.SetPlayerSpeed(EIHSpeed::Ultra);
		const FIHSeasonSummary& Sum = G.GetLastSeason();
		if (Sum.PlayedDay == GChapter.LastSeasonDay) return;
		GChapter.LastSeasonDay = Sum.PlayedDay;
		++GChapter.SeasonsSeen;
		// The first season to close after the age jump began before it: skip it.
		if (GChapter.SeasonsSeen == 1) return;
		if (Sum.Obligation == Want)
		{
			if (Want == EIHObligation::School)
			{
				UE_LOG(LogItsHistory, Display, TEXT("IH_GPL_CHAPTER school pass grade=%s season=%d cards=%d"),
					*Sum.Grade, Sum.PlayedDay, GChapter.Cards);
			}
			else
			{
				UE_LOG(LogItsHistory, Display, TEXT("IH_GPL_CHAPTER work pass job=\"%s\" season=%d cards=%d"),
					*Sum.JobTitle, Sum.PlayedDay, GChapter.Cards);
			}
			Enter(Next);
			return;
		}
		if (GChapter.SeasonsSeen >= kMaxSeasonsPerStep)
			Fail(Want == EIHObligation::School ? TEXT("no_school_season") : TEXT("no_work_season"));
	}

	void DareStep(UIHGameplaySubsystem& G)
	{
		AnswerCards(G);
		const TArray<FIHDareView> Dares = G.GetDares();
		const FIHDareView* Pick = nullptr;
		for (const FIHDareView& D : Dares)
			if (D.bAvailable && D.Tier == EIHDareTier::Thrill) { Pick = &D; break; }
		if (!Pick)
			for (const FIHDareView& D : Dares)
				if (D.bAvailable) { Pick = &D; break; }
		if (!Pick) return; // none yet (e.g. enough for today): wait for the next day
		const FName Id = Pick->Id;
		const EIHDareTier Tier = Pick->Tier;
		if (!G.TryDare(Id)) { Fail(TEXT("try_dare_refused")); return; }
		UE_LOG(LogItsHistory, Display, TEXT("IH_GPL_CHAPTER dare pass id=%s tier=%s"), *Id.ToString(),
			Tier == EIHDareTier::Thrill ? TEXT("Thrill") : Tier == EIHDareTier::Reckless ? TEXT("Reckless") : TEXT("Deadly"));
		Finish();
	}

	bool Tick(float)
	{
		UIHGameplaySubsystem* G = Gameplay();
		UIHSimSubsystem* S = Sim();
		if (!G || !S) { Fail(TEXT("no_game")); return false; }
		if (GChapter.Step == EStep::Done) return false;
		if (S->GetPhase() != EIHPhase::Living) { Fail(TEXT("life_ended")); return false; }
		if (FPlatformTime::Seconds() - GChapter.StepStart > kStepSeconds) { Fail(TEXT("timeout")); return false; }
		switch (GChapter.Step)
		{
		case EStep::School: SeasonStep(*G, *S, 8.f, EIHObligation::School, EStep::Work); break;
		case EStep::Work: SeasonStep(*G, *S, 22.f, EIHObligation::Work, EStep::Dare); break;
		case EStep::Dare: DareStep(*G); break;
		default: break;
		}
		return GChapter.Step != EStep::Done;
	}

	void GplChapter(const TArray<FString>& Args, UWorld* World)
	{
		const bool bStop = Args.Num() > 0 && Args[0].Equals(TEXT("stop"), ESearchCase::IgnoreCase);
		if (GChapter.Handle.IsValid())
		{
			if (bStop) { GChapter.bPass = false; UE_LOG(LogItsHistory, Display, TEXT("IH_GPL_CHAPTER stopped")); Finish(); }
			else { UE_LOG(LogItsHistory, Warning, TEXT("ih.gpl.chapter: already running (ih.gpl.chapter stop).")); }
			return;
		}
		if (bStop) return;
		GChapter = FChapter();
		GChapter.GI = World ? World->GetGameInstance() : nullptr;
		UIHGameplaySubsystem* G = Gameplay();
		UIHSimSubsystem* S = Sim();
		if (!G || !S || S->GetPhase() != EIHPhase::Living)
		{
			UE_LOG(LogItsHistory, Warning, TEXT("IH_GPL_CHAPTER chapter FAIL reason=not_living"));
			UE_LOG(LogItsHistory, Display, TEXT("IH_GPL_CHAPTER done pass=0 seconds=0"));
			return;
		}
		GChapter.Start = FPlatformTime::Seconds();
		G->SetAutopilotForced(true);
		UE_LOG(LogItsHistory, Display, TEXT("IH_GPL_CHAPTER start age=%.1f preset=%.2fh"), S->GetPlayerLife().AgeYears,
			G->GetPacing().PresetHoursPerLife);
		Enter(EStep::School);
		GChapter.Handle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick), 0.1f);
	}

	FAutoConsoleCommandWithWorldAndArgs CmdGplChapter(TEXT("ih.gpl.chapter"),
		TEXT("ih.gpl.chapter [stop]: play one life chapter (a school season, a work season, a dare) and log IH_GPL_CHAPTER lines"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&GplChapter));
}
