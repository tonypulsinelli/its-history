#include "IhUISubsystem.h"

#include "Algo/Reverse.h"
#include "Blueprint/UserWidget.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "IHPlayerController.h"
#include "IHSettings.h"
#include "IHSimSubsystem.h"
#include "IhAccessibilitySettings.h"
#include "IhActivatableScreen.h"
#include "IhPrimaryLayout.h"
#include "IhScreens.h"
#include "IhUIConverters.h"
#include "IhUISettings.h"
#include "IhUITheme.h"
#include "IhViewModels.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "ItsHistoryUIModule.h"
#include "Misc/PackageName.h"

#if IH_UI_USE_RAW_SIM
IH_UI_LIB_BEGIN
#include "ItsHistory/Simulation.h"
IH_UI_LIB_END
#endif

#define LOCTEXT_NAMESPACE "ItsHistoryUI"

// State only the raw-sim path needs. Empty by default.
struct FIhUIRawState
{
#if IH_UI_USE_RAW_SIM
	ih::ui::TownSnapshot Snapshot;
	bool bHasSnapshot = false;
#endif
};

namespace IhUISubsystemImpl
{
	static const TCHAR* const MonthNames[] = {
		TEXT("Jan"), TEXT("Feb"), TEXT("Mar"), TEXT("Apr"), TEXT("May"), TEXT("Jun"),
		TEXT("Jul"), TEXT("Aug"), TEXT("Sep"), TEXT("Oct"), TEXT("Nov"), TEXT("Dec") };
	static const TCHAR* const WeekdayNames[] = {
		TEXT("Monday"), TEXT("Tuesday"), TEXT("Wednesday"), TEXT("Thursday"), TEXT("Friday"), TEXT("Saturday"), TEXT("Sunday") };

	static FText YearText(int32 Year)
	{
		return FText::AsNumber(Year, &FNumberFormattingOptions::DefaultNoGrouping());
	}

	// "Oct, Year 34": the town's own calendar (FIHDate::YearLabel, the sim's
	// World::yearLabel). The sim year is 52 weeks; months are a twelfth of it.
	static FText YearLabelOf(const FIHDate& D)
	{
		return D.YearLabel.IsEmpty() ? YearText(D.Year) : FText::FromString(D.YearLabel);
	}

	static FText MonthYear(const FIHDate& D)
	{
		const int32 Month = FMath::Clamp(D.Week * 12 / 52, 0, 11);
		return FText::Format(LOCTEXT("MonthYear", "{0}, {1}"), FText::FromString(FString(MonthNames[Month])), YearLabelOf(D));
	}

	// "7:40 AM" from FIHDate::Hour.
	static FText TimeOfDay(float Hour)
	{
		const int32 Minutes = FMath::Clamp(FMath::FloorToInt(Hour * 60.f), 0, 24 * 60 - 1);
		const int32 H24 = Minutes / 60;
		const int32 H12 = H24 % 12 == 0 ? 12 : H24 % 12;
		return FText::FromString(FString::Printf(TEXT("%d:%02d %s"), H12, Minutes % 60, H24 < 12 ? TEXT("AM") : TEXT("PM")));
	}

	static FText StageLabel(EIHLifeStage Stage)
	{
		switch (Stage)
		{
		case EIHLifeStage::Infant: return LOCTEXT("StageInfant", "Infant");
		case EIHLifeStage::Child: return LOCTEXT("StageChild", "Child");
		case EIHLifeStage::Adolescent: return LOCTEXT("StageTeen", "Teenager");
		case EIHLifeStage::Adult: return LOCTEXT("StageAdult", "Adult");
		case EIHLifeStage::Elder: return LOCTEXT("StageElder", "Elder");
		}
		return FText::GetEmpty();
	}

	static FText BuildingStageLabel(EIHBuildingStage Stage)
	{
		switch (Stage)
		{
		case EIHBuildingStage::Pristine: return LOCTEXT("BPristine", "well kept");
		case EIHBuildingStage::Worn: return LOCTEXT("BWorn", "worn");
		case EIHBuildingStage::Shabby: return LOCTEXT("BShabby", "shabby");
		case EIHBuildingStage::Derelict: return LOCTEXT("BDerelict", "derelict");
		case EIHBuildingStage::Ruin: return LOCTEXT("BRuin", "a ruin");
		case EIHBuildingStage::EmptyLot: return LOCTEXT("BEmpty", "an empty lot");
		}
		return FText::GetEmpty();
	}

	static FText RelationText(EIhRelation R)
	{
		switch (R)
		{
		case EIhRelation::Parent: return LOCTEXT("RelParent", "Parent");
		case EIhRelation::Child: return LOCTEXT("RelChild", "Child");
		case EIhRelation::Partner: return LOCTEXT("RelPartner", "Partner");
		case EIhRelation::Sibling: return LOCTEXT("RelSibling", "Sibling");
		case EIhRelation::Friend: return LOCTEXT("RelFriend", "Friend");
		case EIhRelation::Crush: return LOCTEXT("RelCrush", "Crush");
		case EIhRelation::Rival: return LOCTEXT("RelRival", "Rival");
		case EIhRelation::Enemy: return LOCTEXT("RelEnemy", "Enemy");
		case EIhRelation::Acquaintance: return LOCTEXT("RelAcq", "Acquaintance");
		}
		return FText::GetEmpty();
	}

	// FIHNotebookEntryView::Source names (Lived, Told, Read, PublicRecord).
	static EIhKnowledgeSource SourceFromName(FName Source)
	{
		if (Source == TEXT("Told")) return EIhKnowledgeSource::Told;
		if (Source == TEXT("Read")) return EIhKnowledgeSource::Read;
		if (Source == TEXT("PublicRecord")) return EIhKnowledgeSource::PublicRecord;
		return EIhKnowledgeSource::Lived;
	}

	static FText SourceStamp(EIhKnowledgeSource Source)
	{
		switch (Source)
		{
		case EIhKnowledgeSource::Lived: return LOCTEXT("StampLived", "LIVED IT");
		case EIhKnowledgeSource::Told: return LOCTEXT("StampTold", "TOLD");
		case EIhKnowledgeSource::Read: return LOCTEXT("StampRead", "READ IT");
		case EIhKnowledgeSource::PublicRecord: return LOCTEXT("StampPublic", "PUBLIC RECORD");
		}
		return FText::GetEmpty();
	}

	static FText SourceLead(EIhKnowledgeSource Source)
	{
		switch (Source)
		{
		case EIhKnowledgeSource::Lived: return LOCTEXT("LeadLived", "I was there when...");
		case EIhKnowledgeSource::Told: return LOCTEXT("LeadTold", "I heard that...");
		case EIhKnowledgeSource::Read: return LOCTEXT("LeadRead", "I read that...");
		case EIhKnowledgeSource::PublicRecord: return LOCTEXT("LeadPublic", "The records say...");
		}
		return FText::GetEmpty();
	}

	static FText GatedReason()
	{
		return LOCTEXT("Gated", "Only you remember this. Find a this-life source to say it.");
	}

	// "own_father" -> "Own Father".
	static FText PrettyRule(const FString& Rule)
	{
		TArray<FString> Words;
		Rule.ParseIntoArray(Words, TEXT("_"));
		for (FString& W : Words)
		{
			if (!W.IsEmpty())
			{
				W[0] = FChar::ToUpper(W[0]);
			}
		}
		return FText::FromString(FString::Join(Words, TEXT(" ")));
	}

	static FText YearsLater(int32 Years)
	{
		if (Years <= 0)
		{
			return LOCTEXT("SameDay", "The same day");
		}
		return Years == 1 ? LOCTEXT("OneYearLater", "1 year later")
		                  : FText::Format(LOCTEXT("YearsLater", "{0} years later"), FText::AsNumber(Years));
	}

	static bool IsConception(const FIHFactView& F)
	{
		return F.KindName == TEXT("Conception");
	}

	static bool IsOmen(const FIHFactView& F)
	{
		return F.KindName == TEXT("Omen");
	}

	// Only the player's character can die by suicide, so a death fact or
	// record about one of the run's past selves who did loses its method.
	static FString WithoutPastSuicideMethod(const FString& Text, const TArray<FString>& Names, const FIHLifeView& Last)
	{
		auto Strip = [](const FString& Name, FString& Io)
		{
			if (!Name.IsEmpty() && Io.Contains(Name + TEXT(" died (")))
			{
				Io = IhUI::WithoutSuicideMethod(Io, Name);
			}
		};
		FString Out = Text;
		for (const FString& Name : Names)
		{
			Strip(Name, Out);
		}
		if (Last.DeathKind == EIHDeathKind::Suicide)
		{
			Strip(Last.Name, Out);
		}
		return Out;
	}

	static bool IsRisky(EIHVerb Verb)
	{
		return Verb == EIHVerb::Insult || Verb == EIHVerb::Sabotage;
	}
}

// --- lifetime ----------------------------------------------------------------

UIhUISubsystem::UIhUISubsystem() = default;

UIhUISubsystem::~UIhUISubsystem()
{
	delete Raw;
	Raw = nullptr;
}

void UIhUISubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	SimSubsystem = Collection.InitializeDependency<UIHSimSubsystem>();
	if (!Raw)
	{
		Raw = new FIhUIRawState();
	}
	HudViewModel = NewObject<UIhHudViewModel>(this);
	NotebookViewModel = NewObject<UIhNotebookViewModel>(this);
	PeopleViewModel = NewObject<UIhPeopleViewModel>(this);
	WheelViewModel = NewObject<UIhWheelViewModel>(this);

	const UIhUISettings* Settings = UIhUISettings::Get();
	if (!Settings->Theme.IsNull() && FPackageName::DoesPackageExist(Settings->Theme.ToSoftObjectPath().GetLongPackageName()))
	{
		Theme = Settings->Theme.LoadSynchronous();
	}

	UIhAccessibilitySettings* Access = GetMutableDefault<UIhAccessibilitySettings>();
	AccessibilityHandle = Access->OnChanged.AddUObject(this, &UIhUISubsystem::HandleAccessibilityChanged);
	Access->Apply();

	BindSimDelegates();
	if (SimSubsystem && SimSubsystem->HasRun())
	{
		BeginLife();
		RefreshAll();
	}
}

void UIhUISubsystem::Deinitialize()
{
	GetMutableDefault<UIhAccessibilitySettings>()->OnChanged.Remove(AccessibilityHandle);
	RemoveInput();
	UnbindSimDelegates();
	if (PrimaryLayout)
	{
		PrimaryLayout->RemoveFromParent();
		PrimaryLayout = nullptr;
	}
	OpenScreens.Reset();
	delete Raw;
	Raw = nullptr;
	SimSubsystem = nullptr;
	Super::Deinitialize();
}

void UIhUISubsystem::BindSimDelegates()
{
	if (!SimSubsystem)
	{
		UE_LOG(LogItsHistoryUI, Error, TEXT("UIhUISubsystem: UIHSimSubsystem is missing; the UI has nothing to show."));
		return;
	}
	UIHSimSubsystem* S = SimSubsystem;
	S->OnStepped.AddUniqueDynamic(this, &UIhUISubsystem::HandleStepped);
	S->OnFact.AddUniqueDynamic(this, &UIhUISubsystem::HandleFact);
	S->OnAchievement.AddUniqueDynamic(this, &UIhUISubsystem::HandleAchievement);
	S->OnPhaseChanged.AddUniqueDynamic(this, &UIhUISubsystem::HandlePhaseChanged);
	S->OnFocusChanged.AddUniqueDynamic(this, &UIhUISubsystem::HandleFocusChanged);
	S->OnVerbDone.AddUniqueDynamic(this, &UIhUISubsystem::HandleVerbDone);
	S->OnSpeedChanged.AddUniqueDynamic(this, &UIhUISubsystem::HandleSpeedChanged);
	S->OnTimeSkipResolved.AddUniqueDynamic(this, &UIhUISubsystem::HandleTimeSkipResolved);
	SimReadyHandle = S->OnSimReadyNative.AddUObject(this, &UIhUISubsystem::HandleSimReady);
#if IH_UI_USE_RAW_SIM
	FactNativeHandle = S->OnFactNative.AddUObject(this, &UIhUISubsystem::HandleFactNative);
#endif
}

void UIhUISubsystem::UnbindSimDelegates()
{
	if (!SimSubsystem)
	{
		return;
	}
	UIHSimSubsystem* S = SimSubsystem;
	S->OnStepped.RemoveAll(this);
	S->OnFact.RemoveAll(this);
	S->OnAchievement.RemoveAll(this);
	S->OnPhaseChanged.RemoveAll(this);
	S->OnFocusChanged.RemoveAll(this);
	S->OnVerbDone.RemoveAll(this);
	S->OnSpeedChanged.RemoveAll(this);
	S->OnTimeSkipResolved.RemoveAll(this);
	S->OnSimReadyNative.Remove(SimReadyHandle);
	S->OnFactNative.Remove(FactNativeHandle);
	SimReadyHandle.Reset();
	FactNativeHandle.Reset();
}

// --- sim events ------------------------------------------------------------------

void UIhUISubsystem::HandleSimReady(ih::Simulation& /*Sim*/)
{
	// A new run: forget the last one.
	Omens.Reset();
	OmenMeter = FIhOmenMeterVM();
	LastDealtOmenFact = INDEX_NONE;
	bOmenToast = false;
	AchievementsAtLifeStart.Reset();
	SuicidePastSelves.Reset();
	LastDeath = FIhDeathVM();
	LastTimeSkip = FIhTimeSkipVM();
	LastRebirth = FIhRebirthVM();
	bNotebookDirty = bPeopleDirty = true;
	bLayoutUnavailable = false;
#if IH_UI_USE_RAW_SIM
	if (Raw)
	{
		Raw->bHasSnapshot = false;
	}
#endif
	EnsureLayout();
}

void UIhUISubsystem::HandleFactNative(const ih::Fact& /*Fact*/)
{
	// Raw path: any fact may change what the character knows.
	bNotebookDirty = true;
}

void UIhUISubsystem::HandleStepped()
{
	EnsureLayout();
	RebuildHud();
	if (bNotebookDirty && bNotebookVisible)
	{
		RebuildNotebook();
	}
	if (bPeopleVisible)
	{
		RebuildPeople();
	}
	else
	{
		bPeopleDirty = true;
	}
	if (SimSubsystem && SimSubsystem->GetFocus().IsSet() && GetOpenScreen(EIhScreen::Wheel))
	{
		RefreshWheel(); // actions left and availability change as weeks pass
	}
}

void UIhUISubsystem::HandleFact(const FIHFactView& Fact)
{
	using namespace IhUISubsystemImpl;
	if (Fact.bInvolvesPlayer || Fact.bCausedByPlayer)
	{
		bNotebookDirty = true;
	}
	// Omens are the Notebook's (Omens tab) and the omen toast's, never the ticker.
	if (IsOmen(Fact))
	{
		ApplyOmenFact(Fact);
		return;
	}
	// Intimacy is off-screen: conception facts are never news.
	if (IsConception(Fact))
	{
		return;
	}
	if (Fact.bInvolvesPlayer || Fact.bCausedByPlayer || Fact.Significance >= 0.5f)
	{
		FIHFactView Shown = Fact;
		Shown.Text = ShownString(Fact.Text);
		OnNews.Broadcast(Shown);
	}
}

void UIhUISubsystem::HandleAchievement(const FString& Achievement)
{
	OnAchievementShown.Broadcast(IhUI::MakeAchievement(Achievement, true));
	AutoPauseForImportantEvent();
}

void UIhUISubsystem::HandleSpeedChanged(EIHSpeed /*Speed*/)
{
	RebuildHud();
}

void UIhUISubsystem::HandleVerbDone(const FIHVerbOption& Verb, const FIHVerbResult& Result)
{
	FIHVerbResult Safe = Result;
	Safe.Message = IhUI::SafeText(Result.Message.ToString());
	Safe.StoryText = IhUI::SafeString(Result.StoryText);
	bNotebookDirty = true;
	OnVerbResult.Broadcast(Verb, Safe);
	RebuildHud();
	if (bNotebookVisible)
	{
		RebuildNotebook();
	}
}

void UIhUISubsystem::HandleFocusChanged(const FIHFocus& Focus)
{
	const bool bAuto = UIhUISettings::Get()->bAutoScreens;
	if (Focus.IsSet() && SimSubsystem && SimSubsystem->GetPhase() == EIHPhase::Living)
	{
		RefreshWheel();
		if (bAuto)
		{
			OpenScreen(EIhScreen::Wheel);
		}
	}
	else if (bAuto)
	{
		CloseScreen(EIhScreen::Wheel);
	}
}

void UIhUISubsystem::HandlePhaseChanged(EIHPhase NewPhase, EIHPhase OldPhase)
{
	const bool bAuto = UIhUISettings::Get()->bAutoScreens;
	switch (NewPhase)
	{
	case EIHPhase::Living:
		if (bAuto)
		{
			CloseScreen(EIhScreen::Death);
			CloseScreen(EIhScreen::TimeSkip);
			CloseScreen(EIhScreen::Rebirth);
		}
		if (OldPhase == EIHPhase::Boot || OldPhase == EIHPhase::Reborn || OldPhase == EIHPhase::Ended)
		{
			BeginLife();
		}
		EnsureLayout();
		RefreshAll();
		break;

	case EIHPhase::Dying:
		BuildDeath();
		if (bAuto)
		{
			CloseScreen(EIhScreen::Wheel);
			if (UIhDeathScreen* Screen = Cast<UIhDeathScreen>(OpenScreen(EIhScreen::Death)))
			{
				Screen->ShowDeath(LastDeath);
			}
		}
		AutoPauseForImportantEvent();
		break;

	case EIHPhase::TimeSkip:
		// The sim belongs to the time-skip worker now: views only, never the raw sim.
		BuildTimeSkip(SimSubsystem ? SimSubsystem->GetLastTimeSkip() : FIHTimeSkipView());
		if (bAuto)
		{
			CloseScreen(EIhScreen::Death);
			if (UIhTimeSkipScreen* Screen = Cast<UIhTimeSkipScreen>(OpenScreen(EIhScreen::TimeSkip)))
			{
				Screen->ShowTimeSkip(LastTimeSkip);
			}
		}
		break;

	case EIHPhase::Reborn:
		BuildRebirth();
		if (bAuto)
		{
			CloseScreen(EIhScreen::TimeSkip);
			if (UIhRebirthScreen* Screen = Cast<UIhRebirthScreen>(OpenScreen(EIhScreen::Rebirth)))
			{
				Screen->ShowRebirth(LastRebirth);
			}
		}
		break;

	case EIHPhase::Ended:
		BuildRunEnded();
		if (bAuto)
		{
			CloseScreen(EIhScreen::TimeSkip);
			CloseScreen(EIhScreen::Wheel);
			if (UIhDeathScreen* Screen = Cast<UIhDeathScreen>(OpenScreen(EIhScreen::Death)))
			{
				Screen->ShowDeath(LastDeath);
			}
		}
		break;

	case EIHPhase::Boot:
		break;
	}
	RebuildHud();
}

