#include "IhUISubsystem.h"

#include "Algo/Reverse.h"
#include "Blueprint/UserWidget.h"
#include "CommonGameViewportClient.h"
#include "CommonInputSettings.h"
#include "ICommonInputModule.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "HAL/PlatformTime.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "IHBuildingActor.h"
#include "IHCharacter.h"
#include "IHPlayerController.h"
#include "IHTownDirector.h"
#include "IHSettings.h"
#include "IHSimSubsystem.h"
#include "IhAccessibilitySettings.h"
#include "IhActivatableScreen.h"
#include "IhPrimaryLayout.h"
#include "Widgets/CommonActivatableWidgetContainer.h"
#include "IhScreens.h"
#include "IhBuildBuyScreen.h"
#include "IhBuildBridge.h"
#include "IhGameplayBridge.h"
#include "IHBuildSubsystem.h"
#include "IhSpeechBridge.h"
#include "IHNpcLife.h"
#include "IHCinematicsSubsystem.h"
#include "IhGameplayCardScreen.h"
#include "IhDayScreen.h"
#include "IHGameplaySubsystem.h"
#include "IhUIConverters.h"
#include "IhUISettings.h"
#include "IhUIText.h"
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

// Kinship from the views' Mother/Father ids, for IsCloseKin (ih::World::closeKin).
struct FIhKinInfo
{
	int32 Id = INDEX_NONE;
	int32 Mother = INDEX_NONE;
	int32 Father = INDEX_NONE;
	TArray<int32> Ancestors;    // parents, grandparents, great-grandparents
	TArray<int32> Grandparents; // for first cousins
};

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

	// Facts about the soul itself (achievements, reincarnations): the player's
	// own bookkeeping, never town news.
	static bool IsMetaFact(const FIHFactView& F)
	{
		return F.KindName == TEXT("Achievement") || F.KindName == TEXT("Reincarnation");
	}

	// A gap headline the UI may show: never conception, omens (the Notebook's),
	// the soul's own bookkeeping or intimate wording. Also Cinematics' headline
	// filter, so a headline the UI won't show gets no card or counter pause.
	static bool IsShowableHeadline(const FIHFactView& F)
	{
		return !IsConception(F) && !IsOmen(F) && !IsMetaFact(F) && !IhUI::IsIntimate(F.Text);
	}

	// Kinds the whole town hears of (records at the town hall, the newspaper,
	// what anyone can see), so the character could plausibly know them.
	static bool IsPublicKind(const FIHFactView& F)
	{
		return F.KindName == TEXT("Wedding") || F.KindName == TEXT("Death") || F.KindName == TEXT("Building")
			|| F.KindName == TEXT("Town");
	}

	// The method taken out of one past self's suicide wherever its exact death
	// phrase appears ("<Name> died (<Cause>) at <Age>"). The age in the sim's
	// text is int(age in years); the view's float may round across a birthday,
	// so a neighbouring age is accepted only when the float sits on the edge.
	static FString WithoutSuicideOf(const FString& Text, const FIhSuicideSelf& Self, int32 Year)
	{
		if (Self.Name.IsEmpty() || Self.Cause.IsEmpty() || (Year != INDEX_NONE && Year < Self.DeathYear))
		{
			return Text; // written before that death: it can't be about it
		}
		const int32 Age = FMath::FloorToInt(Self.AgeYears);
		const float Frac = Self.AgeYears - float(Age);
		FString Out = IhUI::WithoutSuicideMethodOf(Text, Self.Name, Self.Cause, Age);
		if (Frac < 0.01f)
		{
			Out = IhUI::WithoutSuicideMethodOf(Out, Self.Name, Self.Cause, Age - 1);
		}
		if (Frac > 0.99f)
		{
			Out = IhUI::WithoutSuicideMethodOf(Out, Self.Name, Self.Cause, Age + 1);
		}
		return Out;
	}

	// The wheel's topic pages: 8 ink and 2 pencil topics at most (10 wedges),
	// as Libs/UI kInkTopicsPerPage / kGatedTopicsPerPage.
	static constexpr int32 InkTopicsPerPage = 8;
	static constexpr int32 GatedTopicsPerPage = 2;
	static constexpr int32 MaxGatedTopics = 6; // Libs/UI kMaxGatedTopics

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
	// The UI's words (Libs/UI/Strings), before any view model is built.
	IhUI::LoadUiText();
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
	if (!Theme)
	{
		// No DA_IH_UITheme yet: the code tokens, and fonts found by UIhUITheme::MakeFont.
		Theme = NewObject<UIhUITheme>(this, TEXT("IhUITheme_CodeDefaults"), RF_Transient);
	}

	UIhAccessibilitySettings* Access = GetMutableDefault<UIhAccessibilitySettings>();
	AccessibilityHandle = Access->OnChanged.AddUObject(this, &UIhUISubsystem::HandleAccessibilityChanged);
	Access->Apply();

	BindSimDelegates();
	MenuCoverTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UIhUISubsystem::TickMenuCover), 0.1f);
	// The gameplay layer (stance, beats, dawn cards, mood, pacing) when it runs.
	GameplayBridge = NewObject<UIhGameplayBridge>(this);
	GameplayBridge->Start(this, Collection.InitializeDependency<UIHGameplaySubsystem>());
	// The Build studio's build mode: OnBuildModeChanged opens the build-buy screen.
	BuildBridge = NewObject<UIhBuildBridge>(this);
	BuildBridge->Start(this, Collection.InitializeDependency<UIHBuildSubsystem>());
	// NPC life's speech for the HUD's bubbles.
	SpeechBridge = NewObject<UIhSpeechBridge>(this);
	SpeechBridge->Start(Collection.InitializeDependency<UIHNpcLife>());
	if (SimSubsystem && SimSubsystem->HasRun())
	{
		BeginLife();
		RefreshAll();
	}
}

void UIhUISubsystem::Deinitialize()
{
	GetMutableDefault<UIhAccessibilitySettings>()->OnChanged.Remove(AccessibilityHandle);
	FTSTicker::GetCoreTicker().RemoveTicker(MenuCoverTicker);
	MenuCoverTicker.Reset();
	RemoveInput();
	if (GameplayBridge)
	{
		GameplayBridge->Stop();
		GameplayBridge = nullptr;
	}
	if (BuildBridge)
	{
		BuildBridge->Stop();
		BuildBridge = nullptr;
	}
	if (SpeechBridge)
	{
		SpeechBridge->Stop();
		SpeechBridge = nullptr;
	}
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
	S->OnBirthChoiceRequested.AddUniqueDynamic(this, &UIhUISubsystem::HandleBirthChoiceRequested);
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
	S->OnBirthChoiceRequested.RemoveAll(this);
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
	// Intimacy is off-screen: conception facts are never news. Achievements and
	// reincarnations are the soul's own bookkeeping (toasts, Notebook), not news.
	if (IsConception(Fact) || IsMetaFact(Fact))
	{
		return;
	}
	// The ticker is what the character could plausibly know: things they took
	// part in or caused, and big public events (weddings, deaths, buildings,
	// town news) that the town hall, the newspaper or the street would carry.
	// Private news about strangers stays out, however significant.
	const bool bKnowable = Fact.bInvolvesPlayer || Fact.bCausedByPlayer || (IsPublicKind(Fact) && Fact.Significance >= 0.5f);
	if (bKnowable)
	{
		FIHFactView Shown = Fact;
		Shown.Text = ShownString(Fact.Text, INDEX_NONE, Fact.Year);
		OnNews.Broadcast(Shown);
	}
}

void UIhUISubsystem::ShowBriefNews(const FString& Text)
{
	if (Text.IsEmpty() || !SimSubsystem)
	{
		return;
	}
	FIHFactView Shown;
	Shown.Year = SimSubsystem->GetDate().Year;
	Shown.Text = IhUI::SafeString(Text);
	Shown.bInvolvesPlayer = true;
	OnNews.Broadcast(Shown);
}

void UIhUISubsystem::HandleAchievement(const FString& Achievement)
{
	OnAchievementShown.Broadcast(IhUI::MakeAchievement(Achievement, true));
	AutoPauseForImportantEvent();
}

void UIhUISubsystem::HandleSpeedChanged(EIHSpeed Speed)
{
	if (Speed != EIHSpeed::Paused)
	{
		bAutoPaused = false; // the player chose a speed: nothing of ours to give back
	}
	RebuildHud();
}

void UIhUISubsystem::HandleVerbDone(const FIHVerbOption& Verb, const FIHVerbResult& Result)
{
	// Records (ReadRecord, VisitHeadstone) and stories (HearStory) carry sim
	// text: a death record or headstone is about its Subject, matched by id.
	int32 AboutPerson = INDEX_NONE;
	int32 Year = INDEX_NONE;
	FIHRecordView Record;
	if (Verb.Record >= 0 && SimSubsystem && SimSubsystem->GetRecord(Verb.Record, Record))
	{
		AboutPerson = Record.Subject;
		Year = Record.YearWritten;
	}
	// UI-26: a record this life read goes to the Notebook's Finds (latest last).
	if (Result.bSuccess && Verb.Record >= 0 && (Verb.Verb == EIHVerb::ReadRecord || Verb.Verb == EIHVerb::VisitHeadstone))
	{
		ReadRecordIds.Remove(Verb.Record);
		ReadRecordIds.Add(Verb.Record);
	}
	FIHVerbResult Safe = Result;
	Safe.Message = ShownText(Result.Message.ToString(), AboutPerson, Year);
	Safe.StoryText = ShownString(Result.StoryText, AboutPerson, Year);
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
	// UI-26: a new life has read nothing and felt nothing yet.
	// (Boot -> Living too: the sim's own StartNewRun, e.g. `ih.newrun`, broadcasts only that.)
	if (NewPhase == EIHPhase::TimeSkip || NewPhase == EIHPhase::Boot || NewPhase == EIHPhase::Ended || OldPhase == EIHPhase::Boot)
	{
		ResetLifeFinds();
	}
	if (NewPhase != EIHPhase::Living && GameplayBridge)
	{
		// Gameplay drops its moments when the life ends: so do its cards.
		GameplayBridge->ClearQueue();
	}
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
			// A new life never starts paused by an auto-pause from the last one.
			if (bAutoPaused && SimSubsystem)
			{
				if (PauseCount > 0)
				{
					// A pausing screen is still open: hand our saved speed to it, so
					// closing it resumes the new life instead of leaving it paused.
					SpeedBeforePause = SpeedBeforeAutoPause;
				}
				else if (SimSubsystem->GetSpeed() == EIHSpeed::Paused)
				{
					SimSubsystem->SetSpeed(SpeedBeforeAutoPause);
				}
			}
			bAutoPaused = false;
		}
		EnsureLayout();
		RefreshAll();
		// Also here, so a preview (ih.cine.preview) before the first death honours it.
		PushReduceMotionToCinematics();
		break;

	case EIHPhase::Dying:
		// Before the time-skip starts (Cinematics takes the view when Dying ends).
		PushReduceMotionToCinematics();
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

