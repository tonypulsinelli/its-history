// Build and buy panels (COL-15). See IhBuildBuyScreen.h and Docs/Studios/UI.md,
// "Build and buy panels". The rules are the Build studio's (Libs/Build, ihb::);
// the words and the order are the UI's (Libs/UI BuildPanels.cpp).

#include "IhBuildBuyScreen.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanelSlot.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "IhButton.h"
#include "IhUIConverters.h"
#include "IhUIStyle.h"
#include "ItsHistoryUIModule.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include "Lib/IhUILibInclude.h"
IH_UI_LIB_BEGIN
#include "ItsHistoryBuild/Catalog.h"
#include "ItsHistoryBuild/Edit.h"
#include "ItsHistoryBuild/History.h"
#include "ItsHistoryBuild/Plan.h"
#include "ItsHistoryUI/BuildViewModels.h"
#include "ItsHistoryUI/HouseKit.h"
IH_UI_LIB_END

#define LOCTEXT_NAMESPACE "ItsHistoryUI"

// Everything ihb:: the screen holds (kept out of the public header).
struct FIhBuildBuyState
{
	ihb::Catalog Catalog;
	ihb::Rules Rules;
	ihb::Plan Plan;
	ihb::Builder Who;
	ih::ui::BuildKnowledge Know;
	bool bDataTried = false;
	bool bDataLoaded = false;
	bool bHasContext = false;
	bool bHasHovered = false;
	ihb::Action Hovered;
	uint32 Selected = 0;
	FString DataDir;
	FString Error;
};

namespace IhBuildBuyImpl
{
	static const FAnchors TopLeft(0.f, 0.f);
	static const FAnchors BottomLeft(0.f, 1.f);
	static const FAnchors BottomRight(1.f, 1.f);
	static const FAnchors TopCenter(0.5f, 0.f);
	static constexpr float Edge = 24.f;
	static constexpr float CardWidth = 196.f;
	static constexpr float CardGap = 8.f;

	static void SetTextIf(UTextBlock* Block, const FText& Value)
	{
		if (Block)
		{
			Block->SetText(Value);
		}
	}

	static void ShowIf(UWidget* Widget, bool bShow, ESlateVisibility Shown = ESlateVisibility::SelfHitTestInvisible)
	{
		if (Widget)
		{
			Widget->SetVisibility(bShow ? Shown : ESlateVisibility::Collapsed);
		}
	}