void UIhUISubsystem::HandleTimeSkipResolved(const FIHTimeSkipView& Skip)
{
	BuildTimeSkip(Skip);
	if (UIhTimeSkipScreen* Screen = Cast<UIhTimeSkipScreen>(GetOpenScreen(EIhScreen::TimeSkip)))
	{
		Screen->ShowTimeSkip(LastTimeSkip);
	}
}

// --- life beats --------------------------------------------------------------------

FString UIhUISubsystem::ShownString(const FString& SimText) const
{
	const FIHLifeView Last = SimSubsystem ? SimSubsystem->GetLastLife() : FIHLifeView();
	return IhUI::SafeString(IhUISubsystemImpl::WithoutPastSuicideMethod(SimText, SuicidePastSelves, Last));
}

FText UIhUISubsystem::ShownText(const FString& SimText) const
{
	return FText::FromString(ShownString(SimText));
}

void UIhUISubsystem::BeginLife()
{
	// A new life has new omens, written in the Almanac at its birth.
	Omens.Reset();
	OmenMeter = FIhOmenMeterVM();
	bOmenToast = false;
	RefreshOmens();
	AchievementsAtLifeStart = SimSubsystem ? SimSubsystem->GetPlayerLife().Achievements : TArray<FString>();
	bNotebookDirty = bPeopleDirty = true;
}

void UIhUISubsystem::BuildDeath()
{
	using namespace IhUISubsystemImpl;
	LastDeath = FIhDeathVM();
	if (!SimSubsystem)
	{
		return;
	}
	// Views: GetLastLife() is valid from Dying on; the sim is still readable in Dying.
	const FIHLifeView& Life = SimSubsystem->GetLastLife();
	FIhDeathVM& D = LastDeath;
	D.bValid = Life.Person >= 0;
	D.PersonId = Life.Person;
	D.Name = FText::FromString(Life.Name);
	D.LifeNumber = Life.LifeNumber;
	D.BirthYear = Life.BirthYear;
	D.Age = FMath::FloorToInt(Life.AgeYears);
	D.DeathYear = SimSubsystem->GetDate().Year;
	D.BirthYearLabel = FText::FromString(Life.BirthYearLabel);
	D.DeathYearLabel = FText::FromString(Life.DeathYearLabel);
	// How it came about, in plain words (Libs/UI deathCauseText): never the
	// method for a suicide, and "Killed by <name>" only as a plain line.
	D.DeathKind = Life.DeathKind;
	D.DeathKindLabel = IhUI::DeathKindLabel(Life.DeathKind);
	D.bSuicide = Life.DeathKind == EIHDeathKind::Suicide;
	FIHPersonView Dead;
	if (!D.bSuicide && SimSubsystem->GetPerson(Life.Person, Dead) && Dead.KilledBy >= 0)
	{
		FIHPersonView Other;
		if (SimSubsystem->GetPerson(Dead.KilledBy, Other))
		{
			D.KilledById = Other.Id;
			D.KilledByName = FText::FromString(Other.FullName());
		}
	}
	D.Cause = IhUI::DeathCause(Life.DeathKind, Life.CauseOfDeath, D.KilledByName.ToString());
	D.CareNote = D.bSuicide ? IhUI::SuicideCareNote() : FText::GetEmpty();
	if (D.bSuicide && !Life.Name.IsEmpty())
	{
		SuicidePastSelves.AddUnique(Life.Name);
	}
	D.ChildrenTotal = Life.Children;
	for (const FString& A : Life.Achievements)
	{
		if (!AchievementsAtLifeStart.Contains(A))
		{
			D.AchievementsThisLife.Add(IhUI::MakeAchievement(A, true).Name);
		}
	}
	FIHPersonView Person;
	if (SimSubsystem->GetPerson(Life.Person, Person) && Person.Home >= 0)
	{
		FIHBuildingView Home;
		if (SimSubsystem->GetBuilding(Person.Home, Home))
		{
			D.bHadHome = true;
			D.HouseName = FText::FromString(Home.Name);
			D.bHouseStanding = Home.Stage < EIHBuildingStage::Ruin;
			D.HouseStage = BuildingStageLabel(Home.Stage);
		}
	}

#if IH_UI_USE_RAW_SIM
	// Raw path: the full ledger, and the "before" snapshot for the time-skip,
	// taken now because the sim is not readable during TimeSkip.
	if (ih::Simulation* Sim = SimSubsystem->GetPhase() != EIHPhase::TimeSkip ? SimSubsystem->GetSimulation() : nullptr)
	{
		const ih::World& W = Sim->world();
		const ih::SoulId Soul = Sim->playerSoul();
		Raw->Snapshot = ih::ui::captureTownSnapshot(W, Soul);
		Raw->bHasSnapshot = Raw->Snapshot.valid;
		const FIhDeathVM Full = IhUI::Convert(ih::ui::buildDeath(W, Soul));
		if (Full.bValid)
		{
			LastDeath = Full;
			LastDeath.bDetailedLedger = true;
		}
	}
#endif
	OnDeath.Broadcast(LastDeath);
}

void UIhUISubsystem::BuildTimeSkip(const FIHTimeSkipView& Skip)
{
	using namespace IhUISubsystemImpl;
	FIhTimeSkipVM& T = LastTimeSkip;
	T = FIhTimeSkipVM();
	T.bValid = Skip.ToYear >= Skip.FromYear && Skip.FromYear != 0;
	T.GapYears = Skip.GapYears;
	T.Title = Skip.CausalRule.IsEmpty() ? YearsLater(Skip.GapYears) : PrettyRule(Skip.CausalRule);
	T.StartYear = Skip.FromYear;
	T.EndYear = Skip.ToYear;
	T.PopulationBefore = Skip.PopulationBefore;
	T.PopulationAfter = Skip.PopulationAfter;
	T.BirthsInGap = Skip.Births;
	T.DeathsInGap = Skip.Deaths;

	// Headlines: the three most significant, oldest first; never conception.
	TArray<FIHFactView> Top;
	for (const FIHFactView& F : Skip.Headlines)
	{
		// Omens belong to the Notebook, never the headlines.
		if (!IsConception(F) && !IsOmen(F) && !IhUI::IsIntimate(F.Text))
		{
			FIHFactView Shown = F;
			Shown.Text = ShownString(F.Text);
			Top.Add(Shown);
		}
	}
	Top.StableSort([](const FIHFactView& A, const FIHFactView& B) { return A.Significance > B.Significance; });
	if (Top.Num() > 3)
	{
		Top.SetNum(3);
	}
	Top.StableSort([](const FIHFactView& A, const FIHFactView& B) { return A.Year < B.Year; });
	for (const FIHFactView& F : Top)
	{
		FIhHeadlineVM& H = T.Headlines.AddDefaulted_GetRef();
		H.FactId = F.Id;
		H.Year = F.Year;
		H.Text = FText::FromString(F.Text);
	}

	// Building changes from the contract's "condition before" map and the
	// current building views (UE views guard themselves; no raw sim here).
	if (SimSubsystem && Skip.ConditionBefore.Num() > 0)
	{
		struct FChange { FIhBuildingChangeVM VM; float Score; };
		TArray<FChange> Changes;
		for (const FIHBuildingView& B : SimSubsystem->GetBuildings())
		{
			const float* Before = Skip.ConditionBefore.Find(B.Id);
			FChange C;
			C.VM.BuildingId = B.Id;
			C.VM.bPastHome = B.bPastLifeHome;
			if (!Before)
			{
				C.VM.Kind = EIhBuildingChange::Built;
				C.VM.Text = FText::Format(LOCTEXT("BuiltNew", "{0} is new."), FText::FromString(B.Name));
				C.Score = 30.f;
			}
			else
			{
				const float Delta = B.Condition - *Before;
				if (FMath::Abs(Delta) < 20.f)
				{
					continue;
				}
				C.VM.Kind = EIhBuildingChange::StageChanged;
				C.VM.Text = Delta < 0.f
					? FText::Format(LOCTEXT("Decayed", "{0} is {1} now."), FText::FromString(B.Name), BuildingStageLabel(B.Stage))
					: FText::Format(LOCTEXT("Restored", "Someone has fixed up {0}."), FText::FromString(B.Name));
				C.Score = FMath::Abs(Delta);
			}
			if (C.VM.bPastHome)
			{
				C.Score += 1000.f; // your old home first
			}
			Changes.Add(C);
		}
		Changes.StableSort([](const FChange& A, const FChange& B) { return A.Score > B.Score; });
		for (int32 i = 0; i < Changes.Num() && i < 5; ++i) // the town is discovered, not listed
		{
			T.BuildingChanges.Add(Changes[i].VM);
		}
	}
	OnTimeSkipReady.Broadcast(LastTimeSkip);
}

