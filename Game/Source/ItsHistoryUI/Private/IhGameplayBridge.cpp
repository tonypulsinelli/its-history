#include "IhGameplayBridge.h"

#include "Containers/Ticker.h"

#include "IHGameplaySubsystem.h"
#include "IHSimSubsystem.h"
#include "IhGameplayCardScreen.h"
#include "IhUIConverters.h"
#include "IhUISubsystem.h"
#include "Lib/IhUILibInclude.h"

IH_UI_LIB_BEGIN
#include "ItsHistoryUI/DayPlan.h"
#include "ItsHistoryUI/GameplayCards.h"
IH_UI_LIB_END

#define LOCTEXT_NAMESPACE "IhGameplayBridge"

namespace IhGameplayBridgeImpl
{
	FIhGameplayCardVM ToVM(const ih::ui::GameplayCardVM& C)
	{
		FIhGameplayCardVM V;
		V.Kind = static_cast<EIhUIGameplayCard>(static_cast<uint8>(C.kind));
		V.Kicker = IhUI::ToText(C.kicker);
		V.Title = IhUI::ToText(C.title);
		V.Body = IhUI::ToText(C.body);
		for (const std::string& L : C.lines)
		{
			V.Lines.Add(IhUI::ToText(L));
		}
		for (const ih::ui::GameplayChoiceVM& Ch : C.choices)
		{
			FIhGameplayChoiceVM& Out = V.Choices.AddDefaulted_GetRef();
			Out.Label = IhUI::ToText(Ch.label);
			Out.Hint = IhUI::ToText(Ch.hint);
			Out.bEnabled = Ch.enabled;
			Out.Reason = IhUI::ToText(Ch.reason);
			Out.bRecommended = Ch.recommended;
		}
		V.ContinueLabel = IhUI::ToText(C.continueLabel);
		V.bDismissable = C.dismissable;
		V.bWarning = C.warning;
		return V;
	}

	ih::ui::GplObligation Ob(EIHObligation K)
	{
		return static_cast<ih::ui::GplObligation>(static_cast<uint8>(K));
	}

	// Plain text for Libs/UI. Every string the card shows passes its safeText.
	std::string S(const FText& T) { return IhUI::ToUtf8(T.ToString()); }
	std::string S(const FString& T) { return IhUI::ToUtf8(T); }

	ih::ui::GameplayCardVM StanceCard(const FIHObligationView& O)
	{
		const EIHObligation Kind = O.Kind == EIHObligation::None ? EIHObligation::School : O.Kind;
		return ih::ui::buildStanceCard(Ob(Kind), S(O.JobTitle), O.Level, O.bStanceChosen,
			static_cast<ih::ui::GplStance>(static_cast<uint8>(O.Stance)));
	}
}

void UIhGameplayBridge::Start(UIhUISubsystem* InOwner, UIHGameplaySubsystem* InGameplay)
{
	Stop();
	bFirstSeasonOfLife = true;
	Owner = InOwner;
	Gameplay = InGameplay;
	if (!Gameplay)
	{
		return;
	}
	Gameplay->OnStanceRequested.AddUniqueDynamic(this, &UIhGameplayBridge::HandleStanceRequested);
	Gameplay->OnBeatRequested.AddUniqueDynamic(this, &UIhGameplayBridge::HandleBeatRequested);
	Gameplay->OnSeasonEnded.AddUniqueDynamic(this, &UIhGameplayBridge::HandleSeasonEnded);
	Gameplay->OnActivityChanged.AddUniqueDynamic(this, &UIhGameplayBridge::HandleActivityChanged);
	Gameplay->OnMoment.AddUniqueDynamic(this, &UIhGameplayBridge::HandleMoment);
	Gameplay->OnSignsChanged.AddUniqueDynamic(this, &UIhGameplayBridge::HandleSignsChanged);
	LiveOutLabel = IhUI::ToText(ih::ui::liveOutLabel());
}

void UIhGameplayBridge::Stop()
{
	if (Gameplay)
	{
		Gameplay->OnStanceRequested.RemoveDynamic(this, &UIhGameplayBridge::HandleStanceRequested);
		Gameplay->OnBeatRequested.RemoveDynamic(this, &UIhGameplayBridge::HandleBeatRequested);
		Gameplay->OnSeasonEnded.RemoveDynamic(this, &UIhGameplayBridge::HandleSeasonEnded);
		Gameplay->OnActivityChanged.RemoveDynamic(this, &UIhGameplayBridge::HandleActivityChanged);
		Gameplay->OnMoment.RemoveDynamic(this, &UIhGameplayBridge::HandleMoment);
		Gameplay->OnSignsChanged.RemoveDynamic(this, &UIhGameplayBridge::HandleSignsChanged);
	}
	Queue.Reset();
	bShowing = false;
	bOurMoment = false;
	Gameplay = nullptr;
}