void UIhUISubsystem::HandleBirthChoiceRequested(const TArray<FIHBirthChoiceView>& Choices)
{
	// The time-skip card shows the choice. With no card to show it on (no
	// layout, or auto screens off and nobody listening), fate decides so the
	// game never waits on a question nobody can see.
	UIhTimeSkipScreen* Screen = Cast<UIhTimeSkipScreen>(GetOpenScreen(EIhScreen::TimeSkip));
	if (!Screen && UIhUISettings::Get()->bAutoScreens)
	{
		Screen = Cast<UIhTimeSkipScreen>(OpenScreen(EIhScreen::TimeSkip));
	}
	if (Screen)
	{
		Screen->ShowBirthChoices(Choices);
	}
	OnBirthChoice.Broadcast(Choices);
	if (!Screen && !OnBirthChoice.IsBound() && SimSubsystem)
	{
		UE_LOG(LogItsHistoryUI, Warning, TEXT("Birth choice unlocked but no time-skip screen is up; leaving it to fate."));
		SimSubsystem->ChooseBirth(-1);
	}
}

TArray<FIHBirthChoiceView> UIhUISubsystem::GetBirthChoices() const
{
	return SimSubsystem ? SimSubsystem->GetBirthChoices() : TArray<FIHBirthChoiceView>();
}

bool UIhUISubsystem::IsAwaitingBirthChoice() const
{
	return SimSubsystem && SimSubsystem->IsAwaitingBirthChoice();
}

void UIhUISubsystem::ChooseBirth(int32 Index)
{
	if (SimSubsystem)
	{
		SimSubsystem->ChooseBirth(Index);
	}
}

// --- life beats --------------------------------------------------------------------

FString UIhUISubsystem::ShownString(const FString& SimText, int32 AboutPerson, int32 Year) const
{
	using namespace IhUISubsystemImpl;
	FString Out = SimText;
	// Past selves who died by suicide: exact name, cause and age only.
	for (const FIhSuicideSelf& Self : SuicidePastSelves)
	{
		Out = WithoutSuicideOf(Out, Self, Year);
	}
	if (SimSubsystem)
	{
		// The life that just ended, before BuildDeath has recorded it.
		const FIHLifeView& Last = SimSubsystem->GetLastLife();
		if (Last.DeathKind == EIHDeathKind::Suicide && Last.Person >= 0)
		{
			FIhSuicideSelf Self;
			Self.PersonId = Last.Person;
			Self.Name = Last.Name;
			Self.Cause = Last.CauseOfDeath;
			Self.AgeYears = Last.AgeYears;
			Out = WithoutSuicideOf(Out, Self, INDEX_NONE);
		}
		// Known by id (a record's Subject): if they died by suicide, their death
		// phrase loses its cause, whatever it says.
		FIHPersonView About;
		if (AboutPerson >= 0 && SimSubsystem->GetPerson(AboutPerson, About) && About.DeathKind == EIHDeathKind::Suicide)
		{
			Out = IhUI::WithoutSuicideMethodIfPresent(Out, About.FullName());
		}
	}
	return IhUI::SafeString(Out);
}

