#include "IhUITheme.h"

#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "Fonts/CompositeFont.h"
#include "HAL/FileManager.h"
#include "IhAccessibilitySettings.h"
#include "IhUIConverters.h"
#include "ItsHistoryUI/Theme.h"
#include "ItsHistoryUIModule.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"

namespace IhUIThemeImpl
{
	// Weights from light to heavy; a family offers some of them.
	static const FName WeightOrder[] = {
		TEXT("Regular"), TEXT("Medium"), TEXT("SemiBold"), TEXT("Bold"), TEXT("ExtraBold"), TEXT("Black") };

	struct FFamily
	{
		const TCHAR* Name;            // folder and file stem in SourceArt/UI/Fonts, asset suffix
		TArray<FName> Weights;        // what SourceArt/UI/Fonts/<Name>/ ships
	};

	static const FFamily& FamilyFor(EIhFontRole Role, bool bPlainNotebook)
	{
		static const FFamily Title{TEXT("BigShouldersDisplay"), {TEXT("Regular"), TEXT("Bold"), TEXT("ExtraBold"), TEXT("Black")}};
		static const FFamily UI{TEXT("Inter"), {TEXT("Regular"), TEXT("Medium"), TEXT("SemiBold"), TEXT("Bold")}};
		static const FFamily Record{TEXT("IBMPlexMono"), {TEXT("Regular"), TEXT("Medium"), TEXT("SemiBold"), TEXT("Bold")}};
		static const FFamily Hand{TEXT("Caveat"), {TEXT("Regular"), TEXT("Bold")}};
		switch (Role)
		{
		case EIhFontRole::Title: return Title;
		case EIhFontRole::Record: return Record;
		case EIhFontRole::Handwriting: return bPlainNotebook ? UI : Hand;
		case EIhFontRole::UI: break;
		}
		return UI;
	}

	static int32 WeightIndex(FName Weight)
	{
		for (int32 i = 0; i < UE_ARRAY_COUNT(WeightOrder); ++i)
		{
			if (WeightOrder[i] == Weight)
			{
				return i;
			}
		}
		return 0;
	}

	// The family's weight nearest to the one asked for (ties go heavier).
	static FName NearestWeight(const FFamily& Family, FName Want)
	{
		const int32 WantIndex = WeightIndex(Want);
		FName Best = Family.Weights.Num() > 0 ? Family.Weights[0] : FName(TEXT("Regular"));
		int32 BestDistance = MAX_int32;
		for (const FName& W : Family.Weights)
		{
			const int32 D = FMath::Abs(WeightIndex(W) - WantIndex);
			if (D < BestDistance || (D == BestDistance && WeightIndex(W) > WeightIndex(Best)))
			{
				Best = W;
				BestDistance = D;
			}
		}
		return Best;
	}

	// Roboto has Regular and Bold (and Light / Italic): pick the closer.
	static FName EngineWeight(FName Weight)
	{
		return WeightIndex(Weight) >= WeightIndex(TEXT("SemiBold")) ? FName(TEXT("Bold")) : FName(TEXT("Regular"));
	}

	static float ScaledSize(float Size)
	{
		const FIhAccessibility A = GetDefault<UIhAccessibilitySettings>()->GetSettings();
		return FMath::Max(1.f, FMath::RoundToFloat(Size * A.TextScale));
	}

	template <typename T>
	static void SetSize(FSlateFontInfo& Font, T Size)
	{
		// FSlateFontInfo::Size is float in UE 5; cast through its own type either way.
		Font.Size = static_cast<decltype(Font.Size)>(Size);
	}

	static UObject* LoadIfExists(const FString& ObjectPath)
	{
		const FString Package = FPackageName::ObjectPathToPackageName(ObjectPath);
		if (!FPackageName::DoesPackageExist(Package))
		{
			return nullptr;
		}
		return LoadObject<UObject>(nullptr, *ObjectPath);
	}

