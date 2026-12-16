#include "IhBuildBridge.h"

#include "CommonActivatableWidget.h"
#include "IHBuildSubsystem.h"
#include "IhPrimaryLayout.h"
#include "IhUISubsystem.h"
#include "Widgets/CommonActivatableWidgetContainer.h"
#include "ItsHistoryUIModule.h"

THIRD_PARTY_INCLUDES_START
#include "ItsHistoryBuild/Edit.h"
#include "ItsHistoryBuild/Plan.h"
THIRD_PARTY_INCLUDES_END

void UIhBuildBridge::Start(UIhUISubsystem* InOwner, UIHBuildSubsystem* InBuild)
{
	Owner = InOwner;
	Build = InBuild;
	if (!Build)
	{
		return;
	}
	Build->OnBuildModeChanged.AddUniqueDynamic(this, &UIhBuildBridge::HandleModeChanged);
	Build->OnPlanChanged.AddUniqueDynamic(this, &UIhBuildBridge::HandlePlanChanged);
	Build->OnBuildCursorChanged.AddUniqueDynamic(this, &UIhBuildBridge::HandleCursorChanged);
}

void UIhBuildBridge::Stop()
{
	UnbindScreen();
	if (Build)
	{
		Build->OnBuildModeChanged.RemoveDynamic(this, &UIhBuildBridge::HandleModeChanged);
		Build->OnPlanChanged.RemoveDynamic(this, &UIhBuildBridge::HandlePlanChanged);
		Build->OnBuildCursorChanged.RemoveDynamic(this, &UIhBuildBridge::HandleCursorChanged);
	}
	Build = nullptr;
	Owner = nullptr;
}

bool UIhBuildBridge::IsInBuildMode() const
{
	return Build && Build->GetBuildModeBuilding() >= 0;
}

void UIhBuildBridge::AdoptScreen(UIhBuildBuyScreen* Screen)
{
	if (Screen && IsInBuildMode())
	{
		BindScreen(Screen);
		PushContext(Build->GetBuildModeBuilding());
	}
}

void UIhBuildBridge::HandleModeChanged(int32 BuildingId)
{
	UIhUISubsystem* UI = Owner.Get();
	if (!UI)
	{
		return;
	}
	if (BuildingId < 0)
	{
		// Build left build mode (or the player closed the screen and we asked it to).
		// Close it even if another screen covers it (CloseScreen handles that).
		UIhBuildBuyScreen* Bound = BoundScreen.Get();
		UnbindScreen();
		if (Bound && (Bound->IsActivated() || IsInAnyLayer(Bound)))
		{
			TGuardValue<bool> Guard(bClosingFromBuild, true);
			UI->CloseScreen(EIhScreen::BuildBuy);
		}
		return;
	}
	UIhBuildBuyScreen* Screen = Cast<UIhBuildBuyScreen>(UI->OpenScreen(EIhScreen::BuildBuy));
	if (!Screen)
	{
		UE_LOG(LogItsHistoryUI, Warning, TEXT("Build mode on building %d, but the build-buy screen could not open."), BuildingId);
		return;
	}
	BindScreen(Screen);
	PushContext(BuildingId);
}

void UIhBuildBridge::HandlePlanChanged(int32 BuildingId)
{
	if (Build && BoundScreen.IsValid() && BuildingId == Build->GetBuildModeBuilding())
	{
		PushContext(BuildingId);
	}
}

void UIhBuildBridge::HandleCursorChanged(const FIHBuildAction& Action, const FIHBuildVerdict& Verdict)
{
	// The screen prices the tag from the plan (same ihb::check); Build's verdict
	// then corrects what only Build knows (a permit filed or granted).
	UIhBuildBuyScreen* Screen = BoundScreen.Get();
	if (!Screen)
	{
		return;
	}
	if (Action.bDemolish)
	{
		Screen->SetHoveredDemolish(Action.PieceUid);
	}
	else if (Action.Piece.IsEmpty())
	{
		Screen->ClearHovered();
	}
	else
	{
		// Edge pieces (walls, doors, windows, fences) take their side as Rot: N/E/S/W = 0..3.
		const int32 Rot = Action.Side != EIHBuildSide::None ? static_cast<int32>(Action.Side) : Action.Rotation;
		Screen->SetHoveredPlacement(Action.Piece, Action.X, Action.Y, Action.Floor, Rot);
	}
	if (Action.bDemolish || !Action.Piece.IsEmpty())
	{
		Screen->SetHoveredBuildVerdict(Verdict.bOk, Verdict.Refusal, Verdict.Reason, Verdict.bPermitPending);
	}
}

void UIhBuildBridge::HandlePieceChosen(const FString& PieceId)
{
	if (Build)
	{
		Build->SetToolFromUI(PieceId);
	}
}