FText UIhUISubsystem::ShownText(const FString& SimText, int32 AboutPerson, int32 Year) const
{
	return FText::FromString(ShownString(SimText, AboutPerson, Year));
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
	if (D.bSuicide && Life.Person >= 0 && !SuicidePastSelves.ContainsByPredicate([&](const FIhSuicideSelf& S) { return S.PersonId == Life.Person; }))
	{
		FIhSuicideSelf& Self = SuicidePastSelves.AddDefaulted_GetRef();
		Self.PersonId = Life.Person;
		Self.Name = Life.Name;
		Self.Cause = Life.CauseOfDeath;
		Self.AgeYears = Life.AgeYears;
		Self.DeathYear = D.DeathYear;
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
		// Omens belong to the Notebook, never the headlines; nor the soul's own bookkeeping.
		if (IsShowableHeadline(F))
		{
			FIHFactView Shown = F;
			Shown.Text = ShownString(F.Text, INDEX_NONE, F.Year);
			Top.Add(Shown);
		}
	}
	for (const FIHFactView& F : Top)
	{
		FIhHeadlineVM& H = T.AllowedHeadlines.AddDefaulted_GetRef();
		H.FactId = F.Id;
		H.Year = F.Year;
		H.Text = FText::FromString(F.Text);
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

void UIhUISubsystem::MakeKinInfo(const FIHPersonView& P, FIhKinInfo& Out) const
{
	Out = FIhKinInfo();
	Out.Id = P.Id;
	Out.Mother = P.Mother;
	Out.Father = P.Father;
	// Three generations up, as ih::World::isDescendantOf(.., 3) in closeKin.
	TArray<int32> Level = {P.Mother, P.Father};
	for (int32 Depth = 1; Depth <= 3 && Level.Num() > 0; ++Depth)
	{
		TArray<int32> Next;
		for (int32 Id : Level)
		{
			if (Id < 0)
			{
				continue;
			}
			Out.Ancestors.AddUnique(Id);
			if (Depth == 2)
			{
				Out.Grandparents.AddUnique(Id);
			}
			FIHPersonView A;
			if (Depth < 3 && SimSubsystem && SimSubsystem->GetPerson(Id, A))
			{
				Next.Add(A.Mother);
				Next.Add(A.Father);
			}
		}
		Level = MoveTemp(Next);
	}
}

bool UIhUISubsystem::IsCloseKin(const FIhKinInfo& A, const FIhKinInfo& B) const
{
	if (A.Id < 0 || B.Id < 0)
	{
		return false;
	}
	if (A.Id == B.Id)
	{
		return true;
	}
	// Parent or child.
	if (A.Mother == B.Id || A.Father == B.Id || B.Mother == A.Id || B.Father == A.Id)
	{
		return true;
	}
	// Siblings and half-siblings: a shared parent.
	if ((A.Mother >= 0 && A.Mother == B.Mother) || (A.Father >= 0 && A.Father == B.Father))
	{
		return true;
	}
	// Grandparent / grandchild and great-.
	if (A.Ancestors.Contains(B.Id) || B.Ancestors.Contains(A.Id))
	{
		return true;
	}
	// First cousins share a grandparent.
	for (int32 G : A.Grandparents)
	{
		if (B.Grandparents.Contains(G))
		{
			return true;
		}
	}
	return false;
}

bool UIhUISubsystem::RomanceAllowed(const FIHPersonView& P, const FIHLifeView& Life, const FIhKinInfo* PlayerKin) const
{
	// No romance with minors: both Adult or older (the contract offers Flirt
	// from Adolescent; the UI doesn't).
	if (P.Stage < EIHLifeStage::Adult || Life.Stage < EIHLifeStage::Adult || Life.Person < 0 || P.Id == Life.Person)
	{
		return false;
	}
	// No romance with close kin.
	FIhKinInfo Local;
	if (!PlayerKin)
	{
		FIHPersonView Self;
		if (!SimSubsystem || !SimSubsystem->GetPerson(Life.Person, Self))
		{
			return false; // can't tell: say no
		}
		MakeKinInfo(Self, Local);
		PlayerKin = &Local;
	}
	FIhKinInfo Them;
	MakeKinInfo(P, Them);
	return !IsCloseKin(*PlayerKin, Them);
}

FIhPersonVM UIhUISubsystem::MakePerson(const FIHPersonView& P, const FIHLifeView& Life, const FIhKinInfo* PlayerKin) const
{
	using namespace IhUISubsystemImpl;
	FIhKinInfo Local;
	if (!PlayerKin)
	{
		FIHPersonView Self;
		if (SimSubsystem && Life.Person >= 0 && SimSubsystem->GetPerson(Life.Person, Self))
		{
			MakeKinInfo(Self, Local);
			PlayerKin = &Local;
		}
	}
	FIhPersonVM Out;
	Out.PersonId = P.Id;
	Out.Name = FText::FromString(P.FullName());
	Out.Age = FMath::FloorToInt(P.AgeYears);
	Out.bKnown = P.Familiarity > 0.f;
	Out.Affinity = P.AffinityFromPlayer;
	Out.Familiarity = P.Familiarity;
	// No romance shown with minors (either side) or close kin.
	Out.Romance = PlayerKin && RomanceAllowed(P, Life, PlayerKin) ? P.RomanceToPlayer : 0.f;
	Out.Closeness = P.Familiarity * FMath::Abs(P.AffinityFromPlayer);
	// Kin from the views' parent ids; otherwise by feeling. IH_UI_USE_RAW_SIM
	// gives the full labels (crush, ...).
	const bool bParent = PlayerKin && (PlayerKin->Mother == P.Id || PlayerKin->Father == P.Id);
	const bool bChild = Life.Person >= 0 && (P.Mother == Life.Person || P.Father == Life.Person);
	const bool bSibling = PlayerKin
		&& ((PlayerKin->Mother >= 0 && PlayerKin->Mother == P.Mother) || (PlayerKin->Father >= 0 && PlayerKin->Father == P.Father));
	if (Life.Partner == P.Id)
	{
		Out.Relation = EIhRelation::Partner;
	}
	else if (bParent)
	{
		Out.Relation = EIhRelation::Parent;
	}
	else if (bChild)
	{
		Out.Relation = EIhRelation::Child;
	}
	else if (bSibling)
	{
		Out.Relation = EIhRelation::Sibling;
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
		N.Need = static_cast<EIhUINeed>(i);
		N.Label = NeedLabels[i];
		N.Value = Needs[i];
		N.bCritical = Needs[i] < 0.2f;
		N.Tint = N.bCritical ? Pal.Danger : (Needs[i] < 0.45f ? Pal.Warning : Pal.Good);
		H.bAnyNeedCritical |= N.bCritical && bHasNeeds;
	}
	H.bHasNeeds = bHasNeeds;
	FIhKinInfo PlayerKin;
	FIHPersonView Self;
	const bool bHaveSelf = NearbyPeople.Num() > 0 && Life.Person >= 0 && SimSubsystem->GetPerson(Life.Person, Self);
	if (bHaveSelf)
	{
		MakeKinInfo(Self, PlayerKin);
	}
	for (int32 Id : NearbyPeople)
	{
		FIHPersonView P;
		if (Id != Life.Person && SimSubsystem->GetPerson(Id, P) && P.bAlive)
		{
			const FIhPersonVM VM = MakePerson(P, Life, bHaveSelf ? &PlayerKin : nullptr);
			if (VM.bHasEcho && !H.bEchoNearby)
			{
				H.EchoNote = VM.EchoNote; // the nearest echo speaks
			}
			H.bEchoNearby |= VM.bHasEcho;
			H.Nearby.Add(VM);
		}
	}
	if (!H.bEchoNearby && !NearbyPlaceEcho.IsEmpty())
	{
		H.bEchoNearby = true;
		H.EchoNote = NearbyPlaceEcho;
	}
	H.Omens = OmenMeter;
	H.bHasOmenToast = bOmenToast;
	H.OmenToast = OmenToast;
	if (GameplayBridge)
	{
		GameplayBridge->FillHud(H);
	}

	// A new chapter of the same life (not a new life: rebirth has its own screen).
	const bool bNewChapter = H.bValid && HudStagePerson == Life.Person && Life.Stage != HudStage
		&& SimSubsystem->GetPhase() == EIHPhase::Living;
	HudStagePerson = H.bValid ? Life.Person : INDEX_NONE;
	HudStage = Life.Stage;

	LastHud = H;
	HudViewModel->SetFromVM(LastHud);
	OnHudChanged.Broadcast(LastHud);
	if (bNewChapter && GameplayBridge)
	{
		GameplayBridge->ShowChapter(Life.Stage);
	}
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
	// GPL-14: a played day is a year, so a weekday means nothing; the clock shows the time only.
	HudViewModel->SetTimeText(LastHud.TimeOfDay);
	RefreshGameplayHud();
}

void UIhUISubsystem::RefreshGameplayHud()
{
	if (!GameplayBridge || !GameplayBridge->IsRunning() || !SimSubsystem || SimSubsystem->GetPhase() != EIHPhase::Living)
	{
		return;
	}
	float In[6];
	bool bNeedsChanged = false;
	const bool bChanged = GameplayBridge->Poll(In, bNeedsChanged);
	if (bNeedsChanged)
	{
		for (int32 i = 0; i < 6; ++i)
		{
			Needs[i] = In[i];
		}
		bHasNeeds = true;
	}
	if (bChanged || bNeedsChanged)
	{
		RebuildHud();
	}
}

bool UIhUISubsystem::OpenDareConfirm(FName DareId)
{
	return GameplayBridge && SimSubsystem && SimSubsystem->GetPhase() == EIHPhase::Living && GameplayBridge->OpenDareConfirm(DareId);
}

bool UIhUISubsystem::IsLivingForGameplay() const
{
	return GameplayBridge && GameplayBridge->IsRunning() && SimSubsystem && SimSubsystem->GetPhase() == EIHPhase::Living;
}

void UIhUISubsystem::ResetLifeFinds()
{
	FeltHomeIds.Reset();
	ReadRecordIds.Reset();
}

FIhFindsVM UIhUISubsystem::GetFinds() const
{
	std::vector<ih::ui::FindInput> Records;
	std::vector<ih::ui::FoundHomeInput> Homes;
	const bool bReadable = SimSubsystem && SimSubsystem->GetPhase() != EIHPhase::TimeSkip;
	if (bReadable)
	{
		TArray<FIHRecordView> ReadViews;
#if IH_UI_SIM_READ_RECORDS
		ReadViews = SimSubsystem->GetReadRecords(); // newest first
#else
		for (int32 i = ReadRecordIds.Num() - 1; i >= 0; --i)
		{
			FIHRecordView R;
			if (SimSubsystem->GetRecord(ReadRecordIds[i], R))
			{
				ReadViews.Add(R);
			}
		}
#endif
		for (int32 i = 0; i < ReadViews.Num(); ++i)
		{
			const FIHRecordView& R = ReadViews[i];
			ih::ui::FindInput In;
			In.id = R.Id;
			In.kind = static_cast<ih::ui::FindKind>(FMath::Min(static_cast<int32>(R.Kind), static_cast<int32>(ih::ui::FindKind::Will)));
			// ShownString: a suicide's method out (by subject id, past selves), the content rule.
			In.title = IhUI::ToUtf8(ShownString(R.Title, R.Subject, R.YearWritten));
			In.text = IhUI::ToUtf8(ShownString(R.Text, R.Subject, R.YearWritten));
			In.yearWritten = R.YearWritten;
			FIHBuildingView Where;
			if (R.Location >= 0 && SimSubsystem->GetBuilding(R.Location, Where))
			{
				In.place = IhUI::ToUtf8(Where.Name);
			}
			In.condition = R.Condition;
			In.echo = R.bEcho;
			In.readOrder = ReadViews.Num() - i;
			Records.push_back(In);
		}
		for (int32 i = 0; i < FeltHomeIds.Num(); ++i)
		{
			FIHBuildingView B;
			if (SimSubsystem->GetBuilding(FeltHomeIds[i], B) && B.bPastLifeHome)
			{
				ih::ui::FoundHomeInput H;
				H.buildingId = B.Id;
				H.name = IhUI::ToUtf8(B.Name);
				H.feltOrder = i + 1;
				Homes.push_back(H);
			}
		}
	}
	const ih::ui::FindsVM VM = ih::ui::buildFinds(Records, Homes);
	FIhFindsVM Out;
	Out.Header = IhUI::ToText(VM.header);
	Out.Empty = IhUI::ToText(VM.empty);
	Out.bEmpty = VM.isEmpty;
	Out.HomesHeader = IhUI::ToText(VM.homesHeader);
	for (const ih::ui::FindRowVM& Row : VM.finds)
	{
		FIhFindVM F;
		F.RecordId = Row.id;
		F.Heading = IhUI::ToText(Row.heading);
		F.Title = IhUI::ToText(Row.title);
		std::string Joined;
		for (size_t l = 0; l < Row.lines.size(); ++l)
		{
			Joined += (l ? "\n" : "") + Row.lines[l];
		}
		F.Body = IhUI::ToText(Joined);
		F.Meta = IhUI::ToText(Row.meta);
		F.Wear = IhUI::ToText(Row.wear);
		F.bEcho = Row.echo;
		F.EchoLine = IhUI::ToText(Row.echoLine);
		Out.Finds.Add(F);
	}
	for (const ih::ui::FoundHomeRowVM& Row : VM.homes)
	{
		FIhFoundHomeVM H;
		H.BuildingId = Row.buildingId;
		H.Name = IhUI::ToText(Row.name);
		H.Line = IhUI::ToText(Row.line);
		Out.Homes.Add(H);
	}
	return Out;
}

FIhDayPlanVM UIhUISubsystem::GetDayPlan() const
{
	if (!IsLivingForGameplay())
	{
		return FIhDayPlanVM();
	}
	return GameplayBridge->BuildDayPlan();
}

bool UIhUISubsystem::PlanActivity(FName ActivityId)
{
	const bool bDone = IsLivingForGameplay() && GameplayBridge->PlanActivity(ActivityId);
	if (bDone)
	{
		RefreshGameplayHud();
	}
	return bDone;
}

bool UIhUISubsystem::CancelPlanned(int32 Index)
{
	const bool bDone = IsLivingForGameplay() && GameplayBridge->CancelPlanned(Index);
	if (bDone)
	{
		RefreshGameplayHud();
	}
	return bDone;
}

void UIhUISubsystem::SetAutopilot(bool bOn)
{
	if (IsLivingForGameplay())
	{
		GameplayBridge->SetAutopilot(bOn);
		RefreshGameplayHud();
	}
}

bool UIhUISubsystem::SetHabit(FName HabitId, bool bOn)
{
	return IsLivingForGameplay() && GameplayBridge->SetHabit(HabitId, bOn);
}

bool UIhUISubsystem::SkipAhead()
{
	return GameplayBridge && GameplayBridge->SkipAhead();
}

void UIhUISubsystem::LiveOutTheYears()
{
	if (GameplayBridge)
	{
		GameplayBridge->LiveOutTheYears();
	}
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
		FIhKinInfo PlayerKin;
		FIHPersonView Self;
		const bool bHaveSelf = Life.Person >= 0 && SimSubsystem->GetPerson(Life.Person, Self);
		if (bHaveSelf)
		{
			MakeKinInfo(Self, PlayerKin);
		}
		for (int32 Id : SimSubsystem->GetLivingPeople())
		{
			FIHPersonView P;
			if (Id == Life.Person || !SimSubsystem->GetPerson(Id, P) || P.Familiarity <= 0.05f)
			{
				continue;
			}
			People.Add(MakePerson(P, Life, bHaveSelf ? &PlayerKin : nullptr));
		}
		People.StableSort([](const FIhPersonVM& A, const FIhPersonVM& B)
		{
			return A.Closeness != B.Closeness ? A.Closeness > B.Closeness : A.PersonId < B.PersonId;
		});
	}
	PeopleViewModel->SetCount(People.Num());
	PeopleViewModel->SetPeople(People);
	OnPeopleChanged.Broadcast();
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
			FIhKinInfo PlayerKin;
			FIHPersonView Self;
			const bool bHaveSelf = Life.Person >= 0 && SimSubsystem->GetPerson(Life.Person, Self);
			if (bHaveSelf)
			{
				MakeKinInfo(Self, PlayerKin);
			}
			const FIhPersonVM VM = MakePerson(P, Life, bHaveSelf ? &PlayerKin : nullptr);
			TargetId = P.Id;
			// No romance with minors or close kin: both Adult or older (the
			// contract offers Flirt from Adolescent) and not kin (parent, child,
			// sibling, grandparent, grandchild, first cousin).
			bRomanceAllowed = bHaveSelf && RomanceAllowed(P, Life, &PlayerKin);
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
			TargetName = ShownText(R.Title, R.Subject, R.YearWritten);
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
			// Topics: ink ones are said in this life's voice. The contract's
			// past-life slip is pencil, and pencil is never selectable: shown dim
			// with the reason, like every other thing only the player remembers.
			FIhWheelTopicVM T;
			T.FactId = O.Fact;
			T.Option = O;
			T.Text = ShownText(O.Label.ToString());
			T.bGated = O.bPastLife;
			T.bSelectable = !O.bPastLife && O.bAvailable && !IhUI::IsIntimate(O.Label.ToString());
			T.Option.bAvailable = T.bSelectable;
			if (O.bPastLife)
			{
				T.Stamp = LOCTEXT("StampPastLife3", "PAST LIFE");
				T.Reason = LOCTEXT("SlipGated", "Only you remember this. Saying it would be a slip: find a this-life source first.");
			}
			else
			{
				T.Reason = O.Reason;
			}
			T.Tint = O.bPastLife ? Pal.PencilOnDark : Pal.InkBlueOnDark;
			Topics.Add(T);
			continue;
		}
		FIhWheelVerbVM V;
		V.Option = O;
		V.Label = ShownText(O.Label.ToString());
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
			// Libs/UI: every ink topic with its source stamp, then gated pencil
			// ones, over all of its pages (this subsystem pages the merged list).
			const ih::ui::WheelVM VM = ih::ui::buildWheel(Sim->world(), Sim->playerSoul(), Focus.Id);
			const ih::ui::Palette P = ih::ui::paletteFor(ih::ui::ColorSafePalette::Off);
			Relation = IhUI::ToText(VM.labelText);
			bEcho = VM.echo.present;
			EchoNote = IhUI::ToText(VM.echo.text);
			std::vector<ih::ui::WheelTopicVM> AllTopics = VM.topics;
			for (int Page = 1; Page < VM.topicPageCount; ++Page)
			{
				const ih::ui::WheelVM More = ih::ui::buildWheel(Sim->world(), Sim->playerSoul(), Focus.Id, Page);
				AllTopics.insert(AllTopics.end(), More.topics.begin(), More.topics.end());
			}
			for (const ih::ui::WheelTopicVM& Topic : AllTopics)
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
				if (E.bInk || Listed.Contains(E.Fact) || Gated >= MaxGatedTopics || IhUI::IsIntimate(E.Text))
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
		// Ink first, then pencil, each in the order built: the pages take
		// InkTopicsPerPage of one and GatedTopicsPerPage of the other.
		Topics.StableSort([](const FIhWheelTopicVM& A, const FIhWheelTopicVM& B) { return !A.bGated && B.bGated; });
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
	if (!(Focus == WheelTopicFocus))
	{
		WheelTopicPage = 0; // a new target starts on the first page
		WheelTopicFocus = Focus;
	}
	AllWheelTopics = MoveTemp(Topics);
	PublishWheelTopicPage();
	OnWheelChanged.Broadcast();
}

