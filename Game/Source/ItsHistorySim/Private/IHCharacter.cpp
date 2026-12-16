#include "IHCharacter.h"

#include "ItsHistorySim.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const FName ColorParam(TEXT("Color"));

	FLinearColor Hex(uint32 Rgb)
	{
		return FLinearColor::FromSRGBColor(FColor((Rgb >> 16) & 0xff, (Rgb >> 8) & 0xff, Rgb & 0xff));
	}
	const uint32 Clothes[] = { 0xC8553D, 0x2F7F6F, 0x3E5C9A, 0xD9A441, 0x7A4E8C, 0x5E8C61, 0xB86F8E, 0x46566E, 0xE07A3F, 0x8FA9C4 };
	const uint32 Skin[] = { 0xF1D3BD, 0xE2B592, 0xC68A64, 0x9C6644, 0x6E4630 };
	const uint32 Hair[] = { 0x2B211C, 0x5A3A22, 0x9A6A3A, 0xD8B56A, 0x8E3B24 };

	template <int32 N>
	FLinearColor PickHex(const uint32 (&Arr)[N], float Seed01) { return Hex(Arr[FMath::Clamp(int32(Seed01 * N), 0, N - 1)]); }

	constexpr float CapsuleRadius = 30.f;
	constexpr float CapsuleHalfHeight = 85.f;
}

AIHCharacter::AIHCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessAI = EAutoPossessAI::Disabled;
	AIControllerClass = nullptr;

	UCapsuleComponent* Capsule = GetCapsuleComponent();
	Capsule->InitCapsuleSize(CapsuleRadius, CapsuleHalfHeight);
	Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore); // no shoving on the pavement
	Capsule->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block); // clickable
	Capsule->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bRunPhysicsWithNoController = true;
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0.f, 540.f, 0.f);
	Move->MaxWalkSpeed = 180.f;
	Move->MaxAcceleration = 600.f;
	Move->BrakingDecelerationWalking = 900.f;
	bUseControllerRotationYaw = false;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	BaseMaterial = Mat.Object;

	auto MakePart = [this](const TCHAR* Name, UStaticMesh* PartMesh, const FVector& Loc, const FVector& Scale)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(GetCapsuleComponent());
		C->SetStaticMesh(PartMesh);
		C->SetRelativeLocation(Loc);
		C->SetRelativeScale3D(Scale);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return C;
	};
	// A wooden-peg figurine: fits the model-town look until real characters land.
	BodyMesh = MakePart(TEXT("Body"), Cylinder.Object, FVector(0, 0, -25.f), FVector(0.5f, 0.5f, 1.2f));
	HeadMesh = MakePart(TEXT("Head"), Sphere.Object, FVector(0, 0, 60.f), FVector(0.42f));
	HairMesh = MakePart(TEXT("Hair"), Sphere.Object, FVector(-3.f, 0, 70.f), FVector(0.44f, 0.44f, 0.3f));
	Ring = MakePart(TEXT("Ring"), Cylinder.Object, FVector(0, 0, -CapsuleHalfHeight + 1.f), FVector(0.95f, 0.95f, 0.01f));
	Ring->SetCastShadow(false);
	Ring->SetVisibility(false);
}

float AIHCharacter::StageScale(EIHLifeStage Stage)
{
	switch (Stage)
	{
	case EIHLifeStage::Infant: return 0.4f;
	case EIHLifeStage::Child: return 0.62f;
	case EIHLifeStage::Adolescent: return 0.86f;
	case EIHLifeStage::Adult: return 1.f;
	case EIHLifeStage::Elder: return 0.95f;
	}
	return 1.f;
}

void AIHCharacter::BeginPlay()
{
	Super::BeginPlay();
	if (BaseMaterial)
	{
		for (UStaticMeshComponent* C : { BodyMesh.Get(), HeadMesh.Get(), HairMesh.Get(), Ring.Get() })
		{
			if (C) C->CreateAndSetMaterialInstanceDynamicFromMaterial(0, BaseMaterial);
		}
	}
	if (!bUsePlaceholder)
	{
		BodyMesh->SetVisibility(false);
		HeadMesh->SetVisibility(false);
		HairMesh->SetVisibility(false);
	}
	if (bHasView) ApplyPersonView(Person);
}

void AIHCharacter::ApplyPersonView(const FIHPersonView& View)
{
	// Before BeginPlay only store the view; the first real apply always counts as a stage change.
	const bool bStageChanged = !bStageApplied || View.Stage != Person.Stage;
	Person = View;
	bHasView = true;
	if (!HasActorBegunPlay()) return;
	bStageApplied = true;

	if (bStageChanged)
	{
		const float S = StageScale(View.Stage);
		// Scale the whole figure; keep feet on the ground.
		const FVector Loc = GetActorLocation();
		const float OldHalf = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		SetActorScale3D(FVector(S));
		const float NewHalf = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		SetActorLocation(Loc + FVector(0, 0, NewHalf - OldHalf));
		BaseWalkSpeed = View.Stage == EIHLifeStage::Elder ? 120.f : (View.Stage == EIHLifeStage::Child ? 200.f : 180.f);
		SetPace(Pace);
	}
	if (bUsePlaceholder) UpdatePlaceholderLook();
	OnPersonViewChanged(Person, bStageChanged);
}

