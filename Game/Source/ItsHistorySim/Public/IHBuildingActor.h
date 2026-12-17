// Base class for every building on the street. The town director spawns one
// per sim building and calls ApplyView whenever the sim changes it.
//
// World art: subclass this in Blueprint (or C++), turn off bUsePlaceholder,
// add your meshes, and read the one material parameter "Wear" (0 new .. 1 ruin)
// that ApplyWear writes into every material on the actor. Implement
// OnBuildingViewChanged for anything stage-driven (boarded windows at
// Derelict, roof gone at Ruin, rubble at EmptyLot). Register the class in a
// UIHBuildingKit. Keep the actor's footprint inside GetFootprint() (cm, X by Y,
// pivot at ground centre, front door facing -Y toward the street).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IHTypes.h"
#include "IHBuildingActor.generated.h"

class UStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UInstancedStaticMeshComponent;

UCLASS(Blueprintable)
class ITSHISTORYSIM_API AIHBuildingActor : public AActor
{
	GENERATED_BODY()

public:
	AIHBuildingActor();

	// Called by the town director with fresh sim state.
	void ApplyView(const FIHBuildingView& View);

	// Writes "Wear" into every material. The director also calls this alone to
	// animate decay through the time-skip.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory")
	void ApplyWear(float Wear);

	UFUNCTION(BlueprintPure, Category = "ItsHistory")
	const FIHBuildingView& GetView() const { return View; }

	UFUNCTION(BlueprintPure, Category = "ItsHistory")
	int32 GetSimId() const { return View.Id; }

	// Lot size in cm (X along the street, Y deep).
	UFUNCTION(BlueprintNativeEvent, BlueprintPure, Category = "ItsHistory")
	FVector2D GetFootprint() const;

	// Where a visitor stands to interact (world space, in front of the door).
	UFUNCTION(BlueprintPure, Category = "ItsHistory")
	FVector GetDoorLocation() const;

	// Highlight while the cursor is over it or it is focused.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory")
	void SetHighlighted(bool bOn);

	// Window glow (World #245 per-instance custom data: 3 = driven, 4 = glow, 5..7 = RGB).
	// Finds the window nearest LocalPos (actor space, within MaxDistCm, measured to the mesh bounds
	// centre) among this actor's static mesh components (instanced or plain) whose mesh name contains
	// "Window", and writes per-instance custom data (ISM) or custom primitive data (plain) 3..7.
	// Returns false if no window instance is that close. Interiors calls it on OnRoomLightChanged.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory")
	bool SetWindowGlow(FVector LocalPos, float Glow, FLinearColor Color, float MaxDistCm = 100.f);

	UFUNCTION(BlueprintImplementableEvent, Category = "ItsHistory")
	void OnBuildingViewChanged(const FIHBuildingView& NewView, bool bStageChanged);

	UFUNCTION(BlueprintImplementableEvent, Category = "ItsHistory")
	void OnWearChanged(float Wear);

	// Kind the actor was spawned for (set before BeginPlay by the director).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory")
	EIHBuildingKind Kind = EIHBuildingKind::House;

	// The placeholder kit (engine basic shapes). Art subclasses turn this off.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ItsHistory")
	bool bUsePlaceholder = true;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void BuildPlaceholder();
	void UpdatePlaceholder();
	void CollectMaterials();
	UStaticMeshComponent* AddPart(FName Name, UStaticMesh* Mesh, const FVector& Location, const FVector& Scale, const FRotator& Rotation, const FLinearColor& Color);
	void SetPartColor(UStaticMeshComponent* Part, const FLinearColor& Color);

	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<UStaticMeshComponent> EchoMarker;

	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Mids;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Roof;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Lot;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Stones;

	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CylinderMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> SphereMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> BaseMaterial;

	TArray<FLinearColor> PartColors; // base colour per entry of Parts
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> RoofParts; // hidden at Ruin
	FIHBuildingView View;
	bool bHasView = false;
	bool bStageApplied = false;
	bool bBuilt = false;
	bool bHighlighted = false;
	float CurrentWear = 0.f;
	float BodyHeight = 0.f;
};
