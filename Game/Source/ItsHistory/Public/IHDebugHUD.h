// Placeholder HUD drawn on the canvas, so the slice is playable before the UI
// studio's UMG lands. It reads only UIHSimSubsystem's views and calls back
// into the subsystem and the player controller, the same contract the real UI
// uses. It stops drawing once UIHSimSubsystem::SetUIOwnsHud(true) is called.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "IHTypes.h"
#include "IHDebugHUD.generated.h"

class UFont;
class UIHSimSubsystem;

UCLASS()
class ITSHISTORY_API AIHDebugHUD : public AHUD
{
	GENERATED_BODY()

public:
	AIHDebugHUD();

	// Returns true if the click hit the HUD (the world then ignores it).
	bool HandleClick(const FVector2D& Mouse);
	void ToggleNotebook() { bNotebook = !bNotebook; }
	void SetNotebookOpen(bool bOpen) { bNotebook = bOpen; }
	// Closes the notebook or the focus menu. Returns true if something closed.
	bool CloseTopPanel();
	// Shots: hide the title card immediately.
	void SkipTitle() { TitleTime = 100.f; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void DrawHUD() override;

	UFUNCTION() void HandleFact(const FIHFactView& Fact);
	UFUNCTION() void HandleVerbDone(const FIHVerbOption& Verb, const FIHVerbResult& Result);
	UFUNCTION() void HandleAchievement(const FString& Name);

	// Drawing helpers (all sizes in 1080p units, scaled by S).
	void Panel(float X, float Y, float W, float H, const FLinearColor& Color, bool bBlocksClicks = true);
	float Text(const FString& Str, float X, float Y, const FLinearColor& Color, UFont* Font, float Scale = 1.f, bool bCentre = false);
	FVector2D Measure(const FString& Str, UFont* Font, float Scale = 1.f);
	TArray<FString> Wrap(const FString& Str, UFont* Font, float Scale, float MaxWidth);
	bool Button(const FString& Label, float X, float Y, float W, float H, bool bActive, bool bEnabled, TFunction<void()> OnClick, const FLinearColor& Accent);

	void DrawTitle();
	void DrawTopBar();
	void DrawLifeCard();
	void DrawTicker();
	void DrawFocusMenu();
	void DrawToasts();
	void DrawNotebook();
	void DrawHoverLabel();
	void DrawDying();
	void DrawTimeSkip();
	void DrawBirthChoice();
	void DrawReborn();
	void DrawEnded();

	struct FButton { FBox2D Box; TFunction<void()> OnClick; };
	TArray<FButton> Buttons;
	TArray<FBox2D> Blockers;

	struct FTicker { FIHFactView Fact; float Time; };
	TArray<FTicker> Ticker;
	struct FToast { FString Text; FLinearColor Color; float Time; };
	TArray<FToast> Toasts;

	UPROPERTY(Transient) TObjectPtr<UIHSimSubsystem> Sim;
	UPROPERTY(Transient) TObjectPtr<UFont> BigFont;
	UPROPERTY(Transient) TObjectPtr<UFont> BodyFont;
	UPROPERTY(Transient) TObjectPtr<UFont> SmallFont;

	float S = 1.f;  // UI scale
	float Now = 0.f;
	float TitleTime = 0.f;
	bool bNotebook = false;
	FVector2D Mouse = FVector2D::ZeroVector;
};