void UIhUISubsystem::BuildRebirth()
{
	using namespace IhUISubsystemImpl;
	LastRebirth = FIhRebirthVM();
	if (!SimSubsystem)
	{
		return;
	}
	const FIHTimeSkipView& Skip = SimSubsystem->GetLastTimeSkip();
	const FIHLifeView Life = SimSubsystem->GetPlayerLife();
	FIhRebirthVM& R = LastRebirth;
	R.bValid = Life.Person >= 0;
	R.PersonId = Life.Person;
	R.Name = FText::FromString(Life.Name.IsEmpty() ? Skip.NewName : Life.Name);
	R.BirthYear = Life.BirthYear;
	R.BirthDate = MonthYear(SimSubsystem->GetDate());
	R.LifeNumber = Life.LifeNumber;
	R.GapYears = Skip.GapYears;
	R.bCausalLoop = !Skip.CausalRule.IsEmpty();
	R.CausalRuleId = R.bCausalLoop ? FName(*Skip.CausalRule) : NAME_None;
	R.CausalTitle = R.bCausalLoop ? PrettyRule(Skip.CausalRule) : FText::GetEmpty();
	R.GapTitle = R.bCausalLoop ? R.CausalTitle : YearsLater(Skip.GapYears);
	FIHBuildingView Home;
	if (Life.Home >= 0 && SimSubsystem->GetBuilding(Life.Home, Home))
	{
		R.HouseName = FText::FromString(Home.Name);
	}
	else if (!Skip.NewFamily.IsEmpty())
	{
		R.HouseName = FText::Format(LOCTEXT("FamilyHouse", "The {0} family"), FText::FromString(Skip.NewFamily));
	}

#if IH_UI_USE_RAW_SIM
	// Out of TimeSkip now, so the raw sim is readable again: the full summary
	// against the snapshot taken at death, and the rebirth card with parents.
	if (ih::Simulation* Sim = SimSubsystem->GetPhase() != EIHPhase::TimeSkip ? SimSubsystem->GetSimulation() : nullptr)
	{
		const ih::World& W = Sim->world();
		const ih::SoulId Soul = Sim->playerSoul();
		if (Raw->bHasSnapshot)
		{
			const FIhTimeSkipVM Full = IhUI::Convert(ih::ui::buildTimeSkip(Raw->Snapshot, W, Soul));
			Raw->bHasSnapshot = false;
			if (Full.bValid)
			{
				LastTimeSkip = Full;
				OnTimeSkipReady.Broadcast(LastTimeSkip);
			}
		}
		const FIhRebirthVM Full = IhUI::Convert(ih::ui::buildRebirth(W, Soul));
		if (Full.bValid)
		{
			LastRebirth = Full;
		}
	}
#endif
	OnReborn.Broadcast(LastRebirth);
}

void UIhUISubsystem::BuildRunEnded()
{
	LastDeath.bRunEnded = true;
	LastDeath.RunEndTitle = LOCTEXT("RunEndTitle", "The end of the line");
	LastDeath.RunEndText = LOCTEXT("RunEndText", "There is nobody left for you to be born as. The town will go on without you, or it won't.");
#if IH_UI_USE_RAW_SIM
	if (ih::Simulation* Sim = SimSubsystem && SimSubsystem->GetPhase() != EIHPhase::TimeSkip ? SimSubsystem->GetSimulation() : nullptr)
	{
		const FIhDeathVM Full = IhUI::Convert(ih::ui::buildDeath(Sim->world(), Sim->playerSoul()));
		if (Full.bRunEnded)
		{
			LastDeath.RunEnd = Full.RunEnd;
			LastDeath.RunEndTitle = Full.RunEndTitle;
			LastDeath.RunEndText = Full.RunEndText;
		}
	}
#endif
	OnRunEnded.Broadcast(LastDeath);
}

// --- view models -----------------------------------------------------------------

FIhPalette UIhUISubsystem::CurrentPalette() const
{
	return GetActivePalette();
}

FIhPalette UIhUISubsystem::GetActivePalette() const
{
	if (Theme)
	{
		return Theme->GetActivePalette();
	}
	const FIhAccessibility A = GetDefault<UIhAccessibilitySettings>()->GetSettings();
	return IhUI::Convert(ih::ui::paletteFor(static_cast<ih::ui::ColorSafePalette>(A.Palette), A.bHighContrast));
}

FIhPersonVM UIhUISubsystem::MakePerson(const FIHPersonView& P, const FIHLifeView& Life) const
{
	using namespace IhUISubsystemImpl;
	FIhPersonVM Out;
	Out.PersonId = P.Id;
	Out.Name = FText::FromString(P.FullName());
	Out.Age = FMath::FloorToInt(P.AgeYears);
	Out.bKnown = P.Familiarity > 0.f;
	Out.Affinity = P.AffinityFromPlayer;
	Out.Familiarity = P.Familiarity;
	// No romance shown with minors (either side).
	const bool bBothAdults = P.Stage >= EIHLifeStage::Adult && Life.Stage >= EIHLifeStage::Adult;
	Out.Romance = bBothAdults ? P.RomanceToPlayer : 0.f;
	Out.Closeness = P.Familiarity * FMath::Abs(P.AffinityFromPlayer);
	// The views carry no kinship, so the default path labels by feeling only;
	// IH_UI_USE_RAW_SIM gives the full labels (parent, sibling, crush ...).
	if (Life.Partner == P.Id)
	{
		Out.Relation = EIhRelation::Partner;
	}
	else if (P.AffinityFromPlayer >= 0.4f)
	{
		Out.Relation = EIhRelation::Friend;
	}
	else if (P.AffinityFromPlayer <= -0.4f)
	{
		Out.Relation = EIhRelation::Enemy;
	}
	else if (P.AffinityFromPlayer <= -0.15f)
	{
		Out.Relation = EIhRelation::Rival;
	}
	else
	{
		Out.Relation = EIhRelation::Acquaintance;
	}
	Out.RelationText = RelationText(Out.Relation);
	// Player-only echoes (echo amber): never something the character knows.
	Out.bHasEcho = P.bRemembersPastSelf || P.bDescendantOfPastSelf;
	Out.bEchoPlayerOnly = true;
	Out.bRemembersPastSelf = P.bRemembersPastSelf;
	if (P.bRemembersPastSelf)
	{
		Out.EchoNote = FText::Format(LOCTEXT("EchoRemembers", "{0} remembers someone you used to be."), FText::FromString(P.FirstName));
	}
	else if (P.bDescendantOfPastSelf)
	{
		Out.EchoNote = FText::Format(LOCTEXT("EchoDescendant", "Descended from a past you. {0} can't know that."), FText::FromString(P.FirstName));
	}
	return Out;
}

void UIhUISubsystem::RebuildHud()
{
	using namespace IhUISubsystemImpl;
	if (!SimSubsystem)
	{
		return;
	}
	const FIHLifeView Life = SimSubsystem->GetPlayerLife();
	const FIHDate Date = SimSubsystem->GetDate();
	const FIhPalette Pal = CurrentPalette();
	FIhHudVM H;
	H.bValid = Life.Person >= 0;
	H.PersonId = Life.Person;
	H.Name = FText::FromString(Life.Name);
	H.Age = FMath::FloorToInt(Life.AgeYears);
	H.LifeNumber = Life.LifeNumber;
	H.BirthYear = Life.BirthYear;
	H.Stage = Life.Stage;
	H.StageLabel = StageLabel(Life.Stage);
	H.Date = MonthYear(Date);
	H.Weekday = FText::FromString(FString(WeekdayNames[((Date.DayIndex % 7) + 7) % 7]));
	H.TimeOfDay = TimeOfDay(Date.Hour);
	H.Hour = Date.Hour;
	H.DayAlpha = Date.DayAlpha;
	H.Year = Date.Year;
	H.YearLabel = YearLabelOf(Date);
	H.TownName = FText::FromString(UIHSettings::Get()->TownName);
	H.Population = Life.Population;
	H.RequestedSpeed = SimSubsystem->GetSpeed();
	H.Speed = SimSubsystem->GetEffectiveSpeed();
	H.bPaused = H.RequestedSpeed == EIHSpeed::Paused;
	H.ActionsLeft = Life.ActionsLeft;
	H.bOpenToRomance = Life.bOpenToRomance;
	H.bTryingForChild = Life.bTryingForChild;

	static const FText NeedLabels[] = {
		LOCTEXT("NeedHunger", "Hunger"), LOCTEXT("NeedEnergy", "Energy"), LOCTEXT("NeedHygiene", "Hygiene"),
		LOCTEXT("NeedSocial", "Social"), LOCTEXT("NeedFun", "Fun"), LOCTEXT("NeedPurpose", "Purpose") };
	for (int32 i = 0; i < 6; ++i)
	{
		FIhNeedVM& N = H.Needs.AddDefaulted_GetRef();
		N.Need = static_cast<EIhNeed>(i);
		N.Label = NeedLabels[i];
		N.Value = Needs[i];
		N.bCritical = Needs[i] < 0.2f;
		N.Tint = N.bCritical ? Pal.Danger : (Needs[i] < 0.45f ? Pal.Warning : Pal.Good);
		H.bAnyNeedCritical |= N.bCritical;
	}
	for (int32 Id : NearbyPeople)
	{
		FIHPersonView P;
		if (Id != Life.Person && SimSubsystem->GetPerson(Id, P) && P.bAlive)
		{
			const FIhPersonVM VM = MakePerson(P, Life);
			H.bEchoNearby |= VM.bHasEcho;
			H.Nearby.Add(VM);
		}
	}
	H.Omens = OmenMeter;
	H.bHasOmenToast = bOmenToast;
	H.OmenToast = OmenToast;

	LastHud = H;
	HudViewModel->SetFromVM(LastHud);
	OnHudChanged.Broadcast(LastHud);
}

