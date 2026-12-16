// Base for every It's History screen: input mode, optional pause, and
// Blueprint hooks for intro/outro animations (skipped when Reduce Motion is on).
//
// Code-first layouts: when the screen's widget tree is empty (the native class
// itself, or a WBP_* whose designer tree is still empty), NativeOnInitialized
// builds the designed layout in C++ (BuildCodeLayout) and fills the same
// BindWidget members a Widget Blueprint would. A WBP with its own tree wins.
#pragma once

#include "CommonActivatableWidget.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "IhButton.h"
#include "IhUITypes.h"

#include "IhActivatableScreen.generated.h"

class FIhLayoutBuilder;
class UHorizontalBox;
class UWidget;

class UIhUISubsystem;
class UIhUITheme;

UENUM(BlueprintType)
enum class EIhScreenInputMode : uint8
{
	Game, // the HUD: world gets input, UI only where clicked
	Menu, // menus and the wheel: UI gets input
	All,  // both
};

// One code-built text block's style (not a UHT type).
struct FIhStyledText
{
	TWeakObjectPtr<UTextBlock> Widget;
	EIhFontRole Role = EIhFontRole::UI;
	float Size = 14.f;
	FName Weight;
	EIhTone Tone = EIhTone::PanelText;
	float Alpha = 1.f;
};

// One code-built rounded box's style (not a UHT type).
struct FIhStyledBox
{
	TWeakObjectPtr<UBorder> Widget;
	EIhTone Fill = EIhTone::Panel;
	float Radius = 14.f;
	float Alpha = 1.f;
	EIhTone Outline = EIhTone::Clear;
	float OutlineWidth = 0.f;
};

// A horizontal bar built in code: Fill and Rest share the width by value
// (IhSlot::SetBar). Not a UHT type.
struct FIhBar
{
	UWidget* Root = nullptr; // add this to the parent (only valid while building)
	TWeakObjectPtr<UHorizontalBox> Box;
	TWeakObjectPtr<UBorder> Fill;
	TWeakObjectPtr<UBorder> Rest;
};

UCLASS(Abstract, meta = (DisplayName = "It's History Screen"))
class ITSHISTORYUI_API UIhActivatableScreen : public UCommonActivatableWidget
{
	GENERATED_BODY()

public:
	UIhActivatableScreen(const FObjectInitializer& ObjectInitializer);

	virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;
	// Esc / gamepad B on a focused screen when CommonUI's back binding isn't in use.
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	UFUNCTION(BlueprintPure, Category = "It's History|UI")
	UIhUISubsystem* GetUISubsystem() const;

	UFUNCTION(BlueprintPure, Category = "It's History|UI")
	bool ShouldReduceMotion() const;

	UFUNCTION(BlueprintPure, Category = "It's History|UI")
	EIhScreenInputMode GetScreenInputMode() const { return InputMode; }

	// True when this screen built its own layout in C++ (no designer tree).
	UFUNCTION(BlueprintPure, Category = "It's History|UI")
	bool HasCodeLayout() const { return bCodeLayout; }

	// Back / Esc without CommonUI's input routing (no CommonGameViewportClient):
	// the UI subsystem's own back action calls this on the top screen. Returns
	// true if the screen used it (closed, or stepped back inside itself).
	bool RequestBack();
	// The screen closes on back (CommonUI's bIsBackHandler, remembered even
	// when the fallback turns CommonUI's own binding off).
	bool WantsBack() const { return bWantsBack; }

	// Fonts and colours from the theme, the palette and the text scale.
	UFUNCTION(BlueprintCallable, Category = "It's History|UI")
	void RestyleCodeLayout();

	// Registry for code-built widgets (FIhLayoutBuilder fills it).
	void RegisterText(UTextBlock* Text, EIhFontRole Role, float Size, FName Weight, EIhTone Tone, float Alpha);
	void RegisterBox(UBorder* Box, EIhTone Fill, float Radius, float Alpha, EIhTone Outline, float OutlineWidth);
	void RegisterButton(UIhButton* Button);
	// Recolour a registered text (e.g. a need that turned critical).
	void SetTextTone(UTextBlock* Text, EIhTone Tone, float Alpha = 1.f);
	void SetBoxTone(UBorder* Box, EIhTone Fill, float Alpha = 1.f, EIhTone Outline = EIhTone::Clear, float OutlineWidth = 0.f);

	FIhPalette GetPalette() const;
	UIhUITheme* GetTheme() const;

	// Where keyboard / gamepad focus lands when the screen opens (code layouts:
	// the screen's main button). Menus without one focus their first button.
	void SetDefaultFocus(UWidget* Widget) { DefaultFocus = Widget; }

protected:
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;

	// Builds the designed layout into WidgetTree and assigns the BindWidget
	// members. Called once, only when the widget tree is empty.
	virtual void BuildCodeLayout(FIhLayoutBuilder& Build) {}

	// Play the intro (Reduce Motion: snap to the end state instead).
	UFUNCTION(BlueprintImplementableEvent, Category = "It's History|Animation")
	void PlayIntro(bool bReduceMotion);

	UFUNCTION(BlueprintImplementableEvent, Category = "It's History|Animation")
	void PlayOutro(bool bReduceMotion);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "It's History|Input")
	EIhScreenInputMode InputMode = EIhScreenInputMode::Menu;

	UPROPERTY(EditDefaultsOnly, Category = "It's History|Input")
	EMouseCaptureMode GameMouseCaptureMode = EMouseCaptureMode::CaptureDuringMouseDown;

	// Pauses the sim clock while this screen is active.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "It's History|Input")
	bool bPausesGame = false;

private:
	UFUNCTION() void HandleAccessibilityChanged();
	void ApplyText(const FIhStyledText& Entry, const FIhPalette& Palette, UIhUITheme* Theme) const;
	void ApplyBox(const FIhStyledBox& Entry, const FIhPalette& Palette) const;

	bool bHoldsPause = false;
	bool bCodeLayout = false;
	bool bWantsBack = false;
	TArray<FIhStyledText> StyledTexts;
	TArray<FIhStyledBox> StyledBoxes;
	TArray<TWeakObjectPtr<UIhButton>> StyledButtons;
	TWeakObjectPtr<UWidget> DefaultFocus;
};
