#include "IhRadialMenu.h"

#include "IhUIConverters.h"
#include "SIhRadialMenu.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "ItsHistoryUI"

namespace IhRadialMenuImpl
{
	static TArray<FIhRadialWedgeData> ToSlate(const TArray<FIhRadialWedge>& In)
	{
		TArray<FIhRadialWedgeData> Out;
		Out.Reserve(In.Num());
		for (const FIhRadialWedge& W : In)
		{
			FIhRadialWedgeData D;
			D.Label = W.Label;
			D.bEnabled = W.bEnabled;
			D.bGated = W.bGated;
			D.bRisky = W.bRisky;
			Out.Add(D);
		}
		return Out;
	}
}

TSharedRef<SWidget> UIhRadialMenu::RebuildWidget()
{
	Radial = SNew(SIhRadialMenu)
		.DesiredDiameter(Diameter)
		.OnWedgeChosen(SIhRadialMenu::FOnWedgeEvent::CreateUObject(this, &UIhRadialMenu::HandleChosen))
		.OnWedgeHovered(SIhRadialMenu::FOnWedgeEvent::CreateUObject(this, &UIhRadialMenu::HandleHovered));
	return Radial.ToSharedRef();
}

void UIhRadialMenu::SynchronizeProperties()
{
	Super::SynchronizeProperties();
	if (!Radial.IsValid())
	{
		return;
	}
	FIhRadialStyle Style;
	Style.Wedge = WedgeColor;
	Style.Hover = HoverColor;
	Style.Risky = RiskyColor;
	Style.Gated = GatedColor;
	Style.Label = LabelColor;
	Style.DisabledLabel = DisabledLabelColor;
	Style.Font = LabelFont.HasValidFont() ? LabelFont : FCoreStyle::GetDefaultFontStyle("Bold", 18);
	Style.InnerRadiusFraction = InnerRadiusFraction;
	Radial->SetStyle(Style);
	Radial->SetDesiredDiameter(Diameter);
	Radial->SetWedges(IhRadialMenuImpl::ToSlate(Wedges));
}

void UIhRadialMenu::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	Radial.Reset();
}

void UIhRadialMenu::SetWedges(const TArray<FIhRadialWedge>& InWedges)
{
	Wedges = InWedges;
	if (Radial.IsValid())
	{
		Radial->SetWedges(IhRadialMenuImpl::ToSlate(Wedges));
	}
}

void UIhRadialMenu::SetWedgesFromVerbs(const TArray<FIhWheelVerbVM>& Verbs)
{
	TArray<FIhRadialWedge> Out;
	for (const FIhWheelVerbVM& V : Verbs)
	{
		Out.Add(IhUI::MakeWedge(V));
	}
	SetWedges(Out);
}

void UIhRadialMenu::ApplyPalette(const FIhPalette& Palette)
{
	WedgeColor = Palette.Panel;
	HoverColor = Palette.InkBlueOnDark;
	RiskyColor = Palette.Danger;
	GatedColor = Palette.PencilOnDark * FLinearColor(1.f, 1.f, 1.f, 0.45f);
	LabelColor = Palette.PanelText;
	DisabledLabelColor = Palette.Muted;
	SynchronizeProperties();
}

void UIhRadialMenu::SetStickInput(FVector2D Stick)
{
	if (Radial.IsValid())
	{
		Radial->SetStickInput(Stick);
	}
}

bool UIhRadialMenu::ConfirmHovered()
{
	return Radial.IsValid() && Radial->ConfirmHovered();
}

int32 UIhRadialMenu::GetHoveredWedge() const
{
	return Radial.IsValid() ? Radial->GetHoveredWedge() : INDEX_NONE;
}

FName UIhRadialMenu::WedgeId(int32 Index) const
{
	return Wedges.IsValidIndex(Index) ? Wedges[Index].Id : NAME_None;
}

void UIhRadialMenu::HandleChosen(int32 Index)
{
	OnWedgeChosen.Broadcast(Index, WedgeId(Index));
}

void UIhRadialMenu::HandleHovered(int32 Index)
{
	OnWedgeHovered.Broadcast(Index, WedgeId(Index));
}

#if WITH_EDITOR
const FText UIhRadialMenu::GetPaletteCategory()
{
	return LOCTEXT("ItsHistoryPalette", "It's History");
}
#endif

#undef LOCTEXT_NAMESPACE