void UIhUISubsystem::RefreshClock()
{
	using namespace IhUISubsystemImpl;
	if (!SimSubsystem)
	{
		return;
	}
	const FIHDate Date = SimSubsystem->GetDate();
	LastHud.Date = MonthYear(Date);
	LastHud.Weekday = FText::FromString(FString(WeekdayNames[((Date.DayIndex % 7) + 7) % 7]));
	LastHud.TimeOfDay = TimeOfDay(Date.Hour);
	LastHud.Hour = Date.Hour;
	LastHud.DayAlpha = Date.DayAlpha;
	LastHud.Year = Date.Year;
	LastHud.YearLabel = YearLabelOf(Date);
	HudViewModel->SetDateText(LastHud.Date);
	HudViewModel->SetTimeText(FText::Format(LOCTEXT("HudTime", "{0} {1}"), LastHud.Weekday, LastHud.TimeOfDay));
}

void UIhUISubsystem::RebuildNotebook()
{
	using namespace IhUISubsystemImpl;
	if (!SimSubsystem)
	{
		return;
	}
	bNotebookDirty = false;
	const FIhPalette Pal = CurrentPalette();
	TArray<FIhNotebookEntryVM> Ink, Pencil;
	bool bBuilt = false;
#if IH_UI_USE_RAW_SIM
	if (ih::Simulation* Sim = SimSubsystem->GetPhase() != EIHPhase::TimeSkip ? SimSubsystem->GetSimulation() : nullptr)
	{
		const ih::ui::NotebookVM VM = ih::ui::buildNotebook(Sim->world(), Sim->playerSoul());
		const ih::ui::Palette P = ih::ui::paletteFor(ih::ui::ColorSafePalette::Off);
		for (const ih::ui::NotebookEntryVM& E : VM.ink)
		{
			FIhNotebookEntryVM Entry = IhUI::Convert(E, P);
			Entry.Tint = Pal.InkBlue;
			Ink.Add(Entry);
		}
		for (const ih::ui::NotebookEntryVM& E : VM.pencil)
		{
			FIhNotebookEntryVM Entry = IhUI::Convert(E, P);
			Entry.Tint = Pal.Pencil;
			Pencil.Add(Entry);
		}
		bBuilt = true;
	}
#endif
	RefreshOmens();
	if (!bBuilt)
	{
		// Contract view: ink = this life knows it, pencil = only the player remembers.
		for (const FIHNotebookEntryView& E : SimSubsystem->GetNotebook())
		{
			FIhNotebookEntryVM Entry;
			Entry.FactId = E.Fact;
			Entry.bInk = E.bInk;
			Entry.Source = SourceFromName(E.Source);
			Entry.Text = ShownText(E.Text);
			Entry.bSelectable = E.bInk;
			if (E.bInk)
			{
				Entry.Stamp = SourceStamp(Entry.Source);
				Entry.Tint = Pal.InkBlue;
				Ink.Add(Entry);
			}
			else
			{
				Entry.Stamp = LOCTEXT("StampPastLife", "PAST LIFE");
				Entry.Hint = GatedReason();
				Entry.Tint = Pal.Pencil;
				Pencil.Add(Entry);
			}
		}
		Algo::Reverse(Ink); // newest first
	}
	NotebookViewModel->SetInk(Ink);
	NotebookViewModel->SetPencil(Pencil);
	NotebookViewModel->SetOmens(Omens);
	NotebookViewModel->SetInkCount(Ink.Num());
	NotebookViewModel->SetPencilCount(Pencil.Num());
	NotebookViewModel->SetOmenMeter(OmenMeter);
	OnNotebookChanged.Broadcast();
}

void UIhUISubsystem::RebuildPeople()
{
	if (!SimSubsystem)
	{
		return;
	}
	bPeopleDirty = false;
	TArray<FIhPersonVM> People;
	bool bBuilt = false;
#if IH_UI_USE_RAW_SIM
	if (ih::Simulation* Sim = SimSubsystem->GetPhase() != EIHPhase::TimeSkip ? SimSubsystem->GetSimulation() : nullptr)
	{
		for (const ih::ui::PersonVM& P : ih::ui::buildPeople(Sim->world(), Sim->playerSoul()).people)
		{
			People.Add(IhUI::Convert(P));
		}
		bBuilt = true;
	}
#endif
	if (!bBuilt)
	{
		const FIHLifeView Life = SimSubsystem->GetPlayerLife();
		for (int32 Id : SimSubsystem->GetLivingPeople())
		{
			FIHPersonView P;
			if (Id == Life.Person || !SimSubsystem->GetPerson(Id, P) || P.Familiarity <= 0.05f)
			{
				continue;
			}
			People.Add(MakePerson(P, Life));
		}
		People.StableSort([](const FIhPersonVM& A, const FIhPersonVM& B)
		{
			return A.Closeness != B.Closeness ? A.Closeness > B.Closeness : A.PersonId < B.PersonId;
		});
	}
	PeopleViewModel->SetCount(People.Num());
	PeopleViewModel->SetPeople(People);
}