	// Text that may be empty: collapsed when it is.
	static void SetLine(UTextBlock* Block, const FText& Value)
	{
		if (Block)
		{
			Block->SetText(Value);
			Block->SetVisibility(Value.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		}
	}

	static FText T(const std::string& Utf8)
	{
		return IhUI::ToText(Utf8);
	}

	static FName RefusalName(ihb::Refusal R)
	{
		return R == ihb::Refusal::Ok ? NAME_None : FName(ihb::refusalName(R));
	}

	static bool IsEdgePiece(const ihb::Catalog& Cat, const std::string& Id)
	{
		const int Index = Cat.find(Id);
		if (Index < 0)
		{
			return false;
		}
		const ihb::Category C = Cat.pieces[size_t(Index)].category;
		return C == ihb::Category::Wall || C == ihb::Category::Door || C == ihb::Category::Window || C == ihb::Category::Fence;
	}

	static FIhBuyEntryVM ToEntry(const ih::ui::BuyEntryVM& E, int32 TabIndex)
	{
		FIhBuyEntryVM V;
		V.PieceId = IhUI::ToFString(E.id);
		V.Name = T(E.name);
		V.TabIndex = TabIndex;
		V.CostTag = T(E.costTag);
		V.BuildDays = E.buildDays;
		V.DaysTag = T(E.daysTag);
		V.bPermit = E.permit;
		V.PermitFee = E.permitFee;
		V.PermitDays = E.permitDays;
		V.PermitTag = T(E.permitTag);
		V.bSignature = E.signature;
		V.bOutdoor = E.outdoor;
		V.bTeen = E.teen;
		V.bArtPending = E.artPending;
		V.Hint = T(E.hintLine);
		V.bAvailable = E.available;
		V.Reason = T(E.reason);
		V.Refusal = RefusalName(E.refusal);
		return V;
	}

	static FIhPlacementTagVM ToTag(const ih::ui::PlacementTagVM& P)
	{
		FIhPlacementTagVM V;
		V.bVisible = P.visible;
		V.bOk = P.ok;
		V.bDemolish = P.demolish;
		V.bNeedsPermitFirst = P.needsPermitFirst;
		V.bPriced = P.priced;
		V.Title = T(P.title);
		V.Cost = static_cast<float>(P.cost);
		V.CostTag = T(P.costTag);
		V.bRefund = P.refund;
		V.BuildDays = P.buildDays;
		V.DaysTag = T(P.daysTag);
		V.bPermit = P.permit;
		V.PermitFee = P.permitFee;
		V.PermitDays = P.permitDays;
		V.PermitTag = T(P.permitTag);
		V.TotalTag = T(P.totalTag);
		V.Reason = T(P.reason);
		V.Refusal = RefusalName(P.refusal);
		V.BlockerUid = static_cast<int32>(P.blocker);
		V.BlockerName = T(P.blockerName);
		V.AlsoRemoved = T(P.alsoRemovedLine);
		for (const ih::ui::AlsoRemovedVM& R : P.alsoRemoved)
		{
			V.AlsoRemovedUids.Add(static_cast<int32>(R.uid));
		}
		return V;
	}

	static FIhBuildEchoVM ToEcho(const ih::ui::BuildEchoVM& E)
	{
		FIhBuildEchoVM V;
		V.bPresent = E.present;
		V.bPlayerOnly = true; // the echo rule: never character knowledge
		V.Strength = E.strength;
		V.bStrong = E.strong;
		V.bMissing = E.missing;
		V.Text = T(E.text);
		V.Note = T(E.note);
		return V;
	}

	static FIhInspectPieceVM ToPiece(const ih::ui::InspectPieceVM& P)
	{
		FIhInspectPieceVM V;
		V.Uid = static_cast<int32>(P.uid);
		V.PieceId = IhUI::ToFString(P.def);
		V.Name = T(P.name);
		V.FloorLabel = T(P.floorLabel);
		V.BuiltBy = T(P.builtBy);
		V.bBuilderKnown = P.builderKnown;
		V.BuiltYear = T(P.builtYearLabel);
		V.ConditionPct = P.conditionPct;
		V.ConditionLabel = T(P.conditionLabel);
		V.ReadyLine = T(P.readyLine);
		V.Mark = T(P.mark);
		V.RestoredBy = T(P.restoredBy);
		V.Echo = ToEcho(P.echo);
		return V;
	}

	// Data/Build, where the CSVs are: staged content first (packaged builds,
	// once someone copies them there), then the repo checkout (editor and
	// development builds).
	static FString FindDataDirectory()
	{
		const FString Candidates[] = {
			FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data/Build"),
			FPaths::ProjectDir() / TEXT("../Data/Build"),
		};
		for (const FString& Dir : Candidates)
		{
			if (FPaths::FileExists(Dir / TEXT("catalog.csv")) && FPaths::FileExists(Dir / TEXT("rules.csv")))
			{
				return FPaths::ConvertRelativePathToFull(Dir);
			}
		}
		return FString();
	}
}

// --- lifetime ---------------------------------------------------------------------------

UIhBuildBuyScreen::UIhBuildBuyScreen(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bIsBackHandler = true;
	bPausesGame = false;
	// The build cursor lives in the town: the world keeps the mouse too.
	InputMode = EIhScreenInputMode::All;
}

UIhBuildBuyScreen::~UIhBuildBuyScreen()
{
	delete State;
	State = nullptr;
}

void UIhBuildBuyScreen::NativeOnInitialized()
{
	if (!State)
	{
		State = new FIhBuildBuyState();
	}
	Super::NativeOnInitialized();
	if (CloseButton)
	{
		CloseButton->OnClicked().AddWeakLambda(this, [this]() { DeactivateWidget(); });
	}
	if (HouseKitButton)
	{
		HouseKitButton->OnClicked().AddUObject(this, &UIhBuildBuyScreen::BuildHouseFromCard);
	}
}

void UIhBuildBuyScreen::NativeOnActivated()
{
	Super::NativeOnActivated();
	EnsureData(); // first open: load the catalog (ReloadBuildData rebuilds)
	Rebuild();
	RefreshHouseKit();
}

// --- data ---------------------------------------------------------------------------------

bool UIhBuildBuyScreen::EnsureData()
{
	if (!State)
	{
		State = new FIhBuildBuyState();
	}
	if (!State->bDataTried)
	{
		ReloadBuildData();
	}
	return State->bDataLoaded;
}

bool UIhBuildBuyScreen::ReloadBuildData()
{
	using namespace IhBuildBuyImpl;
	if (!State)
	{
		State = new FIhBuildBuyState();
	}
	State->bDataTried = true;
	State->bDataLoaded = false;
	State->Error.Reset();
	State->DataDir = FindDataDirectory();
	if (State->DataDir.IsEmpty())
	{
		State->Error = TEXT("Data/Build/catalog.csv and rules.csv not found");
		UE_LOG(LogItsHistoryUI, Warning, TEXT("Build and buy: %s (looked in Content/ItsHistory/Core/Data/Build and ../Data/Build)."), *State->Error);
		Rebuild();
		return false;
	}
	FString CatalogCsv;
	FString RulesCsv;
	if (!FFileHelper::LoadFileToString(CatalogCsv, *(State->DataDir / TEXT("catalog.csv"))) ||
		!FFileHelper::LoadFileToString(RulesCsv, *(State->DataDir / TEXT("rules.csv"))))
	{
		State->Error = TEXT("could not read the build data");
		UE_LOG(LogItsHistoryUI, Warning, TEXT("Build and buy: %s in %s."), *State->Error, *State->DataDir);
		Rebuild();
		return false;
	}
	std::string Err;
	ihb::Catalog NewCatalog;
	ihb::Rules NewRules;
	if (!NewCatalog.parseCsv(IhUI::ToUtf8(CatalogCsv), Err) || !NewRules.parseCsv(IhUI::ToUtf8(RulesCsv), Err))
	{
		State->Error = IhUI::ToFString(Err);
		UE_LOG(LogItsHistoryUI, Warning, TEXT("Build and buy: bad build data in %s: %s"), *State->DataDir, *State->Error);
		Rebuild();
		return false;
	}
	State->Catalog = NewCatalog;
	State->Rules = NewRules;
	State->bDataLoaded = true;
	UE_LOG(LogItsHistoryUI, Log, TEXT("Build and buy: %d catalog pieces from %s."), static_cast<int32>(State->Catalog.pieces.size()), *State->DataDir);
	Rebuild();
	RefreshHouseKit();
	return true;
}

FString UIhBuildBuyScreen::GetDataDirectory() const
{
	return State ? State->DataDir : FString();
}

bool UIhBuildBuyScreen::HasBuildContext() const
{
	return State && State->bHasContext;
}

void UIhBuildBuyScreen::SetBuildContext(const ihb::Plan& InPlan, const ihb::Builder& InWho)
{
	if (!State)
	{
		State = new FIhBuildBuyState();
	}
	State->Plan = InPlan;
	State->Who = InWho;
	State->bHasContext = true;
	if (!bStagingPreview)
	{
		bTagCentered = false;
	}
	if (State->Selected != 0 && State->Plan.indexOf(State->Selected) < 0)
	{
		State->Selected = 0;
	}
	Rebuild();
	RefreshHouseKit(); // a new plan: the lot may have a house now, or a new price
}

// --- Build's verdict for the hovered action (UI-13) ----------------------------------------

void UIhBuildBuyScreen::SetHoveredBuildVerdict(bool bOk, FName Refusal, const FString& Reason, bool bPermitPending)
{
	bHoverVerdict = true;
	bHoverVerdictOk = bOk;
	HoverRefusal = Refusal;
	HoverReason = Reason;
	bHoverPermitPending = bPermitPending;
	Rebuild();
}

void UIhBuildBuyScreen::ApplyBuildVerdictToTag()
{
	if (!bHoverVerdict || !ShownTag.bVisible)
	{
		return;
	}
	if (bHoverPermitPending && HoverRefusal == FName(TEXT("NeedsPermit")))
	{
		ShownTag.bOk = false;
		ShownTag.bNeedsPermitFirst = true;
		ShownTag.PermitTag = LOCTEXT("TagPermitPending", "Permit filed, waiting for the town");
		ShownTag.TotalTag = FText::GetEmpty();
		ShownTag.Reason = LOCTEXT("TagPermitPendingReason", "You can build this once the permit is granted.");
	}
	else if (bHoverVerdictOk && !ShownTag.bOk)
	{
		// Build knows the permit is granted (or something else the local check can't see).
		ShownTag.bOk = true;
		ShownTag.bNeedsPermitFirst = false;
		ShownTag.Reason = FText::GetEmpty();
		ShownTag.TotalTag = FText::GetEmpty();
		if (!ShownTag.PermitTag.IsEmpty())
		{
			ShownTag.PermitTag = LOCTEXT("TagPermitGranted", "Permit granted");
		}
	}
	else if (!bHoverVerdictOk && ShownTag.bOk)
	{
		ShownTag.bOk = false;
		ShownTag.bNeedsPermitFirst = HoverRefusal == FName(TEXT("NeedsPermit"));
		ShownTag.Reason = HoverReason.IsEmpty() ? LOCTEXT("TagBuildSaysNo", "You can't build this here.") : IhUI::SafeText(HoverReason);
	}
}

// --- house kit (UI-13) ---------------------------------------------------------------------

void UIhBuildBuyScreen::RefreshHouseKit()
{
	using namespace IhBuildBuyImpl;
	KitRooms = ih::ui::clampKitRooms(KitRooms);
	KitStoreys = ih::ui::clampKitStoreys(KitStoreys);
	if (State && State->bDataLoaded && State->bHasContext)
	{
		// Only sizes the kit can really build on this lot (same house, same permit).
		const ih::ui::HouseKitLimits Limits = ih::ui::houseKitLimits(State->Plan, State->Rules);
		KitRooms = FMath::Min(KitRooms, Limits.maxRooms);
		KitStoreys = FMath::Min(KitStoreys, Limits.maxStoreys);
	}
	const bool bShown = HouseKitHandler.IsBound() && State && State->bHasContext && State->bDataLoaded &&
		ih::ui::isEmptyLot(State->Plan, State->Catalog);
	ShownKitQuote = bShown ? HouseKitHandler.Execute(KitRooms, KitStoreys, false) : FIhHouseKitQuote();
	ih::ui::HouseKitQuote Q;
	Q.known = ShownKitQuote.bKnown;
	Q.ok = ShownKitQuote.bOk;
	Q.refusal = IhUI::ToUtf8(ShownKitQuote.Refusal.ToString());
	Q.reason = IhUI::ToUtf8(ShownKitQuote.Reason);
	Q.cost = ShownKitQuote.Cost;
	Q.buildDays = ShownKitQuote.BuildDays;
	Q.needsPermit = ShownKitQuote.bNeedsPermit;
	Q.permitFee = ShownKitQuote.PermitFee;
	Q.permitDays = ShownKitQuote.PermitDays;
	Q.permitPending = ShownKitQuote.bPermitPending;
	const ih::ui::HouseKitOfferVM V = ih::ui::buildHouseKitOffer(KitRooms, KitStoreys, Q);
	KitAction = bShown ? static_cast<int32>(V.action) : 0;

	ShowIf(HouseKitCard.Get(), bShown, ESlateVisibility::Visible);
	SetTextIf(HouseKitRoomsText, T(V.roomsLine));
	SetTextIf(HouseKitStoreysText, T(V.storeysLine));
	const std::string Price = V.costTag.empty() ? std::string() : V.costTag + " · " + V.daysTag;
	SetLine(HouseKitPriceText, T(Price));
	SetLine(HouseKitPermitText, T(V.permitTag));
	SetLine(HouseKitReasonText, T(V.reason));
	SetTextTone(HouseKitReasonText, V.reasonIsWarning ? EIhTone::Warning : EIhTone::Danger);
	if (UIhButton* B = Cast<UIhButton>(HouseKitButton.Get()))
	{
		B->SetLabel(T(V.buttonLabel));
		B->SetDimmed(V.action == ih::ui::HouseKitAction::None);
	}
	OnHouseKitUpdated(bShown, KitRooms, KitStoreys, ShownKitQuote);
}

void UIhBuildBuyScreen::StepKitRooms(int32 Delta)
{
	KitRooms = ih::ui::clampKitRooms(KitRooms + Delta); // RefreshHouseKit caps it to the lot
	RefreshHouseKit();
}

void UIhBuildBuyScreen::StepKitStoreys(int32 Delta)
{
	KitStoreys = ih::ui::clampKitStoreys(KitStoreys + Delta);
	RefreshHouseKit();
}

void UIhBuildBuyScreen::BuildHouseFromCard()
{
	if (KitAction == static_cast<int32>(ih::ui::HouseKitAction::None) || !HouseKitHandler.IsBound())
	{
		return;
	}
	// Builds it (or files the one permit for the whole house). Build then fires
	// OnPlanChanged, the bridge hands over the new plan and the card goes away.
	HouseKitHandler.Execute(KitRooms, KitStoreys, true);
	RefreshHouseKit();
}

void UIhBuildBuyScreen::SetBuildKnowledge(int64 PlayerSoul, const TMap<int64, FString>& KnownNames)
{
	if (!State)
	{
		State = new FIhBuildBuyState();
	}
	State->Know.playerSoul = PlayerSoul;
	State->Know.knownNames.clear();
	for (const TPair<int64, FString>& Known : KnownNames)
	{
		State->Know.knownNames[Known.Key] = IhUI::ToUtf8(Known.Value);
	}
	Rebuild();
}

void UIhBuildBuyScreen::SetBuildListed(bool bListed)
{
	if (!State)
	{
		State = new FIhBuildBuyState();
	}
	State->Know.listed = bListed;
	Rebuild();
}

void UIhBuildBuyScreen::SetCalendar(int32 StartYear, const FString& YearPrefix)
{
	if (!State)
	{
		State = new FIhBuildBuyState();
	}
	State->Know.startYear = StartYear;
	State->Know.yearPrefix = IhUI::ToUtf8(YearPrefix);
	Rebuild();
}

void UIhBuildBuyScreen::SetHoveredPlacement(FString PieceId, int32 X, int32 Y, int32 Floor, int32 Rot)
{
	if (PieceId.IsEmpty())
	{
		ClearHovered();
		return;
	}
	if (!EnsureData())
	{
		return;
	}
	const std::string Id = IhUI::ToUtf8(PieceId);
	ihb::Side EdgeSide = ihb::Side::None;
	if (IhBuildBuyImpl::IsEdgePiece(State->Catalog, Id))
	{
		static const ihb::Side Sides[4] = {ihb::Side::N, ihb::Side::E, ihb::Side::S, ihb::Side::W};
		EdgeSide = Sides[Rot & 3];
	}
	State->Hovered = ihb::Action::place(Id, X, Y, Floor, EdgeSide, Rot);
	State->bHasHovered = true;
	bHoverVerdict = false; // a new spot: Build's verdict for it follows (SetHoveredBuildVerdict)
	bTagCentered = false; // a real cursor again: the tag follows it
	Rebuild();
}

void UIhBuildBuyScreen::SetHoveredDemolish(int32 PieceUid)
{
	if (!State || PieceUid <= 0)
	{
		ClearHovered();
		return;
	}
	State->Hovered = ihb::Action::demolish(static_cast<uint32>(PieceUid));
	State->bHasHovered = true;
	bHoverVerdict = false;
	bTagCentered = false;
	Rebuild();
}

void UIhBuildBuyScreen::ClearHovered()
{
	bHoverVerdict = false;
	if (State && State->bHasHovered)
	{
		State->bHasHovered = false;
		Rebuild();
	}
}

void UIhBuildBuyScreen::SetPlacementTagScreenPosition(FVector2D ScreenPosition)
{
	bTagPositionSet = true;
	bTagCentered = false;
	TagPosition = ScreenPosition;
}

void UIhBuildBuyScreen::SelectPiece(int32 PieceUid)
{
	if (!State)
	{
		State = new FIhBuildBuyState();
	}
	State->Selected = PieceUid > 0 ? static_cast<uint32>(PieceUid) : 0u;
	Rebuild();
}

void UIhBuildBuyScreen::SelectTab(int32 TabIndex)
{
	CurrentTab = ShownTabs.Num() > 0 ? FMath::Clamp(TabIndex, 0, ShownTabs.Num() - 1) : 0;
	ApplyCatalog();
}

void UIhBuildBuyScreen::StagePreview()
{
	if (!EnsureData())
	{
		return;
	}
	ihb::Plan PreviewPlan;
	ihb::Builder PreviewWho;
	ih::ui::BuildKnowledge PreviewKnow;
	ih::ui::buildPreviewContext(State->Catalog, State->Rules, PreviewPlan, PreviewWho, PreviewKnow);
	State->Know = PreviewKnow;
	// The signed step (an Echo), and a big pool hovered over the small one.
	State->Selected = 0;
	for (const ihb::Piece& P : PreviewPlan.pieces)
	{
		if (P.def == "initials_step")
		{
			State->Selected = P.uid;
		}
	}
	State->Hovered = ihb::Action::place("pool_large", 1, 4);
	State->bHasHovered = true;
	bTagCentered = true;
	bStagingPreview = true;
	SetBuildContext(PreviewPlan, PreviewWho);
	bStagingPreview = false;
}

// --- view models ------------------------------------------------------------------------------

void UIhBuildBuyScreen::Rebuild()
{
	using namespace IhBuildBuyImpl;
	ShownTabs.Reset();
	ShownEntries.Reset();
	ShownTraces.Reset();
	ShownListedLine = FText::GetEmpty();
	ShownTag = FIhPlacementTagVM();
	ShownPiece = FIhInspectPieceVM();
	bShownPiece = false;
	if (State && !State->bDataTried)
	{
		ReloadBuildData(); // loads the CSVs, then calls Rebuild again
		return;
	}
	if (!State || !State->bDataLoaded)
	{
		SetTextIf(HeadingText, LOCTEXT("BuildNoData", "Build"));
		SetTextIf(WealthText, LOCTEXT("BuildNoDataBody", "The build catalog isn't here yet (Data/Build)."));
		ApplyCatalog();
		ApplyTag();
		ApplyInspect();
		return;
	}
	const ihb::Action* Hover = State->bHasHovered ? &State->Hovered : nullptr;
	const ih::ui::BuildBuyVM VM = ih::ui::buildBuildBuy(State->Catalog, State->Rules, State->Plan, State->Who, Hover,
		State->Know, State->Selected);

	TArray<ih::ui::BuyTab> TabOrder;
	for (const ih::ui::BuyTabVM& Tab : VM.catalog.tabs)
	{
		FIhBuyTabVM& Out = ShownTabs.AddDefaulted_GetRef();
		Out.TabId = FName(Tab.id.c_str());
		Out.Label = T(Tab.label);
		Out.Count = Tab.count;
		Out.Available = Tab.available;
		TabOrder.Add(Tab.tab);
	}
	for (const ih::ui::BuyEntryVM& E : VM.catalog.entries)
	{
		ShownEntries.Add(ToEntry(E, TabOrder.IndexOfByKey(E.tab)));
	}
	CurrentTab = ShownTabs.Num() > 0 ? FMath::Clamp(CurrentTab, 0, ShownTabs.Num() - 1) : 0;
	SetTextIf(HeadingText, T(VM.catalog.heading));
	SetTextIf(WealthText, T(VM.catalog.subheading));

	ShownTag = ToTag(VM.placement);
	ApplyBuildVerdictToTag();
	if (VM.inspect.selected >= 0)
	{
		ShownPiece = ToPiece(VM.inspect.pieces[size_t(VM.inspect.selected)]);
		bShownPiece = true;
	}
	for (const ih::ui::BuildEchoVM& Trace : VM.inspect.traces)
	{
		ShownTraces.Add(ToEcho(Trace));
	}
	ShownListedLine = T(VM.inspect.listedLine);
	ApplyCatalog();
	ApplyTag();
	ApplyInspect();
}

// --- applying to the code layout -------------------------------------------------------------

void UIhBuildBuyScreen::ApplyCatalog()
{
	using namespace IhBuildBuyImpl;
	OnCatalogUpdated(ShownTabs, ShownEntries, CurrentTab);
	if (!WidgetTree || !TabBar || !EntryList)
	{
		return;
	}
	FIhLayoutBuilder Build(*this, *WidgetTree);

	// Tabs (pooled pills).
	while (TabButtons.Num() < ShownTabs.Num())
	{
		const int32 Index = TabButtons.Num();
		UIhButton* TabButton = Build.Button(FText::GetEmpty(), EIhButtonLook::Pill);
		TabButton->OnClicked().AddWeakLambda(this, [this, Index]() { SelectTab(Index); });
		IhSlot::H(TabBar, TabButton, FMargin(0.f, 0.f, 6.f, 0.f));
		TabButtons.Add(TabButton);
	}
	for (int32 i = 0; i < TabButtons.Num(); ++i)
	{
		UIhButton* TabButton = TabButtons[i].Get();
		if (!TabButton)
		{
			continue;
		}
		const bool bShow = ShownTabs.IsValidIndex(i);
		TabButton->SetVisibility(bShow ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		if (bShow)
		{
			TabButton->SetLabel(ShownTabs[i].Label);
			TabButton->SetActive(i == CurrentTab);
			TabButton->SetGreyed(ShownTabs[i].Available == 0);
		}
	}

	// Entries of the current tab, CardsPerRow to a row (rows and cards pooled).
	TArray<int32> InTab;
	for (int32 i = 0; i < ShownEntries.Num(); ++i)
	{
		if (ShownEntries[i].TabIndex == CurrentTab)
		{
			InTab.Add(i);
		}
	}
	const int32 PerRow = FMath::Max(1, CardsPerRow);
	while (Cards.Num() < InTab.Num())
	{
		const int32 CardIndex = Cards.Num();
		const int32 RowIndex = CardIndex / PerRow;
		while (EntryRows.Num() <= RowIndex)
		{
			UHorizontalBox* RowBox = Build.HBox();
			IhSlot::V(EntryList, RowBox, FMargin(0.f, 0.f, 0.f, CardGap));
			EntryRows.Add(RowBox);
		}
		FIhBuyCardRow Card;
		UOverlay* CardRoot = Build.Overlay();
		UIhButton* Back = Build.Button(FText::GetEmpty(), EIhButtonLook::Entry);
		Back->OnClicked().AddWeakLambda(this, [this, CardIndex]() { HandleCardClicked(CardIndex); });
		IhSlot::O(CardRoot, Back, HAlign_Fill, VAlign_Fill);

		UVerticalBox* Body = Build.VBox();
		UTextBlock* NameLine = Build.Text(FText::GetEmpty(), EIhFontRole::UI, 14.f, IhStyle::SemiBold, EIhTone::PanelText);
		IhSlot::V(Body, NameLine);
		UHorizontalBox* Facts = Build.HBox();
		UTextBlock* CostLine = Build.Text(FText::GetEmpty(), EIhFontRole::Record, 13.f, IhStyle::SemiBold, EIhTone::PanelText);
		UTextBlock* DaysLine = Build.Text(FText::GetEmpty(), EIhFontRole::Record, 11.f, IhStyle::Regular, EIhTone::Muted);
		IhSlot::H(Facts, CostLine, FMargin(0.f), VAlign_Center);
		IhSlot::H(Facts, DaysLine, FMargin(8.f, 0.f, 0.f, 0.f), VAlign_Center, 1.f);
		UTextBlock* PermitLine = Build.Text(LOCTEXT("BuildPermitBadge", "PERMIT"), EIhFontRole::Record, 9.f, IhStyle::Bold, EIhTone::Warning);
		UBorder* Permit = Build.Box(EIhTone::Clear, 5.f, FMargin(5.f, 1.f), 1.f, EIhTone::Warning, 1.f);
		Permit->SetContent(PermitLine);
		IhSlot::H(Facts, Permit, FMargin(6.f, 0.f, 0.f, 0.f), VAlign_Center);
		UBorder* MarkBox = Build.Box(EIhTone::Clear, 5.f, FMargin(5.f, 1.f), 1.f, EIhTone::InkOnDark, 1.f);
		MarkBox->SetContent(Build.Text(LOCTEXT("BuildMarkBadge", "YOUR MARK"), EIhFontRole::Record, 9.f, IhStyle::Bold, EIhTone::InkOnDark));
		IhSlot::H(Facts, MarkBox, FMargin(6.f, 0.f, 0.f, 0.f), VAlign_Center);
		IhSlot::V(Body, Facts, FMargin(0.f, 4.f, 0.f, 0.f));
		UTextBlock* ReasonLine = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 11.f, IhStyle::Regular, EIhTone::Danger, 0.9f);
		IhSlot::V(Body, ReasonLine, FMargin(0.f, 4.f, 0.f, 0.f));
		Body->SetVisibility(ESlateVisibility::HitTestInvisible); // clicks go to the card's button
		IhSlot::O(CardRoot, Body, HAlign_Fill, VAlign_Top, FMargin(12.f, 10.f));

		UWidget* CardBox = Build.Sized(CardRoot, CardWidth, 0.f);
		IhSlot::H(EntryRows[RowIndex].Get(), CardBox, FMargin(0.f, 0.f, CardGap, 0.f), VAlign_Fill);
		Card.Root = CardBox;
		Card.Button = Back;
		Card.Name = NameLine;
		Card.Cost = CostLine;
		Card.Days = DaysLine;
		Card.PermitBadge = Permit;
		Card.PermitText = PermitLine;
		Card.MarkBadge = MarkBox;
		Card.Reason = ReasonLine;
		Cards.Add(Card);
	}
	for (int32 i = 0; i < Cards.Num(); ++i)
	{
		FIhBuyCardRow& Card = Cards[i];
		const bool bShow = InTab.IsValidIndex(i);
		ShowIf(Card.Root.Get(), bShow);
		Card.Entry = bShow ? InTab[i] : INDEX_NONE;
		if (!bShow)
		{
			continue;
		}
		const FIhBuyEntryVM& E = ShownEntries[Card.Entry];
		SetTextIf(Card.Name.Get(), E.Name);
		SetTextIf(Card.Cost.Get(), E.CostTag);
		SetTextIf(Card.Days.Get(), E.DaysTag);
		ShowIf(Card.PermitBadge.Get(), E.bPermit);
		ShowIf(Card.MarkBadge.Get(), E.bSignature);
		SetLine(Card.Reason.Get(), E.bAvailable ? FText::GetEmpty() : E.Reason);
		SetTextTone(Card.Name.Get(), E.bAvailable ? EIhTone::PanelText : EIhTone::Muted);
		SetTextTone(Card.Cost.Get(), E.bAvailable ? EIhTone::PanelText : EIhTone::Muted);
		if (UIhButton* Back = Card.Button.Get())
		{
			Back->SetGreyed(!E.bAvailable);
			Back->SetActive(E.bAvailable && E.PieceId == PickedPieceId);
			// Hover shows why (and what it costs with the permit).
			Back->SetToolTipText(E.bAvailable ? (E.bPermit ? E.PermitTag : FText::GetEmpty()) : E.Reason);
		}
	}
	for (int32 r = 0; r < EntryRows.Num(); ++r)
	{
		ShowIf(EntryRows[r].Get(), r * PerRow < InTab.Num());
	}
	if (EntryDetailText && PickedPieceId.IsEmpty())
	{
		EntryDetailText->SetText(ShownEntries.Num() > 0
			? LOCTEXT("BuildPickHint", "Pick a piece to place it. Greyed pieces say why not.")
			: FText::GetEmpty());
	}
}

void UIhBuildBuyScreen::ShowEntryDetail(int32 EntryIndex)
{
	if (!EntryDetailText || !ShownEntries.IsValidIndex(EntryIndex))
	{
		return;
	}
	const FIhBuyEntryVM& E = ShownEntries[EntryIndex];
	const FText Body = E.bAvailable ? E.Hint : E.Reason;
	TArray<FText> Parts;
	Parts.Add(E.Name);
	if (E.bPermit)
	{
		Parts.Add(E.PermitTag);
	}
	if (!Body.IsEmpty())
	{
		Parts.Add(Body);
	}
	EntryDetailText->SetText(FText::Join(FText::FromString(TEXT(". ")), Parts));
}

void UIhBuildBuyScreen::HandleCardClicked(int32 RowIndex)
{
	if (!Cards.IsValidIndex(RowIndex) || !ShownEntries.IsValidIndex(Cards[RowIndex].Entry))
	{
		return;
	}
	const int32 EntryIndex = Cards[RowIndex].Entry;
	ShowEntryDetail(EntryIndex);
	const FIhBuyEntryVM& E = ShownEntries[EntryIndex];
	if (!E.bAvailable)
	{
		return; // greyed: the reason is all there is
	}
	PickedPieceId = E.PieceId;
	for (const FIhBuyCardRow& Card : Cards)
	{
		if (UIhButton* Back = Card.Button.Get())
		{
			Back->SetActive(ShownEntries.IsValidIndex(Card.Entry) && ShownEntries[Card.Entry].PieceId == PickedPieceId);
		}
	}
	OnPieceChosen.Broadcast(PickedPieceId);
}

void UIhBuildBuyScreen::ApplyTag()
{
	using namespace IhBuildBuyImpl;
	OnPlacementTagUpdated(ShownTag);
	ShowIf(PlacementTag, ShownTag.bVisible, ESlateVisibility::HitTestInvisible);
	if (!ShownTag.bVisible)
	{
		return;
	}
	SetTextIf(TagTitleText, ShownTag.Title);
	SetTextIf(TagCostText, ShownTag.CostTag);
	SetTextIf(TagDaysText, ShownTag.DaysTag);
	SetLine(TagPermitText, ShownTag.PermitTag);
	SetLine(TagTotalText.Get(), ShownTag.TotalTag);
	SetLine(TagReasonText, ShownTag.Reason);
	SetLine(TagAlsoText, ShownTag.AlsoRemoved);
	// Green edge when it will go through, amber-yellow for "file a permit first", red for no.
	const EIhTone EdgeTone = ShownTag.bOk ? EIhTone::Good : (ShownTag.bNeedsPermitFirst ? EIhTone::Warning : EIhTone::Danger);
	SetBoxTone(TagBorder.Get(), EIhTone::Panel, 1.f, EdgeTone, 1.5f);
	SetTextTone(TagReasonText, ShownTag.bNeedsPermitFirst ? EIhTone::Warning : EIhTone::Danger);
	SetTextTone(TagCostText, ShownTag.bRefund ? EIhTone::Good : (ShownTag.bPriced ? EIhTone::PanelText : EIhTone::Muted));
}

void UIhBuildBuyScreen::ApplyInspect()
{
	using namespace IhBuildBuyImpl;
	OnInspectUpdated(ShownPiece, bShownPiece, ShownTraces);
	SetLine(InspectListedText.Get(), ShownListedLine);
	ShowIf(InspectDetails.Get(), bShownPiece);
	ShowIf(InspectEmptyText.Get(), !bShownPiece);
	if (bShownPiece)
	{
		SetTextIf(InspectNameText, ShownPiece.Name);
		SetTextIf(InspectFloorText.Get(), ShownPiece.FloorLabel);
		SetTextIf(InspectBuiltText, FText::Format(LOCTEXT("BuildBuiltLine", "{0}, {1}"), ShownPiece.BuiltBy, ShownPiece.BuiltYear));
		SetTextIf(InspectConditionText, FText::Format(LOCTEXT("BuildCondition", "{0}  {1}%"), ShownPiece.ConditionLabel, FText::AsNumber(ShownPiece.ConditionPct)));
		IhSlot::SetBar(ConditionBar, ShownPiece.ConditionPct / 100.f);
		const EIhTone Wear = ShownPiece.ConditionPct >= 60 ? EIhTone::Good : (ShownPiece.ConditionPct >= 40 ? EIhTone::Warning : EIhTone::Danger);
		SetBoxTone(ConditionBar.Fill.Get(), Wear);
		SetLine(InspectReadyText.Get(), ShownPiece.ReadyLine);
		SetLine(InspectMarkText, ShownPiece.Mark.IsEmpty() ? FText::GetEmpty()
			: FText::Format(LOCTEXT("BuildMarkLine", "Carved in it: \"{0}\""), ShownPiece.Mark));
		SetLine(InspectRestoredText.Get(), ShownPiece.RestoredBy);
	}
	// The echo: the selected piece's, or with nothing selected, what's missing.
	// Player-only, amber, never said as something the character knows.
	FIhBuildEchoVM Echo;
	if (bShownPiece && ShownPiece.Echo.bPresent)
	{
		Echo = ShownPiece.Echo;
	}
	else if (!bShownPiece && ShownTraces.Num() > 0)
	{
		Echo = ShownTraces[0];
	}
	ShowIf(EchoPanel, Echo.bPresent);
	SetTextIf(EchoText, Echo.Text);
	SetTextIf(EchoNoteText.Get(), Echo.Note);
	SetBoxTone(Cast<UBorder>(EchoPanel), EIhTone::Panel, 1.f, EIhTone::Echo, Echo.bStrong ? 2.f : 1.f);
}

// --- tick: the tag follows the cursor ------------------------------------------------------------

void UIhBuildBuyScreen::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (ShownTag.bVisible)
	{
		PlaceTag(MyGeometry);
	}
}

