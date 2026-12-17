// Draws one building's lot plan while in build mode, and the build cursor
// (Build studio, BLD-03). It's History, a game by Apoth/TP.
//
// Spawned by UIHBuildSubsystem::BeginBuildMode at the building actor's
// transform (pivot at ground centre, street along -Y). Pieces are drawn with
// World art's kit meshes (BLD-04, /Game/ItsHistory/World/Kit/<name>, table
// in Private/IHBuildKit.h), one instanced component per mesh, each instance
// carrying its Wear (0 new .. 1 ruin) in custom data 0 for the kit materials.
// A piece whose mesh isn't imported (or with ih.build.kitmeshes 0) falls back
// to a placeholder block, one instanced component per colour. States a mesh
// can't show are thin outlines around it: scaffold yellow while under
// construction, pencil grey for remnants, echo amber for past-life work.
//
// While bDriveFromLocalPlayer is on (the default) the preview drives itself
// from the first local player: each tick it deprojects the mouse into
// AimFromRay, and it pushes its own Enhanced Input context (built in code,
// priority 2, above Slice's 0 and UI's 1): left mouse Confirm, R rotate,
// PageUp / PageDown floor, Delete demolish tool, B leave build mode. Esc is
// left to UI's back action. Slice can turn it off (SetDriveFromLocalPlayer)
// and feed AimFromRay / Confirm itself. UI picks the tool (SetTool, or the
// subsystem's SetToolFromUI). The ghost turns green when the spot is allowed,
// blue when only the permit is missing, red when not; OnCursorChanged and
// GetCursorVerdict give UI the price and the reason.
//
// While it drives from the local player it also takes the view with its own
// build camera (AIHBuildCamera; ih.build.camera 0 keeps the player's camera),
// whose keys are in a second code-built context at the same priority,
// IMC_ItsHistoryBuildCamera, that is only added while the camera is up:
// WASD / arrows pan, mouse wheel and = / - zoom, Q / E turn by 45 degrees,
// Home re-centres, right-drag orbits, middle-drag pans. The focus follows the
// working floor (PageUp / PageDown). Its keys shadow Slice's camera keys, and
// the controller's move input is ignored while building.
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
class AIHBuildCamera;
class APlayerController;
class UEnhancedInputComponent;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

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
	// Move tool (BLD-11): the first click picks up the piece under the cursor
	// (furniture and garden beds), the next click puts it down; free and instant.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	void SetMoveTool();
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Build")
	bool IsCarrying() const { return CursorAction.bMove; }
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
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Build")
	int32 GetWorkingFloor() const { return WorkingFloor; }

	// --- driving from the local player ----------------------------------------
	// On: mouse ray and keys from the first local player controller. Off: the
	// caller feeds AimFromRay and calls Confirm, Rotate, SetFloor itself.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	void SetDriveFromLocalPlayer(bool bOn);
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Build")
	bool IsDrivenFromLocalPlayer() const { return bDriveFromLocalPlayer; }

	// --- build camera (for on-screen buttons; no-ops while there is none) -----
	// 0 nearest .. 1 farthest.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	void SetBuildCameraZoom(float Alpha01);
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Build")
	float GetBuildCameraZoom() const;
	// 45-degree steps; positive turns clockwise seen from above (E).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	void RotateBuildCamera(int32 Steps = 1);
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Build")
	void RecentreBuildCamera();
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Build")
	AIHBuildCamera* GetBuildCamera() const { return BuildCamera; }
	// Spawns or releases the build camera to match driving and ih.build.camera.
	void RefreshBuildCamera();

	// Fired when the cursor's action or verdict changes (also re-broadcast as
	// UIHBuildSubsystem::OnBuildCursorChanged, which is what UI binds).
	UPROPERTY(BlueprintAssignable, Category = "ItsHistory|Build") FIHOnBuildCursorChanged OnCursorChanged;

	virtual void Tick(float DeltaSeconds) override;

	// Redraws the plan (ih.build.kitmeshes calls it when switched).
	void Redraw();

protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	void SendCursor(const FIHBuildAction& Shown);
	// Local player input (bDriveFromLocalPlayer).
	APlayerController* FindLocalController() const;
	bool InstallLocalInput();
	void RemoveLocalInput();
	void OnConfirmKey(const FInputActionValue& Value);
	void OnRotateKey(const FInputActionValue& Value);
	void OnFloorUpKey(const FInputActionValue& Value);
	void OnFloorDownKey(const FInputActionValue& Value);
	void OnDemolishKey(const FInputActionValue& Value);
	void OnMoveKey(const FInputActionValue& Value);
	void OnUndoKey(const FInputActionValue& Value);
	void OnLeaveKey(const FInputActionValue& Value);
	// Build camera.
	void ReleaseBuildCamera();
	void TickBuildCamera(APlayerController* PC, float DeltaSeconds);
	FVector2D LotHalfExtent() const;
	void OnCamPanKey(const FInputActionValue& Value);
	void OnCamZoomWheel(const FInputActionValue& Value);
	void OnCamZoomKeys(const FInputActionValue& Value);
	void OnCamTurnLeftKey(const FInputActionValue& Value);
	void OnCamTurnRightKey(const FInputActionValue& Value);
	void OnCamHomeKey(const FInputActionValue& Value);
	UFUNCTION() void HandlePlanChanged(int32 InBuildingId);
	void Rebuild();
	void RefreshCursor();
	UInstancedStaticMeshComponent* Group(const FLinearColor& Color);
	void AddBlock(const FLinearColor& Color, const FVector& Min, const FVector& Max, float Wear);
	FVector CellMin(int32 X, int32 Y, int32 Floor) const; // local cm, lower-left of a cell
	void PieceBox(const FIHBuildPieceView& P, FVector& Min, FVector& Max) const;
	// Kit meshes (BLD-04). DrawKitPiece is false when the piece's main mesh
	// isn't there, and the caller draws the block instead; else Min/Max is
	// the box its meshes fill, for the state outline.
	bool DrawKitPiece(const FIHBuildPieceView& P, const TMap<FIntVector, float>& FloorTops, FVector& Min, FVector& Max);
	bool DrawKitRoof(const FIHBuildPieceView& Roof, const FIHBuildPieceView& Room, int32 TopFloor);
	UStaticMesh* LoadKitMesh(const FString& MeshName);
	UInstancedStaticMeshComponent* KitGroup(UStaticMesh* Mesh);
	FBox AddKitInstance(UStaticMesh* Mesh, const FVector& ModuleSize, int32 QuarterTurns, const FVector& BoxMin,
	                    const FVector& BoxMax, float BaseZ, bool bFitX, bool bFitY, float Wear, const FString& MeshName,
	                    bool bCentrePivot = false);
	void AddOutline(const FLinearColor& Color, const FVector& Min, const FVector& Max, float Thickness);

	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<UStaticMeshComponent> Ghost;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GhostMid;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Groups;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CubeMesh;
	// One instanced component per kit mesh (KitGroupMeshes[i] draws in KitGroups[i]).
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> KitGroups;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> KitGroupMeshes;
	// Every kit mesh asked for, by asset name; null = not imported (asked once).
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UStaticMesh>> KitMeshCache;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> BaseMaterial;
	UPROPERTY(Transient) TObjectPtr<UIHBuildSubsystem> BuildOwner;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> BuildInputContext;
	UPROPERTY(Transient) TObjectPtr<UEnhancedInputComponent> BuildInput;
	UPROPERTY(Transient) TArray<TObjectPtr<UInputAction>> BuildInputActions;
	// The build camera's keys: added with BuildInputPriority only while BuildCamera is up.
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> BuildCameraContext;
	UPROPERTY(Transient) TObjectPtr<AIHBuildCamera> BuildCamera;

	// Off: Slice's controller (or anything else) feeds the cursor instead.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ItsHistory|Build") bool bDriveFromLocalPlayer = true;
	// Above Slice's context (0) and UI's (1): left mouse is ours while building.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ItsHistory|Build") int32 BuildInputPriority = 2;
	// Blend into and out of the build camera, seconds.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ItsHistory|Build") float BuildCameraBlendSeconds = 0.35f;

	TArray<FLinearColor> GroupColors;
	FIHBuildAction CursorAction;
	FIHBuildVerdict CursorVerdict;
	FVector CursorLocal = FVector::ZeroVector;
	bool bHasCursor = false;
	int32 BuildingId = -1;
	int32 WorkingFloor = 0; // the floor the player chose; CursorAction.Floor may differ per piece
	FIntPoint LotCells = FIntPoint(3, 3);

	TWeakObjectPtr<APlayerController> DrivenBy; // the controller whose input stack holds BuildInput
	bool bSavedShowMouseCursor = false;
	bool bIgnoringMoveInput = false;             // our SetIgnoreMoveInput(true) on DrivenBy, to undo once
	bool bCameraContextAdded = false;            // BuildCameraContext is in DrivenBy's input stack
	FVector2D CamPanInput = FVector2D::ZeroVector; // this frame's pan keys (consumed in Tick)
	float CamZoomKeysInput = 0.f;                // this frame's = / - keys
	FVector2D LastMouse = FVector2D::ZeroVector; // for right / middle drags
	bool bHadLastMouse = false;
	bool bPickingToMove = false;                 // move tool, nothing picked up yet
	bool bLeaveRequested = false;                // B pressed: leave on the next tick, not inside input dispatch
	bool bGhostShown = false;
	bool bCursorSent = false;
	FIHBuildAction SentAction;
	FIHBuildVerdict SentVerdict;
};