void UIhGameplayBridge::ClearQueue()
{
	Queue.Reset();
	bOurMoment = false;
	// Called when a life ends and when a new game starts: the next season closed is a new life's first.
	bFirstSeasonOfLife = true;
	if (bShowing)
	{
		bShowing = false;
		if (Owner)
		{
			Owner->CloseScreen(EIhScreen::GameplayCard);
		}
	}
}

// --- HUD --------------------------------------------------------------------------------------

bool UIhGameplayBridge::Poll(float OutNeeds[6], bool& bOutNeedsChanged)
{
	bOutNeedsChanged = false;
	if (!Gameplay)
	{
		return false;
	}
	bool bChanged = false;
	const FIHMoodView Mood = Gameplay->GetMood();
	if (Mood.Needs.Num() >= 6)
	{
		for (int32 i = 0; i < 6; ++i)
		{
			const float V = FMath::Clamp(Mood.Needs[i], 0.f, 1.f);
			OutNeeds[i] = V;
			// The bars are 120 px: a change under half a percent doesn't show.
			if (FMath::Abs(V - LastNeeds[i]) >= 0.005f)
			{
				bOutNeedsChanged = true;
			}
		}
		if (bOutNeedsChanged)
		{
			FMemory::Memcpy(LastNeeds, OutNeeds, sizeof(LastNeeds));
		}
		if (!bHaveMood || Mood.Band != LastBand)
		{
			bHaveMood = true;
			LastBand = Mood.Band;
			MoodLabel = IhUI::ToText(ih::ui::moodBandLabel(static_cast<ih::ui::GplMoodBand>(static_cast<uint8>(Mood.Band))));
			bChanged = true;
		}
	}

	const FIHActivityView Act = Gameplay->GetActivity();
	const FText Line = Act.Label.IsEmpty() ? FText::GetEmpty()
		: IhUI::ToText(ih::ui::activityLine(IhGameplayBridgeImpl::S(Act.Label), Act.HoursLeft, Act.bFromAutopilot));
	if (!Line.EqualTo(ActivityLine))
	{
		ActivityLine = Line;
		bChanged = true;
	}
	const bool bAuto = Gameplay->IsAutopilot();
	if (bAuto != bAutopilotNow)
	{
		bAutopilotNow = bAuto;
		bChanged = true;
	}

	const FIHPacingView Pace = Gameplay->GetPacing();
	const FText Skip = IhUI::ToText(ih::ui::skipAheadLabel(IhGameplayBridgeImpl::S(Pace.SkipTo)));
	if (Pace.bOfferSkip != bOfferSkip || !Skip.EqualTo(SkipLabel) || Pace.bOfferLiveOut != bOfferLiveOut)
	{
		bOfferSkip = Pace.bOfferSkip;
		SkipLabel = Skip;
		bOfferLiveOut = Pace.bOfferLiveOut;
		bChanged = true;
	}
	return bChanged;
}

void UIhGameplayBridge::FillHud(FIhHudVM& Hud) const
{
	Hud.bHasGameplay = Gameplay != nullptr;
	if (!Gameplay)
	{
		return;
	}
	Hud.MoodLabel = MoodLabel;
	Hud.ActivityLine = ActivityLine;
	Hud.bAutopilot = bAutopilotNow;
	Hud.bOfferSkip = bOfferSkip;
	Hud.SkipLabel = SkipLabel;
	Hud.bOfferLiveOut = bOfferLiveOut;
	Hud.LiveOutLabel = LiveOutLabel;
}

// --- Your day (UI-09) -------------------------------------------------------------------------

namespace IhGameplayBridgeImpl
{
	ih::ui::DayActivityInput DayInput(const FIHActivityView& A)
	{
		ih::ui::DayActivityInput In;
		In.id = S(A.Id.ToString());
		In.label = S(A.Label);
		In.hours = A.HoursLeft;
		In.place = A.Place.IsNone() ? std::string() : S(A.Place.ToString());
		In.fromAutopilot = A.bFromAutopilot;
		return In;
	}

