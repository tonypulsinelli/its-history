#include "IHCameraPawn.h"

#include "ItsHistory.h"
#include "IHDataAssets.h"
#include "IHSettings.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Engine/World.h"

AIHCameraPawn::AIHCameraPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics; // after characters move

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("Arm"));
	Arm->SetupAttachment(Root);
	// Pull in when a roof, wall or hill sits between the focus and the lens (Town's terrain and
	// packed lots put houses right behind the player).
	Arm->bDoCollisionTest = false; // switched on in Tick for the close follow camera
	Arm->ProbeChannel = ECC_Camera;
	Arm->ProbeSize = 16.f;
	// Start the probe at chest height: foci sit on the ground (or in the hillside), and a sweep that
	// starts inside the terrain would pull the lens onto the focus.
	Arm->TargetOffset = FVector(0.f, 0.f, 150.f);
	Arm->bEnableCameraLag = false;
	Arm->bInheritPitch = false;
	Arm->bInheritYaw = false;
	Arm->bInheritRoll = false;
	Arm->bUsePawnControlRotation = false;
	Arm->TargetArmLength = CurrentDistance;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Arm);
	Camera->SetFieldOfView(40.f);
	Camera->PostProcessBlendWeight = 1.f;

	SetActorEnableCollision(false);
}

void AIHCameraPawn::BeginPlay()
{
	Super::BeginPlay();
	const UIHSettings* S = UIHSettings::Get();
	bMiniature = S->bMiniatureTiltShift;
	CinematicFStop = S->CinematicFStop;
	Camera->SetFieldOfView(bMiniature ? 28.f : S->CameraFieldOfView);
	if (!S->EraLook.IsNull())
	{
		if (const UIHEraLook* Look = S->EraLook.LoadSynchronous()) TiltShiftFStop = Look->TiltShiftFStop;
	}
}

void AIHCameraPawn::Pan(const FVector2D& Input, float DeltaSeconds)
{
	if (Input.IsNearlyZero()) return;
	bFollowing = false;
	const FRotator Yaw(0.f, CurrentYaw, 0.f);
	const FVector Forward = Yaw.RotateVector(FVector::ForwardVector);
	const FVector Right = Yaw.RotateVector(FVector::RightVector);
	FocusPoint += (Forward * Input.Y + Right * Input.X) * CurrentDistance * PanSpeed * DeltaSeconds * 0.5f;
}

void AIHCameraPawn::Orbit(float YawDegrees, float PitchDegrees)
{
	TargetYaw += YawDegrees;
	OrbitHoldoff = 2.f;
	TargetPitch = FMath::Clamp(TargetPitch + PitchDegrees, -82.f, -18.f);
}

void AIHCameraPawn::Zoom(float Steps)
{
	TargetDistance = FMath::Clamp(TargetDistance * FMath::Pow(0.85f, Steps), MinDistance, MaxDistance);
}

void AIHCameraPawn::Follow(AActor* Target)
{
	FollowTarget = Target;
	bFollowing = Target != nullptr;
}

void AIHCameraPawn::SetView(const FVector& Focus, float Yaw, float Pitch, float Distance, bool bSnap)
{
	bFollowing = false;
	FocusPoint = Focus;
	TargetYaw = Yaw;
	TargetPitch = FMath::Clamp(Pitch, -85.f, -10.f);
	TargetDistance = FMath::Clamp(Distance, MinDistance, 40000.f);
	if (bSnap)
	{
		CurrentYaw = TargetYaw;
		CurrentPitch = TargetPitch;
		CurrentDistance = TargetDistance;
		SetActorLocation(FocusPoint);
	}
}

float AIHCameraPawn::ClearYaw(const FVector& Focus, float PreferredYaw, float Pitch, float Distance) const
{
	const UWorld* World = GetWorld();
	if (!World) return PreferredYaw;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(IHClearYaw), false, this);
	const FVector From = Focus + FVector(0.f, 0.f, 150.f);
	for (int32 i = 0; i < 12; ++i)
	{
		// Preferred, then +30, -30, +60, -60 ... around it.
		const float Step = 30.f * float((i + 1) / 2) * (i % 2 == 1 ? 1.f : -1.f);
		const float Yaw = PreferredYaw + Step;
		const FVector Back = FRotator(Pitch, Yaw, 0.f).Vector() * -Distance;
		FHitResult Hit;
		if (!World->LineTraceSingleByChannel(Hit, From, From + Back, ECC_Camera, Params)) return Yaw;
	}
	return PreferredYaw;
}

void AIHCameraPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bFollowing && FollowTarget.IsValid())
	{
		// Feet height (the capsule centre sits ~90 cm up), so hillside lots frame correctly.
		FocusPoint = FollowTarget->GetActorLocation() - FVector(0.f, 0.f, 90.f);
	}
	const FVector Loc = FMath::VInterpTo(GetActorLocation(), FocusPoint, DeltaSeconds, 6.f);
	SetActorLocation(Loc);
	CurrentYaw = FMath::FInterpTo(CurrentYaw, TargetYaw, DeltaSeconds, 8.f);
	CurrentPitch = FMath::FInterpTo(CurrentPitch, TargetPitch, DeltaSeconds, 8.f);
	CurrentDistance = FMath::FInterpTo(CurrentDistance, TargetDistance, DeltaSeconds, 7.f);
	Arm->SetWorldRotation(FRotator(CurrentPitch, CurrentYaw, 0.f));
	Arm->TargetArmLength = CurrentDistance;
	// Pull in past roofs only for the close follow camera; overviews and framed shots keep their
	// distance (a probe there snaps the lens onto whatever roof sits on the line).
	Arm->bDoCollisionTest = bFollowing && CurrentDistance < 4000.f;
	KeepLensClear(DeltaSeconds);
	UpdateTiltShift();
}

void AIHCameraPawn::KeepLensClear(float DeltaSeconds)
{
	OrbitHoldoff = FMath::Max(0.f, OrbitHoldoff - DeltaSeconds);
	if (!bFollowing || !FollowTarget.IsValid() || OrbitHoldoff > 0.f) return;
	ClearCheckIn -= DeltaSeconds;
	if (ClearCheckIn > 0.f) return;
	ClearCheckIn = 0.5f;
	const UWorld* World = GetWorld();
	if (!World) return;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(IHLensClear), false, this);
	Params.AddIgnoredActor(FollowTarget.Get());
	const FVector From = FocusPoint + FVector(0.f, 0.f, 150.f);
	auto Blocked = [&](float Yaw, float Pitch)
	{
		FHitResult Hit;
		const FVector Back = FRotator(Pitch, Yaw, 0.f).Vector() * -TargetDistance;
		return World->LineTraceSingleByChannel(Hit, From, From + Back, ECC_Camera, Params);
	};
	if (!Blocked(TargetYaw, TargetPitch)) return;
	// Try every 30 degrees around the current yaw, nearest first, then a steeper look-down.
	for (const float Pitch : {TargetPitch, FMath::Min(TargetPitch, -62.f)})
	{
		for (int32 i = 1; i < 12; ++i)
		{
			const float Step = 30.f * float((i + 1) / 2) * (i % 2 == 1 ? 1.f : -1.f);
			if (!Blocked(TargetYaw + Step, Pitch))
			{
				TargetYaw += Step;
				TargetPitch = Pitch;
				return;
			}
		}
	}
}

void AIHCameraPawn::UpdateTiltShift()
{
	FPostProcessSettings& P = Camera->PostProcessSettings;
	if (!bMiniature)
	{
		// Photoreal: a full-frame lens, gently soft beyond the focus.
		P.bOverride_DepthOfFieldFocalDistance = true;
		P.DepthOfFieldFocalDistance = CurrentDistance;
		P.bOverride_DepthOfFieldFstop = true;
		P.DepthOfFieldFstop = CinematicFStop * FMath::Max(1.f, CurrentDistance / 2500.f);
		P.bOverride_DepthOfFieldSensorWidth = true;
		P.DepthOfFieldSensorWidth = 36.f;
		return;
	}
	// Miniature look: a shallow, wide-sensor depth of field focused on the rig.
	// Stronger when far (the whole street reads as a model), gentle up close.
	const float Far = FMath::Clamp((CurrentDistance - MinDistance) / (6000.f - MinDistance), 0.f, 1.f);
	P.bOverride_DepthOfFieldFocalDistance = true;
	P.DepthOfFieldFocalDistance = CurrentDistance;
	P.bOverride_DepthOfFieldFstop = true;
	P.DepthOfFieldFstop = FMath::Lerp(TiltShiftFStop * 2.5f, TiltShiftFStop, Far);
	P.bOverride_DepthOfFieldMinFstop = true;
	P.DepthOfFieldMinFstop = 0.5f;
	P.bOverride_DepthOfFieldSensorWidth = true;
	P.DepthOfFieldSensorWidth = FMath::Lerp(36.f, 120.f, Far);
	P.bOverride_DepthOfFieldBladeCount = true;
	P.DepthOfFieldBladeCount = 7;
}