void AIHCharacter::SetMeshColor(UStaticMeshComponent* Part, const FLinearColor& Color)
{
	if (UMaterialInstanceDynamic* Mid = Part ? Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0)) : nullptr)
	{
		Mid->SetVectorParameterValue(ColorParam, Color);
	}
}

void AIHCharacter::UpdatePlaceholderLook()
{
	const float Seed = Person.AppearanceSeed;
	FLinearColor Cloth = PickHex(Clothes, Seed);
	if (Person.bIsPlayer) Cloth = IHColors::InkBlue;
	const float Bright = bHighlighted ? 1.25f : 1.f;
	SetMeshColor(BodyMesh, Cloth * Bright);
	SetMeshColor(HeadMesh, PickHex(Skin, FMath::Frac(Seed * 7.3f)) * Bright);
	FLinearColor HairC = PickHex(Hair, FMath::Frac(Seed * 3.7f));
	if (Person.Stage == EIHLifeStage::Elder) HairC = Hex(0xD9D6CF);
	SetMeshColor(HairMesh, HairC * Bright);
	// Long hair reads as a taller cap: a cheap but legible cue.
	HairMesh->SetRelativeScale3D(Person.Sex == EIHSex::Female ? FVector(0.46f, 0.46f, 0.42f) : FVector(0.44f, 0.44f, 0.26f));
	BodyMesh->SetRelativeScale3D(Person.Sex == EIHSex::Female ? FVector(0.56f, 0.56f, 1.2f) : FVector(0.5f, 0.5f, 1.2f));

	// Ring: ink blue for you, amber for someone tied to a past life, white when focused.
	const bool bEcho = Person.bRemembersPastSelf || Person.bDescendantOfPastSelf;
	Ring->SetVisibility(Person.bIsPlayer || bEcho || bHighlighted);
	SetMeshColor(Ring, Person.bIsPlayer ? IHColors::InkBlue * 1.5f : (bEcho ? IHColors::EchoAmber * 1.5f : FLinearColor(1.5f, 1.5f, 1.5f)));
}

void AIHCharacter::MoveAlong(const TArray<FVector>& Points, float InAcceptRadius)
{
	if (Points.Num() == 0) return;
	MoveTo(Points[0], InAcceptRadius);
	Path = Points;
	Path.RemoveAt(0);
}

void AIHCharacter::SetPace(float Multiplier)
{
	Pace = FMath::Clamp(Multiplier, 0.25f, 6.f);
	GetCharacterMovement()->MaxWalkSpeed = BaseWalkSpeed * Pace;
	GetCharacterMovement()->MaxAcceleration = 600.f * Pace;
}

void AIHCharacter::MoveTo(const FVector& Target, float InAcceptRadius)
{
	Path.Reset();
	MoveTarget = Target;
	AcceptRadius = FMath::Max(10.f, InAcceptRadius);
	bMoving = true;
}

void AIHCharacter::StopMoving()
{
	bMoving = false;
	Path.Reset();
	GetCharacterMovement()->StopMovementImmediately();
}

void AIHCharacter::FaceTowards(const FVector& Point)
{
	FVector Dir = Point - GetActorLocation();
	Dir.Z = 0.f;
	if (!Dir.IsNearlyZero()) SetActorRotation(Dir.Rotation());
}

void AIHCharacter::SetIndoors(bool bInside)
{
	if (bIndoors == bInside) return;
	bIndoors = bInside;
	SetActorHiddenInGame(bInside);
	SetActorEnableCollision(!bInside);
	if (bInside) StopMoving();
}

void AIHCharacter::SetHighlighted(bool bOn)
{
	if (bHighlighted == bOn) return;
	bHighlighted = bOn;
	if (bUsePlaceholder && bHasView) UpdatePlaceholderLook();
}

void AIHCharacter::PlayReaction_Implementation(EIHVerb Verb, bool bSuccess)
{
	ReactionTime = 0.f;
	bReactionGood = bSuccess && Verb != EIHVerb::Insult && Verb != EIHVerb::Sabotage;
}

void AIHCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bMoving)
	{
		FVector Delta = MoveTarget - GetActorLocation();
		Delta.Z = 0.f;
		const bool bLast = Path.Num() == 0;
		if (Delta.Size() <= (bLast ? AcceptRadius : FMath::Max(AcceptRadius, 60.f)))
		{
			if (bLast)
			{
				bMoving = false;
				OnArrived.Broadcast(this);
			}
			else
			{
				MoveTarget = Path[0];
				Path.RemoveAt(0);
			}
		}
		else
		{
			AddMovementInput(Delta.GetSafeNormal(), 1.f, true);
		}
	}
	if (bUsePlaceholder && ReactionTime >= 0.f)
	{
		// A little hop (good) or a recoil (bad) on the head.
		ReactionTime += DeltaSeconds;
		const float A = FMath::Clamp(ReactionTime / 0.6f, 0.f, 1.f);
		const float Hop = FMath::Sin(A * UE_PI) * (bReactionGood ? 14.f : -8.f);
		HeadMesh->SetRelativeLocation(FVector(0, 0, 60.f + Hop));
		HairMesh->SetRelativeLocation(FVector(-3.f, 0, 70.f + Hop));
		if (A >= 1.f) ReactionTime = -1.f;
	}
}