void UIhUISubsystem::PublishWheelTopicPage()
{
	using namespace IhUISubsystemImpl;
	TArray<FIhWheelTopicVM> Ink, Pencil;
	for (const FIhWheelTopicVM& T : AllWheelTopics)
	{
		(T.bGated ? Pencil : Ink).Add(T);
	}
	const int32 InkPages = FMath::DivideAndRoundUp(Ink.Num(), InkTopicsPerPage);
	const int32 PencilPages = FMath::DivideAndRoundUp(Pencil.Num(), GatedTopicsPerPage);
	const int32 PageCount = FMath::Max(1, FMath::Max(InkPages, PencilPages));
	WheelTopicPage = FMath::Clamp(WheelTopicPage, 0, PageCount - 1);
	TArray<FIhWheelTopicVM> Page;
	for (int32 i = WheelTopicPage * InkTopicsPerPage; i < Ink.Num() && i < (WheelTopicPage + 1) * InkTopicsPerPage; ++i)
	{
		Page.Add(Ink[i]);
	}
	for (int32 i = WheelTopicPage * GatedTopicsPerPage; i < Pencil.Num() && i < (WheelTopicPage + 1) * GatedTopicsPerPage; ++i)
	{
		Page.Add(Pencil[i]);
	}
	WheelViewModel->SetTopicPageCount(PageCount);
	WheelViewModel->SetTopicPage(WheelTopicPage);
	WheelViewModel->SetTopics(Page);
}

void UIhUISubsystem::SetWheelTopicPage(int32 Page)
{
	WheelTopicPage = Page;
	PublishWheelTopicPage();
	OnWheelChanged.Broadcast();
}

void UIhUISubsystem::NextWheelTopicPage()
{
	const int32 Count = FMath::Max(1, WheelViewModel->GetTopicPageCount());
	SetWheelTopicPage((WheelTopicPage + 1) % Count);
}

void UIhUISubsystem::PreviousWheelTopicPage()
{
	const int32 Count = FMath::Max(1, WheelViewModel->GetTopicPageCount());
	SetWheelTopicPage((WheelTopicPage + Count - 1) % Count);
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

void UIhUISubsystem::GetSpeakingNow(TArray<FIhSpeakingNow>& Out)
{
	Out.Reset();
	if (SpeechBridge && SimSubsystem && SimSubsystem->GetPhase() == EIHPhase::Living)
	{
		SpeechBridge->Gather(Out);
	}
	else if (SpeechBridge)
	{
		SpeechBridge->Reset();
	}
}

int32 UIhUISubsystem::GetPlayerPersonId() const
{
	return SimSubsystem ? SimSubsystem->GetPlayerPerson() : INDEX_NONE;
}

void UIhUISubsystem::StartNewRun(EIHLifePreset LifeLength, int32 Seed)
{
	if (!SimSubsystem)
	{
		return;
	}
	// Session only (never saved to settings); StartNewRun keeps it.
	SimSubsystem->SetLifePreset(LifeLength);
	// Cards of the run that ends (even one parked under the title) never show
	// in the new one; the sim goes Boot -> Living without a phase broadcast.
	if (GameplayBridge)
	{
		GameplayBridge->ClearQueue();
	}
	ResetLifeFinds();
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
	// No romance with minors or close kin, even for a Blueprint that builds its
	// options straight from GetVerbsFor rather than from our wheel view model.
	if (Verb.Verb == EIHVerb::Flirt)
	{
		if (!SimSubsystem)
		{
			return false;
		}
		const FIHLifeView Life = SimSubsystem->GetPlayerLife();
		FIHPersonView Self, Target;
		if (Life.Person < 0 || !SimSubsystem->GetPerson(Life.Person, Self) || !SimSubsystem->GetPerson(Verb.Target, Target))
		{
			return false;
		}
		FIhKinInfo PlayerKin;
		MakeKinInfo(Self, PlayerKin);
		if (!RomanceAllowed(Target, Life, &PlayerKin))
		{
			return false;
		}
	}
	// A risk shows its odds before the sim rolls (the dare confirm), never after.
	if (Verb.Verb == EIHVerb::TakeRisk && GameplayBridge)
	{
		GameplayBridge->OpenRiskConfirm(Verb);
		return true;
	}
	return PerformConfirmedVerb(Verb);
}

bool UIhUISubsystem::PerformConfirmedVerb(const FIHVerbOption& Verb)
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
	for (const FIhWheelTopicVM& T : AllWheelTopics)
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
	bHasNeeds = true;
	RebuildHud();
}

void UIhUISubsystem::SetNearbyPeople(const TArray<int32>& PersonIds)
{
	bNearbyExternal = true;
	NearbyPeople = PersonIds;
	RebuildHud();
}

void UIhUISubsystem::RefreshNearbyFromWorld()
{
	if (bNearbyExternal || !SimSubsystem || SimSubsystem->GetPhase() != EIHPhase::Living)
	{
		return;
	}
	const UGameInstance* GI = GetGameInstance();
	UWorld* World = GI ? GI->GetWorld() : nullptr;
	AIHTownDirector* Town = World ? AIHTownDirector::Get(World) : nullptr;
	const AIHCharacter* Me = Town ? Town->GetPlayerCharacter() : nullptr;
	if (!Me)
	{
		return;
	}
	const float Radius = UIhUISettings::Get()->NearbyRadiusCm;
	const FVector Here = Me->GetActorLocation();
	TArray<TPair<float, int32>> Found;
	for (TActorIterator<AIHCharacter> It(World); It; ++It)
	{
		const AIHCharacter* C = *It;
		if (C == Me || C->IsHidden() || C->GetSimId() < 0)
		{
			continue;
		}
		const float D = FVector::Dist2D(C->GetActorLocation(), Here);
		if (D <= Radius)
		{
			Found.Emplace(D, C->GetSimId());
		}
	}
#if IH_UI_NPC_PEOPLE_AT
	// QA-27: people inside a building have no visible actor (indoors hides it), but
	// the ones in the building you are at are close by: a newborn's parents asleep
	// in the same house. NPC life's plan says who is in it now. Only the nearest
	// building within reach (the one you are at), never the neighbours' through
	// walls; they count at its distance, after anyone seen in the street.
	const TArray<FIHBuildingView> Buildings = SimSubsystem->GetBuildings();
	if (UIHNpcLife* Npc = GI->GetSubsystem<UIHNpcLife>())
	{
		int32 AtBuilding = INDEX_NONE;
		float AtDist = FMath::Min(Radius, UIhUISettings::Get()->NearbyAtBuildingCm);
		for (const FIHBuildingView& B : Buildings)
		{
			const AIHBuildingActor* Actor = Town->FindBuilding(B.Id);
			const float D = Actor ? FVector::Dist2D(Actor->GetActorLocation(), Here) : TNumericLimits<float>::Max();
			if (D <= AtDist)
			{
				AtDist = D;
				AtBuilding = B.Id;
			}
		}
		if (AtBuilding != INDEX_NONE)
		{
			const int32 PlayerId = SimSubsystem->GetPlayerPerson();
			TArray<int32> Inside;
			Npc->GetPeopleAt(AtBuilding, Inside);
			for (int32 Id : Inside)
			{
				if (Id < 0 || Id == PlayerId || Found.ContainsByPredicate([Id](const TPair<float, int32>& F) { return F.Value == Id; }))
				{
					continue;
				}
				Found.Emplace(AtDist, Id);
			}
		}
	}
#endif
	Found.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B)
	{
		return A.Key != B.Key ? A.Key < B.Key : A.Value < B.Value;
	});
	TArray<int32> Ids;
	for (int32 i = 0; i < Found.Num() && Ids.Num() < 5; ++i)
	{
		Ids.Add(Found[i].Value);
	}
	// A roof a past self lived under, close by: the echo panel hums (player-only).
	FText PlaceEcho;
