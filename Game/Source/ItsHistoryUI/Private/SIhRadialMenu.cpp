#include "SIhRadialMenu.h"

#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"

void SIhRadialMenu::Construct(const FArguments& InArgs)
{
	Wedges = InArgs._Wedges;
	Style = InArgs._Style;
	DesiredDiameter = InArgs._DesiredDiameter;
	OnWedgeChosen = InArgs._OnWedgeChosen;
	OnWedgeHovered = InArgs._OnWedgeHovered;
}

void SIhRadialMenu::SetWedges(const TArray<FIhRadialWedgeData>& InWedges)
{
	Wedges = InWedges;
	if (!Wedges.IsValidIndex(Hovered))
	{
		Hovered = INDEX_NONE;
	}
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SIhRadialMenu::SetStyle(const FIhRadialStyle& InStyle)
{
	Style = InStyle;
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SIhRadialMenu::SetDesiredDiameter(float InDiameter)
{
	DesiredDiameter = FMath::Max(32.f, InDiameter);
	Invalidate(EInvalidateWidgetReason::Layout);
}

int32 SIhRadialMenu::WedgeForAngle(float AngleDegrees, int32 Count)
{
	if (Count <= 0)
	{
		return INDEX_NONE;
	}
	const float Step = 360.f / static_cast<float>(Count);
	float A = FMath::Fmod(AngleDegrees + Step * 0.5f, 360.f);
	if (A < 0.f)
	{
		A += 360.f;
	}
	return FMath::Clamp(FMath::FloorToInt(A / Step), 0, Count - 1);
}

void SIhRadialMenu::SetHovered(int32 Index)
{
	if (Index == Hovered)
	{
		return;
	}
	Hovered = Index;
	OnWedgeHovered.ExecuteIfBound(Hovered);
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SIhRadialMenu::SetStickInput(const FVector2D& Stick)
{
	StickState = Stick;
	if (Stick.Size() < Style.StickDeadzone)
	{
		return;
	}
	// Stick +Y is up; 0 degrees is up, clockwise.
	const float Angle = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(Stick.X), static_cast<float>(Stick.Y)));
	SetHovered(WedgeForAngle(Angle, Wedges.Num()));
}

bool SIhRadialMenu::ConfirmHovered()
{
	if (!Wedges.IsValidIndex(Hovered) || !Wedges[Hovered].bEnabled || Wedges[Hovered].bGated)
	{
		return false;
	}
	OnWedgeChosen.ExecuteIfBound(Hovered);
	return true;
}

int32 SIhRadialMenu::WedgeAtLocal(const FVector2D& Local, const FVector2D& Size) const
{
	const FVector2D Center = Size * 0.5;
	const FVector2D D = Local - Center;
	const double Outer = FMath::Min(Size.X, Size.Y) * 0.5;
	// The hole in the middle selects nothing.
	if (D.Size() < Outer * Style.InnerRadiusFraction * 0.5)
	{
		return INDEX_NONE;
	}
	const float Angle = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(D.X), static_cast<float>(-D.Y)));
	return WedgeForAngle(Angle, Wedges.Num());
}

FReply SIhRadialMenu::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FVector2D Local(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	SetHovered(WedgeAtLocal(Local, FVector2D(MyGeometry.GetLocalSize())));
	return FReply::Handled();
}

FReply SIhRadialMenu::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	const FVector2D Local(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	SetHovered(WedgeAtLocal(Local, FVector2D(MyGeometry.GetLocalSize())));
	ConfirmHovered();
	return FReply::Handled();
}

FReply SIhRadialMenu::OnAnalogValueChanged(const FGeometry& MyGeometry, const FAnalogInputEvent& InAnalogInputEvent)
{
	const FKey Key = InAnalogInputEvent.GetKey();
	if (Key == EKeys::Gamepad_LeftX)
	{
		SetStickInput(FVector2D(InAnalogInputEvent.GetAnalogValue(), StickState.Y));
		return FReply::Handled();
	}
	if (Key == EKeys::Gamepad_LeftY)
	{
		SetStickInput(FVector2D(StickState.X, InAnalogInputEvent.GetAnalogValue()));
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SIhRadialMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Gamepad_FaceButton_Bottom || Key == EKeys::Enter || Key == EKeys::SpaceBar)
	{
		return ConfirmHovered() ? FReply::Handled() : FReply::Unhandled();
	}
	const int32 Count = Wedges.Num();
	if (Count > 0 && (Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down))
	{
		SetHovered(Hovered == INDEX_NONE ? 0 : (Hovered + 1) % Count);
		return FReply::Handled();
	}
	if (Count > 0 && (Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up))
	{
		SetHovered(Hovered == INDEX_NONE ? Count - 1 : (Hovered + Count - 1) % Count);
		return FReply::Handled();
	}
	return FReply::Unhandled(); // back/escape go to CommonUI
}

