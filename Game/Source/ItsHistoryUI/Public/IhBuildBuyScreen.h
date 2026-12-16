// Build and buy mode panels (card COL-15), code-first like every screen
// (IhScreens.h). The data comes from the Build studio's ihb:: library
// (Libs/Build) through the Libs/UI view models (ItsHistoryUI/BuildViewModels.h):
//
//   - catalog panel (bottom left): category tabs and a grid of entry cards
//     (name, cost tag, build days, permit badge), greyed with the reason when
//     ihb::availability() says no;
//   - placement tag: follows the build cursor; ihb::check() gives the cost,
//     days, permit fee and the refusal in plain words;
//   - inspect card (bottom right): the selected piece, who built it (only
//     names the character knows), the year and its condition, and an Echo
//     block in amber for ihb::recognise() hits (player-only).
//
// GameMenu layer, does not pause, input mode All (the build cursor in the
// town keeps working). Until the sim stores plans (BLD-05), the screen reads
// Data/Build/catalog.csv and rules.csv itself and `ih.ui.open buildbuy`
// stages a preview plan. See Docs/Studios/UI.md, "Build and buy panels".
#pragma once

#include "CoreMinimal.h"
#include "IhActivatableScreen.h"
#include "IhUITypes.h"

#include "IhBuildBuyScreen.generated.h"

class UBorder;
class UCanvasPanelSlot;
class UCommonButtonBase;
class UHorizontalBox;
class UIhButton;
class UTextBlock;
class UVerticalBox;
class UWidget;
struct FIhBuildBuyState;
namespace ihb
{
	struct Plan;
	struct Builder;
}

// One catalog entry (ih::ui::BuyEntryVM).
USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhBuyEntryVM
{
	GENERATED_BODY()

	// ihb::PieceDef::id ("room", "pool_small"): what SetHoveredPlacement takes.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FString PieceId;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Name;
	// Index into the tab list (FIhBuyTabVM).
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 TabIndex = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText CostTag;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 BuildDays = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText DaysTag;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bPermit = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 PermitFee = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 PermitDays = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText PermitTag;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bSignature = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bOutdoor = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bTeen = false;
	// World art's kit module is still to come (BLD-04).
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bArtPending = false;
	// Wear / keep / survivor lines.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Hint;
	// ihb::availability(): greyed with a reason when false.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bAvailable = true;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Reason;
	// ihb::refusalName ("TooYoung"), None when available.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FName Refusal;
};

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhBuyTabVM
{
	GENERATED_BODY()

	// "structure", "openings", "stairs_roofs", "yard", "furniture", "surfaces"
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FName TabId;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Label;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 Count = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 Available = 0;
};

// The tag beside the build cursor (ih::ui::PlacementTagVM, from ihb::check()).
USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhPlacementTagVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bVisible = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bOk = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bDemolish = false;
	// Fine apart from the permit, which must be filed first (a warning, not a no).
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bNeedsPermitFirst = false;
	// False only for an unknown piece or a demolish of nothing; CostTag and DaysTag are empty then.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bPriced = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Title;
	// Verdict::cost (negative = refund).
	UPROPERTY(BlueprintReadOnly, Category = "It's History") float Cost = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText CostTag;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bRefund = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 BuildDays = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText DaysTag;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bPermit = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 PermitFee = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 PermitDays = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText PermitTag;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText TotalTag;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Reason;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FName Refusal;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 BlockerUid = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText BlockerName;
	// Demolish: "Also removes: Wall (2), Sofa".
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText AlsoRemoved;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") TArray<int32> AlsoRemovedUids;
};

// A recognise() hit: for the player's eyes only, never character knowledge.
USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhBuildEchoVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bPresent = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bPlayerOnly = true;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 Strength = 0;
	// Strength >= 60: "You built this." Weaker: "This feels familiar."
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bStrong = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bMissing = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Text;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Note;
};

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhInspectPieceVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 Uid = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FString PieceId;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Name;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText FloorLabel;
	// "Built by the town" / "Built by Ada Bell" / "Built by someone you don't know".
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText BuiltBy;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bBuilderKnown = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText BuiltYear;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 ConditionPct = 100;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText ConditionLabel;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText ReadyLine;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Mark;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText RestoredBy;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FIhBuildEchoVM Echo;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIhOnBuildPieceChosen, const FString&, PieceId);