#if !IH_UI_NPC_PEOPLE_AT
	const TArray<FIHBuildingView> Buildings = SimSubsystem->GetBuildings();
#endif
	for (const FIHBuildingView& B : Buildings)
	{
		if (!B.bPastLifeHome)
		{
			continue;
		}
		const AIHBuildingActor* Actor = Town->FindBuilding(B.Id);
		if (Actor && FVector::Dist2D(Actor->GetActorLocation(), Here) <= Radius * 1.5f)
		{
			PlaceEcho = FText::Format(LOCTEXT("EchoPlace", "You lived at {0} once. Only you feel it."), ShownText(B.Name));
			FeltHomeIds.AddUnique(B.Id); // UI-26: the Notebook's "Houses that felt like home"
			break;
		}
	}
	if (Ids != NearbyPeople || !PlaceEcho.EqualTo(NearbyPlaceEcho))
	{
		NearbyPeople = MoveTemp(Ids);
		NearbyPlaceEcho = PlaceEcho;
		RebuildHud();
	}
}

void UIhUISubsystem::AutoPauseForImportantEvent()
{
	if (!GetDefault<UIhAccessibilitySettings>()->GetSettings().bAutoPauseOnImportant || !SimSubsystem)
	{
		return;
	}
	const EIHPhase Phase = SimSubsystem->GetPhase();
	if (Phase != EIHPhase::Living && Phase != EIHPhase::Dying)
	{
		return;
	}
	// Remember the speed we took away (a bPausesGame screen may already hold
	// it): it comes back when the next life starts (HandlePhaseChanged).
	const EIHSpeed Current = bWePaused ? SpeedBeforePause : SimSubsystem->GetSpeed();
	if (Current != EIHSpeed::Paused && !bAutoPaused)
	{
		SpeedBeforeAutoPause = Current;
		bAutoPaused = true;
	}
	if (bWePaused)
	{
		// A pausing screen gives its speed back on close; keep the clock paused instead.
		SpeedBeforePause = EIHSpeed::Paused;
	}
	SimSubsystem->SetSpeed(EIHSpeed::Paused);
}

void UIhUISubsystem::PushReduceMotionToCinematics()
{
	// Cinematics reads it at the next time-skip (no orbit, cuts under a dip to black).
	UWorld* World = GetWorld();
	if (UIHCinematicsSubsystem* Cine = World ? World->GetSubsystem<UIHCinematicsSubsystem>() : nullptr)
	{
		Cine->SetReduceMotion(GetDefault<UIhAccessibilitySettings>()->GetSettings().bReduceMotion);
		// The UI's content rules for gap headlines (a world subsystem: set again each
		// Living and Dying). A plain function: nothing to capture.
		Cine->SetHeadlineFilter([](const FIHFactView& F) { return IhUISubsystemImpl::IsShowableHeadline(F); });
	}
}

void UIhUISubsystem::HandleAccessibilityChanged()
{
	PushReduceMotionToCinematics();
	RefreshAll();
	OnAccessibilityChanged.Broadcast();
}

// --- omens -----------------------------------------------------------------------

// Gameplay's Signs as Libs/UI inputs (UI-21). False when Gameplay isn't running.
static bool GatherSignInputs(const UIhGameplayBridge* Bridge, std::vector<ih::ui::SignInput>& Out)
{
	Out.clear();
	TArray<FIHSignView> Signs;
	if (!Bridge || !Bridge->GetSigns(Signs))
	{
		return false;
	}
	for (const FIHSignView& S : Signs)
	{
		ih::ui::SignInput& In = Out.emplace_back();
		In.id = IhUI::ToUtf8(S.Id.ToString());
		In.kind = IhUI::ToUtf8(S.Kind.ToString());
		In.read = S.bRead;
		In.met = S.bMet;
		In.almanacText = S.bRead ? IhUI::ToUtf8(S.AlmanacText.ToString()) : std::string();
	}
	return true;
}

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
	// Gameplay's Signs (UI-21): the Almanac's line only once the current self has
	// read it; otherwise only where to read it. Never a Sign's kind or progress.
	std::vector<ih::ui::SignInput> SignInputs;
	if (GatherSignInputs(GameplayBridge, SignInputs))
	{
		Omens.Reset();
		for (const ih::ui::SignRowVM& R : ih::ui::buildSignRows(SignInputs))
		{
			FIhOmenVM& O = Omens.AddDefaulted_GetRef();
			O.Index = R.index;
			O.OmenId = R.id.empty() ? NAME_None : FName(IhUI::ToFString(R.id));
			O.Kind = R.kind.empty() ? NAME_None : FName(IhUI::ToFString(R.kind));
			O.Text = IhUI::ToText(R.text);
			O.Hint = IhUI::ToText(R.hint);
			O.bFulfilled = R.met;
			O.bReadInAlmanac = R.read;
		}
	}
	// Contract path: the newest Almanac record at the town hall lists this
	// life's signs (written at birth); omen facts mark them met (ApplyOmenFact).
	else if (Omens.Num() == 0 && SimSubsystem->GetPhase() != EIHPhase::TimeSkip && SimSubsystem->HasRun())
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

void UIhUISubsystem::HandleSignsChanged()
{
	bNewSigns = true;
	RefreshOmens();
	bNotebookDirty = true;
	if (bNotebookVisible)
	{
		RebuildNotebook();
	}
	RebuildHud();
}

void UIhUISubsystem::MarkSignsSeen()
{
	if (bNewSigns)
	{
		bNewSigns = false;
		bNotebookDirty = true;
		if (bNotebookVisible)
		{
			RebuildNotebook();
		}
	}
}

void UIhUISubsystem::ApplyOmenFact(const FIHFactView& Fact)
{
	// Only the player's soul's omens (the sim attributes them to the soul).
	if (!Fact.bCausedByPlayer && !Fact.bInvolvesPlayer)
	{
		return;
	}
	std::vector<ih::ui::SignInput> SignInputs;
	const bool bGated = GatherSignInputs(GameplayBridge, SignInputs);
	// With Gameplay's Signs, a sign not yet read in the Almanac shows only where it is written (UI-21).
	const FIhOmenToastVM Toast = bGated ? IhUI::MakeGatedOmenToast(Fact.Id, Fact.Text, SignInputs) : IhUI::MakeOmenToast(Fact.Id, Fact.Text);
	if (Toast.News == EIhOmenNews::None)
	{
		return;
	}
	// Contract path bookkeeping (the raw path re-reads the soul in RefreshOmens).
	bool bRepeatDealt = false;
	if (Toast.News == EIhOmenNews::Dealt)
	{
		// Gated, every unread sign of a birth reads the same: one toast per birth.
		bRepeatDealt = bGated && LastDealtOmenFact != INDEX_NONE && Fact.Id == LastDealtOmenFact + 1;
		if (LastDealtOmenFact == INDEX_NONE || Fact.Id != LastDealtOmenFact + 1)
		{
			// A new birth's signs: the last life's list is done.
			Omens.Reset();
			OmenMeter.bBirthChoiceUnlocked = false;
		}
		LastDealtOmenFact = Fact.Id;
	}
	if (!bGated && Toast.News == EIhOmenNews::Dealt && !Omens.ContainsByPredicate([&](const FIhOmenVM& O) { return O.Text.EqualTo(Toast.Text); }))
	{
		FIhOmenVM& O = Omens.AddDefaulted_GetRef();
		O.Index = Omens.Num() - 1;
		O.Text = Toast.Text;
		O.Hint = IhUI::AlmanacHint(false);
	}
	else if (Toast.News == EIhOmenNews::CameToPass && !bGated)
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
	if (bRepeatDealt)
	{
		bNotebookDirty = true;
		return;
	}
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
	// WBP_PrimaryLayout wins when it exists; otherwise the native layout builds
	// its four stacks in code, so the UI comes up with no assets at all.
	TSubclassOf<UIhPrimaryLayout> LayoutClass = UIhPrimaryLayout::StaticClass();
	const TSoftClassPtr<UIhPrimaryLayout>& Soft = UIhUISettings::Get()->PrimaryLayoutClass;
	if (!Soft.IsNull() && FPackageName::DoesPackageExist(Soft.ToSoftObjectPath().GetLongPackageName()))
	{
		if (UClass* Loaded = Soft.LoadSynchronous())
		{
			LayoutClass = Loaded;
		}
	}
	if (!CreatePrimaryLayout(PC, LayoutClass))
	{
		// Checked once per run: the placeholder HUD stays up.
		bLayoutUnavailable = true;
		UE_LOG(LogItsHistoryUI, Warning, TEXT("Could not create the UI layout (%s); the placeholder HUD stays up."), *GetNameSafe(LayoutClass));
	}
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
		ActiveScreens.Reset();
	}
	PrimaryLayout = CreateWidget<UIhPrimaryLayout>(Owner, LayoutClass);
	// New layers start uncovered: TickMenuCover decides again from scratch.
	bMenuCover = false;
	MenuCoverHoldUntil = 0.0;
	bCinematicCover = false;
	bSceneCover = false;
	if (!PrimaryLayout)
	{
		return nullptr;
	}
	if (!IsCommonUIInputRouted(this) && !bWarnedNoCommonViewport)
	{
		bWarnedNoCommonViewport = true;
		UE_LOG(LogItsHistoryUI, Warning,
			TEXT("The game viewport client is not UCommonGameViewportClient (DefaultEngine.ini GameViewportClientClassName): ")
			TEXT("UI input routing falls back to SetInputMode and the UI's own Enhanced Input back action (Esc / gamepad B)."));
	}
	PrimaryLayout->AddToViewport();
	UE_LOG(LogItsHistoryUI, Log, TEXT("UI layout up: %s (%s)."), *LayoutClass->GetName(),
		LayoutClass->HasAnyClassFlags(CLASS_Native) ? TEXT("code-built") : TEXT("Widget Blueprint"));
	InstallInput(Owner);
	OpenScreen(EIhScreen::Hud);
	RefreshAll();
	ApplyFallbackInput();
	// ih.ui.hud hide lasts across a rebuilt layout (the new layer starts shown).
	ApplyHudHidden();
	// The new layout is up: cards held for the old one may show (TickMenuCover holds them again under a menu).
	if (GameplayBridge)
	{
		GameplayBridge->SetHeld(bMomentsHeld);
	}
	return PrimaryLayout;
}

