#include "IHBuildCamera.h"

#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"

AIHBuildCamera::AIHBuildCamera()
{
	// Exists only while build mode has the view, so it simply always ticks;
	// before the spring arm (post-physics), and while paused like the preview.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("Arm"));
	Arm->SetupAttachment(Root);
	Arm->bDoCollisionTest = false; // walls are cut away in build mode; never pull the camera in
	Arm->bEnableCameraLag = false;  // easing is done here
	Arm->bEnableCameraRotationLag = false;
	Arm->bUsePawnControlRotation = false;
	Arm->TargetArmLength = DefaultArm;
	Arm->SetRelativeRotation(FRotator(DefaultPitch, 0.f, 0.f));
	Arm->PrimaryComponentTick.bTickEvenWhenPaused = true; // it places the camera in its own tick
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Arm, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false;

	TargetYaw = CurrentYaw = DefaultYaw;
	TargetPitch = CurrentPitch = DefaultPitch;
	TargetArm = CurrentArm = DefaultArm;
}

void AIHBuildCamera::SetLot(const FTransform& InLot, const FVector2D& InHalfExtent)
{
	Lot = InLot;
	HalfExtent = InHalfExtent;
	ClampFocus();
}

void AIHBuildCamera::SetFloorHeight(float LocalZ)
{
	FloorZ = LocalZ;
	TargetFocus.Z = FloorZ;
}

void AIHBuildCamera::Recentre()
{
	TargetFocus = FVector(0.f, 0.f, FloorZ);
}

void AIHBuildCamera::SnapToTargets()
{
	CurrentFocus = TargetFocus;
	CurrentYaw = TargetYaw;
	CurrentPitch = TargetPitch;
	CurrentArm = TargetArm;
	Apply();
}

void AIHBuildCamera::ClampFocus()
{
	const double Mx = double(HalfExtent.X) + double(LotMargin);
	const double My = double(HalfExtent.Y) + double(LotMargin);
	TargetFocus.X = FMath::Clamp(TargetFocus.X, -Mx, Mx);
	TargetFocus.Y = FMath::Clamp(TargetFocus.Y, -My, My);
}

void AIHBuildCamera::Pan(const FVector2D& Input, float DeltaSeconds)
{
	if (Input.IsNearlyZero()) return;
	const FRotator Yaw(0.f, CurrentYaw, 0.f);
	const FVector Forward = Yaw.RotateVector(FVector::ForwardVector);
	const FVector Right = Yaw.RotateVector(FVector::RightVector);
	TargetFocus += (Forward * Input.Y + Right * Input.X) * CurrentArm * PanSpeed * DeltaSeconds;
	ClampFocus();
}

void AIHBuildCamera::PanPixels(const FVector2D& Pixels)
{
	if (Pixels.IsNearlyZero()) return;
	const FRotator Yaw(0.f, CurrentYaw, 0.f);
	const FVector Forward = Yaw.RotateVector(FVector::ForwardVector);
	const FVector Right = Yaw.RotateVector(FVector::RightVector);
	// Mouse right: the ground goes right, so the focus goes left. Mouse down: the focus goes forward.
	TargetFocus += (Right * -Pixels.X + Forward * Pixels.Y) * CurrentArm * DragPanPerPixel;
	ClampFocus();
}

void AIHBuildCamera::Zoom(float Notches)
{
	TargetArm = FMath::Clamp(TargetArm * FMath::Pow(ZoomStep, Notches), MinArm, MaxArm);
}

void AIHBuildCamera::SetZoomAlpha(float Alpha01)
{
	const float A = FMath::Clamp(Alpha01, 0.f, 1.f);
	TargetArm = FMath::Clamp(MinArm * FMath::Pow(MaxArm / FMath::Max(MinArm, 1.f), A), MinArm, MaxArm);
}

float AIHBuildCamera::GetZoomAlpha() const
{
	if (MaxArm <= MinArm || MinArm <= 0.f) return 0.f;
	return FMath::Clamp(FMath::Loge(TargetArm / MinArm) / FMath::Loge(MaxArm / MinArm), 0.f, 1.f);
}

void AIHBuildCamera::RotateSteps(int32 Steps)
{
	// From the nearest 45-degree heading, so Q/E line up again after a free orbit.
	const float Snapped = FMath::RoundToFloat(TargetYaw / 45.f) * 45.f;
	TargetYaw = Snapped + 45.f * float(Steps);
}

void AIHBuildCamera::Orbit(float YawDegrees, float PitchDegrees)
{
	TargetYaw += YawDegrees;
	TargetPitch = FMath::Clamp(TargetPitch + PitchDegrees, MinPitch, MaxPitch);
}

void AIHBuildCamera::Apply()
{
	const double LotYaw = Lot.GetRotation().Rotator().Yaw;
	SetActorLocationAndRotation(Lot.TransformPosition(CurrentFocus), FRotator(0.0, LotYaw + double(CurrentYaw), 0.0));
	Arm->SetRelativeRotation(FRotator(CurrentPitch, 0.f, 0.f));
	Arm->TargetArmLength = CurrentArm;
}

void AIHBuildCamera::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	CurrentFocus = FMath::VInterpTo(CurrentFocus, TargetFocus, DeltaSeconds, EaseSpeed);
	CurrentYaw = FMath::FInterpTo(CurrentYaw, TargetYaw, DeltaSeconds, EaseSpeed);
	CurrentPitch = FMath::FInterpTo(CurrentPitch, TargetPitch, DeltaSeconds, EaseSpeed);
	CurrentArm = FMath::FInterpTo(CurrentArm, TargetArm, DeltaSeconds, EaseSpeed);
	Apply();
	if (bReleasing)
	{
		ReleaseLeft -= DeltaSeconds;
		if (ReleaseLeft <= 0.f)
		{
			Destroy();
		}
	}
}

void AIHBuildCamera::TakeView(APlayerController* PC, float BlendSeconds)
{
	if (!PC) return;
	// Remember what the player was looking at. If that is a build camera still
	// blending away (build mode left and entered again at once), remember what it goes back to.
	AActor* Before = PC->GetViewTarget();
	if (const AIHBuildCamera* Old = Cast<AIHBuildCamera>(Before))
	{
		Before = Old->GetReturnTarget();
	}
	ReturnTarget = Before;
	ViewOf = PC;
	bReleasing = false;
	SnapToTargets();
	PC->SetViewTargetWithBlend(this, BlendSeconds);
}

void AIHBuildCamera::ReleaseView(float BlendSeconds)
{
	if (bReleasing) return;
	bReleasing = true;
	ReleaseLeft = 0.f; // destroyed on the next tick unless it blends below
	APlayerController* PC = ViewOf.Get();
	if (!PC) return;
	const AActor* Self = this;
	AActor* Back = ReturnTarget.Get();
	// Showing this camera, or still blending in from where it came from (the
	// camera manager keeps the outgoing target as the view target until the
	// blend ends; setting it again cancels the blend).
	const AActor* Showing = PC->GetViewTarget();
	const bool bOurs = Showing == Self || (Showing && Showing == Back);
	if (!bOurs) return; // something else (a cinematic) took the view meanwhile: leave it be
	if (!IsValid(Back) || Back == Self)
	{
		Back = PC->GetPawn();
	}
	if (!Back)
	{
		Back = PC;
	}
	PC->SetViewTargetWithBlend(Back, BlendSeconds);
	ReleaseLeft = BlendSeconds + 0.25f; // stay drawable until the blend has finished
}
