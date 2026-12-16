// The UI's button: a UCommonButtonBase that builds its own look in code
// (a rounded background, a label, an optional hint line or key cap), coloured
// from the active palette and sized by the player's text scale. The code-built
// screens use it for every button; a Widget Blueprint may use any
// UCommonButtonBase instead (BindWidget types stay UCommonButtonBase).
#pragma once

#include "CommonButtonBase.h"
#include "CoreMinimal.h"
#include "IhUITypes.h"

#include "IhButton.generated.h"

class UBorder;
class UHorizontalBox;
class USizeBox;
class UTextBlock;
class UVerticalBox;

UENUM(BlueprintType)
enum class EIhButtonLook : uint8
{
	Menu,    // title menu row: big label, optional mono hint under it
	Primary, // the one big Ink-blue action (Be born, Let go, Begin life)
	Pill,    // small secondary action
	Speed,   // HUD time control: glyph over its key
	Tab,     // Notebook paper tab
	Card,    // a choice card (life length, birth)
	Chip,    // key cap + label (HUD legend: "N  Notebook")
	Entry,   // a catalog card's background (build and buy); its content is laid over it
};

// No brushes: UIhButton draws its own background so the palette applies.
// (Configured on its class default object before first use.)
UCLASS()
class ITSHISTORYUI_API UIhButtonStyle : public UCommonButtonStyle
{
	GENERATED_BODY()

public:
	static TSubclassOf<UCommonButtonStyle> GetConfigured();
};

UCLASS(meta = (DisplayName = "It's History Button"))
class ITSHISTORYUI_API UIhButton : public UCommonButtonBase
{
	GENERATED_BODY()

public:
	UIhButton(const FObjectInitializer& ObjectInitializer);

	virtual bool Initialize() override;

	UFUNCTION(BlueprintCallable, Category = "It's History|Button")
	void Setup(const FText& InLabel, EIhButtonLook InLook, const FText& InHint);

	UFUNCTION(BlueprintCallable, Category = "It's History|Button")
	void SetLabel(const FText& InLabel);

	UFUNCTION(BlueprintCallable, Category = "It's History|Button")
	void SetHint(const FText& InHint);

	// The "on" look: the current speed, the open tab, the picked card.
	UFUNCTION(BlueprintCallable, Category = "It's History|Button")
	void SetActive(bool bInActive);

	UFUNCTION(BlueprintPure, Category = "It's History|Button")
	bool IsActive() const { return bActive; }

	// Greyed out and not clickable (a verb that isn't available, say).
	UFUNCTION(BlueprintCallable, Category = "It's History|Button")
	void SetDimmed(bool bInDimmed);

	// Drawn greyed but still hoverable and clickable (a catalog entry that is
	// unavailable: hovering shows why).
	UFUNCTION(BlueprintCallable, Category = "It's History|Button")
	void SetGreyed(bool bInGreyed);

	// Echo amber accent (a birth tied to a past life).
	UFUNCTION(BlueprintCallable, Category = "It's History|Button")
	void SetEchoAccent(bool bInEcho);

	// Card width (Card and Menu looks); 0 = size to content.
	void SetFixedWidth(float Width);

	// Re-applies fonts and colours (palette or text scale changed).
	UFUNCTION(BlueprintCallable, Category = "It's History|Button")
	void Restyle();

protected:
	virtual void NativeOnHovered() override;
	virtual void NativeOnUnhovered() override;

private:
	void BuildContent();

	UPROPERTY(Transient) TObjectPtr<USizeBox> SizeRoot;
	UPROPERTY(Transient) TObjectPtr<UBorder> Background;
	UPROPERTY(Transient) TObjectPtr<UHorizontalBox> Row;
	UPROPERTY(Transient) TObjectPtr<UBorder> KeyCap;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> KeyText;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> Lines;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> LabelText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> HintText;

	FText Label;
	FText Hint;
	EIhButtonLook Look = EIhButtonLook::Pill;
	bool bActive = false;
	bool bHoveredNow = false;
	bool bDimmed = false;
	bool bGreyed = false;
	bool bEcho = false;
	float FixedWidth = 0.f;
};