UIhPrimaryLayout* UIhUISubsystem::GetPrimaryLayout() const
{
	return PrimaryLayout;
}

TSubclassOf<UIhActivatableScreen> UIhUISubsystem::NativeScreenClass(EIhScreen Screen)
{
	switch (Screen)
	{
	case EIhScreen::Hud: return UIhHudScreen::StaticClass();
	case EIhScreen::Wheel: return UIhWheelScreen::StaticClass();
	case EIhScreen::Notebook: return UIhNotebookScreen::StaticClass();
	case EIhScreen::LifeOverview: return UIhPeopleScreen::StaticClass();
	case EIhScreen::Death: return UIhDeathScreen::StaticClass();
	case EIhScreen::TimeSkip: return UIhTimeSkipScreen::StaticClass();
	case EIhScreen::Rebirth: return UIhRebirthScreen::StaticClass();
	case EIhScreen::Achievements: return UIhAchievementsScreen::StaticClass();
	case EIhScreen::Settings: return UIhSettingsScreen::StaticClass();
	case EIhScreen::Title: return UIhTitleScreen::StaticClass();
	case EIhScreen::NewRun: return UIhNewRunScreen::StaticClass();
	case EIhScreen::BuildBuy: return UIhBuildBuyScreen::StaticClass();
	case EIhScreen::GameplayCard: return UIhGameplayCardScreen::StaticClass();
	case EIhScreen::Day: return UIhDayScreen::StaticClass();
	}
	return nullptr;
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
	case EIhScreen::Title: Soft = &S->TitleScreenClass; break;
	case EIhScreen::NewRun: Soft = &S->NewRunScreenClass; break;
	case EIhScreen::BuildBuy: Soft = &S->BuildBuyScreenClass; break;
	case EIhScreen::GameplayCard: Soft = &S->GameplayCardScreenClass; break;
	case EIhScreen::Day: Soft = &S->DayScreenClass; break;
	}
	// The Widget Blueprint wins when it exists.
	if (Soft && !Soft->IsNull() && FPackageName::DoesPackageExist(Soft->ToSoftObjectPath().GetLongPackageName()))
	{
		if (UClass* Loaded = Soft->LoadSynchronous())
		{
			return Loaded;
		}
	}
	return NativeScreenClass(Screen);
}

bool UIhUISubsystem::ParseScreen(const FString& Name, EIhScreen& Out)
{
	static const TPair<const TCHAR*, EIhScreen> Names[] = {
		{TEXT("hud"), EIhScreen::Hud}, {TEXT("wheel"), EIhScreen::Wheel}, {TEXT("notebook"), EIhScreen::Notebook},
		{TEXT("people"), EIhScreen::LifeOverview}, {TEXT("lifeoverview"), EIhScreen::LifeOverview},
		{TEXT("death"), EIhScreen::Death}, {TEXT("timeskip"), EIhScreen::TimeSkip}, {TEXT("rebirth"), EIhScreen::Rebirth},
		{TEXT("achievements"), EIhScreen::Achievements}, {TEXT("settings"), EIhScreen::Settings},
		{TEXT("title"), EIhScreen::Title}, {TEXT("newrun"), EIhScreen::NewRun},
		{TEXT("buildbuy"), EIhScreen::BuildBuy}, {TEXT("build"), EIhScreen::BuildBuy}, {TEXT("buy"), EIhScreen::BuildBuy},
		{TEXT("gameplaycard"), EIhScreen::GameplayCard}, {TEXT("card"), EIhScreen::GameplayCard},
		{TEXT("day"), EIhScreen::Day}, {TEXT("yourday"), EIhScreen::Day}, {TEXT("habits"), EIhScreen::Day}};
	const FString Key = Name.Replace(TEXT("_"), TEXT("")).Replace(TEXT("-"), TEXT(""));
	for (const TPair<const TCHAR*, EIhScreen>& N : Names)
	{
		if (Key.Equals(N.Key, ESearchCase::IgnoreCase))
		{
			Out = N.Value;
			return true;
		}
	}
	return false;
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
	case EIhScreen::LifeOverview:
	case EIhScreen::BuildBuy: Layer = EIhUILayer::GameMenu; break;
	case EIhScreen::Day: Layer = EIhUILayer::GameMenu; break;
	case EIhScreen::GameplayCard: Layer = EIhUILayer::Modal; break;
	default: Layer = EIhUILayer::Menu; break;
	}
	UIhActivatableScreen* Widget = Cast<UIhActivatableScreen>(PrimaryLayout->PushScreen(Layer, Class));
	if (Widget)
	{
		OpenScreens.Add(Screen, Widget);
		// A full-screen menu covers the game at once: CommonUI makes it the
		// layer's active screen only after its transition, and a card fading
		// out on the Modal layer would show over the menu until then.
		if (Screen == EIhScreen::Title || Screen == EIhScreen::NewRun || Screen == EIhScreen::Settings ||
			Screen == EIhScreen::Achievements)
		{
			MenuCoverHoldUntil = FPlatformTime::Seconds() + MenuCoverHoldSeconds;
			SetMenuCover(true);
		}
	}
	return Widget;
}

void UIhUISubsystem::CloseScreen(EIhScreen Screen)
{
	// A full-screen menu closing ends the hold: the poll decides from here.
	if (Screen == EIhScreen::Title || Screen == EIhScreen::NewRun || Screen == EIhScreen::Settings ||
		Screen == EIhScreen::Achievements)
	{
		MenuCoverHoldUntil = 0.0;
	}
	if (UIhActivatableScreen* Open = GetOpenScreen(Screen))
	{
		Open->DeactivateWidget();
	}
	// A screen covered by another on the same stack is inactive, so GetOpenScreen
	// skips it; take it off its stack too, or the stack re-activates it (and a
	// pausing screen such as Title pauses the new life) when the cover closes.
	if (const TObjectPtr<UIhActivatableScreen>* Entry = OpenScreens.Find(Screen))
	{
		UIhActivatableScreen* W = Entry->Get();
		UIhPrimaryLayout* Layout = W ? GetPrimaryLayout() : nullptr;
		if (Layout)
		{
			for (EIhUILayer L : { EIhUILayer::Game, EIhUILayer::GameMenu, EIhUILayer::Menu, EIhUILayer::Modal })
			{
				UCommonActivatableWidgetStack* Stack = Layout->GetLayer(L);
				if (Stack && Stack->GetWidgetList().Contains(W))
				{
					Stack->RemoveWidget(*W);
					break;
				}
			}
		}
	}
	OpenScreens.Remove(Screen);
}

void UIhUISubsystem::SetCinematicCover(bool bCover)
{
	// The time-skip cinematic is the whole picture: the HUD and in-game panels
	// step aside like under a full-screen menu (UI-10). The poll lifts it.
	bCinematicCover = bCover;
	if (bCover)
	{
		SetMenuCover(true);
	}
}

void UIhUISubsystem::SetSceneCover(bool bCover)
{
	if (bSceneCover == bCover)
	{
		return;
	}
	bSceneCover = bCover;
	if (bCover)
	{
		SetMenuCover(true); // at once; the poll lifts it after the scene
	}
}

bool UIhUISubsystem::GetSceneBars(float& OutWeight, FText& OutLine) const
{
	OutWeight = 0.f;
	OutLine = FText::GetEmpty();
	const UWorld* World = GetWorld();
	const UIHCinematicsSubsystem* Cine = World ? World->GetSubsystem<UIHCinematicsSubsystem>() : nullptr;
	if (!Cine)
	{
		return false;
	}
	auto Clamp01 = [](float V) { return V > 0.f ? FMath::Min(V, 1.f) : 0.f; }; // NaN -> 0
	if (Cine->GetSceneKind() != EIHSceneKind::None)
	{
		const FIHSceneFrame& Scene = Cine->GetSceneFrame();
		OutWeight = Clamp01(Scene.Letterbox);
		if (Scene.Kind == EIHSceneKind::Milestone && Scene.bShowText && GameplayBridge)
		{
			OutLine = GameplayBridge->GetMomentLine(Scene.MilestoneId);
		}
		return true;
	}
	// The death scene's bars ease out over the start of the time-skip's lift.
	// The time-skip counts as a scene too: the cover never drops between the
	// death scene and the time-skip screen activating (CommonUI's transition),
	// nor during the descent before the birth scene.
	if (Cine->IsPlaying())
	{
		OutWeight = Clamp01(Cine->GetFrame().Letterbox);
		return true;
	}
	return false;
}

bool UIhUISubsystem::TickMenuCover(float /*DeltaSeconds*/)
{
	const UCommonActivatableWidgetStack* Menu = PrimaryLayout ? PrimaryLayout->GetLayer(EIhUILayer::Menu) : nullptr;
	const UCommonActivatableWidget* Active = Menu ? Menu->GetActiveWidget() : nullptr;
	const bool bCover = bCinematicCover || bSceneCover || (Active && (Active->IsA<UIhTitleScreen>() || Active->IsA<UIhNewRunScreen>() ||
		Active->IsA<UIhSettingsScreen>() || Active->IsA<UIhAchievementsScreen>()));
	// Just opened (OpenScreen covered already): wait for CommonUI's transition
	// to make it the active screen before trusting the poll.
	if (!bCover && bMenuCover && FPlatformTime::Seconds() < MenuCoverHoldUntil)
	{
		return true;
	}
	SetMenuCover(bCover);
	return true; // keep ticking
}

