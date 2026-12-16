// UMG wrapper for SIhRadialMenu.
#pragma once

#include "Components/Widget.h"
#include "CoreMinimal.h"
#include "IhUITypes.h"

#include "IhRadialMenu.generated.h"

class SIhRadialMenu;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FIhOnWedgeChosen, int32, WedgeIndex, FName, WedgeId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FIhOnWedgeHovered, int32, WedgeIndex, FName, WedgeId);

UCLASS(meta = (DisplayName = "It's History Radial Menu"))
class ITSHISTORYUI_API UIhRadialMenu : public UWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu")
	TArray<FIhRadialWedge> Wedges;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu", meta = (ClampMin = "64"))
	float Diameter = 420.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu", meta = (ClampMin = "0.05", ClampMax = "0.95"))
	float InnerRadiusFraction = 0.42f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Style")
	FLinearColor WedgeColor = FLinearColor(0.012f, 0.010f, 0.009f, 0.88f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Style")
	FLinearColor HoverColor = FLinearColor(0.102f, 0.352f, 0.822f, 1.f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Style")
	FLinearColor RiskyColor = FLinearColor(0.686f, 0.060f, 0.028f, 1.f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Style")
	FLinearColor GatedColor = FLinearColor(0.462f, 0.429f, 0.371f, 0.45f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Style")
	FLinearColor LabelColor = FLinearColor(0.896f, 0.822f, 0.686f, 1.f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Style")
	FLinearColor DisabledLabelColor = FLinearColor(0.397f, 0.356f, 0.283f, 1.f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Style")
	FSlateFontInfo LabelFont;

	UPROPERTY(BlueprintAssignable, Category = "Radial Menu")
	FIhOnWedgeChosen OnWedgeChosen;

	UPROPERTY(BlueprintAssignable, Category = "Radial Menu")
	FIhOnWedgeHovered OnWedgeHovered;

	UFUNCTION(BlueprintCallable, Category = "Radial Menu")
	void SetWedges(const TArray<FIhRadialWedge>& InWedges);

	// One wedge per verb, in the wheel view model's order.
	UFUNCTION(BlueprintCallable, Category = "Radial Menu")
	void SetWedgesFromVerbs(const TArray<FIhWheelVerbVM>& Verbs);

	// Applies palette colours (e.g. after the accessibility palette changes).
	UFUNCTION(BlueprintCallable, Category = "Radial Menu")
	void ApplyPalette(const FIhPalette& Palette);

	// For Enhanced Input: feed the left stick (+Y up).
	UFUNCTION(BlueprintCallable, Category = "Radial Menu")
	void SetStickInput(FVector2D Stick);

	UFUNCTION(BlueprintCallable, Category = "Radial Menu")
	bool ConfirmHovered();

	UFUNCTION(BlueprintPure, Category = "Radial Menu")
	int32 GetHoveredWedge() const;

	virtual void SynchronizeProperties() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

#if WITH_EDITOR
	virtual const FText GetPaletteCategory() override;
#endif

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	void HandleChosen(int32 Index);
	void HandleHovered(int32 Index);
	FName WedgeId(int32 Index) const;

	TSharedPtr<SIhRadialMenu> Radial;
};