	FIhDayRowVM DayRow(const ih::ui::DayRowVM& R)
	{
		FIhDayRowVM V;
		V.Id = FName(*IhUI::ToFString(R.id));
		V.Label = IhUI::ToText(R.label);
		V.Hint = IhUI::ToText(R.hint);
		V.Tag = IhUI::ToText(R.tag);
		V.bEnabled = R.enabled;
		V.Reason = IhUI::ToText(R.reason);
		V.bOn = R.on;
		V.bGood = R.good;
		return V;
	}
}

FIhDayPlanVM UIhGameplayBridge::BuildDayPlan() const
{
	using namespace IhGameplayBridgeImpl;
	std::vector<ih::ui::DayActivityInput> QueueIn, ActsIn;
	std::vector<ih::ui::DayHabitInput> HabitsIn;
	std::vector<ih::ui::DayDareInput> DaresIn;
	if (Gameplay)
	{
		for (const FIHActivityView& A : Gameplay->GetQueue())
		{
			QueueIn.push_back(DayInput(A));
		}
		for (const FIHActivityView& A : Gameplay->GetActivities())
		{
			ActsIn.push_back(DayInput(A));
		}
		for (const FIHHabitView& H : Gameplay->GetHabits())
		{
			ih::ui::DayHabitInput In;
			In.id = S(H.Id.ToString());
			In.label = S(H.Label);
			In.on = H.bOn;
			In.allowed = H.bAllowed;
			In.healthPerSeason = H.HealthPerSeason;
			HabitsIn.push_back(In);
		}
		for (const FIHDareView& D : Gameplay->GetDares())
		{
			ih::ui::DayDareInput In;
			In.id = S(D.Id.ToString());
			In.label = S(D.Label);
			In.tier = static_cast<ih::ui::GplDareTier>(static_cast<uint8>(D.Tier));
			In.place = D.Place.IsNone() ? std::string() : S(D.Place.ToString());
			In.available = D.bAvailable;
			In.reason = S(D.Reason);
			In.cooldownSeasonsLeft = D.CooldownSeasonsLeft;
			DaresIn.push_back(In);
		}
	}
	const ih::ui::DayPlanVM P = ih::ui::buildDayPlan(QueueIn, ActsIn, Gameplay && Gameplay->IsAutopilot(), HabitsIn, DaresIn);
	FIhDayPlanVM V;
	V.bAvailable = Gameplay != nullptr;
	V.Title = IhUI::ToText(P.title);
	V.QueueHeading = IhUI::ToText(P.queueHeading);
	V.QueueEmpty = IhUI::ToText(P.queueEmpty);
	V.AddHeading = IhUI::ToText(P.addHeading);
	V.AutopilotLabel = IhUI::ToText(P.autopilotLabel);
	V.AutopilotHint = IhUI::ToText(P.autopilotHint);
	V.bAutopilot = P.autopilot;
	V.HabitsHeading = IhUI::ToText(P.habitsHeading);
	V.HabitsHint = IhUI::ToText(P.habitsHint);
	for (const ih::ui::DayRowVM& R : P.queue) { V.Queue.Add(DayRow(R)); }
	for (const ih::ui::DayRowVM& R : P.activities) { V.Activities.Add(DayRow(R)); }
	for (const ih::ui::DayRowVM& R : P.habits) { V.Habits.Add(DayRow(R)); }
	V.DaresHeading = IhUI::ToText(P.daresHeading);
	V.DaresHint = IhUI::ToText(P.daresHint);
	for (const ih::ui::DayRowVM& R : P.dares) { V.Dares.Add(DayRow(R)); }
	return V;
}

bool UIhGameplayBridge::PlanActivity(FName Id)
{
	return Gameplay && Gameplay->QueueActivity(Id);
}

bool UIhGameplayBridge::CancelPlanned(int32 Index)
{
	return Gameplay && Gameplay->CancelQueued(Index);
}

void UIhGameplayBridge::SetAutopilot(bool bOn)
{
	if (Gameplay)
	{
		Gameplay->SetAutopilot(bOn);
	}
}

bool UIhGameplayBridge::SetHabit(FName Id, bool bOn)
{
	return Gameplay && Gameplay->SetHabit(Id, bOn);
}

bool UIhGameplayBridge::SkipAhead()
{
	return Gameplay && bOfferSkip && Gameplay->SkipAhead();
}