void UIhUISubsystem::SetMenuCover(bool bCover)
{
	if (bMenuCover == bCover)
	{
		return;
	}
	bMenuCover = bCover;
	// Only what is drawn and clicked: the HUD and in-game panels underneath keep their state.
	// The card layer goes too, so a parked card still fading out never shows over the menu.
	const EIhUILayer Layers[3] = { EIhUILayer::Game, EIhUILayer::GameMenu, EIhUILayer::Modal };
	for (int32 i = 0; i < 3; ++i)
	{
		if (UCommonActivatableWidgetStack* Stack = PrimaryLayout ? PrimaryLayout->GetLayer(Layers[i]) : nullptr)
		{
			if (bCover)
			{
				CoveredLayerVisibility[i] = Stack->GetVisibility();
				Stack->SetVisibility(ESlateVisibility::Collapsed);
			}
			else
			{
				Stack->SetVisibility(CoveredLayerVisibility[i]);
			}
		}
	}
	if (GameplayBridge)
	{
		GameplayBridge->SetHeld(bCover || bMomentsHeld);
	}
	// Uncovering restores what the HUD layer had; a hidden HUD stays hidden.
	ApplyHudHidden();
}

void UIhUISubsystem::SetHudHidden(bool bHide)
{
	if (bHudHidden == bHide)
	{
		return;
	}
	bHudHidden = bHide;
	UE_LOG(LogItsHistoryUI, Display, TEXT("IH_UI_HUD %s"), bHide ? TEXT("hidden") : TEXT("shown"));
	ApplyHudHidden();
}