// A starter house's price on an empty lot (UI-13): the Build studio's
// FIHBuildVerdict from CheckHouseKit / BuildHouseKit, field for field, so no
// Build type appears in the UI's public headers.
USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhHouseKitQuote
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "It's History") bool bKnown = false; // false: no price (not in build mode)
	UPROPERTY(BlueprintReadWrite, Category = "It's History") bool bOk = false;
	UPROPERTY(BlueprintReadWrite, Category = "It's History") FName Refusal;       // ihb::refusalName, "NoRoom", "NotInBuildMode"
	UPROPERTY(BlueprintReadWrite, Category = "It's History") FString Reason;      // Build's plain-English fallback
	UPROPERTY(BlueprintReadWrite, Category = "It's History") float Cost = 0.f;
	UPROPERTY(BlueprintReadWrite, Category = "It's History") int32 BuildDays = 0;
	UPROPERTY(BlueprintReadWrite, Category = "It's History") bool bNeedsPermit = false;
	UPROPERTY(BlueprintReadWrite, Category = "It's History") int32 PermitFee = 0;
	UPROPERTY(BlueprintReadWrite, Category = "It's History") int32 PermitDays = 0;
	UPROPERTY(BlueprintReadWrite, Category = "It's History") bool bPermitPending = false;
};

// Prices (bBuild false) or builds (true) a starter house of Rooms x Storeys.
DECLARE_DELEGATE_RetVal_ThreeParams(FIhHouseKitQuote, FIhHouseKitHandler, int32 /*Rooms*/, int32 /*Storeys*/, bool /*bBuild*/);

// Pooled rows of the code layout (not UHT types).
struct FIhBuyCardRow
{
	TWeakObjectPtr<UWidget> Root;
	TWeakObjectPtr<UIhButton> Button;
	TWeakObjectPtr<UTextBlock> Name;
	TWeakObjectPtr<UTextBlock> Cost;
	TWeakObjectPtr<UTextBlock> Days;
	TWeakObjectPtr<UBorder> PermitBadge;
	TWeakObjectPtr<UTextBlock> PermitText;
	TWeakObjectPtr<UBorder> MarkBadge;
	TWeakObjectPtr<UTextBlock> Reason;
	int32 Entry = INDEX_NONE; // index into ShownEntries
};

UCLASS()
class ITSHISTORYUI_API UIhBuildBuyScreen : public UIhActivatableScreen
{
	GENERATED_BODY()

public:
	UIhBuildBuyScreen(const FObjectInitializer& ObjectInitializer);
	virtual ~UIhBuildBuyScreen() override;

	// --- for Sim (BLD-05) and Slice (BLD-03) ---------------------------------------
	// The plan of the building being edited and who is building, as the sim
	// knows them now (age, wealth, ownership, own room, permit, condition, today).
	// Plain C++: ihb types are not Blueprint types. Copies both.
	void SetBuildContext(const ihb::Plan& InPlan, const ihb::Builder& InWho);

	// The player's soul (ihb::SoulKey = ih::SoulId) for recognise(), and the
	// people the current character knows by name (ih::PersonId -> full name).
	// Builders not listed are never named.
	UFUNCTION(BlueprintCallable, Category = "It's History|Build")
	void SetBuildKnowledge(int64 PlayerSoul, const TMap<int64, FString>& KnownNames);

	// The building is heritage-listed (ihb::GapInput::listed). A public record,
	// so the inspector says so in ink: later owners keep most of what's here.
	UFUNCTION(BlueprintCallable, Category = "It's History|Build")
	void SetBuildListed(bool bListed);

	// The town calendar for "Year 34" (TownConfig::startYear, yearPrefix).
	UFUNCTION(BlueprintCallable, Category = "It's History|Build")
	void SetCalendar(int32 StartYear, const FString& YearPrefix);

	// Slice's build cursor: the piece under the cursor and where. X/Y are lot
	// cells (furniture: 50 cm units, 6 per cell), Floor -1..n, Rot 0..3 quarter
	// turns. Edge pieces (walls, doors, windows, fences) take their side from
	// Rot: 0 N, 1 E, 2 S, 3 W. An empty PieceId clears the tag.
	UFUNCTION(BlueprintCallable, Category = "It's History|Build")
	void SetHoveredPlacement(FString PieceId, int32 X, int32 Y, int32 Floor, int32 Rot);

