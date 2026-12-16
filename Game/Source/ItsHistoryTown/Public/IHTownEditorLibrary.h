// Editor-time builders for the Town studio (TWN-05). Called from
// SourceArt/Town/Editor/ith_town_terrain.py; does nothing in a packaged game.
// It's History, a game by Apoth/TP.
#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "IHTownEditorLibrary.generated.h"

class ALandscape;
class UMaterialInterface;

UCLASS()
class ITSHISTORYTOWN_API UIHTownEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// Builds (or rebuilds) the Marrow Falls valley Landscape in the editor world from a
	// raw little-endian uint16 heightfield written by towngen.py --heightmap.
	// Size must be N*126+1 (2017 for the town: 16 x 16 components of 2 x 63 quads).
	// Location / Scale come from the heightmap's .json sidecar (landscapeLocation_cm,
	// 100 cm per vertex, landscapeZScale). Any existing actor labelled Label is deleted
	// first, so re-running replaces the terrain. Returns null on bad input.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Town|Editor")
	static ALandscape* BuildTownLandscape(const FString& HeightmapPath, int32 Size, FVector Location, FVector Scale,
		UMaterialInterface* Material, const FString& Label);
};