void UIhUISubsystem::RefreshWheel()
{
	using namespace IhUISubsystemImpl;
	if (!SimSubsystem)
	{
		return;
	}
	const FIHFocus Focus = SimSubsystem->GetFocus();
	const FIHLifeView Life = SimSubsystem->GetPlayerLife();
	const FIhPalette Pal = CurrentPalette();
	TArray<FIhWheelVerbVM> Verbs;
	TArray<FIhWheelTopicVM> Topics;
	FText TargetName, Relation, EchoNote;
	bool bEcho = false;
	int32 TargetId = INDEX_NONE;
	bool bRomanceAllowed = false;

	// Who or what the wheel is about.
	if (Focus.Kind == EIHFocusKind::Person)
	{
		FIHPersonView P;
		if (SimSubsystem->GetPerson(Focus.Id, P))
		{
			const FIhPersonVM VM = MakePerson(P, Life);
			TargetId = P.Id;
			// No romance with minors: both must be adults (the contract allows adolescents).
			bRomanceAllowed = P.Stage >= EIHLifeStage::Adult && Life.Stage >= EIHLifeStage::Adult;
			TargetName = VM.Name;
			Relation = VM.RelationText;
			bEcho = VM.bHasEcho;
			EchoNote = VM.EchoNote;
		}
	}
	else if (Focus.Kind == EIHFocusKind::Building)
	{
		FIHBuildingView B;
		if (SimSubsystem->GetBuilding(Focus.Id, B))
		{
			TargetName = FText::FromString(B.Name);
			Relation = B.OccupantFamily.IsEmpty() ? FText::GetEmpty()
			                                      : FText::Format(LOCTEXT("Occupants", "The {0} family"), FText::FromString(B.OccupantFamily));
			bEcho = B.bPastLifeHome;
			if (bEcho)
			{
				EchoNote = LOCTEXT("EchoHome", "You lived here once.");
			}
		}
	}
	else if (Focus.Kind == EIHFocusKind::Record)
	{
		FIHRecordView R;
		if (SimSubsystem->GetRecord(Focus.Id, R))
		{
			TargetName = IhUI::SafeText(R.Title);
			bEcho = R.bEcho;
		}
	}

	// Verbs: exactly what the contract offers for this focus.
	const TArray<FIHVerbOption> Options = Focus.IsSet() ? SimSubsystem->GetVerbsFor(Focus) : TArray<FIHVerbOption>();
	bool bCanAct = false;
	FText CantActReason;
	for (const FIHVerbOption& O : Options)
	{
		if (O.Verb == EIHVerb::Flirt && !bRomanceAllowed)
		{
			continue;
		}
		if (O.Verb == EIHVerb::Befriend || O.Verb == EIHVerb::HearStory)
		{
			bCanAct = O.bAvailable;
			CantActReason = O.Reason;
		}
		if (O.Verb == EIHVerb::TellFact)
		{
			// Topics: ink ones are said in this life's voice; the past-life slip is
			// drawn in pencil and flagged risky (others may find it uncanny).
			FIhWheelTopicVM T;
			T.FactId = O.Fact;
			T.Option = O;
			T.Text = ShownText(O.Label.ToString());
			T.bGated = O.bPastLife;
			T.bSelectable = O.bAvailable && !IhUI::IsIntimate(O.Label.ToString());
			T.Reason = O.bPastLife ? LOCTEXT("Slip", "A slip: they'll wonder how you could know.") : O.Reason;
			T.Tint = O.bPastLife ? Pal.PencilOnDark : Pal.InkBlueOnDark;
			Topics.Add(T);
			continue;
		}
		FIhWheelVerbVM V;
		V.Option = O;
		V.Label = IhUI::SafeText(O.Label.ToString());
		V.bEnabled = O.bAvailable;
		V.Reason = O.bAvailable && IsRisky(O.Verb) ? LOCTEXT("RiskyVerb", "People will remember this.") : O.Reason;
		V.bRisky = IsRisky(O.Verb);
		V.bGated = O.bPastLife;
		Verbs.Add(V);
	}

	if (Focus.Kind == EIHFocusKind::Person)
	{
		TSet<int32> Listed;
		for (const FIhWheelTopicVM& T : Topics)
		{
			Listed.Add(T.FactId);
		}
		bool bRawTopics = false;
#if IH_UI_USE_RAW_SIM
		if (ih::Simulation* Sim = SimSubsystem->GetPhase() != EIHPhase::TimeSkip ? SimSubsystem->GetSimulation() : nullptr)
		{
			// Libs/UI: every ink topic with its source stamp, then gated pencil ones.
			const ih::ui::WheelVM VM = ih::ui::buildWheel(Sim->world(), Sim->playerSoul(), Focus.Id);
			const ih::ui::Palette P = ih::ui::paletteFor(ih::ui::ColorSafePalette::Off);
			Relation = IhUI::ToText(VM.labelText);
			bEcho = VM.echo.present;
			EchoNote = IhUI::ToText(VM.echo.text);
			for (const ih::ui::WheelTopicVM& Topic : VM.topics)
			{
				if (Listed.Contains(Topic.fact))
				{
					continue;
				}
				FIhWheelTopicVM T = IhUI::Convert(Topic, P);
				T.Tint = Topic.bGated ? Pal.PencilOnDark : Pal.InkBlueOnDark;
				T.Option.Verb = EIHVerb::TellFact;
				T.Option.Label = T.Text;
				T.Option.Target = Focus.Id;
				T.Option.Fact = Topic.fact;
				T.Option.bAvailable = Topic.bSelectable && bCanAct;
				T.Option.Reason = bCanAct ? T.Reason : CantActReason;
				T.bSelectable = T.Option.bAvailable;
				Topics.Add(T);
				Listed.Add(Topic.fact);
			}
			bRawTopics = true;
		}
#endif
		if (!bRawTopics)
		{
			// Fill in stamps and leads from the notebook, and show what only the
			// player remembers as gated pencil topics (never selectable).
			TMap<int32, FIHNotebookEntryView> Book;
			for (const FIHNotebookEntryView& E : SimSubsystem->GetNotebook())
			{
				Book.Add(E.Fact, E);
			}
			for (FIhWheelTopicVM& T : Topics)
			{
				if (const FIHNotebookEntryView* E = Book.Find(T.FactId))
				{
					T.Text = ShownText(E->Text);
					if (E->bInk)
					{
						T.Source = SourceFromName(E->Source);
						T.Stamp = SourceStamp(T.Source);
						T.Lead = SourceLead(T.Source);
					}
				}
			}
			int32 Gated = 0;
			for (const FIHNotebookEntryView& E : SimSubsystem->GetNotebook())
			{
				if (E.bInk || Listed.Contains(E.Fact) || Gated >= 8 || IhUI::IsIntimate(E.Text))
				{
					continue;
				}
				FIhWheelTopicVM T;
				T.FactId = E.Fact;
				T.Text = ShownText(E.Text);
				T.Stamp = LOCTEXT("StampPastLife2", "PAST LIFE");
				T.bGated = true;
				T.bSelectable = false;
				T.Reason = GatedReason();
				T.Tint = Pal.PencilOnDark;
				Topics.Add(T);
				Listed.Add(E.Fact);
				++Gated;
			}
		}
		if (Topics.Num() > 0)
		{
			// One wedge opens the topic list.
			FIhWheelVerbVM Talk;
			Talk.Option.Verb = EIHVerb::TellFact;
			Talk.Option.Target = Focus.Id;
			Talk.Label = LOCTEXT("TalkAbout", "Talk about...");
			Talk.bOpensTopics = true;
			for (const FIhWheelTopicVM& T : Topics)
			{
				Talk.bEnabled |= T.bSelectable;
			}
			Talk.Option.bAvailable = Talk.bEnabled;
			Talk.Reason = Talk.bEnabled ? FText::GetEmpty() : (bCanAct ? GatedReason() : CantActReason);
			Verbs.Insert(Talk, FMath::Min(2, Verbs.Num()));
		}
	}

	WheelViewModel->SetTargetId(Focus.Kind == EIHFocusKind::Person ? TargetId : INDEX_NONE);
	WheelViewModel->SetTargetName(TargetName);
	WheelViewModel->SetRelationText(Relation);
	WheelViewModel->SetbHasEcho(bEcho);
	WheelViewModel->SetEchoNote(EchoNote);
	WheelViewModel->SetActionsLeft(Life.ActionsLeft);
	WheelViewModel->SetVerbs(Verbs);
	WheelViewModel->SetTopics(Topics);
	OnWheelChanged.Broadcast();
}

void UIhUISubsystem::RefreshAll()
{
	RebuildHud();
	RebuildNotebook();
	RebuildPeople();
	RefreshWheel();
}

void UIhUISubsystem::SetNotebookVisible(bool bVisible)
{
	bNotebookVisible = bVisible;
	if (bVisible)
	{
		RebuildNotebook();
	}
}

void UIhUISubsystem::SetPeopleVisible(bool bVisible)
{
	bPeopleVisible = bVisible;
	if (bVisible)
	{
		RebuildPeople();
	}
}

void UIhUISubsystem::SetHudActive(bool bActive)
{
	bHudActive = bActive;
	if (SimSubsystem)
	{
		SimSubsystem->SetUIOwnsHud(bActive);
	}
	if (bActive)
	{
		RebuildHud();
	}
}

// --- actions ----------------------------------------------------------------------

void UIhUISubsystem::SetSpeed(EIHSpeed Speed)
{
	if (SimSubsystem)
	{
		SimSubsystem->SetSpeed(Speed);
	}
}

void UIhUISubsystem::TogglePause()
{
	if (SimSubsystem)
	{
		SimSubsystem->TogglePause();
	}
}

void UIhUISubsystem::PushPause()
{
	if (PauseCount++ == 0 && SimSubsystem && SimSubsystem->GetSpeed() != EIHSpeed::Paused)
	{
		SpeedBeforePause = SimSubsystem->GetSpeed();
		bWePaused = true;
		SimSubsystem->SetSpeed(EIHSpeed::Paused);
	}
}

void UIhUISubsystem::PopPause()
{
	if (PauseCount <= 0)
	{
		return;
	}
	if (--PauseCount == 0 && bWePaused)
	{
		bWePaused = false;
		// Only resume if the player didn't pick a speed themselves meanwhile.
		if (SimSubsystem && SimSubsystem->GetSpeed() == EIHSpeed::Paused)
		{
			SimSubsystem->SetSpeed(SpeedBeforePause);
		}
	}
}

void UIhUISubsystem::StartNewRun(EIHLifePreset LifeLength, int32 Seed)
{
	if (!SimSubsystem)
	{
		return;
	}
	// UIHSettings::LifePreset is a public config property; this changes it for
	// this session only (never saved). Slice: a SetLifePreset() would be nicer.
	GetMutableDefault<UIHSettings>()->LifePreset = LifeLength;
	SimSubsystem->StartNewRun(Seed);
}

TArray<FIhLifePresetVM> UIhUISubsystem::GetLifePresets() const
{
#if IH_UI_USE_RAW_SIM
	if (ih::Simulation* Sim = SimSubsystem && SimSubsystem->GetPhase() != EIHPhase::TimeSkip ? SimSubsystem->GetSimulation() : nullptr)
	{
		return IhUI::MakeLifePresets(Sim->world().cfg);
	}
#endif
	// No run yet (the new-run screen), or the contract path: the sim's shipped
	// presets. A designer's SimTuningJson pacing change shows once a run exists
	// on the raw path; Slice could expose the loaded config to cover this too.
	return IhUI::MakeLifePresets(ih::SimConfig());
}

bool UIhUISubsystem::ChooseVerb(const FIHVerbOption& Verb)
{
	if (!Verb.bAvailable)
	{
		return false;
	}
	AIHPlayerController* PC = Cast<AIHPlayerController>(GetLocalController());
	if (!PC)
	{
		UE_LOG(LogItsHistoryUI, Warning, TEXT("ChooseVerb: no AIHPlayerController; verbs are performed only through it."));
		return false;
	}
	PC->ChooseVerb(Verb);
	return true;
}