	static FLinearColor Hex(uint8 R, uint8 G, uint8 B, uint8 A = 255)
	{
		return FLinearColor::FromSRGBColor(FColor(R, G, B, A));
	}
}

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
		return MakeFont(Role, 18.f, Role == EIhFontRole::Title ? FName(TEXT("Black")) : FName(TEXT("Regular")));
	}
	IhUIThemeImpl::SetSize(Font, FMath::Max(1.f, FMath::RoundToFloat(float(Font.Size) * A.TextScale)));
	return Font;
}

FSlateFontInfo UIhUITheme::MakeFont(EIhFontRole Role, float Size, FName Weight) const
{
	using namespace IhUIThemeImpl;
	const FIhAccessibility A = GetDefault<UIhAccessibilitySettings>()->GetSettings();
	const FFamily& Family = FamilyFor(Role, A.bPlainNotebookFont);
	const FName Typeface = NearestWeight(Family, Weight.IsNone() ? FName(TEXT("Regular")) : Weight);
	const float Scaled = ScaledSize(Size);

	// 1. This asset's font for the role.
	const FSlateFontInfo* Authored = nullptr;
	switch (Role)
	{
	case EIhFontRole::Title: Authored = &TitleFont; break;
	case EIhFontRole::UI: Authored = &UIFont; break;
	case EIhFontRole::Record: Authored = &RecordFont; break;
	case EIhFontRole::Handwriting: Authored = A.bPlainNotebookFont ? &PlainNotebookFont : &HandwritingFont; break;
	}
	if (Authored && Authored->HasValidFont())
	{
		FSlateFontInfo Font = *Authored;
		Font.TypefaceFontName = Typeface;
		SetSize(Font, Scaled);
		return Font;
	}

	// 2-4. The UI studio's fonts, as assets or straight from SourceArt.
	FSlateFontInfo Font = ResolveFamilyFont(Family.Name, Typeface);
	if (Font.HasValidFont())
	{
		SetSize(Font, Scaled);
		return Font;
	}

	// 5. Roboto.
	return FCoreStyle::GetDefaultFontStyle(EngineWeight(Weight), FMath::RoundToInt(Scaled));
}

