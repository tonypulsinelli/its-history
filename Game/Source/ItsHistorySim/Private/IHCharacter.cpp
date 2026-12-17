#include "IHCharacter.h"

#include "ItsHistorySim.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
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
		C->bReceivesDecals = false; // Lighting's snow/wet decals cover the valley, not people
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

AIHCharacter::FLookProvider AIHCharacter::LookProvider;
FIHWhereaboutsHooks::FProvider FIHWhereaboutsHooks::Provider;
FIHWhereaboutsHooks::FReactionProvider FIHWhereaboutsHooks::ReactionProvider;
FIHWhereaboutsHooks::FDoorOf FIHWhereaboutsHooks::DoorOf;
FIHWhereaboutsHooks::FLotOf FIHWhereaboutsHooks::LotOf;
FIHWhereaboutsHooks::FRouteProvider FIHWhereaboutsHooks::RouteProvider;
FIHWhereaboutsHooks::FPavementNear FIHWhereaboutsHooks::PavementNear;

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

	FIHCharacterLook NewLook;
	if (LookProvider && LookProvider(*this, View, NewLook) && NewLook.bValid) Look = NewLook;
	else Look = FIHCharacterLook();

	// Scale: the genetic height when a look is resolved, else the stage default.
	// Height changes every day while growing, so re-scale when it moves by >0.5%.
	const float S = Look.bValid ? FMath::Clamp(Look.HeightCm / PlaceholderHeightCm, 0.26f, 1.25f) : StageScale(View.Stage);
	const bool bBandChanged = Look.bValid ? (!AppliedBand.IsSet() || Look.BodyBand != AppliedBand.GetValue()) : AppliedBand.IsSet();
	if (bStageChanged || bBandChanged || AppliedScale < 0.f || FMath::Abs(S - AppliedScale) > AppliedScale * 0.005f)
	{
		// Scale the whole figure; keep feet on the ground.
		const FVector Loc = GetActorLocation();
		const float OldHalf = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		SetActorScale3D(FVector(S));
		const float NewHalf = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		SetActorLocation(Loc + FVector(0, 0, NewHalf - OldHalf));
		AppliedScale = S;
	}
	if (bStageChanged || bBandChanged)
	{
		if (Look.bValid)
		{
			AppliedBand = Look.BodyBand;
			switch (Look.BodyBand)
			{
			case EIHBodyBand::Baby: BaseWalkSpeed = 40.f; break;     // carried / crawling
			case EIHBodyBand::Toddler: BaseWalkSpeed = 90.f; break;
			case EIHBodyBand::Child: BaseWalkSpeed = 200.f; break;
			case EIHBodyBand::Teen: BaseWalkSpeed = 190.f; break;
			case EIHBodyBand::Adult: BaseWalkSpeed = FMath::Lerp(180.f, 110.f, FMath::Clamp(Look.Posture, 0.f, 1.f)); break;
			}
		}
		else
		{
			AppliedBand.Reset();
			BaseWalkSpeed = View.Stage == EIHLifeStage::Elder ? 120.f : (View.Stage == EIHLifeStage::Child ? 200.f : 180.f);
		}
		SetPace(Pace);
	}
	if (bUsePlaceholder) UpdatePlaceholderLook();
	OnPersonViewChanged(Person, bStageChanged);
	// Look meshes (Characters) can be added by the provider or the event above: keep weather
	// decals (snow, wet; LGT-04) off every part of a person.
	TInlineComponentArray<UPrimitiveComponent*> Parts(this);
	for (UPrimitiveComponent* P : Parts) if (P && P->bReceivesDecals) P->SetReceivesDecals(false);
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
	if (Look.bValid)
	{
		// Genes: skin and hair colour, grey and baldness, head size by age (heads tall),
		// body width by mass and frame, an elder's stoop.
		SetMeshColor(HeadMesh, Look.Skin * Bright);
		const FLinearColor Grey(0.85f, 0.84f, 0.81f);
		SetMeshColor(HairMesh, FMath::Lerp(Look.Hair, Grey, FMath::Clamp(Look.GreyFraction, 0.f, 1.f)) * Bright);
		const float Head = 0.42f * FMath::Clamp(7.5f / FMath::Max(Look.HeadsTall, 3.f), 0.9f, 1.9f);
		HeadMesh->SetRelativeScale3D(FVector(Head));
		const float Cap = Person.Sex == EIHSex::Female ? 0.42f : 0.26f;
		const float HairZ = FMath::Lerp(Cap, 0.08f, FMath::Clamp((Look.Baldness - 0.3f) / 0.7f, 0.f, 1.f));
		HairMesh->SetRelativeScale3D(FVector(Head * 1.06f, Head * 1.06f, HairZ * Head / 0.42f));
		const float Frame = Person.Sex == EIHSex::Female ? Look.HipWidth : Look.ShoulderWidth;
		const float Width = (0.44f + 0.12f * Look.BodyMass + 0.06f * Frame) * (Look.BodyBand == EIHBodyBand::Baby ? 1.25f : 1.f);
		BodyMesh->SetRelativeScale3D(FVector(Width, Width, 1.2f));
		BodyMesh->SetRelativeRotation(FRotator(-12.f * FMath::Clamp(Look.Posture, 0.f, 1.f), 0.f, 0.f));
	}
	else
	{
		SetMeshColor(HeadMesh, PickHex(Skin, FMath::Frac(Seed * 7.3f)) * Bright);
		FLinearColor HairC = PickHex(Hair, FMath::Frac(Seed * 3.7f));
		if (Person.Stage == EIHLifeStage::Elder) HairC = Hex(0xD9D6CF);
		SetMeshColor(HairMesh, HairC * Bright);
		// Long hair reads as a taller cap: a cheap but legible cue.
		HairMesh->SetRelativeScale3D(Person.Sex == EIHSex::Female ? FVector(0.46f, 0.46f, 0.42f) : FVector(0.44f, 0.44f, 0.26f));
		BodyMesh->SetRelativeScale3D(Person.Sex == EIHSex::Female ? FVector(0.56f, 0.56f, 1.2f) : FVector(0.5f, 0.5f, 1.2f));
		// Undo a previous look's head size and stoop if the look stops resolving.
		HeadMesh->SetRelativeScale3D(FVector(0.42f));
		BodyMesh->SetRelativeRotation(FRotator::ZeroRotator);
	}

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
	// Without collision the capsule finds no floor, so walking movement would make a hidden
	// character fall forever while indoors (the shot cameras that follow the player then
	// looked at nothing from kilometres under the town: SLC-30). Park movement while inside.
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		if (bInside) Move->DisableMovement();
		else Move->SetMovementMode(MOVE_Walking);
	}
}