void UIhBuildBuyScreen::PlaceTag(const FGeometry& MyGeometry)
{
	UCanvasPanelSlot* TagSlotPtr = TagCanvasSlot.Get();
	if (!TagSlotPtr || !PlacementTag)
	{
		return;
	}
	const FVector2D Area(MyGeometry.GetLocalSize());
	FVector2D Where(0.0, 0.0);
	if (bTagCentered)
	{
		Where = Area * 0.5 + FVector2D(-140.0, -160.0);
	}
	else if (bTagPositionSet)
	{
		// Already in the viewport's widget space (this screen fills the viewport).
		Where = TagPosition + TagCursorOffset;
	}
	else
	{
		if (!FSlateApplication::IsInitialized())
		{
			return;
		}
		const FVector2D MousePos(FSlateApplication::Get().GetCursorPos());
		const FVector2D Local(MyGeometry.AbsoluteToLocal(MousePos));
		Where = Local + TagCursorOffset;
	}
	// Keep it on screen.
	const FVector2D TagSize(PlacementTag->GetDesiredSize());
	Where.X = FMath::Clamp(Where.X, 8.0, FMath::Max(8.0, Area.X - TagSize.X - 8.0));
	Where.Y = FMath::Clamp(Where.Y, 8.0, FMath::Max(8.0, Area.Y - TagSize.Y - 8.0));
	TagSlotPtr->SetPosition(Where);
}