	// The cursor is over a built piece in demolish mode.
	UFUNCTION(BlueprintCallable, Category = "It's History|Build")
	void SetHoveredDemolish(int32 PieceUid);

	UFUNCTION(BlueprintCallable, Category = "It's History|Build")
	void ClearHovered();

	// Where to draw the placement tag, in the viewport's widget space (what
	// UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition returns for
	// the ghost). Until called, the tag follows the mouse.
	UFUNCTION(BlueprintCallable, Category = "It's History|Build")
	void SetPlacementTagScreenPosition(FVector2D ScreenPosition);

	// Show a built piece on the inspect card (0 = none).
	UFUNCTION(BlueprintCallable, Category = "It's History|Build")
	void SelectPiece(int32 PieceUid);

	UFUNCTION(BlueprintCallable, Category = "It's History|Build")
	void SelectTab(int32 TabIndex);

	// Reads Data/Build/catalog.csv and rules.csv (see DataDirectory). Called on
	// first use; call again to pick up edited CSVs.
	UFUNCTION(BlueprintCallable, Category = "It's History|Build")
	bool ReloadBuildData();

	// Where the CSVs were read from (empty if not found).
	UFUNCTION(BlueprintPure, Category = "It's History|Build")
	FString GetDataDirectory() const;

	// A preview to look at before the sim stores plans: the town's house with
	// pieces a past life built, a hovered pool and a selected signed step
	// (ih::ui::buildPreviewContext). Used by `ih.ui.open buildbuy`.
	UFUNCTION(BlueprintCallable, Category = "It's History|Build")
	void StagePreview();

	UFUNCTION(BlueprintPure, Category = "It's History|Build")
	bool HasBuildContext() const;

	UFUNCTION(BlueprintPure, Category = "It's History|Build")
	FIhPlacementTagVM GetPlacementTag() const { return ShownTag; }

	UFUNCTION(BlueprintPure, Category = "It's History|Build")
	TArray<FIhBuyEntryVM> GetCatalogEntries() const { return ShownEntries; }

	// The player picked an available catalog entry: Slice's cursor takes it from here.
	UPROPERTY(BlueprintAssignable, Category = "It's History|Build")
	FIhOnBuildPieceChosen OnPieceChosen;

	// "Build a house" on an empty lot (UI-13). Bound by the UI's build bridge
	// while the Build studio is in build mode; the house card shows only when
	// this is bound, the plan has no house (ih::ui::isEmptyLot) and data loaded.
	FIhHouseKitHandler HouseKitHandler;
	// Re-prices the house card (call after binding or unbinding the handler).
	void RefreshHouseKit();
	// House card actions (also for a designer layout's own buttons).
	UFUNCTION(BlueprintCallable, Category = "It's History|Build") void StepKitRooms(int32 Delta);
	UFUNCTION(BlueprintCallable, Category = "It's History|Build") void StepKitStoreys(int32 Delta);
	UFUNCTION(BlueprintCallable, Category = "It's History|Build") void BuildHouseFromCard();

	// Build's own verdict for the hovered action (after SetHoveredPlacement /
	// SetHoveredDemolish): it knows permits the screen's local check can't see
	// (filed and waiting, or granted), so it has the last word on the tag.
	UFUNCTION(BlueprintCallable, Category = "It's History|Build")
	void SetHoveredBuildVerdict(bool bOk, FName Refusal, const FString& Reason, bool bPermitPending);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void BuildCodeLayout(FIhLayoutBuilder& Build) override;

