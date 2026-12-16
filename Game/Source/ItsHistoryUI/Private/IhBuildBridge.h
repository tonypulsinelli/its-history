// The UI's door into the Build studio's live build mode (card UI-13, recipe
// in Docs/Studios/build.md "How UI binds"). Binds only UIHBuildSubsystem:
//
//   OnBuildModeChanged(Id)        -> open the build-buy screen (-1 closes it)
//   OnPlanChanged(Id)             -> GetBuildContext -> SetBuildContext
//   screen OnPieceChosen          -> SetToolFromUI
//   OnBuildCursorChanged(Act, V)  -> SetHoveredDemolish / SetHoveredPlacement / ClearHovered
//   the screen's house card       -> CheckHouseKit / BuildHouseKit (empty lots)
//
// Closing the screen (Esc, Close) leaves build mode (EndBuildMode); being
// covered by another screen on the same layer does not.
// Owned by UIhUISubsystem; private to the module.
#pragma once

#include "CoreMinimal.h"
#include "IHBuildTypes.h"
#include "IhBuildBuyScreen.h"
#include "UObject/Object.h"

#include "IhBuildBridge.generated.h"

class UIHBuildSubsystem;
class UIhUISubsystem;

UCLASS(Transient)
class UIhBuildBridge : public UObject
{
	GENERATED_BODY()

public:
	// Binds to Build's delegates (no-op when the build subsystem isn't there).
	void Start(UIhUISubsystem* InOwner, UIHBuildSubsystem* InBuild);
	void Stop();
	// True while the Build studio has a building in build mode.
	bool IsInBuildMode() const;
	// The screen was opened another way (console) while in build mode: bind it.
	void AdoptScreen(UIhBuildBuyScreen* Screen);

private:
	UFUNCTION() void HandleModeChanged(int32 BuildingId);
	UFUNCTION() void HandlePlanChanged(int32 BuildingId);
	UFUNCTION() void HandleCursorChanged(const FIHBuildAction& Action, const FIHBuildVerdict& Verdict);
	UFUNCTION() void HandlePieceChosen(const FString& PieceId);
	FIhHouseKitQuote HandleHouseKit(int32 Rooms, int32 Storeys, bool bBuild);
	void HandleScreenDeactivated();
	// A frame after deactivation: still in its layer = only covered (Notebook,
	// wheel on the same stack), keep building; gone = closed, leave build mode.
	void CheckScreenClosed(TWeakObjectPtr<UIhBuildBuyScreen> Screen);
	bool IsInAnyLayer(const UIhBuildBuyScreen* Screen) const;

	void BindScreen(UIhBuildBuyScreen* Screen);
	void UnbindScreen();
	void PushContext(int32 BuildingId);

	TWeakObjectPtr<UIhUISubsystem> Owner;
	UPROPERTY() TObjectPtr<UIHBuildSubsystem> Build;
	TWeakObjectPtr<UIhBuildBuyScreen> BoundScreen;
	FDelegateHandle DeactivatedHandle;
	// Build left build mode itself: closing the screen must not call EndBuildMode again.
	bool bClosingFromBuild = false;
};
