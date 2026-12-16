// Theme data asset: colour tokens, fonts per role and colour-safe palettes.
// Defaults come from Libs/UI (ItsHistoryUI/Theme.h), so code and art agree.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Fonts/SlateFontInfo.h"
#include "IhUITypes.h"

#include "IhUITheme.generated.h"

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
	// Caveat: the Notebook's ink and pencil.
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

	// Family names the art team should assign to each role.
	UFUNCTION(BlueprintPure, Category = "It's History|Theme")
	static FString GetFontFamilyName(EIhFontRole Role);

	// Resets Base to the tokens in code.
	UFUNCTION(CallInEditor, Category = "Colours")
	void ResetColoursToCodeDefaults();
};