void UIhGameplayBridge::LiveOutTheYears()
{
	if (Gameplay && bOfferLiveOut)
	{
		Gameplay->LiveOutTheYears();
	}
}

// --- cards the gameplay layer asks for -------------------------------------------------------

void UIhGameplayBridge::HandleStanceRequested(const FIHObligationView& Obligation)
{
	FPending P;
	P.Card = IhGameplayBridgeImpl::ToVM(IhGameplayBridgeImpl::StanceCard(Obligation));
	P.Action = EAction::Stance;
	P.bGameplayMoment = true;
	// Gameplay waits on this: it goes before any card still queued.
	Enqueue(MoveTemp(P), true);
}

void UIhGameplayBridge::HandleBeatRequested(const FIHObligationView& /*Obligation*/, const FIHBeatView& Beat)
{
	std::vector<std::string> Labels;
	for (const FIHBeatChoiceView& C : Beat.Choices)
	{
		Labels.push_back(IhGameplayBridgeImpl::S(C.Label));
	}
#if IH_UI_GPL_BEAT_KICKER
	const std::string Kicker = IhGameplayBridgeImpl::S(Beat.Kicker); // "In retirement", "At home"
#else
	const std::string Kicker;
#endif
	FPending P;
	P.Card = IhGameplayBridgeImpl::ToVM(ih::ui::buildBeatCard(IhGameplayBridgeImpl::S(Beat.Deck), IhGameplayBridgeImpl::S(Beat.Text), Labels, Kicker));
	P.Action = EAction::Beat;
	P.bGameplayMoment = true;
	Enqueue(MoveTemp(P), true);
}

void UIhGameplayBridge::HandleSeasonEnded(const FIHSeasonSummary& Summary)
{
	// QA-28: no "Another season behind you" card at birth, when nothing is behind you yet.
	// Gameplay's bPartial (the season a life was born or a save loaded in) when it has
	// one; before that, the first season closed in a life.
#if IH_UI_GPL_SEASON_PARTIAL
	const bool bSkipDawn = Summary.bPartial;
#else
	const bool bSkipDawn = bFirstSeasonOfLife;
#endif
	bFirstSeasonOfLife = false;
	if (bSkipDawn)
	{
		return;
	}
	ih::ui::SeasonInput In;
	In.playedDay = Summary.PlayedDay;
	In.obligation = IhGameplayBridgeImpl::Ob(Summary.Obligation);
	In.performance = Summary.Performance;
	In.grade = IhGameplayBridgeImpl::S(Summary.Grade);
	In.careerOutcome = Summary.CareerOutcome.IsNone() ? std::string("none") : IhGameplayBridgeImpl::S(Summary.CareerOutcome.ToString());
	In.jobTitle = IhGameplayBridgeImpl::S(Summary.JobTitle);
	In.healthDelta = Summary.HealthDelta;
	In.miserableShare = Summary.MiserableShare;
	const ih::ui::GameplayCardVM Dawn = ih::ui::buildDawnCard(In);
	// Brief cards (a short preset such as Demo, GPL-04): no dawn card. A season
	// a few seconds long only gets a toast when the career moved (UI-22).
	if (Summary.bBrief)
	{
		const bool bCareerNews = In.careerOutcome == "promoted" || In.careerOutcome == "demoted" || In.careerOutcome == "let_go";
		if (bCareerNews && !Dawn.lines.empty() && Owner)
		{
			Owner->ShowBriefNews(IhUI::ToFString(Dawn.lines[0]));
		}
		return;
	}
	FPending P;
	P.Card = IhGameplayBridgeImpl::ToVM(Dawn);
	P.Action = EAction::None;
	P.Id = TEXT("dawn");
	Enqueue(MoveTemp(P));
}

void UIhGameplayBridge::HandleActivityChanged(const FIHActivityView& /*Activity*/)
{
	if (Owner)
	{
		Owner->RefreshGameplayHud();
	}
}

void UIhGameplayBridge::HandleMoment(FName Id, FText Label)
{
	// The deathbed belongs to the death screen.
	if (Id == TEXT("deathbed"))
	{
		return;
	}
	FPending P;
	P.Card = IhGameplayBridgeImpl::ToVM(ih::ui::buildMomentCard(IhGameplayBridgeImpl::S(Id.ToString()), IhGameplayBridgeImpl::S(Label)));
	P.Action = EAction::Moment;
	P.Id = Id;
	LastMomentId = Id;
	LastMomentLine = P.Card.Body; // safeText'd by buildMomentCard

	// Milestones: Gameplay calls BeginMoment right after this broadcast.
	// The dare line and the loop day have no moment of their own (TryDare and the
	// loop-day check broadcast without BeginMoment); the bridge holds one.
	P.bGameplayMoment = Id != TEXT("loop_day") && Id != TEXT("dare");
	Enqueue(MoveTemp(P));
}

