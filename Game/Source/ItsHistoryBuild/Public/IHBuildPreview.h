// Draws one building's lot plan while in build mode, and the build cursor
// (Build studio, BLD-03). It's History, a game by Apoth/TP.
//
// Spawned by UIHBuildSubsystem::BeginBuildMode at the building actor's
// transform (pivot at ground centre, street along -Y). Pieces are drawn as
// placeholder blocks, one instanced component per look, each instance
// carrying its Wear (0 new .. 1 ruin) in custom data 0 so a kit material can
// read it. World art's kit meshes replace the blocks in BLD-04.
//
// Input belongs to Slice's controller and UI: they choose a tool
// (SetTool / SetDemolishTool), feed the mouse ray (AimFromRay) and call
// Confirm. The ghost turns green when the spot is allowed, red when not, and
// GetCursorVerdict gives UI the price and the reason.
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IHBuildTypes.h"
#include "IHBuildPreview.generated.h"

class UIHBuildSubsystem;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;
class UMaterialInstanceDynamic;

// The World art kit grid (Data/World/kit.json): 3 m cells and storeys, 50 cm furniture snap.
namespace IHBuildGrid
{
	constexpr float CellCm = 300.f;
	constexpr float StoreyCm = 300.f;
	constexpr float SubCm = 50.f;
}

UCLASS(NotBlueprintable)
class ITSHISTORYBUILD_API AIHBuildPreview : public AActor
{
	GENERATED_BODY()
public:
	AIHBuildPreview();

	void Setup(UIHBuildSubsystem* InOwner, int32 InBuildingId);

	// --- tools --------------------------------------------------------------
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	void SetTool(const FString& Piece);
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	void SetDemolishTool();
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	void Rotate(int32 QuarterTurns = 1);
	// Floor the cursor works on (-1 basement, 0 ground, 1 upstairs ...).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	void SetFloor(int32 Floor);
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	void SetMark(const FString& Mark);

	// --- cursor -------------------------------------------------------------
	// A world ray (from the mouse); hits the working floor's plane. False if it misses.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	bool AimFromRay(const FVector& Origin, const FVector& Direction);
	// A world point on the lot.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	void AimAt(const FVector& WorldPoint);
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Build")
	const FIHBuildAction& GetCursorAction() const { return CursorAction; }
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Build")
	const FIHBuildVerdict& GetCursorVerdict() const { return CursorVerdict; }
	// Does the cursor's action (placing, filing a permit or demolishing).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	FIHBuildVerdict Confirm();

	// World height of a floor of this lot.
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Build")
	float FloorHeight(int32 Floor) const;

protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	UFUNCTION() void HandlePlanChanged(int32 InBuildingId);
	void Rebuild();
	void RefreshCursor();
	UInstancedStaticMeshComponent* Group(const FLinearColor& Color);
	void AddBlock(const FLinearColor& Color, const FVector& Min, const FVector& Max, float Wear);
	FVector CellMin(int32 X, int32 Y, int32 Floor) const; // local cm, lower-left of a cell
	void PieceBox(const FIHBuildPieceView& P, FVector& Min, FVector& Max) const;

	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<UStaticMeshComponent> Ghost;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GhostMid;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Groups;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> BaseMaterial;
	UPROPERTY(Transient) TObjectPtr<UIHBuildSubsystem> BuildOwner;

	TArray<FLinearColor> GroupColors;
	FIHBuildAction CursorAction;
	FIHBuildVerdict CursorVerdict;
	FVector CursorLocal = FVector::ZeroVector;
	bool bHasCursor = false;
	int32 BuildingId = -1;
	int32 WorkingFloor = 0; // the floor the player chose; CursorAction.Floor may differ per piece
	FIntPoint LotCells = FIntPoint(3, 3);
};