	// Blueprint hooks (a WBP with its own tree draws from these).
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History|Build")
	void OnCatalogUpdated(const TArray<FIhBuyTabVM>& CatalogTabs, const TArray<FIhBuyEntryVM>& CatalogEntries, int32 SelectedTab);
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History|Build")
	void OnPlacementTagUpdated(const FIhPlacementTagVM& Tag);
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History|Build")
	void OnInspectUpdated(const FIhInspectPieceVM& Piece, bool bHasPiece, const TArray<FIhBuildEchoVM>& Traces);

	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> HeadingText;
	// "You have $400." / why nothing can be built.
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> WealthText;
	// Code layout: tab buttons and entry rows are added here (pooled).
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UHorizontalBox> TabBar;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UVerticalBox> EntryList;
	// The hovered or picked entry's hints / reason, under the grid.
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> EntryDetailText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UWidget> PlacementTag;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> TagTitleText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> TagCostText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> TagDaysText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> TagPermitText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> TagReasonText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> TagAlsoText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UWidget> InspectCard;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> InspectNameText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> InspectBuiltText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> InspectConditionText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> InspectMarkText;
	// Player-only echo block, drawn in EchoAmber.
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UWidget> EchoPanel;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> EchoText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> CloseButton;
	// The house card (UI-13), top centre, only on an empty lot in build mode.
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UWidget> HouseKitCard;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> HouseKitRoomsText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> HouseKitStoreysText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> HouseKitPriceText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> HouseKitPermitText;
	// Red for a hard no, amber for "file the permit first".
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> HouseKitReasonText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History", meta = (BindWidgetOptional)) TObjectPtr<UCommonButtonBase> HouseKitButton;

	UFUNCTION(BlueprintImplementableEvent, Category = "It's History|Build")
	void OnHouseKitUpdated(bool bShown, int32 Rooms, int32 Storeys, const FIhHouseKitQuote& Quote);

	// Placement tag offset from the cursor (slate units).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "It's History|Build") FVector2D TagCursorOffset = FVector2D(28.f, 20.f);
	// Catalog grid: cards per row.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "It's History|Build") int32 CardsPerRow = 3;

private:
	bool EnsureData();
	void Rebuild();
	void ApplyCatalog();
	void ApplyTag();
	void ApplyInspect();
	void PlaceTag(const FGeometry& MyGeometry);
	void ShowEntryDetail(int32 EntryIndex);
	void HandleCardClicked(int32 RowIndex);

	int32 KitRooms = 3;
	int32 KitStoreys = 1;
	FIhHouseKitQuote ShownKitQuote;
	int32 KitAction = 0; // ih::ui::HouseKitAction
	// Build's verdict for the hovered action (SetHoveredBuildVerdict).
	bool bHoverVerdict = false;
	bool bHoverVerdictOk = false;
	bool bHoverPermitPending = false;
	FName HoverRefusal;
	FString HoverReason;
	void ApplyBuildVerdictToTag();

	FIhBuildBuyState* State = nullptr;

	TArray<FIhBuyTabVM> ShownTabs;
	TArray<FIhBuyEntryVM> ShownEntries;
	FIhPlacementTagVM ShownTag;
	FIhInspectPieceVM ShownPiece;
	bool bShownPiece = false;
	TArray<FIhBuildEchoVM> ShownTraces;
	FText ShownListedLine;
	int32 CurrentTab = 0;
	FString PickedPieceId;
	bool bTagPositionSet = false;
	bool bTagCentered = false; // the staged preview: no cursor to follow
	bool bStagingPreview = false; // set only while StagePreview hands over its context
	FVector2D TagPosition = FVector2D::ZeroVector;

	// Code layout (null with a designer tree).
	TArray<TWeakObjectPtr<UIhButton>> TabButtons;
	TArray<TWeakObjectPtr<UHorizontalBox>> EntryRows;
	TArray<FIhBuyCardRow> Cards;
	TWeakObjectPtr<UCanvasPanelSlot> TagCanvasSlot;
	TWeakObjectPtr<UBorder> TagBorder;
	TWeakObjectPtr<UTextBlock> TagTotalText;
	TWeakObjectPtr<UTextBlock> InspectFloorText;
	TWeakObjectPtr<UTextBlock> InspectReadyText;
	TWeakObjectPtr<UTextBlock> InspectRestoredText;
	TWeakObjectPtr<UTextBlock> InspectListedText;
	TWeakObjectPtr<UTextBlock> InspectEmptyText;
	TWeakObjectPtr<UWidget> InspectDetails;
	TWeakObjectPtr<UTextBlock> EchoNoteText;
	TWeakObjectPtr<UTextBlock> EchoLabelText;
	FIhBar ConditionBar;
};