// --- layout -------------------------------------------------------------------------------------

void UIhBuildBuyScreen::BuildCodeLayout(FIhLayoutBuilder& Build)
{
	using namespace IhBuildBuyImpl;
	UCanvasPanel* Root = Build.Canvas(TEXT("Root"));
	Build.Tree.RootWidget = Root;

	// Bottom left: the catalog.
	{
		UBorder* CatalogPanel = Build.Panel(FMargin(18.f, 14.f), 16.f);
		CatalogPanel->SetVisibility(ESlateVisibility::Visible); // the grid scrolls; clicks stay in it
		UVerticalBox* Column = Build.VBox();
		UHorizontalBox* Header = Build.HBox();
		UVerticalBox* Titles = Build.VBox();
		IhSlot::V(Titles, Build.Label(LOCTEXT("BuildKicker", "Build and buy"), EIhTone::InkOnDark));
		HeadingText = Build.Text(LOCTEXT("BuildHeading", "Build"), EIhFontRole::Title, 32.f, IhStyle::Black, EIhTone::PanelText, 1.f, TEXT("HeadingText"));
		IhSlot::V(Titles, HeadingText);
		IhSlot::H(Header, Titles, FMargin(0.f), VAlign_Bottom, 1.f);
		UIhButton* Close = Build.Button(LOCTEXT("BuildClose", "Close"), EIhButtonLook::Chip, LOCTEXT("KeyEsc", "Esc"), TEXT("CloseButton"));
		IhSlot::H(Header, Close, FMargin(0.f), VAlign_Top);
		CloseButton = Close;
		IhSlot::V(Column, Header);
		WealthText = Build.Para(FText::GetEmpty(), EIhFontRole::Record, 12.f, IhStyle::Medium, EIhTone::Muted, 1.f, TEXT("WealthText"));
		IhSlot::V(Column, WealthText, FMargin(0.f, 2.f, 0.f, 10.f));

		UScrollBox* TabScroll = Build.Scroll();
		TabScroll->SetOrientation(Orient_Horizontal);
		TabBar = Build.HBox(TEXT("TabBar"));
		TabScroll->AddChild(TabBar);
		IhSlot::V(Column, TabScroll, FMargin(0.f, 0.f, 0.f, 10.f));

		UScrollBox* Grid = Build.Scroll();
		EntryList = Build.VBox(TEXT("EntryList"));
		Grid->AddChild(EntryList);
		IhSlot::V(Column, Build.Sized(Grid, 0.f, 300.f));

		IhSlot::V(Column, Build.Rule(), FMargin(0.f, 6.f, 0.f, 8.f));
		EntryDetailText = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 12.f, IhStyle::Regular, EIhTone::Muted, 1.f, TEXT("EntryDetailText"));
		IhSlot::V(Column, EntryDetailText);

		const float Inner = CardsPerRow * (CardWidth + CardGap);
		CatalogPanel->SetContent(Build.Sized(Column, Inner, 0.f));
		IhSlot::Pin(Root, CatalogPanel, BottomLeft, FVector2D(0.f, 1.f), FVector2D(Edge, -Edge));
	}

	// The placement tag, moved to the cursor every frame.
	{
		UBorder* Tag = Build.Box(EIhTone::Panel, 12.f, FMargin(14.f, 10.f), 1.f, EIhTone::Good, 1.5f, TEXT("PlacementTag"));
		UVerticalBox* Box = Build.VBox();
		TagTitleText = Build.Text(FText::GetEmpty(), EIhFontRole::UI, 15.f, IhStyle::Bold, EIhTone::PanelText, 1.f, TEXT("TagTitleText"));
		IhSlot::V(Box, TagTitleText);
		UHorizontalBox* Price = Build.HBox();
		TagCostText = Build.Text(FText::GetEmpty(), EIhFontRole::Title, 28.f, IhStyle::Black, EIhTone::PanelText, 1.f, TEXT("TagCostText"));
		TagDaysText = Build.Text(FText::GetEmpty(), EIhFontRole::Record, 12.f, IhStyle::Medium, EIhTone::Muted, 1.f, TEXT("TagDaysText"));
		IhSlot::H(Price, TagCostText, FMargin(0.f), VAlign_Bottom);
		IhSlot::H(Price, TagDaysText, FMargin(10.f, 0.f, 0.f, 5.f), VAlign_Bottom);
		IhSlot::V(Box, Price, FMargin(0.f, 2.f, 0.f, 0.f));
		TagPermitText = Build.Text(FText::GetEmpty(), EIhFontRole::Record, 11.f, IhStyle::Medium, EIhTone::Warning, 1.f, TEXT("TagPermitText"));
		IhSlot::V(Box, TagPermitText, FMargin(0.f, 2.f, 0.f, 0.f));
		UTextBlock* Total = Build.Text(FText::GetEmpty(), EIhFontRole::Record, 11.f, IhStyle::Regular, EIhTone::Muted);
		IhSlot::V(Box, Total, FMargin(0.f, 1.f, 0.f, 0.f));
		TagReasonText = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 13.f, IhStyle::Medium, EIhTone::Danger, 1.f, TEXT("TagReasonText"));
		IhSlot::V(Box, TagReasonText, FMargin(0.f, 6.f, 0.f, 0.f));
		TagAlsoText = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 12.f, IhStyle::Regular, EIhTone::Muted, 1.f, TEXT("TagAlsoText"));
		IhSlot::V(Box, TagAlsoText, FMargin(0.f, 4.f, 0.f, 0.f));
		Tag->SetContent(Build.Sized(Box, 280.f, 0.f));
		Tag->SetVisibility(ESlateVisibility::Collapsed);
		TagCanvasSlot = IhSlot::Pin(Root, Tag, TopLeft, FVector2D::ZeroVector, FVector2D::ZeroVector);
		PlacementTag = Tag;
		TagBorder = Tag;
		TagTotalText = Total;
	}

	// Bottom right, above the HUD's key chips: the inspect card.
	{
		UBorder* Card = Build.Panel(FMargin(18.f, 14.f), 16.f, TEXT("InspectCard"));
		UVerticalBox* Box = Build.VBox();
		IhSlot::V(Box, Build.Label(LOCTEXT("BuildInspect", "Inspect")));
		UTextBlock* Empty = Build.Para(LOCTEXT("BuildInspectEmpty", "Click a piece of the house to see who built it and how it has worn."),
			EIhFontRole::UI, 13.f, IhStyle::Regular, EIhTone::Muted);
		IhSlot::V(Box, Empty, FMargin(0.f, 4.f, 0.f, 0.f));

		UVerticalBox* Details = Build.VBox();
		InspectNameText = Build.Text(FText::GetEmpty(), EIhFontRole::Title, 26.f, IhStyle::Black, EIhTone::PanelText, 1.f, TEXT("InspectNameText"));
		IhSlot::V(Details, InspectNameText, FMargin(0.f, 2.f, 0.f, 0.f));
		UTextBlock* Floor = Build.Label(FText::GetEmpty());
		IhSlot::V(Details, Floor);
		InspectBuiltText = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 13.f, IhStyle::Medium, EIhTone::PanelText, 1.f, TEXT("InspectBuiltText"));
		IhSlot::V(Details, InspectBuiltText, FMargin(0.f, 8.f, 0.f, 0.f));
		UHorizontalBox* Wear = Build.HBox();
		InspectConditionText = Build.Text(FText::GetEmpty(), EIhFontRole::Record, 12.f, IhStyle::Medium, EIhTone::Muted, 1.f, TEXT("InspectConditionText"));
		IhSlot::H(Wear, InspectConditionText, FMargin(0.f), VAlign_Center, 1.f);
		ConditionBar = Build.Bar(EIhTone::Good, 110.f, 6.f);
		IhSlot::H(Wear, ConditionBar.Root, FMargin(10.f, 0.f, 0.f, 0.f), VAlign_Center);
		IhSlot::V(Details, Wear, FMargin(0.f, 6.f, 0.f, 0.f));
		UTextBlock* Ready = Build.Text(FText::GetEmpty(), EIhFontRole::UI, 12.f, IhStyle::Medium, EIhTone::InkOnDark);
		IhSlot::V(Details, Ready, FMargin(0.f, 4.f, 0.f, 0.f));
		InspectMarkText = Build.Para(FText::GetEmpty(), EIhFontRole::Record, 13.f, IhStyle::Medium, EIhTone::PanelText, 1.f, TEXT("InspectMarkText"));
		IhSlot::V(Details, InspectMarkText, FMargin(0.f, 6.f, 0.f, 0.f));
		UTextBlock* Restored = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 12.f, IhStyle::Regular, EIhTone::Muted);
		IhSlot::V(Details, Restored, FMargin(0.f, 4.f, 0.f, 0.f));
		IhSlot::V(Box, Details);
		// Heritage listing: public record, so ordinary ink (not Echo amber).
		UTextBlock* Listed = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 12.f, IhStyle::Medium, EIhTone::PanelText);
		Listed->SetVisibility(ESlateVisibility::Collapsed);
		IhSlot::V(Box, Listed, FMargin(0.f, 8.f, 0.f, 0.f));

		// The echo: amber, and only ever the player's feeling.
		UBorder* Echo = Build.Box(EIhTone::Panel, 12.f, FMargin(14.f, 10.f), 1.f, EIhTone::Echo, 1.5f, TEXT("EchoPanel"));
		UVerticalBox* EchoBox = Build.VBox();
		UTextBlock* EchoLabel = Build.Label(LOCTEXT("BuildEcho", "Echo"), EIhTone::Echo);
		IhSlot::V(EchoBox, EchoLabel);
		EchoText = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 14.f, IhStyle::Medium, EIhTone::Echo, 1.f, TEXT("EchoText"));
		IhSlot::V(EchoBox, EchoText, FMargin(0.f, 3.f, 0.f, 0.f));
		UTextBlock* EchoNote = Build.Text(FText::GetEmpty(), EIhFontRole::UI, 12.f, IhStyle::Regular, EIhTone::Muted);
		IhSlot::V(EchoBox, EchoNote, FMargin(0.f, 2.f, 0.f, 0.f));
		Echo->SetContent(EchoBox);
		Echo->SetVisibility(ESlateVisibility::Collapsed);
		IhSlot::V(Box, Echo, FMargin(0.f, 10.f, 0.f, 0.f));

		Card->SetContent(Build.Sized(Box, 300.f, 0.f));
		IhSlot::Pin(Root, Card, BottomRight, FVector2D(1.f, 1.f), FVector2D(-Edge, -(Edge + 64.f)));
		InspectCard = Card;
		InspectEmptyText = Empty;
		InspectDetails = Details;
		InspectFloorText = Floor;
		InspectReadyText = Ready;
		InspectRestoredText = Restored;
		InspectListedText = Listed;
		EchoPanel = Echo;
		EchoLabelText = EchoLabel;
		EchoNoteText = EchoNote;
	}
	// Top centre, only on an empty lot in build mode (UI-13): build a whole house at once.
	{
		UBorder* Card = Build.Panel(FMargin(20.f, 16.f), 16.f, TEXT("HouseKitCard"));
		Card->SetVisibility(ESlateVisibility::Collapsed);
		UVerticalBox* Box = Build.VBox();
		const ih::ui::HouseKitOfferVM Words = ih::ui::buildHouseKitOffer(KitRooms, KitStoreys, ih::ui::HouseKitQuote{});
		IhSlot::V(Box, Build.Label(T(Words.kicker), EIhTone::InkOnDark));
		IhSlot::V(Box, Build.Text(T(Words.title), EIhFontRole::Title, 32.f, IhStyle::Black, EIhTone::PanelText));
		IhSlot::V(Box, Build.Para(T(Words.body), EIhFontRole::UI, 13.f, IhStyle::Regular, EIhTone::Muted), FMargin(0.f, 4.f, 0.f, 10.f));
		auto Stepper = [&](TObjectPtr<UTextBlock>& Value, FName Name, TFunction<void(int32)> Step)
		{
			UHorizontalBox* Row = Build.HBox();
			UIhButton* Less = Build.Button(LOCTEXT("KitLess", "-"), EIhButtonLook::Pill);
			UIhButton* More = Build.Button(LOCTEXT("KitMore", "+"), EIhButtonLook::Pill);
			Less->OnClicked().AddWeakLambda(this, [Step]() { Step(-1); });
			More->OnClicked().AddWeakLambda(this, [Step]() { Step(1); });
			UTextBlock* Text = Build.Text(FText::GetEmpty(), EIhFontRole::UI, 15.f, IhStyle::SemiBold, EIhTone::PanelText, 1.f, Name);
			Text->SetJustification(ETextJustify::Center);
			IhSlot::H(Row, Less, FMargin(0.f), VAlign_Center);
			IhSlot::H(Row, Build.Sized(Text, 110.f, 0.f), FMargin(6.f, 0.f), VAlign_Center);
			IhSlot::H(Row, More, FMargin(0.f), VAlign_Center);
			Value = Text;
			return Row;
		};
		UHorizontalBox* Size = Build.HBox();
		IhSlot::H(Size, Stepper(HouseKitRoomsText, TEXT("HouseKitRoomsText"), [this](int32 D) { StepKitRooms(D); }), FMargin(0.f, 0.f, 16.f, 0.f));
		IhSlot::H(Size, Stepper(HouseKitStoreysText, TEXT("HouseKitStoreysText"), [this](int32 D) { StepKitStoreys(D); }));
		IhSlot::V(Box, Size);
		HouseKitPriceText = Build.Text(FText::GetEmpty(), EIhFontRole::Title, 26.f, IhStyle::Black, EIhTone::PanelText, 1.f, TEXT("HouseKitPriceText"));
		IhSlot::V(Box, HouseKitPriceText, FMargin(0.f, 12.f, 0.f, 0.f));
		HouseKitPermitText = Build.Text(FText::GetEmpty(), EIhFontRole::Record, 12.f, IhStyle::Medium, EIhTone::Warning, 1.f, TEXT("HouseKitPermitText"));
		IhSlot::V(Box, HouseKitPermitText, FMargin(0.f, 2.f, 0.f, 0.f));
		HouseKitReasonText = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 13.f, IhStyle::Medium, EIhTone::Danger, 1.f, TEXT("HouseKitReasonText"));
		IhSlot::V(Box, HouseKitReasonText, FMargin(0.f, 6.f, 0.f, 0.f));
		UIhButton* BuildIt = Build.Button(T(Words.buttonLabel), EIhButtonLook::Primary, FText::GetEmpty(), TEXT("HouseKitButton"));
		IhSlot::V(Box, BuildIt, FMargin(0.f, 12.f, 0.f, 0.f), HAlign_Left);
		HouseKitButton = BuildIt;
		Card->SetContent(Build.Sized(Box, 420.f, 0.f));
		IhSlot::Pin(Root, Card, TopCenter, FVector2D(0.5f, 0.f), FVector2D(0.f, Edge + 120.f));
		HouseKitCard = Card;
	}
	SetDefaultFocus(CloseButton.Get());
}

#undef LOCTEXT_NAMESPACE