bool UIhUISubsystem::ChooseTopic(int32 FactId)
{
	for (const FIhWheelTopicVM& T : WheelViewModel->GetTopics())
	{
		if (T.FactId == FactId)
		{
			return T.bSelectable && ChooseVerb(T.Option);
		}
	}
	return false;
}

void UIhUISubsystem::SetOpenToRomance(bool bOpen)
{
	if (SimSubsystem)
	{
		SimSubsystem->SetOpenToRomance(bOpen);
		RebuildHud();
	}
}

void UIhUISubsystem::SetTryingForChild(bool bTrying)
{
	if (SimSubsystem)
	{
		SimSubsystem->SetTryingForChild(bTrying);
		RebuildHud();
	}
}

void UIhUISubsystem::SetNeeds(float Hunger, float Energy, float Hygiene, float Social, float Fun, float Purpose)
{
	const float In[6] = {Hunger, Energy, Hygiene, Social, Fun, Purpose};
	for (int32 i = 0; i < 6; ++i)
	{
		Needs[i] = FMath::Clamp(In[i], 0.f, 1.f);
	}
	RebuildHud();
}

void UIhUISubsystem::SetNearbyPeople(const TArray<int32>& PersonIds)
{
	NearbyPeople = PersonIds;
	RebuildHud();
}

void UIhUISubsystem::AutoPauseForImportantEvent()
{
	if (GetDefault<UIhAccessibilitySettings>()->GetSettings().bAutoPauseOnImportant && SimSubsystem
		&& SimSubsystem->GetPhase() == EIHPhase::Living)
	{
		SimSubsystem->SetSpeed(EIHSpeed::Paused);
	}
}

void UIhUISubsystem::HandleAccessibilityChanged()
{
	RefreshAll();
	OnAccessibilityChanged.Broadcast();
}

// --- omens -----------------------------------------------------------------------

void UIhUISubsystem::RefreshOmens()
{
	if (!SimSubsystem)
	{
		return;
	}
#if IH_UI_USE_RAW_SIM
	// Raw path: exactly ih::Soul::omens and the soul's unlock flag.
	if (ih::Simulation* Sim = SimSubsystem->GetPhase() != EIHPhase::TimeSkip ? SimSubsystem->GetSimulation() : nullptr)
	{
		Omens.Reset();
		for (const ih::ui::OmenVM& O : ih::ui::buildOmens(Sim->world(), Sim->playerSoul()))
		{
			Omens.Add(IhUI::Convert(O));
		}
		OmenMeter = IhUI::Convert(ih::ui::buildOmenMeter(Sim->world(), Sim->playerSoul()));
		return;
	}
#endif
	// Contract path: the newest Almanac record at the town hall lists this
	// life's signs (written at birth); omen facts mark them met (ApplyOmenFact).
	if (Omens.Num() == 0 && SimSubsystem->GetPhase() != EIHPhase::TimeSkip && SimSubsystem->HasRun())
	{
		const FIHRecordView* Newest = nullptr;
		const TArray<FIHRecordView> Records = SimSubsystem->GetRecordsAt(SimSubsystem->GetTownHall());
		for (const FIHRecordView& R : Records)
		{
			if (R.Kind == EIHRecordKind::Almanac && (!Newest || R.Id > Newest->Id))
			{
				Newest = &R;
			}
		}
		if (Newest)
		{
			for (const FString& Sign : IhUI::AlmanacSigns(Newest->Text))
			{
				FIhOmenVM& O = Omens.AddDefaulted_GetRef();
				O.Index = Omens.Num() - 1;
				O.Text = FText::FromString(Sign);
				O.Hint = IhUI::AlmanacHint(false);
			}
		}
	}
	int32 Met = 0;
	for (const FIhOmenVM& O : Omens)
	{
		Met += O.bFulfilled ? 1 : 0;
	}
	OmenMeter.Met = Met;
	OmenMeter.Total = Omens.Num();
	OmenMeter.bEnabled = Omens.Num() > 0;
	OmenMeter.Place = IhUI::AlmanacPlace();
	OmenMeter.BirthChoices = ih::SimConfig().rebirthChoice.choices; // shipped default; the contract has no config view
}

void UIhUISubsystem::ApplyOmenFact(const FIHFactView& Fact)
{
	// Only the player's soul's omens (the sim attributes them to the soul).
	if (!Fact.bCausedByPlayer && !Fact.bInvolvesPlayer)
	{
		return;
	}
	const FIhOmenToastVM Toast = IhUI::MakeOmenToast(Fact.Id, Fact.Text);
	if (Toast.News == EIhOmenNews::None)
	{
		return;
	}
	// Contract path bookkeeping (the raw path re-reads the soul in RefreshOmens).
	if (Toast.News == EIhOmenNews::Dealt)
	{
		if (LastDealtOmenFact == INDEX_NONE || Fact.Id != LastDealtOmenFact + 1)
		{
			// A new birth's signs: the last life's list is done.
			Omens.Reset();
			OmenMeter.bBirthChoiceUnlocked = false;
		}
		LastDealtOmenFact = Fact.Id;
	}
	if (Toast.News == EIhOmenNews::Dealt && !Omens.ContainsByPredicate([&](const FIhOmenVM& O) { return O.Text.EqualTo(Toast.Text); }))
	{
		FIhOmenVM& O = Omens.AddDefaulted_GetRef();
		O.Index = Omens.Num() - 1;
		O.Text = Toast.Text;
		O.Hint = IhUI::AlmanacHint(false);
	}
	else if (Toast.News == EIhOmenNews::CameToPass)
	{
		for (FIhOmenVM& O : Omens)
		{
			if (O.Text.EqualTo(Toast.Text))
			{
				O.bFulfilled = true;
			}
		}
	}
	else if (Toast.News == EIhOmenNews::AllMet)
	{
		OmenMeter.bBirthChoiceUnlocked = true;
	}
	RefreshOmens();
	bOmenToast = true;
	OmenToast = Toast;
	OnOmen.Broadcast(Toast);
	bNotebookDirty = true;
	if (bNotebookVisible)
	{
		RebuildNotebook();
	}
	RebuildHud();
	if (Toast.News != EIhOmenNews::Dealt)
	{
		AutoPauseForImportantEvent();
	}
}

void UIhUISubsystem::DismissOmenToast()
{
	bOmenToast = false;
	RebuildHud();
}

TArray<FIhAchievementVM> UIhUISubsystem::GetAchievements() const
{
	// Catalog (Libs/UI, sim-free) merged with what the soul has earned, from the view.
	return IhUI::MakeAchievements(SimSubsystem ? SimSubsystem->GetPlayerLife().Achievements : TArray<FString>());
}

// --- layout, screens and input ---------------------------------------------------------

APlayerController* UIhUISubsystem::GetLocalController() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetFirstLocalPlayerController() : nullptr;
}

void UIhUISubsystem::EnsureLayout()
{
	if (!UIhUISettings::Get()->bAutoCreateLayout || bLayoutUnavailable)
	{
		return;
	}
	APlayerController* PC = GetLocalController();
	if (!PC || !PC->IsLocalController())
	{
		return;
	}
	if (PrimaryLayout && PrimaryLayout->GetOwningPlayer() == PC)
	{
		return; // already up for this player (a new map brings a new controller)
	}
	const TSoftClassPtr<UIhPrimaryLayout>& Soft = UIhUISettings::Get()->PrimaryLayoutClass;
	if (Soft.IsNull() || !FPackageName::DoesPackageExist(Soft.ToSoftObjectPath().GetLongPackageName()))
	{
		// Checked once per run: until WBP_PrimaryLayout exists, Slice's placeholder HUD stays up.
		bLayoutUnavailable = true;
		UE_LOG(LogItsHistoryUI, Log, TEXT("No UI layout at '%s' yet; the placeholder HUD stays up."), *Soft.ToString());
		return;
	}
	CreatePrimaryLayout(PC, Soft.LoadSynchronous());
}

UIhPrimaryLayout* UIhUISubsystem::CreatePrimaryLayout(APlayerController* Owner, TSubclassOf<UIhPrimaryLayout> LayoutClass)
{
	if (!Owner || !LayoutClass)
	{
		return nullptr;
	}
	if (PrimaryLayout)
	{
		PrimaryLayout->RemoveFromParent();
		OpenScreens.Reset();
	}
	PrimaryLayout = CreateWidget<UIhPrimaryLayout>(Owner, LayoutClass);
	if (!PrimaryLayout)
	{
		return nullptr;
	}
	PrimaryLayout->AddToViewport();
	InstallInput(Owner);
	OpenScreen(EIhScreen::Hud);
	RefreshAll();
	return PrimaryLayout;
}

UIhPrimaryLayout* UIhUISubsystem::GetPrimaryLayout() const
{
	return PrimaryLayout;
}