void AIHCharacter::SetHighlighted(bool bOn)
{
	if (bHighlighted == bOn) return;
	bHighlighted = bOn;
	if (bUsePlaceholder && bHasView) UpdatePlaceholderLook();
}

void AIHCharacter::SetActivity(FName InAnimId, FName InFaceAnimId)
{
	ActivityAnim = InAnimId;
	ActivityFace = InFaceAnimId;
}

void AIHCharacter::SetInteractionPartner(AIHCharacter* InPartner, bool bInitiator)
{
	if (InPartner == this) InPartner = nullptr;
	if (InteractionPartner.Get() == InPartner && (InPartner == nullptr || bInteractionInitiator == bInitiator)) return;
	InteractionPartner = InPartner;
	bInteractionInitiator = InPartner != nullptr && bInitiator;
	OnInteractionPartnerChanged.Broadcast(InPartner, bInteractionInitiator);
}

void AIHCharacter::ReactToPlayer_Implementation(const FIHReaction& Reaction, const FVector& PlayerLocation)
{
	if (!Reaction.AnimId.IsNone() || !Reaction.FaceAnimId.IsNone()) SetActivity(Reaction.AnimId, Reaction.FaceAnimId);
	if (Reaction.LookSeconds > 0.f && !IsMoving()) FaceTowards(PlayerLocation);
}

void AIHCharacter::PlayReaction_Implementation(EIHVerb Verb, bool bSuccess)
{
	ReactionTime = 0.f;
	bReactionGood = bSuccess && Verb != EIHVerb::Insult && Verb != EIHVerb::Sabotage;
}

void AIHCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	RescueIfUnderGround(DeltaSeconds);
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

// SLC-30b: people spawn at a building's door, and on hillside lots the terrain can sit above
// the door, so the capsule started under the landscape (one-sided collision) and fell for
// the whole run (tour/smoke cameras then followed it kilometres down). After a second of
// free fall, look straight down from far above for the first thing that blocks and stand on it.
void AIHCharacter::RescueIfUnderGround(float DeltaSeconds)
{
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move || !Move->IsFalling() || bIndoors)
	{
		FallingFor = 0.f;
		return;
	}
	FallingFor += DeltaSeconds;
	if (FallingFor < 1.f) return;
	FallingFor = 0.f;
	UWorld* World = GetWorld();
	if (!World) return;
	const FVector At = GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(IHRescue), false, this);
	const float Half = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	// Walk down from 2 km up through roofs and canopies to the LOWEST surface that is
	// still above us: that is the ground we fell through, not a roof to stand on.
	FHitResult Hit;
	FVector Start(At.X, At.Y, At.Z + 200000.f);
	const FVector End(At.X, At.Y, At.Z - 1000.f);
	bool bFound = false;
	FHitResult Best;
	for (int32 Step = 0; Step < 8; ++Step)
	{
		// Object-type query: only static world geometry, never another person's capsule.
		if (!World->LineTraceSingleByObjectType(Hit, Start, End, FCollisionObjectQueryParams(ECC_WorldStatic), Params)) break;
		if (Hit.ImpactPoint.Z + Half <= At.Z) break; // this surface is below us
		Best = Hit;
		bFound = true;
		Start.Z = Hit.ImpactPoint.Z - 5.f;
	}
	if (!bFound) return; // ground is still below us: an ordinary fall
	Hit = Best;
	SetActorLocation(FVector(At.X, At.Y, Hit.ImpactPoint.Z + Half + 2.f), false, nullptr, ETeleportType::TeleportPhysics);
	if (UCharacterMovementComponent* M = GetCharacterMovement())
	{
		M->Velocity = FVector::ZeroVector;
		M->SetMovementMode(MOVE_Walking);
	}
	UE_LOG(LogItsHistory, Display, TEXT("IH_RESCUE %s was %.0f cm under the ground at (%.0f, %.0f); stood on %s"),
		*GetName(), Hit.ImpactPoint.Z - At.Z, At.X, At.Y, Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("?"));
}
