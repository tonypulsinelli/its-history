// Input for the slice. Builds its Enhanced Input actions in code (no assets
// needed) at mapping priority 0; the UI studio's context goes above it.
//   Left click: focus a person or building / walk to a spot on the ground
//   WASD / arrows: pan   Q E: orbit   R F-wheel: zoom   right-drag: orbit and tilt
//   middle-drag: pan     F: follow your character   O: town overview
//   Space: pause   1 2 3 4: speeds   0: speed back to the director   P: autopilot
//   N: notebook   Esc: close / clear focus
//   Enter: new run (after the run has ended)
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "IHTypes.h"
#include "IHPlayerController.generated.h"

class UInputAction;
class UInputMappingContext;
class AIHCameraPawn;
class AIHDebugHUD;
struct FInputActionValue;

UCLASS()
class ITSHISTORY_API AIHPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AIHPlayerController();

	// The HUD (placeholder or UI studio) calls this when a verb is picked.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory")
	void ChooseVerb(const FIHVerbOption& Verb);

	UFUNCTION(BlueprintCallable, Category = "ItsHistory")
	void ShowOverview();

	UFUNCTION(BlueprintCallable, Category = "ItsHistory")
	void FollowPlayer();

	// Speed buttons (keys 1-4, HUD). A pick is the player's: Gameplay holds it until
	// ReturnToDirector (key 0) hands pacing back to its director.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay")
	void SetPlayerSpeed(EIHSpeed Speed);

	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay")
	void ReturnToDirector();

	// Day plan (UI's plan widget): queue an activity, or let the day run itself (key P toggles).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay")
	bool QueueActivity(FName Id);

	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Gameplay")
	void SetAutopilot(bool bOn);

	// Turns Autopilot off at the start of a player's game (UIHSettings::bAutopilotAtStart).
	void ApplyStartAutopilot();

	AIHCameraPawn* GetCameraPawn() const;

	// Hovered thing under the cursor, for labels.
	const FIHFocus& GetHover() const { return Hover; }

protected:
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UFUNCTION() void HandlePhaseChanged(EIHPhase NewPhase, EIHPhase OldPhase);

	UInputAction* MakeAction(const TCHAR* Name, uint8 ValueType);
	void OnPan(const FInputActionValue& Value);
	void OnRotate(const FInputActionValue& Value);
	void OnZoom(const FInputActionValue& Value);
	void OnClick(const FInputActionValue& Value);
	void OnPause(const FInputActionValue& Value);
	void OnSpeed1(const FInputActionValue& Value);
	void OnSpeed2(const FInputActionValue& Value);
	void OnSpeed3(const FInputActionValue& Value);
	void OnSpeed4(const FInputActionValue& Value);
	void OnDirector(const FInputActionValue& Value);
	void OnAutopilot(const FInputActionValue& Value);
	void OnFollow(const FInputActionValue& Value);
	void OnOverview(const FInputActionValue& Value);
	void OnNotebook(const FInputActionValue& Value);
	void OnCancel(const FInputActionValue& Value);
	void OnConfirm(const FInputActionValue& Value);
	void OnDebugSkipSeason(const FInputActionValue& Value);
	void OnDebugDie(const FInputActionValue& Value);
	void UpdateHover();
	FIHFocus FocusFromActor(AActor* Actor) const;

	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> Context;
	UPROPERTY(Transient) TArray<TObjectPtr<UInputAction>> Actions;

	FIHFocus Hover;
	TWeakObjectPtr<AActor> HoverActor;
	FVector2D LastMouse = FVector2D::ZeroVector;
	bool bHadLastMouse = false;
	float PanInputTime = 0.f;
};