TSubclassOf<UIhActivatableScreen> UIhUISubsystem::ScreenClass(EIhScreen Screen) const
{
	const UIhUISettings* S = UIhUISettings::Get();
	const TSoftClassPtr<UIhActivatableScreen>* Soft = nullptr;
	switch (Screen)
	{
	case EIhScreen::Hud: Soft = &S->HudScreenClass; break;
	case EIhScreen::Wheel: Soft = &S->WheelScreenClass; break;
	case EIhScreen::Notebook: Soft = &S->NotebookScreenClass; break;
	case EIhScreen::LifeOverview: Soft = &S->LifeOverviewScreenClass; break;
	case EIhScreen::Death: Soft = &S->DeathScreenClass; break;
	case EIhScreen::TimeSkip: Soft = &S->TimeSkipScreenClass; break;
	case EIhScreen::Rebirth: Soft = &S->RebirthScreenClass; break;
	case EIhScreen::Achievements: Soft = &S->AchievementsScreenClass; break;
	case EIhScreen::Settings: Soft = &S->SettingsScreenClass; break;
	}
	if (!Soft || Soft->IsNull() || !FPackageName::DoesPackageExist(Soft->ToSoftObjectPath().GetLongPackageName()))
	{
		return nullptr;
	}
	return Soft->LoadSynchronous();
}

UIhActivatableScreen* UIhUISubsystem::GetOpenScreen(EIhScreen Screen) const
{
	const TObjectPtr<UIhActivatableScreen>* Found = OpenScreens.Find(Screen);
	UIhActivatableScreen* Widget = Found ? Found->Get() : nullptr;
	return Widget && Widget->IsActivated() ? Widget : nullptr;
}

UIhActivatableScreen* UIhUISubsystem::OpenScreen(EIhScreen Screen)
{
	if (UIhActivatableScreen* Open = GetOpenScreen(Screen))
	{
		return Open;
	}
	EnsureLayout();
	if (!PrimaryLayout)
	{
		return nullptr;
	}
	TSubclassOf<UIhActivatableScreen> Class = ScreenClass(Screen);
	if (!Class)
	{
		return nullptr;
	}
	EIhUILayer Layer = EIhUILayer::Menu;
	switch (Screen)
	{
	case EIhScreen::Hud: Layer = EIhUILayer::Game; break;
	case EIhScreen::Wheel:
	case EIhScreen::Notebook:
	case EIhScreen::LifeOverview: Layer = EIhUILayer::GameMenu; break;
	default: Layer = EIhUILayer::Menu; break;
	}
	UIhActivatableScreen* Widget = Cast<UIhActivatableScreen>(PrimaryLayout->PushScreen(Layer, Class));
	if (Widget)
	{
		OpenScreens.Add(Screen, Widget);
	}
	return Widget;
}

void UIhUISubsystem::CloseScreen(EIhScreen Screen)
{
	if (UIhActivatableScreen* Open = GetOpenScreen(Screen))
	{
		Open->DeactivateWidget();
	}
	OpenScreens.Remove(Screen);
}

void UIhUISubsystem::ToggleScreen(EIhScreen Screen)
{
	if (GetOpenScreen(Screen))
	{
		CloseScreen(Screen);
	}
	else
	{
		OpenScreen(Screen);
	}
}

void UIhUISubsystem::InstallInput(APlayerController* Owner)
{
	RemoveInput();
	if (!Owner || !UIhUISettings::Get()->bAddInputMappingContext)
	{
		return;
	}
	ULocalPlayer* LP = Owner->GetLocalPlayer();
	UEnhancedInputLocalPlayerSubsystem* EI = LP ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LP) : nullptr;
	if (!EI)
	{
		return;
	}
	auto MakeAction = [this](const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* A = NewObject<UInputAction>(this, Name);
		A->ValueType = Type;
		InputActions.Add(A);
		return A;
	};

	// Always on (priority 1, above Slice's 0): Notebook and Life overview.
	// Slice owns the speed keys, camera, click, Esc and Enter.
	InputContext = NewObject<UInputMappingContext>(this, TEXT("IMC_ItsHistoryUI"));
	UInputAction* Notebook = MakeAction(TEXT("IA_UI_Notebook"), EInputActionValueType::Boolean);
	InputContext->MapKey(Notebook, EKeys::N);
	InputContext->MapKey(Notebook, EKeys::Gamepad_Special_Left); // View
	UInputAction* Overview = MakeAction(TEXT("IA_UI_LifeOverview"), EInputActionValueType::Boolean);
	InputContext->MapKey(Overview, EKeys::Tab);
	InputContext->MapKey(Overview, EKeys::Gamepad_Special_Right); // Menu

	// Only while the wheel is up: confirm, cancel and the stick.
	WheelInputContext = NewObject<UInputMappingContext>(this, TEXT("IMC_ItsHistoryUI_Wheel"));
	UInputAction* Confirm = MakeAction(TEXT("IA_UI_WheelConfirm"), EInputActionValueType::Boolean);
	WheelInputContext->MapKey(Confirm, EKeys::Gamepad_FaceButton_Bottom);
	WheelInputContext->MapKey(Confirm, EKeys::Enter);
	WheelInputContext->MapKey(Confirm, EKeys::SpaceBar);
	UInputAction* Cancel = MakeAction(TEXT("IA_UI_WheelCancel"), EInputActionValueType::Boolean);
	WheelInputContext->MapKey(Cancel, EKeys::Gamepad_FaceButton_Right);
	WheelInputContext->MapKey(Cancel, EKeys::Escape);
	UInputAction* Stick = MakeAction(TEXT("IA_UI_WheelStick"), EInputActionValueType::Axis2D);
	WheelInputContext->MapKey(Stick, EKeys::Gamepad_Left2D);

	UIInput = NewObject<UEnhancedInputComponent>(Owner, TEXT("IhUIInput"));
	UIInput->RegisterComponent();
	UIInput->BindAction(Notebook, ETriggerEvent::Started, this, &UIhUISubsystem::OnNotebookAction);
	UIInput->BindAction(Overview, ETriggerEvent::Started, this, &UIhUISubsystem::OnLifeOverviewAction);
	UIInput->BindAction(Confirm, ETriggerEvent::Started, this, &UIhUISubsystem::OnWheelConfirmAction);
	UIInput->BindAction(Cancel, ETriggerEvent::Started, this, &UIhUISubsystem::OnWheelCancelAction);
	UIInput->BindAction(Stick, ETriggerEvent::Triggered, this, &UIhUISubsystem::OnWheelStickAction);
	UIInput->BindAction(Stick, ETriggerEvent::Completed, this, &UIhUISubsystem::OnWheelStickAction);
	Owner->PushInputComponent(UIInput);

	EI->AddMappingContext(InputContext, UIhUISettings::Get()->InputMappingPriority);
	InputOwner = Owner;
}

void UIhUISubsystem::SetWheelInputActive(bool bActive)
{
	APlayerController* PC = InputOwner.Get();
	ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
	UEnhancedInputLocalPlayerSubsystem* EI = LP ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LP) : nullptr;
	if (!EI || !WheelInputContext)
	{
		return;
	}
	if (bActive)
	{
		EI->AddMappingContext(WheelInputContext, UIhUISettings::Get()->InputMappingPriority);
	}
	else
	{
		EI->RemoveMappingContext(WheelInputContext);
	}
}

void UIhUISubsystem::RemoveInput()
{
	if (APlayerController* PC = InputOwner.Get())
	{
		ULocalPlayer* LP = PC->GetLocalPlayer();
		if (UEnhancedInputLocalPlayerSubsystem* EI = LP ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LP) : nullptr)
		{
			if (InputContext)
			{
				EI->RemoveMappingContext(InputContext);
			}
			if (WheelInputContext)
			{
				EI->RemoveMappingContext(WheelInputContext);
			}
		}
		if (UIInput)
		{
			PC->PopInputComponent(UIInput);
			UIInput->DestroyComponent();
		}
	}
	UIInput = nullptr;
	InputContext = nullptr;
	WheelInputContext = nullptr;
	InputActions.Reset();
	InputOwner.Reset();
}

void UIhUISubsystem::OnNotebookAction(const FInputActionValue& /*Value*/)
{
	if (SimSubsystem && SimSubsystem->GetPhase() == EIHPhase::Living)
	{
		ToggleScreen(EIhScreen::Notebook);
	}
}

void UIhUISubsystem::OnLifeOverviewAction(const FInputActionValue& /*Value*/)
{
	if (SimSubsystem && SimSubsystem->GetPhase() == EIHPhase::Living)
	{
		ToggleScreen(EIhScreen::LifeOverview);
	}
}

void UIhUISubsystem::OnWheelConfirmAction(const FInputActionValue& /*Value*/)
{
	if (UIhWheelScreen* Wheel = Cast<UIhWheelScreen>(GetOpenScreen(EIhScreen::Wheel)))
	{
		Wheel->ConfirmHovered();
	}
}

void UIhUISubsystem::OnWheelCancelAction(const FInputActionValue& /*Value*/)
{
	if (UIhWheelScreen* Wheel = Cast<UIhWheelScreen>(GetOpenScreen(EIhScreen::Wheel)))
	{
		Wheel->Cancel();
	}
}

void UIhUISubsystem::OnWheelStickAction(const FInputActionValue& Value)
{
	if (UIhWheelScreen* Wheel = Cast<UIhWheelScreen>(GetOpenScreen(EIhScreen::Wheel)))
	{
		Wheel->SetStick(Value.Get<FVector2D>());
	}
}

#undef LOCTEXT_NAMESPACE