// --- cards the UI adds -----------------------------------------------------------------------

void UIhGameplayBridge::ShowChapter(EIHLifeStage Stage)
{
	if (!Gameplay)
	{
		return;
	}
	const FText Title = Gameplay->GetChapterTitle(Stage);
	if (Title.IsEmpty())
	{
		return;
	}
	FPending P;
	P.Card = IhGameplayBridgeImpl::ToVM(ih::ui::buildChapterCard(IhGameplayBridgeImpl::S(Title),
		IhGameplayBridgeImpl::S(Gameplay->GetChapterSubtitle(Stage))));
	P.Id = TEXT("chapter");
	Enqueue(MoveTemp(P));
}

bool UIhGameplayBridge::OpenDareConfirm(FName DareId)
{
	if (!Gameplay)
	{
		return false;
	}
	for (const FIHDareView& D : Gameplay->GetDares())
	{
		if (D.Id != DareId)
		{
			continue;
		}
		ih::ui::DareInput In;
		In.label = IhGameplayBridgeImpl::S(D.Label);
		In.tier = static_cast<ih::ui::GplDareTier>(static_cast<uint8>(D.Tier));
		In.available = D.bAvailable;
		In.reason = IhGameplayBridgeImpl::S(D.Reason);
		In.deathChance = D.DeathChance;
		In.cooldownSeasonsLeft = D.CooldownSeasonsLeft;
		FPending P;
		P.Card = IhGameplayBridgeImpl::ToVM(ih::ui::buildDareCard(In));
		P.Action = EAction::Dare;
		P.Id = DareId;
		Enqueue(MoveTemp(P));
		return true;
	}
	return false;
}

void UIhGameplayBridge::OpenRiskConfirm(const FIHVerbOption& Verb)
{
	// One risk card at a time (the wheel stays up behind it, and Enter could pick the wedge again).
	if (bShowing && Current.Action == EAction::RiskVerb)
	{
		return;
	}
	for (const FPending& Q : Queue)
	{
		if (Q.Action == EAction::RiskVerb)
		{
			return;
		}
	}
	ih::ui::DareInput In;
	In.label = IhGameplayBridgeImpl::S(Verb.Label);
	// Any TakeRisk can kill: the sim rolls it. The card always says so.
	In.tier = ih::ui::GplDareTier::Deadly;
	In.available = Verb.bAvailable;
	In.reason = IhGameplayBridgeImpl::S(Verb.Reason);
#if IH_UI_GPL_RISK_CHANCE
	In.deathChance = Gameplay ? double(Gameplay->GetRiskChance(Verb.Danger)) : 0.0;
#endif
#if IH_UI_GPL_RISK_COOLDOWN
	In.cooldownSeasonsLeft = Gameplay ? int(Gameplay->GetRiskCooldownSeasons()) : 0;
#endif
	FPending P;
	P.Card = IhGameplayBridgeImpl::ToVM(ih::ui::buildDareCard(In));
	P.Action = EAction::RiskVerb;
	P.Id = TEXT("risk");
	P.Verb = Verb;
	Enqueue(MoveTemp(P));
}

void UIhGameplayBridge::StagePreview()
{
	FIHObligationView O;
	if (Gameplay)
	{
		O = Gameplay->GetObligation();
	}
	FPending P;
	P.Card = IhGameplayBridgeImpl::ToVM(IhGameplayBridgeImpl::StanceCard(O));
	// A look only: no action, and no moment is held.
	P.Action = EAction::None;
	P.bGameplayMoment = true;
	Enqueue(MoveTemp(P), true);
}

// --- queue -------------------------------------------------------------------------------------

void UIhGameplayBridge::Enqueue(FPending&& Card, bool bFront)
{
	if (bFront)
	{
		Queue.Insert(MoveTemp(Card), 0);
	}
	else
	{
		Queue.Add(MoveTemp(Card));
	}
	if (!bShowing)
	{
		ShowNext();
	}
}

