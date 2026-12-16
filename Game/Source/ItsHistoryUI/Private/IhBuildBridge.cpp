#include "IhBuildBridge.h"

#include "IHBuildSubsystem.h"
#include "IhUISubsystem.h"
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
		if (BoundScreen.IsValid() && BoundScreen->IsActivated())
		{
			TGuardValue<bool> Guard(bClosingFromBuild, true);
			UI->CloseScreen(EIhScreen::BuildBuy);
		}
		UnbindScreen();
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

void UIhBuildBridge::HandleCursorChanged(const FIHBuildAction& Action, const FIHBuildVerdict& /*Verdict*/)
{
	// The screen prices the tag itself from the plan (same ihb::check), so only the action is passed.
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
	UnbindScreen();
	// The player closed the panels: leave build mode too.
	if (!bClosingFromBuild && IsInBuildMode())
	{
		TGuardValue<bool> Guard(bClosingFromBuild, true);
		Build->EndBuildMode();
	}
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
