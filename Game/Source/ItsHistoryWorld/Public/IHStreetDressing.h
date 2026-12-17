// WLD-10: street dressing at runtime. A game by Apoth/TP.
//
// Spawns World art's kit props along every street and lot of the town (Data/World/dressing_town.txt,
// made by SourceArt/World/Tools/dressgen.py --runtime): one hierarchical instanced component per kit
// mesh. The sim decides what stands: town upkeep and each lot's building wear pick props through
// Libs/World (bands [lo, hi)), so a run-down town grows litter and loses benches, a ruined lot loses
// its car. Per-instance custom data: 0 = wear (masters add it to Wear), 1 = tint, 2 = fails_below.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/TimerHandle.h"
#include "IHStreetDressing.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UIHSimSubsystem;
namespace ihw { struct Dressing; }

UCLASS()
class ITSHISTORYWORLD_API AIHStreetDressing : public AActor
{
	GENERATED_BODY()

public:
	AIHStreetDressing();
	virtual ~AIHStreetDressing() override;

	/** dressgen layers left out (surface, lighting, utility, traffic, transit, furniture, parking, clutter, lot, trees).
	 *  Defaults leave out what the town director still draws itself (pavements, lamps, street trees)
	 *  and street parking, which belongs to the Vehicles fleet. */
	UPROPERTY(EditAnywhere, Category = "ItsHistory|World")
	TArray<FString> ExcludeLayers = { TEXT("surface"), TEXT("lighting"), TEXT("trees"), TEXT("parking") };

	/** Kit meshes left out by name prefix. Cars belong to the Vehicles studio's fleet (it parks on streets and driveways). */
	UPROPERTY(EditAnywhere, Category = "ItsHistory|World")
	TArray<FString> ExcludeMeshPrefixes = { TEXT("SM_Car_") };

	/** Small props (clutter, furniture, traffic, transit, utility) fade out past this distance, cm. 0 = never. */
	UPROPERTY(EditAnywhere, Category = "ItsHistory|World")
	float SmallPropCullDistance = 9000.f;

	/** Town upkeep must move this much before instance wear is rewritten. */
	UPROPERTY(EditAnywhere, Category = "ItsHistory|World")
	float WearRefreshStep = 0.02f;

	/** Re-read the sim and rebuild whatever changed. Cheap when nothing did. */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|World")
	void Refresh();

	UFUNCTION(BlueprintPure, Category = "ItsHistory|World")
	int32 GetVisibleCount() const { return VisibleCount; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UFUNCTION() void HandleStepped();
	void RefreshFromTimer();

	bool LoadDressing();
	UIHSimSubsystem* GetSim() const;
	void RebuildMesh(int32 MeshIndex, const TArray<uint32>& Placements, float Upkeep);

	TSharedPtr<ihw::Dressing> Data;   // shared, not unique: UHT's generated code only sees the forward declaration
	uint32 LayerMask = 0;

	UPROPERTY(Transient) TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> Components; // by mesh index, null = missing mesh
	TArray<TArray<uint32>> Shown;     // placement indices per mesh, as last built
	float BuiltUpkeep = -1.f;
	int32 VisibleCount = 0;
	double LastRefreshSeconds = -1.0;
	bool bHaveSimState = false;
	FTimerHandle RefreshTimer;
};