UIhGameplayCardScreen* UIhGameplayBridge::OpenCardScreen()
{
	return Owner ? Cast<UIhGameplayCardScreen>(Owner->OpenScreen(EIhScreen::GameplayCard)) : nullptr;
}

void UIhGameplayBridge::SetHeld(bool bInHeld)
{
	if (bHeld == bInHeld)
	{
		return;
	}
	bHeld = bInHeld;
	if (bHeld)
	{
		if (bShowing)
		{
			// Park the card: back to the front of the queue, unanswered. Our
			// moment stays open, so the director keeps holding the clock.
			Queue.Insert(Current, 0);
			bShowing = false;
			TGuardValue<bool> Guard(bParking, true);
			if (Owner)
			{
				Owner->CloseScreen(EIhScreen::GameplayCard);
			}
		}
	}
	else if (!bShowing && Queue.Num() > 0)
	{
		ShowNext();
	}
}

void UIhGameplayBridge::ShowNext()
{
	if (bHeld && Queue.Num() > 0)
	{
		bShowing = false; // shown again when the menu in front goes (SetHeld(false))
		return;
	}
	if (Queue.Num() == 0)
	{
		bShowing = false;
		if (Owner)
		{
			Owner->CloseScreen(EIhScreen::GameplayCard);
		}
		// The last card closed: give the clock back to the director.
		if (bOurMoment && Gameplay)
		{
			bOurMoment = false;
			Gameplay->EndMoment();
		}
		return;
	}
	UIhGameplayCardScreen* Screen = OpenCardScreen();
	if (!Screen)
	{
		// No layout (a headless run, or before the HUD exists): Gameplay must
		// never wait on a card nobody can see. Take each default and move on.
		bShowing = false;
		for (const FPending& P : Queue)
		{
			ResolveUnseen(P);
		}
		Queue.Reset();
		if (bOurMoment && Gameplay)
		{
			bOurMoment = false;
			Gameplay->EndMoment();
		}
		return;
	}
	Current = Queue[0];
	Queue.RemoveAt(0);
	bShowing = true;
	if (!Current.bGameplayMoment && Gameplay && !bOurMoment)
	{
		bOurMoment = true;
		Gameplay->BeginMoment(Current.Id.IsNone() ? FName(TEXT("card")) : Current.Id, true);
	}
	TWeakObjectPtr<UIhGameplayBridge> WeakThis(this);
	Screen->OnChoiceChosen = [WeakThis](int32 Index) { if (WeakThis.IsValid()) { WeakThis->OnChoice(Index); } };
	Screen->OnContinued = [WeakThis]() { if (WeakThis.IsValid()) { WeakThis->OnContinue(); } };
	Screen->OnClosed = [WeakThis]() { if (WeakThis.IsValid()) { WeakThis->OnScreenClosed(); } };
	Screen->ShowCard(Current.Card);
	++CardSerial;
	// Brief cards: Gameplay ends a milestone's moment by itself after
	// MilestoneSeconds; the card goes with it (UI-22). The player can still
	// close it sooner. Never ends Gameplay's moment twice.
	if (Current.Action == EAction::Moment && Current.bGameplayMoment && Gameplay && Gameplay->GetPacing().bBriefCards)
	{
		const float Seconds = FMath::Max(Gameplay->GetPacing().MilestoneSeconds, 1.f) + 0.25f;
		const int32 Serial = CardSerial;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis, Serial](float) -> bool
		{
			UIhGameplayBridge* Self = WeakThis.Get();
			if (Self && Self->bShowing && Self->CardSerial == Serial)
			{
				Self->Current.bGameplayMoment = false; // Gameplay already ended it
				Self->OnContinue();
			}
			return false; // once
		}), Seconds);
	}
}

void UIhGameplayBridge::ResolveUnseen(const FPending& P)
{
	if (!Gameplay)
	{
		return;
	}
	switch (P.Action)
	{
	case EAction::Stance:
		Gameplay->ChooseStance(Gameplay->GetObligation().Stance); // last season's stance
		break;
	case EAction::Beat:
		Gameplay->AnswerBeatChoice(INDEX_NONE); // no answer: no performance change
		break;
	case EAction::Moment:
		if (P.bGameplayMoment)
		{
			// A milestone's BeginMoment comes right after its broadcast: end it a tick later.
			TWeakObjectPtr<UIHGameplaySubsystem> Weak(Gameplay);
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak](float) -> bool
			{
				if (UIHGameplaySubsystem* G = Weak.Get())
				{
					G->EndMoment();
				}
				return false;
			}));
		}
		break;
	default:
		break; // dawn, chapter, dare: nothing waits on them
	}
}

