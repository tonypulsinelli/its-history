// Theme data asset: colour tokens, fonts per role and colour-safe palettes.
// Defaults come from Libs/UI (ItsHistoryUI/Theme.h), so code and art agree.
//
// Fonts resolve in this order (MakeFont), so the game always has type:
//   1. this asset's font for the role (TitleFont, UIFont, ...), when set;
//   2. the composite font assets ith_ui_widgets.py makes:
//      /Game/ItsHistory/UI/Fonts/F_IH_<Family> (when it has typefaces);
//   3. a composite built at runtime from that script's font faces:
//      /Game/ItsHistory/UI/Fonts/<Family>/FF_IH_<Family>_<Weight>;
//   4. a composite built at runtime from the TTFs in SourceArt/UI/Fonts
//      (editor and -game runs from the repo: no assets needed);
//   5. the engine's default font (Roboto, FCoreStyle::GetDefaultFontStyle).
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Fonts/SlateFontInfo.h"
#include "IhUITypes.h"

#include "IhUITheme.generated.h"

struct FCompositeFont;

UCLASS(BlueprintType, meta = (DisplayName = "It's History UI Theme"))
class ITSHISTORYUI_API UIhUITheme : public UDataAsset
{
	GENERATED_BODY()

public:
	UIhUITheme();

	// Base palette (tokens from the art direction).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Colours")
	FIhPalette Base;

	// Optional hand-tuned replacements for the generated colour-safe palettes.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Colours")
	TMap<EIhColorSafePalette, FIhPalette> PaletteOverrides;

	// Big Shoulders Display: title cards, screen headers, the gap title.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fonts")
	FSlateFontInfo TitleFont;
	// Inter: everything interactive.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fonts")
	FSlateFontInfo UIFont;
	// IBM Plex Mono: records, headstones, dates, the legacy ledger.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fonts")
	FSlateFontInfo RecordFont;
	// Caveat: the Notebook's pencil (and anything handwritten).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fonts")
	FSlateFontInfo HandwritingFont;
	// Used for the Notebook when "plain notebook font" is on (Inter).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fonts")
	FSlateFontInfo PlainNotebookFont;

	// The palette for the current accessibility settings.
	UFUNCTION(BlueprintPure, Category = "It's History|Theme")
	FIhPalette GetPalette(EIhColorSafePalette Variant, bool bHighContrast) const;

	UFUNCTION(BlueprintPure, Category = "It's History|Theme")
	FIhPalette GetActivePalette() const;

	// A font for a role, scaled by the player's text scale. Handwriting
	// switches to PlainNotebookFont when the setting asks for it.
	UFUNCTION(BlueprintPure, Category = "It's History|Theme")
	FSlateFontInfo GetFont(EIhFontRole Role) const;

	// A font for a role at a design size (points at 1080p, before the player's
	// text scale) and weight: Regular, Medium, SemiBold, Bold, ExtraBold or
	// Black (the nearest weight the family has). See the order at the top.
	UFUNCTION(BlueprintPure, Category = "It's History|Theme")
	FSlateFontInfo MakeFont(EIhFontRole Role, float Size, FName Weight) const;

	// A colour role resolved against a palette.
	UFUNCTION(BlueprintPure, Category = "It's History|Theme")
	static FLinearColor ToneColor(const FIhPalette& Palette, EIhTone Tone);

	// Family names the art team should assign to each role.
	UFUNCTION(BlueprintPure, Category = "It's History|Theme")
	static FString GetFontFamilyName(EIhFontRole Role);

	// Where ith_ui_widgets.py puts the font assets.
	static const TCHAR* FontAssetFolder() { return TEXT("/Game/ItsHistory/UI/Fonts"); }

	// Resets Base to the tokens in code.
	UFUNCTION(CallInEditor, Category = "Colours")
	void ResetColoursToCodeDefaults();

private:
	// Steps 2-4 above for one family; cached per family. Null: use Roboto.
	FSlateFontInfo ResolveFamilyFont(const FString& Family, FName Weight) const;

	// Runtime composites (steps 3-4), per family, and the font faces they use
	// (kept alive here: the composite's FFontData does not reference them for GC).
	mutable TMap<FString, TSharedPtr<const FCompositeFont>> RuntimeComposites;
	mutable TMap<FString, TWeakObjectPtr<UObject>> FontAssets;
	mutable TSet<FString> MissingFamilies;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> RuntimeFontObjects;
};
