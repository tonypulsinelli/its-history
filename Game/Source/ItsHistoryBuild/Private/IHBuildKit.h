// World art's kit table for build mode (Build studio, BLD-04). It's History, a game by Apoth/TP.
//
// Read once from Data/World/kit.json and the files its "module_files" names
// (kit_build.json, kit_street.json, kit_interior.json): per module its size,
// grade_z, mount, variants, variant_sizes and catalog_variant. Found like the
// build subsystem's data: the packaged Content/ItsHistory/Core/Data/World/
// copy first, then the repo's ../Data/World/.
//
// Module space (kit.json "_doc"): cm, X out of the front, Y along it, Z up,
// pivot at the bottom-left-back corner. kit_build.json modules (the ones with
// a "catalog" list) are sized [catalog d, catalog w, height]; edge pieces
// ("mount": "edge", and kit.json's walls and fences) and wall-mounted pieces
// ("mount": "wall") only match the catalog along Y.
//
// Meshes: World art imports each module to /Game/ItsHistory/World/Kit/<name>
// (SourceArt/World/Editor/ith_import_kit.py). The base mesh is the plain id
// (= the first variant); every other variant is <id>_<Variant> with the
// variant in CamelCase (kitgen.variant_mesh_name), e.g. SM_Pool_Small,
// SM_Pool_SmallRemnant, SM_Basement_1x1_Remnant.
//
// Interiors' props (BLD-12): a catalog kit_module "INT:<propId>" is a row of
// Data/Interiors/props.csv, drawn with Interiors' mesh
// /Game/ItsHistory/Interiors/Props/SM_INT_<propId> at its own cm size.
//
// Plain C++, no UObjects: AIHBuildPreview owns the loaded meshes.
#pragma once
#include "CoreMinimal.h"

enum class EIHBuildKitMount : uint8
{
	None, // sits on its footprint
	Edge, // on a cell edge, X is its thickness (fences, hedge, garden wall)
	Wall  // hung on a wall, X is its thickness (poster, height chart)
};

struct FIHBuildKitModule
{
	FString Id;
	FVector Size = FVector::ZeroVector; // cm in module axes (X depth, Y width, Z height)
	float GradeZ = 0.f;                 // ground level inside a below-grade module: place at Z = -GradeZ
	EIHBuildKitMount Mount = EIHBuildKitMount::None;
	bool bCatalogSized = false;         // kit_build.json: Size = [catalog d, catalog w, height]
	bool bCentrePivot = false;          // Interiors' props: pivot at the footprint centre, base at z 0 (front +X)
	TArray<FString> Variants;           // the first is the base mesh
	TMap<FString, FVector> VariantSizes;
	TMap<FString, FString> CatalogVariant; // catalog piece id -> variant
};

// One mesh to draw for a module.
struct FIHBuildKitMesh
{
	const FIHBuildKitModule* Module = nullptr;
	FString MeshName;                   // asset name under /Game/ItsHistory/World/Kit/
	FVector Size = FVector::ZeroVector; // this variant's size, module axes
	bool bRemnant = false;              // a *_remnant / *Remnant variant
};

class FIHBuildKit
{
public:
	// Loaded on first use; empty (every piece falls back to a cube) if kit.json is missing.
	static const FIHBuildKit& Get();

	const FIHBuildKitModule* Find(const FString& Id) const { return Modules.Find(Id); }
	int32 Num() const { return Modules.Num(); }

	// The mesh for a module as a catalog piece uses it: the catalog's variant
	// (pool_small -> SM_Pool_Small), and with bRemnantLook that variant's
	// remnant. False if the module is unknown, or bRemnantLook and it has no
	// remnant variant (call again without it for the plain mesh).
	bool Resolve(const FString& ModuleId, const FString& CatalogId, bool bRemnantLook, FIHBuildKitMesh& Out) const;

	// kitgen.variant_mesh_name: "SM_Pool" + "small_remnant" -> "SM_Pool_SmallRemnant".
	static FString VariantMeshName(const FString& ModuleId, const FString& Variant);
	// "/Game/ItsHistory/World/Kit/<Name>.<Name>"
	static FString MeshObjectPath(const FString& MeshName);

private:
	void Load();
	void LoadInteriorProps(); // Data/Interiors/props.csv as "INT:<propId>" modules (BLD-12)
	bool LoadFile(const FString& Path, TArray<FString>* OutModuleFiles);

	TMap<FString, FIHBuildKitModule> Modules;
};
