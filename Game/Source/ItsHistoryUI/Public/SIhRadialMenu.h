// The interaction wheel, drawn in Slate: a ring of wedges around the target.
// Mouse: hover picks by angle, click chooses. Gamepad: left stick picks by
// angle, A (face bottom) chooses. Disabled/gated wedges are dashed and dim.
#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Widgets/SLeafWidget.h"

struct ITSHISTORYUI_API FIhRadialWedgeData
{
	FText Label;
	bool bEnabled = true;
	bool bGated = false;
	bool bRisky = false;
};

struct ITSHISTORYUI_API FIhRadialStyle
{
	FLinearColor Wedge = FLinearColor(0.012f, 0.011f, 0.009f, 0.88f);   // Panel
	FLinearColor Hover = FLinearColor(0.102f, 0.352f, 0.827f, 1.f);     // InkBlueOnDark
	FLinearColor Risky = FLinearColor(0.693f, 0.044f, 0.028f, 1.f);     // Danger
	FLinearColor Gated = FLinearColor(0.462f, 0.428f, 0.371f, 0.45f);   // PencilOnDark, dim
	FLinearColor Label = FLinearColor(0.896f, 0.823f, 0.687f, 1.f);     // PanelText
	FLinearColor DisabledLabel = FLinearColor(0.396f, 0.356f, 0.287f, 1.f); // Muted
	FSlateFontInfo Font;
	float InnerRadiusFraction = 0.42f;
	float GapDegrees = 2.5f;
	float StickDeadzone = 0.35f;
};

class ITSHISTORYUI_API SIhRadialMenu : public SLeafWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnWedgeEvent, int32 /*WedgeIndex*/);

	SLATE_BEGIN_ARGS(SIhRadialMenu)
		: _DesiredDiameter(420.f)
	{}
		SLATE_ARGUMENT(TArray<FIhRadialWedgeData>, Wedges)
		SLATE_ARGUMENT(FIhRadialStyle, Style)
		SLATE_ARGUMENT(float, DesiredDiameter)
		SLATE_EVENT(FOnWedgeEvent, OnWedgeChosen)
		SLATE_EVENT(FOnWedgeEvent, OnWedgeHovered)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	void SetWedges(const TArray<FIhRadialWedgeData>& InWedges);
	void SetStyle(const FIhRadialStyle& InStyle);
	void SetDesiredDiameter(float InDiameter);
	// Stick in [-1,1]^2, +Y up. Inside the deadzone the selection is kept.
	void SetStickInput(const FVector2D& Stick);
	// Chooses the hovered wedge if it is enabled. Returns true if chosen.
	bool ConfirmHovered();
	int32 GetHoveredWedge() const { return Hovered; }

	// SWidget
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnAnalogValueChanged(const FGeometry& MyGeometry, const FAnalogInputEvent& InAnalogInputEvent) override;
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }

	// Angle in degrees, 0 = up, clockwise. Wedge 0 is centred at the top.
	static int32 WedgeForAngle(float AngleDegrees, int32 Count);

protected:
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	void SetHovered(int32 Index);
	int32 WedgeAtLocal(const FVector2D& Local, const FVector2D& Size) const;
	void AddArc(TArray<FVector2D>& Out, const FVector2D& Center, float Radius, float FromDeg, float ToDeg) const;

	TArray<FIhRadialWedgeData> Wedges;
	FIhRadialStyle Style;
	float DesiredDiameter = 420.f;
	int32 Hovered = INDEX_NONE;
	FVector2D StickState = FVector2D::ZeroVector;
	FOnWedgeEvent OnWedgeChosen;
	FOnWedgeEvent OnWedgeHovered;
};