void UIhGameplayBridge::OnScreenClosed()
{
	if (bParking || !bShowing)
	{
		return; // the bridge closed it itself
	}
	// Closed from outside: every card left takes Gameplay's default.
	bShowing = false;
	ResolveUnseen(Current);
	for (const FPending& P : Queue)
	{
		ResolveUnseen(P);
	}
	Queue.Reset();
	if (bOurMoment && Gameplay)
	{
		bOurMoment = false;
		Gameplay->EndMoment();
	}
}

void UIhGameplayBridge::OnChoice(int32 Index)
{
	if (!bShowing || !Current.Card.Choices.IsValidIndex(Index) || !Current.Card.Choices[Index].bEnabled)
	{
		return;
	}
	switch (Current.Action)
	{
	case EAction::Stance:
		if (Gameplay && Index < static_cast<int32>(EIHStance::Skip) + 1)
		{
			Gameplay->ChooseStance(static_cast<EIHStance>(Index));
		}
		break;
	case EAction::Beat:
		if (Gameplay)
		{
			const FText Result = Gameplay->AnswerBeatChoice(Index);
			// Narrative's choices are in Beat order; the card keeps that order.
			ih::ui::GameplayCardVM Base;
			Base.kind = ih::ui::GameplayCardKind::Beat;
			Base.kicker = IhGameplayBridgeImpl::S(Current.Card.Kicker);
			Base.title = IhGameplayBridgeImpl::S(Current.Card.Title);
			Base.body = IhGameplayBridgeImpl::S(Current.Card.Body);
			for (const FIhGameplayChoiceVM& C : Current.Card.Choices)
			{
				ih::ui::GameplayChoiceVM& Out = Base.choices.emplace_back();
				Out.label = IhGameplayBridgeImpl::S(C.Label);
			}
			FPending After;
			After.Card = IhGameplayBridgeImpl::ToVM(ih::ui::beatAnswered(Base, Index, IhGameplayBridgeImpl::S(Result)));
			After.Action = EAction::BeatResult;
			// The answer ended Gameplay's moment; the result line holds a short one.
			After.bGameplayMoment = false;
			After.Id = TEXT("beat_result");
			Queue.Insert(MoveTemp(After), 0);
		}
		break;
	case EAction::Dare:
		// "Do it" is the first choice; the sim rolls the risk, the UI never decides.
		if (Gameplay && Index == 0)
		{
			Gameplay->TryDare(Current.Id);
		}
		break;
	case EAction::RiskVerb:
		// The character walks there first; the sim rolls when the verb is done.
		if (Owner && Index == 0)
		{
			Owner->PerformConfirmedVerb(Current.Verb);
		}
		break;
	default:
		break;
	}
	ShowNext();
}

void UIhGameplayBridge::OnContinue()
{
	if (!bShowing)
	{
		return;
	}
	switch (Current.Action)
	{
	case EAction::Stance:
		// "Same as last season" / "Choose for me": Gameplay keeps last season's stance (or the default).
		if (Gameplay)
		{
			const FIHObligationView O = Gameplay->GetObligation();
			Gameplay->ChooseStance(O.Stance);
		}
		break;
	case EAction::Beat:
		// A beat with no choices: nothing to answer, just let the day go on.
		if (Gameplay)
		{
			Gameplay->AnswerBeatChoice(INDEX_NONE);
		}
		break;
	case EAction::Moment:
		if (Gameplay && Current.bGameplayMoment && !bOurMoment && Queue.Num() == 0)
		{
			Gameplay->EndMoment();
		}
		break;
	default:
		break;
	}
	ShowNext();
}

#undef LOCTEXT_NAMESPACE

bool UIhGameplayBridge::GetSigns(TArray<FIHSignView>& Out) const
{
	Out.Reset();
	if (!Gameplay)
	{
		return false;
	}
	Out = Gameplay->GetSigns();
	return true;
}

void UIhGameplayBridge::HandleSignsChanged(const TArray<FIHSignView>& /*Signs*/)
{
	// A Sign changed band at the season's close: the Notebook re-reads and its
	// Omens tab gets a dot (UI-21). Never what the Sign is.
	if (Owner)
	{
		Owner->HandleSignsChanged();
	}
}