FVector2D SIhRadialMenu::ComputeDesiredSize(float LayoutScaleMultiplier) const
{
	return FVector2D(DesiredDiameter, DesiredDiameter);
}

void SIhRadialMenu::AddArc(TArray<FVector2D>& Out, const FVector2D& Center, float Radius, float FromDeg, float ToDeg) const
{
	const int32 Segments = FMath::Max(2, FMath::CeilToInt((ToDeg - FromDeg) / 2.f));
	for (int32 S = 0; S <= Segments; ++S)
	{
		const float Deg = FMath::Lerp(FromDeg, ToDeg, static_cast<float>(S) / static_cast<float>(Segments));
		const float Rad = FMath::DegreesToRadians(Deg);
		Out.Add(Center + FVector2D(FMath::Sin(Rad), -FMath::Cos(Rad)) * Radius);
	}
}

namespace IhRadialPaint
{
	// Slate line points are FVector2f in UE 5.1+.
	static TArray<FVector2f> ToPoints(const TArray<FVector2D>& In)
	{
		TArray<FVector2f> Out;
		Out.Reserve(In.Num());
		for (const FVector2D& P : In)
		{
			Out.Add(FVector2f(static_cast<float>(P.X), static_cast<float>(P.Y)));
		}
		return Out;
	}
}

int32 SIhRadialMenu::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 Count = Wedges.Num();
	if (Count == 0)
	{
		return LayerId;
	}
	const FVector2D Size(AllottedGeometry.GetLocalSize());
	const FVector2D Center = Size * 0.5;
	const float Outer = FMath::Max(8.f, static_cast<float>(FMath::Min(Size.X, Size.Y)) * 0.5f - 4.f);
	const float Inner = Outer * FMath::Clamp(Style.InnerRadiusFraction, 0.05f, 0.95f);
	const float Mid = (Outer + Inner) * 0.5f;
	const float Thickness = Outer - Inner;
	const float Step = 360.f / static_cast<float>(Count);
	const FPaintGeometry Geometry = AllottedGeometry.ToPaintGeometry();
	const ESlateDrawEffect Effect = bParentEnabled ? ESlateDrawEffect::None : ESlateDrawEffect::DisabledEffect;
	const FLinearColor Tint = InWidgetStyle.GetColorAndOpacityTint();
	const TSharedRef<FSlateFontMeasure> FontMeasure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();

	for (int32 I = 0; I < Count; ++I)
	{
		const FIhRadialWedgeData& W = Wedges[I];
		const bool bUsable = W.bEnabled && !W.bGated;
		const bool bHover = I == Hovered;
		const float From = static_cast<float>(I) * Step - Step * 0.5f + Style.GapDegrees * 0.5f;
		const float To = static_cast<float>(I) * Step + Step * 0.5f - Style.GapDegrees * 0.5f;

		// Body: one thick arc along the middle of the ring.
		FLinearColor Fill = Style.Wedge;
		if (!bUsable)
		{
			Fill.A *= 0.5f;
		}
		else if (bHover)
		{
			Fill = W.bRisky ? Style.Risky : Style.Hover;
		}
		TArray<FVector2D> Body;
		AddArc(Body, Center, Mid, From, To);
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, Geometry, IhRadialPaint::ToPoints(Body), Effect, Fill * Tint, true, Thickness);

		// Edges: dashed for disabled/gated wedges, a thin warning rim for risky ones.
		if (!bUsable)
		{
			for (float A = From; A < To; A += 7.f)
			{
				const float B = FMath::Min(A + 4.f, To);
				for (const float Radius : {Outer - 1.f, Inner + 1.f})
				{
					TArray<FVector2D> Dash;
					AddArc(Dash, Center, Radius, A, B);
					FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, Geometry, IhRadialPaint::ToPoints(Dash), Effect, Style.Gated * Tint, true, 1.5f);
				}
			}
		}
		else if (W.bRisky)
		{
			TArray<FVector2D> Rim;
			AddArc(Rim, Center, Outer - 1.5f, From, To);
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, Geometry, IhRadialPaint::ToPoints(Rim), Effect, Style.Risky * Tint, true, 3.f);
		}

		// Label at the wedge's centre.
		if (!W.Label.IsEmpty())
		{
			const float Rad = FMath::DegreesToRadians(static_cast<float>(I) * Step);
			const FVector2D LabelCenter = Center + FVector2D(FMath::Sin(Rad), -FMath::Cos(Rad)) * Mid;
			const FVector2D TextSize(FontMeasure->Measure(W.Label, Style.Font));
			const FLinearColor LabelColor = bUsable ? Style.Label : Style.DisabledLabel;
			FSlateDrawElement::MakeText(OutDrawElements, LayerId + 2,
				AllottedGeometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(LabelCenter - TextSize * 0.5)),
				W.Label, Style.Font, Effect, LabelColor * Tint);
		}
	}
	return LayerId + 2;
}