FSlateFontInfo UIhUITheme::ResolveFamilyFont(const FString& Family, FName Weight) const
{
	using namespace IhUIThemeImpl;
	FSlateFontInfo Out;
	Out.TypefaceFontName = Weight;
	if (MissingFamilies.Contains(Family))
	{
		return Out;
	}

	// 2. F_IH_<Family>: a composite font asset with typefaces.
	if (const TWeakObjectPtr<UObject>* Cached = FontAssets.Find(Family))
	{
		if (UObject* FontObject = Cached->Get())
		{
			Out.FontObject = FontObject;
			return Out;
		}
	}
	if (const TSharedPtr<const FCompositeFont>* Composite = RuntimeComposites.Find(Family))
	{
		Out.CompositeFont = *Composite;
		return Out;
	}

	const FString Folder = FontAssetFolder();
	const FString FontName = FString::Printf(TEXT("F_IH_%s"), *Family);
	if (UFont* FontAsset = Cast<UFont>(LoadIfExists(FString::Printf(TEXT("%s/%s.%s"), *Folder, *FontName, *FontName))))
	{
		const FCompositeFont* Composite = FontAsset->GetCompositeFont();
		if (Composite && Composite->DefaultTypeface.Fonts.Num() > 0)
		{
			FontAssets.Add(Family, FontAsset);
			const_cast<UIhUITheme*>(this)->RuntimeFontObjects.Add(FontAsset);
			Out.FontObject = FontAsset;
			return Out;
		}
	}

	// 3. A runtime composite from the imported font faces.
	const FFamily* Spec = nullptr;
	for (const EIhFontRole Role : {EIhFontRole::Title, EIhFontRole::UI, EIhFontRole::Record, EIhFontRole::Handwriting})
	{
		const FFamily& F = FamilyFor(Role, false);
		if (Family == F.Name)
		{
			Spec = &F;
		}
	}
	TArray<FName> Weights = Spec ? Spec->Weights : TArray<FName>{TEXT("Regular")};

	TSharedRef<FCompositeFont> FromAssets = MakeShared<FCompositeFont>();
	for (const FName& W : Weights)
	{
		const FString FaceName = FString::Printf(TEXT("FF_IH_%s_%s"), *Family, *W.ToString());
		if (UFontFace* Face = Cast<UFontFace>(LoadIfExists(FString::Printf(TEXT("%s/%s/%s.%s"), *Folder, *Family, *FaceName, *FaceName))))
		{
			const_cast<UIhUITheme*>(this)->RuntimeFontObjects.Add(Face);
			FTypefaceEntry& Entry = FromAssets->DefaultTypeface.Fonts.AddDefaulted_GetRef();
			Entry.Name = W;
			Entry.Font = FFontData(Face);
		}
	}
	if (FromAssets->DefaultTypeface.Fonts.Num() > 0)
	{
		RuntimeComposites.Add(Family, FromAssets);
		Out.CompositeFont = FromAssets;
		return Out;
	}

	// 4. A runtime composite from the repo's TTFs (Game/../SourceArt/UI/Fonts).
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT(".."), TEXT("SourceArt"), TEXT("UI"), TEXT("Fonts"), Family));
	TSharedRef<FCompositeFont> FromFiles = MakeShared<FCompositeFont>();
	for (const FName& W : Weights)
	{
		const FString File = FPaths::Combine(Dir, FString::Printf(TEXT("%s-%s.ttf"), *Family, *W.ToString()));
		if (IFileManager::Get().FileExists(*File))
		{
			FromFiles->DefaultTypeface.AppendFont(W, File, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
		}
	}
	if (FromFiles->DefaultTypeface.Fonts.Num() > 0)
	{
		UE_LOG(LogItsHistoryUI, Log, TEXT("Font %s: using the TTFs in %s (run Game/Scripts/ith_ui_widgets.py to import them as assets)."), *Family, *Dir);
		RuntimeComposites.Add(Family, FromFiles);
		Out.CompositeFont = FromFiles;
		return Out;
	}

	UE_LOG(LogItsHistoryUI, Log, TEXT("Font %s not found as an asset or in %s; using the engine font."), *Family, *Dir);
	MissingFamilies.Add(Family);
	return Out;
}

FLinearColor UIhUITheme::ToneColor(const FIhPalette& P, EIhTone Tone)
{
	using IhUIThemeImpl::Hex;
	switch (Tone)
	{
	case EIhTone::PanelText: return P.PanelText;
	case EIhTone::Muted: return P.Muted;
	case EIhTone::InkOnDark: return P.InkBlueOnDark;
	case EIhTone::Echo: return P.EchoAmber;
	case EIhTone::PencilOnDark: return P.PencilOnDark;
	case EIhTone::OmenOnDark: return P.OmenVioletOnDark;
	case EIhTone::Good: return P.Good;
	case EIhTone::Warning: return P.Warning;
	case EIhTone::Danger: return P.Danger;
	case EIhTone::Panel: return P.Panel;
	case EIhTone::PanelRaised: return Hex(0x2B, 0x28, 0x23);
	case EIhTone::Track: return Hex(0x3D, 0x39, 0x33);
	case EIhTone::PaperText: return P.Ink;
	case EIhTone::InkOnPaper: return P.InkBlue;
	case EIhTone::PencilOnPaper: return P.Pencil;
	case EIhTone::OmenOnPaper: return P.OmenViolet;
	case EIhTone::Paper: return Hex(0xF4, 0xEE, 0xDF);
	case EIhTone::PaperDeep: return Hex(0xE3, 0xD8, 0xBF);
	case EIhTone::Scrim: return FLinearColor(P.Ink.R, P.Ink.G, P.Ink.B, 1.f);
	case EIhTone::White: return FLinearColor::White;
	case EIhTone::Clear: return FLinearColor::Transparent;
	}
	return P.PanelText;
}

FString UIhUITheme::GetFontFamilyName(EIhFontRole Role)
{
	return FString(UTF8_TO_TCHAR(ih::ui::fontFamily(static_cast<ih::ui::FontRole>(Role))));
}