FIhHouseKitQuote UIhBuildBridge::HandleHouseKit(int32 Rooms, int32 Storeys, bool bBuild)
{
	FIhHouseKitQuote Q;
	if (!IsInBuildMode())
	{
		return Q;
	}
	const FIHBuildVerdict V = bBuild ? Build->BuildHouseKit(Rooms, Storeys) : Build->CheckHouseKit(Rooms, Storeys);
	Q.bKnown = true;
	Q.bOk = V.bOk;
	Q.Refusal = V.Refusal;
	Q.Reason = V.Reason;
	Q.Cost = V.Cost;
	Q.BuildDays = V.BuildDays;
	Q.bNeedsPermit = V.bNeedsPermit;
	Q.PermitFee = V.PermitFee;
	Q.PermitDays = V.PermitDays;
	Q.bPermitPending = V.bPermitPending;
	return Q;
}

void UIhBuildBridge::HandleScreenDeactivated()
{
	UIhBuildBuyScreen* S = BoundScreen.Get();
	if (bClosingFromBuild || !S)
	{
		return; // HandleModeChanged(-1) is closing it and has unbound already
	}
	// CommonUI also deactivates a screen that another screen on the same stack
	// covers (Notebook, People, the wheel): then it is still listed with a newer
	// widget above it, and it comes back bound when that one closes. A closing
	// screen is the last in its list (the switcher removes it only after its
	// transition) or already gone from it.
	if (IsCovered(S))
	{
		return;
	}
	// The player closed the panels: leave build mode too.
	UnbindScreen();
	if (IsInBuildMode())
	{
		TGuardValue<bool> Guard(bClosingFromBuild, true);
		Build->EndBuildMode();
	}
}

bool UIhBuildBridge::IsCovered(const UIhBuildBuyScreen* Screen) const
{
	const UIhUISubsystem* UI = Owner.Get();
	const UIhPrimaryLayout* Layout = UI ? UI->GetPrimaryLayout() : nullptr;
	if (!Layout || !Screen)
	{
		return false;
	}
	UCommonActivatableWidget* AsWidget = const_cast<UIhBuildBuyScreen*>(Screen);
	for (EIhUILayer L : { EIhUILayer::Game, EIhUILayer::GameMenu, EIhUILayer::Menu, EIhUILayer::Modal })
	{
		const UCommonActivatableWidgetStack* Stack = Layout->GetLayer(L);
		if (!Stack)
		{
			continue;
		}
		const TArray<UCommonActivatableWidget*> List = Stack->GetWidgetList();
		const int32 Index = List.Find(AsWidget);
		if (Index != INDEX_NONE)
		{
			return Index < List.Num() - 1;
		}
	}
	return false;
}

bool UIhBuildBridge::IsInAnyLayer(const UIhBuildBuyScreen* Screen) const
{
	const UIhUISubsystem* UI = Owner.Get();
	const UIhPrimaryLayout* Layout = UI ? UI->GetPrimaryLayout() : nullptr;
	if (!Layout || !Screen)
	{
		return false;
	}
	for (EIhUILayer L : { EIhUILayer::Game, EIhUILayer::GameMenu, EIhUILayer::Menu, EIhUILayer::Modal })
	{
		const UCommonActivatableWidgetStack* Stack = Layout->GetLayer(L);
		UCommonActivatableWidget* AsWidget = const_cast<UIhBuildBuyScreen*>(Screen);
		if (Stack && Stack->GetWidgetList().Contains(AsWidget))
		{
			return true;
		}
	}
	return false;
}

void UIhBuildBridge::BindScreen(UIhBuildBuyScreen* Screen)
{
	if (BoundScreen.Get() == Screen)
	{
		return;
	}
	UnbindScreen();
	BoundScreen = Screen;
	Screen->OnPieceChosen.AddUniqueDynamic(this, &UIhBuildBridge::HandlePieceChosen);
	Screen->HouseKitHandler.BindUObject(this, &UIhBuildBridge::HandleHouseKit);
	DeactivatedHandle = Screen->OnDeactivated().AddUObject(this, &UIhBuildBridge::HandleScreenDeactivated);
}

void UIhBuildBridge::UnbindScreen()
{
	if (UIhBuildBuyScreen* Screen = BoundScreen.Get())
	{
		Screen->OnPieceChosen.RemoveDynamic(this, &UIhBuildBridge::HandlePieceChosen);
		Screen->HouseKitHandler.Unbind();
		Screen->OnDeactivated().Remove(DeactivatedHandle);
		Screen->RefreshHouseKit();
	}
	DeactivatedHandle.Reset();
	BoundScreen.Reset();
}

void UIhBuildBridge::PushContext(int32 BuildingId)
{
	UIhBuildBuyScreen* Screen = BoundScreen.Get();
	if (!Screen || !Build)
	{
		return;
	}
	ihb::Plan Plan;
	ihb::Builder Who;
	if (Build->GetBuildContext(BuildingId, Plan, Who))
	{
		// Echoes need the player's soul. Nobody is named yet: a builder's name
		// shows only once the UI passes who this character knows (a later card),
		// and this also clears the preview's made-up names.
		Screen->SetBuildKnowledge(static_cast<int64>(Who.soul), TMap<int64, FString>());
		Screen->SetBuildContext(Plan, Who);
	}
	else
	{
		// The sim can't be read right now (the time-skip): keep what the screen shows.
		Screen->RefreshHouseKit();
	}
}
