// The Sims-style camera: a rig on the ground that follows the player's
// character, orbits, tilts and zooms. Photoreal lens by default; the miniature
// tilt-shift look is a setting (UIHSettings::bMiniatureTiltShift). WASD pans and stops following; F follows again.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "IHCameraPawn.generated.h"

class USpringArmComponent;
class UCameraComponent;

UCLASS()
class ITSHISTORY_API AIHCameraPawn : public APawn
{
	GENERATED_BODY()

public:
	AIHCameraPawn();

	void Pan(const FVector2D& Input, float DeltaSeconds); // x right, y forward, -1..1
	void Orbit(float YawDegrees, float PitchDegrees);
	void Zoom(float Steps);                               // + in, - out
	void Follow(AActor* Target);
	void StopFollowing() { bFollowing = false; }
	bool IsFollowing() const { return bFollowing; }
	AActor* GetFollowTarget() const { return FollowTarget.Get(); }

	// Jump straight to a framing (shots and the time-skip establishing view).
	void SetView(const FVector& Focus, float Yaw, float Pitch, float Distance, bool bSnap);

	// A yaw near Preferred whose line from the focus (150 cm up) to the lens hits nothing on the
	// Camera channel, so framed shots don't land inside a roof. Preferred if none is clear.
	float ClearYaw(const FVector& Focus, float PreferredYaw, float Pitch, float Distance) const;

	float GetDistance() const { return TargetDistance; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	void UpdateTiltShift();

	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<USpringArmComponent> Arm;
	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(EditAnywhere, Category = "ItsHistory") float MinDistance = 700.f;
	UPROPERTY(EditAnywhere, Category = "ItsHistory") float MaxDistance = 9000.f;
	UPROPERTY(EditAnywhere, Category = "ItsHistory") float PanSpeed = 2.2f; // fraction of distance per second
	UPROPERTY(EditAnywhere, Category = "ItsHistory") float TiltShiftFStop = 1.2f;

	bool bMiniature = false;
	float CinematicFStop = 4.f;
	TWeakObjectPtr<AActor> FollowTarget;
	bool bFollowing = true;
	FVector FocusPoint = FVector::ZeroVector;
	float TargetYaw = -30.f;
	float TargetPitch = -42.f;
	float TargetDistance = 2400.f;
	float CurrentYaw = -30.f;
	float CurrentPitch = -42.f;
	float CurrentDistance = 2400.f;
	// SLC-32: the follow camera swings round to an open side instead of pulling in against a roof.
	void KeepLensClear(float DeltaSeconds);
	float ClearCheckIn = 0.f;
	float OrbitHoldoff = 0.f; // seconds after a player orbit before we steer the yaw ourselves
};
