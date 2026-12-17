// Build mode's camera (Build studio, BLD-03). It's History, a game by Apoth/TP.
//
// A Sims-style top-down orbit camera over one lot: a camera on a spring arm
// (no collision test) around a focus point that stays on the lot (plus a
// margin). AIHBuildPreview spawns it when it takes the local player's input
// (and ih.build.camera is 1), gives it the view with a short blend, feeds it
// pan / zoom / rotate input, and releases it when build mode ends: the camera
// blends the player back to the view it took over, then destroys itself.
//
// Focus, yaw and floor height are kept in the lot's local space (the
// preview's: centre on the ground, +X along the street, +Y away from it), so
// pans and clamps don't care how the building is turned in the town. Every
// change sets a target; Tick eases toward it, and ticks even while paused.
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IHBuildCamera.generated.h"

class APlayerController;
class UCameraComponent;
class USpringArmComponent;

UCLASS(NotBlueprintable)
class ITSHISTORYBUILD_API AIHBuildCamera : public AActor
{
	GENERATED_BODY()
public:
	AIHBuildCamera();

	// The lot: the preview's transform and the lot's half size in cm (local X, Y).
	void SetLot(const FTransform& InLot, const FVector2D& InHalfExtent);
	// The working storey's walking level (lot-local Z); the focus rises or sinks to it.
	void SetFloorHeight(float LocalZ);
	// Focus back on the lot's centre (keeps zoom and yaw).
	void Recentre();
	// Jumps to the targets at once (used before taking the view).
	void SnapToTargets();

	// Keys: X right, Y forward (relative to the camera's yaw), -1..1, per second.
	void Pan(const FVector2D& Input, float DeltaSeconds);
	// Mouse drag in pixels: the ground follows the mouse.
	void PanPixels(const FVector2D& Pixels);
	// Positive notches zoom in (shorter arm), negative out.
	void Zoom(float Notches);
	// 0 nearest (MinArm) .. 1 farthest (MaxArm), even steps in log space.
	void SetZoomAlpha(float Alpha01);
	float GetZoomAlpha() const;
	// Turns the view by 45-degree steps (positive: clockwise seen from above).
	void RotateSteps(int32 Steps);
	// Free orbit (mouse drag): yaw and pitch in degrees.
	void Orbit(float YawDegrees, float PitchDegrees);

	// Takes the player's view (remembering what it showed before).
	void TakeView(APlayerController* PC, float BlendSeconds);
	// Gives the view back (if it still has it) and destroys itself once the blend is done.
	void ReleaseView(float BlendSeconds);
	bool IsReleasing() const { return bReleasing; }
	// What the view goes back to when this camera is released.
	AActor* GetReturnTarget() const { return ReturnTarget.Get(); }

	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, Category = "ItsHistory|Build") float DefaultPitch = -50.f;
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Build") float MinPitch = -80.f;
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Build") float MaxPitch = -20.f;
	// Looking from the street (-Y) at the house: +90 in lot space.
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Build") float DefaultYaw = 90.f;
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Build") float DefaultArm = 2200.f;
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Build") float MinArm = 600.f;
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Build") float MaxArm = 6000.f;
	// Arm multiplier per wheel notch in.
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Build") float ZoomStep = 0.85f;
	// Key pan speed, in arm lengths per second.
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Build") float PanSpeed = 1.f;
	// Mouse-drag pan, in arm lengths per pixel.
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Build") float DragPanPerPixel = 0.0012f;
	// How far past the lot's edge the focus may go (two kit cells).
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Build") float LotMargin = 600.f;
	// Ease rate toward the targets (FInterpTo speed).
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Build") float EaseSpeed = 8.f;

protected:
	void ClampFocus();
	void Apply();

	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<USpringArmComponent> Arm;
	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<UCameraComponent> Camera;

	FTransform Lot = FTransform::Identity;
	FVector2D HalfExtent = FVector2D(450.f, 450.f);
	float FloorZ = 0.f;
	FVector TargetFocus = FVector::ZeroVector;
	FVector CurrentFocus = FVector::ZeroVector;
	float TargetYaw = 90.f;
	float CurrentYaw = 90.f;
	float TargetPitch = -50.f;
	float CurrentPitch = -50.f;
	float TargetArm = 2200.f;
	float CurrentArm = 2200.f;

	TWeakObjectPtr<APlayerController> ViewOf;
	TWeakObjectPtr<AActor> ReturnTarget;
	bool bReleasing = false;
	float ReleaseLeft = 0.f;
};
