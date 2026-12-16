#include "IHTownEditorLibrary.h"

#include "Landscape.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"

#if WITH_EDITOR
#include "Editor.h"
#include "EngineUtils.h"
#include "LandscapeInfo.h"
#include "LandscapeProxy.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogIHTownEditor, Log, All);

ALandscape* UIHTownEditorLibrary::BuildTownLandscape(const FString& HeightmapPath, int32 Size, FVector Location, FVector Scale,
	UMaterialInterface* Material, const FString& Label)
{
#if WITH_EDITOR
	constexpr int32 SubsectionSizeQuads = 63;
	constexpr int32 NumSubsections = 2;
	constexpr int32 ComponentSizeQuads = SubsectionSizeQuads * NumSubsections;
	if (Size < ComponentSizeQuads + 1 || (Size - 1) % ComponentSizeQuads != 0)
	{
		UE_LOG(LogIHTownEditor, Error, TEXT("Landscape size %d is not N*%d+1."), Size, ComponentSizeQuads);
		return nullptr;
	}
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *HeightmapPath) || Bytes.Num() != Size * Size * 2)
	{
		UE_LOG(LogIHTownEditor, Error, TEXT("Heightmap %s missing or not %d x %d uint16."), *HeightmapPath, Size, Size);
		return nullptr;
	}
	TArray<uint16> Heights;
	Heights.SetNumUninitialized(Size * Size);
	for (int32 i = 0; i < Size * Size; ++i)
	{
		Heights[i] = uint16(Bytes[2 * i]) | (uint16(Bytes[2 * i + 1]) << 8); // little-endian on every platform
	}

	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World)
	{
		UE_LOG(LogIHTownEditor, Error, TEXT("No editor world."));
		return nullptr;
	}
	// Re-runs replace the old terrain.
	TArray<AActor*> Old;
	for (TActorIterator<ALandscapeProxy> It(World); It; ++It)
	{
		if (It->GetActorLabel() == Label) Old.Add(*It);
	}
	for (AActor* A : Old) World->EditorDestroyActor(A, true);

	FActorSpawnParameters Params;
	Params.ObjectFlags = RF_Transactional;
	ALandscape* Landscape = World->SpawnActor<ALandscape>(Location, FRotator::ZeroRotator, Params);
	if (!Landscape) return nullptr;
	Landscape->SetActorRelativeScale3D(Scale);
	Landscape->SetActorLabel(Label);
	if (Material) Landscape->LandscapeMaterial = Material;

	// Height and paint data are keyed by edit layer; the default layer is the zero GUID
	// (keying by a new GUID trips an assert inside Import).
	TMap<FGuid, TArray<uint16>> HeightPerLayer;
	HeightPerLayer.Add(FGuid(), MoveTemp(Heights));
	TMap<FGuid, TArray<FLandscapeImportLayerInfo>> PaintPerLayer;
	PaintPerLayer.Add(FGuid(), TArray<FLandscapeImportLayerInfo>());

	Landscape->Import(FGuid::NewGuid(), 0, 0, Size - 1, Size - 1, NumSubsections, SubsectionSizeQuads,
		HeightPerLayer, nullptr, PaintPerLayer, ELandscapeImportAlphamapType::Additive,
		TArrayView<const FLandscapeLayer>()); // UE 5.8 made the edit-layer list required; empty = default layer

	if (ULandscapeInfo* Info = Landscape->GetLandscapeInfo())
	{
		Info->UpdateLayerInfoMap(Landscape);
	}
	Landscape->RegisterAllComponents();
	Landscape->PostEditChange();
	UE_LOG(LogIHTownEditor, Log, TEXT("Built %s: %d x %d at %s, scale %s"), *Label, Size, Size, *Location.ToString(), *Scale.ToString());
	return Landscape;
#else
	return nullptr;
#endif
}