void UIhUISubsystem::ApplyHudHidden()
{
	UCommonActivatableWidgetStack* Stack = PrimaryLayout ? PrimaryLayout->GetLayer(EIhUILayer::Game) : nullptr;
	if (!Stack)
	{
		return;
	}
	// Under a menu cover the layer is already collapsed: change what the cover restores.
	const ESlateVisibility Current = bMenuCover ? CoveredLayerVisibility[0] : Stack->GetVisibility();
	if (bHudHidden)
	{
		if (Current != ESlateVisibility::Collapsed)
		{
			HudShownVisibility = Current;
			if (bMenuCover)
			{
				CoveredLayerVisibility[0] = ESlateVisibility::Collapsed;
			}
			else
			{
				Stack->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
	}
	else if (Current == ESlateVisibility::Collapsed)
	{
		if (bMenuCover)
		{
			CoveredLayerVisibility[0] = HudShownVisibility;
		}
		else
		{
			Stack->SetVisibility(HudShownVisibility);
		}
	}
}

void UIhUISubsystem::SetMomentsHeld(bool bHold)
{
	if (bMomentsHeld == bHold)
	{
		return;
	}
	bMomentsHeld = bHold;
	UE_LOG(LogItsHistoryUI, Display, TEXT("IH_UI_MOMENTS %s"), bHold ? TEXT("held") : TEXT("released"));
	if (GameplayBridge)
	{
		GameplayBridge->SetHeld(bMenuCover || bMomentsHeld);
	}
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

// --- input -----------------------------------------------------------------------------

bool UIhUISubsystem::IsCommonUIInputRouted(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport && GEngine)
	{
		Viewport = GEngine->GameViewport;
	}
	return Cast<UCommonGameViewportClient>(Viewport) != nullptr;
}

bool UIhUISubsystem::UsesCommonUIBack(const UObject* WorldContext)
{
	return IsCommonUIInputRouted(WorldContext) && !ICommonInputModule::GetSettings().GetDefaultBackAction().IsNull();
}

bool UIhUISubsystem::RequestBackOnTop()
{
	for (int32 i = ActiveScreens.Num() - 1; i >= 0; --i)
	{
		UIhActivatableScreen* S = ActiveScreens[i].Get();
		if (S && S->IsActivated() && S->WantsBack())
		{
			return S->RequestBack();
		}
	}
	return false;
}

void UIhUISubsystem::SetBackContext(APlayerController* PC, bool bOn)
{
	ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
	UEnhancedInputLocalPlayerSubsystem* EI = LP ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LP) : nullptr;
	if (EI && BackInputContext && bOn != bBackContextOn)
	{
		bBackContextOn = bOn;
		if (bOn)
		{
			// One above the wheel's context, so Esc closes the Notebook before the wheel under it.
			EI->AddMappingContext(BackInputContext, UIhUISettings::Get()->InputMappingPriority + 1);
		}
		else
		{
			EI->RemoveMappingContext(BackInputContext);
		}
	}
}

void UIhUISubsystem::NotifyScreenActive(UIhActivatableScreen* Screen, bool bActive)
{
	ActiveScreens.RemoveAll([Screen](const TWeakObjectPtr<UIhActivatableScreen>& S) { return !S.IsValid() || S.Get() == Screen; });
	if (bActive && Screen)
	{
		ActiveScreens.Add(Screen);
	}
	ApplyFallbackInput();
}

void UIhUISubsystem::ApplyFallbackInput()
{
	ActiveScreens.RemoveAll([](const TWeakObjectPtr<UIhActivatableScreen>& S) { return !S.IsValid() || !S->IsActivated(); });
	APlayerController* PC = InputOwner.IsValid() ? InputOwner.Get() : GetLocalController();
	if (IsCommonUIInputRouted(this))
	{
		// CommonUI's action router applies each screen's GetDesiredInputConfig.
		// Back is ours unless CommonInputSettings has a default back action.
		bool bOurBack = false;
		if (!UsesCommonUIBack(this))
		{
			for (const TWeakObjectPtr<UIhActivatableScreen>& W : ActiveScreens)
			{
				bOurBack |= W->WantsBack() && !W->IsA<UIhWheelScreen>();
			}
		}
		if (PC && PC->IsLocalController())
		{
			SetBackContext(PC, bOurBack);
		}
		return;
	}
	if (!PC || !PC->IsLocalController())
	{
		return;
	}
	UIhActivatableScreen* Top = nullptr;
	bool bBack = false;
	for (int32 i = ActiveScreens.Num() - 1; i >= 0; --i)
	{
		UIhActivatableScreen* S = ActiveScreens[i].Get();
		if (!Top && S->GetScreenInputMode() != EIhScreenInputMode::Game)
		{
			Top = S;
		}
		// The wheel has its own cancel (IMC_ItsHistoryUI_Wheel).
		bBack |= S->WantsBack() && !S->IsA<UIhWheelScreen>();
	}

	// Menus: keyboard focus on the screen (its first button), mouse free, and
	// unhandled keys still reach Enhanced Input (N, Tab, Esc). HUD only: the
	// same mode Slice's controller sets (GameAndUI, focus on the viewport).
	// GameOnly is not used for the HUD: it captures the mouse on click, which
	// would stop clicks reaching the HUD's buttons and the town's people.
	FInputModeGameAndUI Mode;
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Mode.SetHideCursorDuringCapture(false);
	if (Top)
	{
		UWidget* FocusTarget = Top->GetDesiredFocusTarget();
		TSharedPtr<SWidget> FocusWidget = FocusTarget ? FocusTarget->GetCachedWidget() : Top->GetCachedWidget();
		if (FocusWidget.IsValid())
		{
			Mode.SetWidgetToFocus(FocusWidget);
		}
	}
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(true);

	SetBackContext(PC, bBack);
}

void UIhUISubsystem::OnBackAction(const FInputActionValue& /*Value*/)
{
	for (int32 i = ActiveScreens.Num() - 1; i >= 0; --i)
	{
		UIhActivatableScreen* S = ActiveScreens[i].Get();
		if (S && S->WantsBack() && !S->IsA<UIhWheelScreen>() && S->RequestBack())
		{
			return;
		}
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
	// "Your day" (UI-09) on Y (P and O are Slice's).
	UInputAction* Day = MakeAction(TEXT("IA_UI_Day"), EInputActionValueType::Boolean);
	InputContext->MapKey(Day, EKeys::Y);

	// Only while the wheel is up: confirm, cancel and the stick.
	WheelInputContext = NewObject<UInputMappingContext>(this, TEXT("IMC_ItsHistoryUI_Wheel"));
	UInputAction* Confirm = MakeAction(TEXT("IA_UI_WheelConfirm"), EInputActionValueType::Boolean);
	WheelInputContext->MapKey(Confirm, EKeys::Gamepad_FaceButton_Bottom);
	WheelInputContext->MapKey(Confirm, EKeys::Enter);
	WheelInputContext->MapKey(Confirm, EKeys::SpaceBar);
	UInputAction* Cancel = MakeAction(TEXT("IA_UI_WheelCancel"), EInputActionValueType::Boolean);
	WheelInputContext->MapKey(Cancel, EKeys::Gamepad_FaceButton_Right);
	WheelInputContext->MapKey(Cancel, EKeys::Escape);
	WheelInputContext->MapKey(Cancel, EKeys::RightMouseButton);
	UInputAction* Stick = MakeAction(TEXT("IA_UI_WheelStick"), EInputActionValueType::Axis2D);
	WheelInputContext->MapKey(Stick, EKeys::Gamepad_Left2D);

	// Only without CommonGameViewportClient, while a closable screen is up:
	// Esc / gamepad B closes the top one (CommonUI's back action otherwise).
	BackInputContext = NewObject<UInputMappingContext>(this, TEXT("IMC_ItsHistoryUI_Back"));
	UInputAction* Back = MakeAction(TEXT("IA_UI_Back"), EInputActionValueType::Boolean);
	BackInputContext->MapKey(Back, EKeys::Escape);
	BackInputContext->MapKey(Back, EKeys::Gamepad_FaceButton_Right);
	bBackContextOn = false;

	UIInput = NewObject<UEnhancedInputComponent>(Owner, TEXT("IhUIInput"));
	UIInput->RegisterComponent();
	UIInput->BindAction(Notebook, ETriggerEvent::Started, this, &UIhUISubsystem::OnNotebookAction);
	UIInput->BindAction(Overview, ETriggerEvent::Started, this, &UIhUISubsystem::OnLifeOverviewAction);
	UIInput->BindAction(Day, ETriggerEvent::Started, this, &UIhUISubsystem::OnDayAction);
	UIInput->BindAction(Confirm, ETriggerEvent::Started, this, &UIhUISubsystem::OnWheelConfirmAction);
	UIInput->BindAction(Cancel, ETriggerEvent::Started, this, &UIhUISubsystem::OnWheelCancelAction);
	UIInput->BindAction(Stick, ETriggerEvent::Triggered, this, &UIhUISubsystem::OnWheelStickAction);
	UIInput->BindAction(Stick, ETriggerEvent::Completed, this, &UIhUISubsystem::OnWheelStickAction);
	UIInput->BindAction(Back, ETriggerEvent::Started, this, &UIhUISubsystem::OnBackAction);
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
			for (UInputMappingContext* Context : {InputContext.Get(), WheelInputContext.Get(), BackInputContext.Get()})
			{
				if (Context)
				{
					EI->RemoveMappingContext(Context);
				}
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
	BackInputContext = nullptr;
	bBackContextOn = false;
	InputActions.Reset();
	InputOwner.Reset();
}

void UIhUISubsystem::OnNotebookAction(const FInputActionValue& /*Value*/)
{
	// Not under a menu in front (title, settings...): the layer is hidden there.
	if (!bMenuCover && SimSubsystem && SimSubsystem->GetPhase() == EIHPhase::Living)
	{
		ToggleScreen(EIhScreen::Notebook);
	}
}

void UIhUISubsystem::OnLifeOverviewAction(const FInputActionValue& /*Value*/)
{
	// Not under a menu in front (title, settings...): the layer is hidden there.
	if (!bMenuCover && SimSubsystem && SimSubsystem->GetPhase() == EIHPhase::Living)
	{
		ToggleScreen(EIhScreen::LifeOverview);
	}
}

void UIhUISubsystem::OnDayAction(const FInputActionValue& /*Value*/)
{
	// Not under a menu in front (title, settings...): the layer is hidden there.
	if (!bMenuCover && SimSubsystem && SimSubsystem->GetPhase() == EIHPhase::Living)
	{
		ToggleScreen(EIhScreen::Day);
	}
}

void UIhUISubsystem::OnWheelConfirmAction(const FInputActionValue& /*Value*/)
{
	if (bMenuCover)
	{
		return; // the wheel is hidden under a menu in front
	}
	if (UIhWheelScreen* Wheel = Cast<UIhWheelScreen>(GetOpenScreen(EIhScreen::Wheel)))
	{
		Wheel->ConfirmHovered();
	}
}

void UIhUISubsystem::OnWheelCancelAction(const FInputActionValue& /*Value*/)
{
	if (bMenuCover)
	{
		return; // the wheel is hidden under a menu in front
	}
	if (UIhWheelScreen* Wheel = Cast<UIhWheelScreen>(GetOpenScreen(EIhScreen::Wheel)))
	{
		Wheel->Cancel();
	}
}

void UIhUISubsystem::OnWheelStickAction(const FInputActionValue& Value)
{
	if (bMenuCover)
	{
		return; // the wheel is hidden under a menu in front
	}
	if (UIhWheelScreen* Wheel = Cast<UIhWheelScreen>(GetOpenScreen(EIhScreen::Wheel)))
	{
		Wheel->SetStick(Value.Get<FVector2D>());
	}
}

// --- staging (console: ih.ui.open / ih.ui.shot) ----------------------------------------

UIhActivatableScreen* UIhUISubsystem::StageScreen(EIhScreen Screen)
{
	using namespace IhUISubsystemImpl;
	if (!SimSubsystem)
	{
		return nullptr;
	}
	EnsureLayout();
	const FIHLifeView Life = SimSubsystem->GetPlayerLife();
	const FIHDate Date = SimSubsystem->GetDate();
	switch (Screen)
	{
	case EIhScreen::Wheel:
	{
		if (!SimSubsystem->GetFocus().IsSet())
		{
			// Focus the nearest person (or anyone this life knows) so the wheel has someone.
			RefreshNearbyFromWorld();
			int32 Target = NearbyPeople.Num() > 0 ? NearbyPeople[0] : INDEX_NONE;
			if (Target == INDEX_NONE)
			{
				for (int32 Id : SimSubsystem->GetLivingPeople())
				{
					FIHPersonView P;
					if (Id != Life.Person && SimSubsystem->GetPerson(Id, P) && P.Familiarity > 0.05f)
					{
						Target = Id;
						break;
					}
				}
			}
			if (Target != INDEX_NONE)
			{
				FIHFocus F;
				F.Kind = EIHFocusKind::Person;
				F.Id = Target;
				SimSubsystem->SetFocus(F); // opens the wheel through HandleFocusChanged
			}
		}
		RefreshWheel();
		return OpenScreen(EIhScreen::Wheel);
	}
	case EIhScreen::Death:
	{
		FIhDeathVM D = LastDeath;
		if (!D.bValid)
		{
			// A preview of this life's card (nobody has died yet).
			D.bValid = true;
			D.PersonId = Life.Person;
			D.Name = FText::FromString(Life.Name);
			D.LifeNumber = Life.LifeNumber;
			D.BirthYear = Life.BirthYear;
			D.DeathYear = Date.Year;
			D.Age = FMath::FloorToInt(Life.AgeYears);
			D.BirthYearLabel = Life.BirthYearLabel.IsEmpty() ? YearText(Life.BirthYear) : FText::FromString(Life.BirthYearLabel);
			D.DeathYearLabel = YearLabelOf(Date);
			D.Cause = LOCTEXT("PreviewCause", "Still living. This is how the card will look.");
			D.Epitaph = LOCTEXT("PreviewEpitaph", "“Not yet.”");
			FIHBuildingView Home;
			D.bHadHome = Life.Home >= 0 && SimSubsystem->GetBuilding(Life.Home, Home);
			if (D.bHadHome)
			{
				D.HouseName = ShownText(Home.Name);
				D.HouseStage = BuildingStageLabel(Home.Stage);
				D.bHouseStanding = Home.Stage != EIHBuildingStage::EmptyLot;
			}
			D.ChildrenTotal = Life.Children;
		}
		UIhDeathScreen* S = Cast<UIhDeathScreen>(OpenScreen(EIhScreen::Death));
		if (S)
		{
			S->ShowDeath(D);
		}
		return S;
	}
	case EIhScreen::TimeSkip:
	{
		FIhTimeSkipVM T = LastTimeSkip;
		if (!T.bValid)
		{
			T.bValid = true;
			T.Title = LOCTEXT("PreviewSkipTitle", "The years ahead");
			T.StartYear = Date.Year;
			T.EndYear = 0;
			T.PopulationBefore = T.PopulationAfter = Life.Population;
			for (const FIHFactView& F : SimSubsystem->GetRecentFacts(8, false))
			{
				if (IsConception(F) || IsOmen(F) || IsMetaFact(F) || T.Headlines.Num() >= 3)
				{
					continue;
				}
				FIhHeadlineVM& H = T.Headlines.AddDefaulted_GetRef();
				H.FactId = F.Id;
				H.Year = F.Year;
				H.Text = ShownText(F.Text, INDEX_NONE, F.Year);
			}
		}
		UIhTimeSkipScreen* S = Cast<UIhTimeSkipScreen>(OpenScreen(EIhScreen::TimeSkip));
		if (S)
		{
			S->ShowTimeSkip(T);
			if (SimSubsystem->IsAwaitingBirthChoice())
			{
				S->ShowBirthChoices(SimSubsystem->GetBirthChoices());
			}
		}
		return S;
	}
	case EIhScreen::Rebirth:
	{
		FIhRebirthVM R = LastRebirth;
		if (!R.bValid)
		{
			R.bValid = true;
			R.PersonId = Life.Person;
			R.Name = FText::FromString(Life.Name);
			R.BirthYear = Life.BirthYear;
			R.BirthDate = Life.BirthYearLabel.IsEmpty() ? YearText(Life.BirthYear) : FText::FromString(Life.BirthYearLabel);
			R.LifeNumber = Life.LifeNumber;
			R.GapTitle = YearsLater(SimSubsystem->GetCurrentLifeGapYears());
			FIHPersonView Self;
			if (Life.Person >= 0 && SimSubsystem->GetPerson(Life.Person, Self))
			{
				FIHPersonView Parent;
				if (Self.Mother >= 0 && SimSubsystem->GetPerson(Self.Mother, Parent))
				{
					R.MotherName = FText::FromString(Parent.FullName());
				}
				if (Self.Father >= 0 && SimSubsystem->GetPerson(Self.Father, Parent))
				{
					R.FatherName = FText::FromString(Parent.FullName());
				}
			}
			FIHBuildingView Home;
			if (Life.Home >= 0 && SimSubsystem->GetBuilding(Life.Home, Home))
			{
				R.HouseName = ShownText(Home.Name);
			}
		}
		UIhRebirthScreen* S = Cast<UIhRebirthScreen>(OpenScreen(EIhScreen::Rebirth));
		if (S)
		{
			S->ShowRebirth(R);
		}
		return S;
	}
	case EIhScreen::BuildBuy:
	{
		// Until the sim stores plans (BLD-05): the town's house with a past
		// life's pieces, a hovered pool and a selected signed step.
		UIhBuildBuyScreen* S = Cast<UIhBuildBuyScreen>(OpenScreen(EIhScreen::BuildBuy));
		if (S && BuildBridge && BuildBridge->IsInBuildMode())
		{
			// Build mode is on (UI-13): the live plan, not the preview.
			BuildBridge->AdoptScreen(S);
		}
		else if (S && !S->HasBuildContext())
		{
			S->StagePreview();
		}
		return S;
	}
	case EIhScreen::GameplayCard:
	{
		// A stance card for today's obligation (school when there is none).
		if (GameplayBridge && !GetOpenScreen(EIhScreen::GameplayCard))
		{
			GameplayBridge->StagePreview();
		}
		return GetOpenScreen(EIhScreen::GameplayCard) ? GetOpenScreen(EIhScreen::GameplayCard) : OpenScreen(Screen);
	}
	default:
		return OpenScreen(Screen);
	}
}

#undef LOCTEXT_NAMESPACE
