#include "IhUITheme.h"

#include "IhAccessibilitySettings.h"
#include "IhUIConverters.h"
#include "ItsHistoryUI/Theme.h"
#include "Styling/CoreStyle.h"

UIhUITheme::UIhUITheme()
{
	ResetColoursToCodeDefaults();
}

void UIhUITheme::ResetColoursToCodeDefaults()
{
	Base = IhUI::Convert(ih::ui::paletteFor(ih::ui::ColorSafePalette::Off, false));
}

FIhPalette UIhUITheme::GetPalette(EIhColorSafePalette Variant, bool bHighContrast) const
{
	if (!bHighContrast)
	{
		if (const FIhPalette* Override = PaletteOverrides.Find(Variant))
		{
			return *Override;
		}
		if (Variant == EIhColorSafePalette::Off)
		{
			return Base;
		}
	}
	return IhUI::Convert(ih::ui::paletteFor(static_cast<ih::ui::ColorSafePalette>(Variant), bHighContrast));
}

FIhPalette UIhUITheme::GetActivePalette() const
{
	const FIhAccessibility A = GetDefault<UIhAccessibilitySettings>()->GetSettings();
	return GetPalette(A.Palette, A.bHighContrast);
}

FSlateFontInfo UIhUITheme::GetFont(EIhFontRole Role) const
{
	const FIhAccessibility A = GetDefault<UIhAccessibilitySettings>()->GetSettings();
	FSlateFontInfo Font;
	switch (Role)
	{
	case EIhFontRole::Title: Font = TitleFont; break;
	case EIhFontRole::UI: Font = UIFont; break;
	case EIhFontRole::Record: Font = RecordFont; break;
	case EIhFontRole::Handwriting: Font = A.bPlainNotebookFont ? PlainNotebookFont : HandwritingFont; break;
	}
	if (!Font.HasValidFont())
	{
		Font = FCoreStyle::GetDefaultFontStyle(Role == EIhFontRole::Title ? "Bold" : "Regular", 18);
	}
	Font.Size = FMath::Max(1.f, FMath::RoundToFloat(Font.Size * A.TextScale));
	return Font;
}

FString UIhUITheme::GetFontFamilyName(EIhFontRole Role)
{
	return FString(UTF8_TO_TCHAR(ih::ui::fontFamily(static_cast<ih::ui::FontRole>(Role))));
}
