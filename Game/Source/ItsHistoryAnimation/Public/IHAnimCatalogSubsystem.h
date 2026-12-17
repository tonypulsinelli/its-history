// Loads the animation catalogue once per game instance. It's History, a game by Apoth/TP.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "IHAnimTypes.h"
#include "IHAnimCatalogSubsystem.generated.h"

namespace ihanim { class Catalog; }
class UAnimSequenceBase;
class USkeleton;

UCLASS()
class ITSHISTORYANIMATION_API UIHAnimCatalogSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// Null if the tables failed to load (the error is logged once).
	const ihanim::Catalog* GetCatalog() const;

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Animation")
	bool IsLoaded() const { return GetCatalog() != nullptr; }

	UFUNCTION(BlueprintPure, Category = "ItsHistory|Animation")
	FString GetLoadError() const { return LoadError; }

	// The imported clip for a row at a stage, by naming convention under
	// /Game/ItsHistory/Animation: AM_IH_<row>__<stage>, AM_IH_<row>,
	// AS_IH_<row>__<stage>, AS_IH_<row>. Role Partner (side b of a paired/group row)
	// looks up AM/AS_IH_<row>__b__<stage> and AM/AS_IH_<row>__b instead; it only falls
	// back to the initiator names when the row is solo (a paired row with no __b clip
	// returns null and logs once). Null until clips exist. Hits and misses are
	// cached for the game instance: a clip imported during PIE shows up next session.
	// Packaged builds need /Game/ItsHistory/Animation in DirectoriesToAlwaysCook (Slice).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Animation")
	UAnimSequenceBase* FindClip(FName RowId, FName StageToken, EIHAnimRole Role = EIHAnimRole::Initiator);

	// ANM-04: the same lookup, but only a clip on Skeleton counts (e.g. the ANM-10 body's
	// UEFN mannequin, whose everyday clips live under Retargeted/UEFN/<Source>). Null Skeleton
	// = FindClip. Cached per skeleton.
	UAnimSequenceBase* FindClipOnSkeleton(FName RowId, FName StageToken, EIHAnimRole Role, const USkeleton* Skeleton);

	// Folders searched for clips, in order (Retargeted/<Source> first).
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Animation")
	TArray<FString> ClipFolders;

private:
	// Shared pointer: the library type stays incomplete in this header (it deletes safely).
	TSharedPtr<ihanim::Catalog> Catalog;
	FString LoadError;
	// Strong refs: keeps found clips loaded for the game instance (no GC reload hitches).
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UAnimSequenceBase>> ClipCache;
	TSet<FName> ClipMisses;
};
