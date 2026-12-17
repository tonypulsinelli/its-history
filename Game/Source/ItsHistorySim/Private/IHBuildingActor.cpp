#include "IHBuildingActor.h"

#include "ItsHistorySim.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const FName ColorParam(TEXT("Color"));
	const FName WearParam(TEXT("Wear"));

	FLinearColor Hex(uint32 Rgb)
	{
		return FLinearColor::FromSRGBColor(FColor((Rgb >> 16) & 0xff, (Rgb >> 8) & 0xff, Rgb & 0xff));
	}

	const uint32 HouseWalls[] = { 0xF2E6CF, 0xA9BFA0, 0x9DB4C8, 0xD98E6A, 0xF0D28A, 0xE3A9A0, 0xB9D8C2, 0xEDE1F0 };
	const uint32 Roofs[] = { 0x4A4F5A, 0x9C4A3A, 0x5E6B4A, 0x6E4E3A };
	const uint32 Awnings[] = { 0xC8553D, 0x2F7F6F, 0x3E5C9A, 0xD9A441, 0x7A4E8C };
	const FLinearColor Grime = Hex(0x6B6358);
	const FLinearColor Glass = Hex(0xBFD8E6);
	const FLinearColor DoorWood = Hex(0x5A3B2A);
	const FLinearColor Lawn = Hex(0x86A86E);
	const FLinearColor Paving = Hex(0xCFC6B4);
	const FLinearColor Dirt = Hex(0x8A7258);

	template <typename T, int32 N>
	const T& Pick(const T (&Arr)[N], float Seed01) { return Arr[FMath::Clamp(int32(Seed01 * N), 0, N - 1)]; }
}

AIHBuildingActor::AIHBuildingActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.f;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	CubeMesh = Cube.Object;
	CylinderMesh = Cylinder.Object;
	SphereMesh = Sphere.Object;
	BaseMaterial = Mat.Object;

	EchoMarker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EchoMarker"));
	EchoMarker->SetupAttachment(Root);
	EchoMarker->SetStaticMesh(CubeMesh);
	EchoMarker->SetRelativeScale3D(FVector(0.7f));
	EchoMarker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EchoMarker->SetCastShadow(false);
	EchoMarker->SetVisibility(false);
}

void AIHBuildingActor::BeginPlay()
{
	Super::BeginPlay();
	if (BaseMaterial)
	{
		UMaterialInstanceDynamic* Mid = EchoMarker->CreateAndSetMaterialInstanceDynamicFromMaterial(0, BaseMaterial);
		Mid->SetVectorParameterValue(ColorParam, IHColors::EchoAmber * 1.6f);
	}
	if (bUsePlaceholder) BuildPlaceholder();
	CollectMaterials();
	bBuilt = true;
	if (bHasView) ApplyView(View);
}

FVector2D AIHBuildingActor::GetFootprint_Implementation() const
{
	switch (Kind)
	{
	case EIHBuildingKind::House: return FVector2D(900.f, 900.f);
	case EIHBuildingKind::School: return FVector2D(1800.f, 1300.f);
	case EIHBuildingKind::TownHall: return FVector2D(1700.f, 1400.f);
	case EIHBuildingKind::Cemetery: return FVector2D(1900.f, 1500.f);
	case EIHBuildingKind::Workplace: return FVector2D(1300.f, 1100.f);
	}
	return FVector2D(900.f, 900.f);
}

FVector AIHBuildingActor::GetDoorLocation() const
{
	const FVector2D Size = GetFootprint();
	return GetActorTransform().TransformPosition(FVector(0.f, -Size.Y * 0.5f - 60.f, 0.f));
}

UStaticMeshComponent* AIHBuildingActor::AddPart(FName Name, UStaticMesh* Mesh, const FVector& Location, const FVector& Scale, const FRotator& Rotation, const FLinearColor& Color)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this, Name);
	Part->SetupAttachment(Root);
	Part->SetStaticMesh(Mesh);
	Part->SetRelativeLocationAndRotation(Location, Rotation);
	Part->SetRelativeScale3D(Scale);
	Part->SetCollisionProfileName(TEXT("BlockAll"));
	Part->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore); // people walk through lots; doors are the targets
	Part->RegisterComponent();
	if (BaseMaterial) Part->CreateAndSetMaterialInstanceDynamicFromMaterial(0, BaseMaterial);
	Parts.Add(Part);
	PartColors.Add(Color);
	SetPartColor(Part, Color);
	return Part;
}

void AIHBuildingActor::SetPartColor(UStaticMeshComponent* Part, const FLinearColor& Color)
{
	if (UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0)))
	{
		Mid->SetVectorParameterValue(ColorParam, Color);
	}
}

void AIHBuildingActor::BuildPlaceholder()
{
	const float Seed = View.AppearanceSeed;
	const FVector2D Size = GetFootprint();
	const FRotator None = FRotator::ZeroRotator;
	auto S = [](float X, float Y, float Z) { return FVector(X / 100.f, Y / 100.f, Z / 100.f); };

	// The lot itself: lawn for homes, paving for civic buildings.
	Lot = AddPart(TEXT("Lot"), CubeMesh, FVector(0, 0, 2.f), S(Size.X - 40.f, Size.Y - 40.f, 4.f), None,
		Kind == EIHBuildingKind::House || Kind == EIHBuildingKind::Cemetery ? Lawn : Paving);

	switch (Kind)
	{
	case EIHBuildingKind::House:
	{
		const FLinearColor Wall = Hex(Pick(HouseWalls, Seed));
		const FLinearColor RoofC = Hex(Pick(Roofs, FMath::Frac(Seed * 7.f)));
		const bool bWide = FMath::Frac(Seed * 13.f) > 0.5f;
		const float W = bWide ? 720.f : 560.f, D = 560.f, H = bWide ? 380.f : 470.f;
		Body = AddPart(TEXT("Body"), CubeMesh, FVector(0, 60, H * 0.5f), S(W, D, H), None, Wall);
		// Gable: a cube turned 45 degrees about the ridge, half sunk into the walls.
		const float Side = (D + 60.f) / UE_SQRT_2;
		Roof = AddPart(TEXT("Roof"), CubeMesh, FVector(0, 60, H), S(W + 60.f, Side, Side), FRotator(0, 0, 45.f), RoofC);
		RoofParts.Add(Roof);
		RoofParts.Add(AddPart(TEXT("Chimney"), CubeMesh, FVector(W * 0.3f, 140, H + 170.f), S(60, 60, 200), None, Hex(0x8C5A46)));
		AddPart(TEXT("Door"), CubeMesh, FVector(-W * 0.18f, 60 - D * 0.5f - 4.f, 105.f), S(100, 10, 210), None, DoorWood);
		AddPart(TEXT("WindowL"), CubeMesh, FVector(W * 0.18f, 60 - D * 0.5f - 4.f, H * 0.55f), S(120, 8, 110), None, Glass);
		if (!bWide) AddPart(TEXT("WindowUp"), CubeMesh, FVector(-W * 0.18f, 60 - D * 0.5f - 4.f, H * 0.82f), S(90, 8, 80), None, Glass);
		AddPart(TEXT("Step"), CubeMesh, FVector(-W * 0.18f, 60 - D * 0.5f - 50.f, 8.f), S(160, 90, 16), None, Paving);
		// A hedge or a small tree, by seed.
		if (FMath::Frac(Seed * 29.f) > 0.4f)
		{
			AddPart(TEXT("Trunk"), CylinderMesh, FVector(Size.X * 0.36f, -Size.Y * 0.3f, 90.f), S(30, 30, 180), None, Hex(0x6A4B35));
			AddPart(TEXT("Canopy"), SphereMesh, FVector(Size.X * 0.36f, -Size.Y * 0.3f, 250.f), S(220, 220, 200), None, Hex(0x5F8F55));
		}
		else
		{
			AddPart(TEXT("Hedge"), CubeMesh, FVector(0, -Size.Y * 0.5f + 40.f, 45.f), S(Size.X - 260.f, 60, 90), None, Hex(0x5C8550));
		}
		break;
	}
	case EIHBuildingKind::School:
	{
		Body = AddPart(TEXT("Body"), CubeMesh, FVector(0, 100, 330), S(1500, 850, 660), None, Hex(0xB5533C));
		Roof = AddPart(TEXT("Roof"), CubeMesh, FVector(0, 100, 675), S(1560, 910, 30), None, Hex(0x3E3A38));
		RoofParts.Add(Roof);
		RoofParts.Add(AddPart(TEXT("Bell"), CubeMesh, FVector(0, 100, 780), S(220, 220, 180), None, Hex(0xE9E1D0)));
		for (int32 i = 0; i < 5; ++i)
		{
			AddPart(*FString::Printf(TEXT("Win%d"), i), CubeMesh, FVector(-560.f + i * 280.f, 100 - 430.f, 420.f), S(150, 8, 160), None, Glass);
		}
		AddPart(TEXT("Door"), CubeMesh, FVector(0, 100 - 430.f, 130.f), S(200, 10, 260), None, Hex(0x2F4F6F));
		AddPart(TEXT("Pole"), CylinderMesh, FVector(-820.f, -500.f, 450.f), S(12, 12, 900), None, Hex(0xDDDDDD));
		AddPart(TEXT("Flag"), CubeMesh, FVector(-760.f, -500.f, 840.f), S(110, 4, 70), None, Hex(0xD94A3A));
		break;
	}
	case EIHBuildingKind::TownHall:
	{
		const FLinearColor Stone = Hex(0xE6DCC8);
		Body = AddPart(TEXT("Body"), CubeMesh, FVector(0, 120, 400), S(1400, 950, 800), None, Stone);
		Roof = AddPart(TEXT("Roof"), CubeMesh, FVector(0, 120, 815), S(1460, 1010, 30), None, Hex(0x5B6770));
		RoofParts.Add(Roof);
		RoofParts.Add(AddPart(TEXT("Tower"), CubeMesh, FVector(0, 120, 1100), S(360, 360, 560), None, Stone));
		RoofParts.Add(AddPart(TEXT("Clock"), CylinderMesh, FVector(0, 120 - 185.f, 1180), S(220, 220, 10), FRotator(0, 0, 90.f), Hex(0xFFF8E7)));
		const float TowerSide = 380.f / UE_SQRT_2;
		RoofParts.Add(AddPart(TEXT("Spire"), CubeMesh, FVector(0, 120, 1390), S(TowerSide, TowerSide, TowerSide), FRotator(45.f, 0, 45.f), Hex(0x3F6E64)));
		for (int32 i = 0; i < 4; ++i)
		{
			AddPart(*FString::Printf(TEXT("Col%d"), i), CylinderMesh, FVector(-450.f + i * 300.f, 120 - 560.f, 330.f), S(70, 70, 660), None, Hex(0xF4EEE1));
		}
		AddPart(TEXT("Portico"), CubeMesh, FVector(0, 120 - 560.f, 690.f), S(1150, 220, 60), None, Stone);
		AddPart(TEXT("Door"), CubeMesh, FVector(0, 120 - 478.f, 150.f), S(220, 10, 300), None, DoorWood);
		AddPart(TEXT("Steps"), CubeMesh, FVector(0, 120 - 640.f, 15.f), S(1200, 200, 30), None, Paving);
		break;
	}
	case EIHBuildingKind::Cemetery:
	{
		const FLinearColor Iron = Hex(0x2E2E30);
		const float FX = Size.X - 120.f, FY = Size.Y - 120.f;
		AddPart(TEXT("FenceN"), CubeMesh, FVector(0, FY * 0.5f, 50), S(FX, 8, 100), None, Iron);
		AddPart(TEXT("FenceE"), CubeMesh, FVector(FX * 0.5f, 0, 50), S(8, FY, 100), None, Iron);
		AddPart(TEXT("FenceW"), CubeMesh, FVector(-FX * 0.5f, 0, 50), S(8, FY, 100), None, Iron);
		AddPart(TEXT("FenceSL"), CubeMesh, FVector(-FX * 0.3f, -FY * 0.5f, 50), S(FX * 0.4f, 8, 100), None, Iron);
		AddPart(TEXT("FenceSR"), CubeMesh, FVector(FX * 0.3f, -FY * 0.5f, 50), S(FX * 0.4f, 8, 100), None, Iron);
		AddPart(TEXT("Path"), CubeMesh, FVector(0, -FY * 0.15f, 6), S(180, FY * 0.7f, 6), None, Paving);
		AddPart(TEXT("Yew"), SphereMesh, FVector(FX * 0.36f, FY * 0.3f, 260), S(260, 260, 420), None, Hex(0x3F5F45));
		AddPart(TEXT("YewTrunk"), CylinderMesh, FVector(FX * 0.36f, FY * 0.3f, 60), S(40, 40, 120), None, Hex(0x5A4030));
		Stones = NewObject<UInstancedStaticMeshComponent>(this, TEXT("Headstones"));
		Stones->SetupAttachment(Root);
		Stones->SetStaticMesh(CubeMesh);
		Stones->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Stones->SetCollisionResponseToAllChannels(ECR_Ignore);
		Stones->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		Stones->RegisterComponent();
		if (BaseMaterial)
		{
			UMaterialInstanceDynamic* Mid = Stones->CreateAndSetMaterialInstanceDynamicFromMaterial(0, BaseMaterial);
			Mid->SetVectorParameterValue(ColorParam, Hex(0x9A9A94));
		}
		break;
	}
	case EIHBuildingKind::Workplace:
	{
		const FLinearColor Wall = Hex(Pick(HouseWalls, FMath::Frac(Seed * 3.f)));
		const FLinearColor Awning = Hex(Pick(Awnings, Seed));
		Body = AddPart(TEXT("Body"), CubeMesh, FVector(0, 120, 280), S(1150, 780, 560), None, Wall);
		Roof = AddPart(TEXT("Roof"), CubeMesh, FVector(0, 120, 590), S(1190, 820, 60), None, Hex(0x4A4F5A));
		RoofParts.Add(Roof);
		RoofParts.Add(AddPart(TEXT("Sign"), CubeMesh, FVector(0, 120 - 395.f, 500.f), S(800, 12, 110), None, Hex(0xF4EEE1)));
		AddPart(TEXT("Awning"), CubeMesh, FVector(0, 120 - 470.f, 330.f), S(1000, 160, 14), FRotator(0, 0, -18.f), Awning);
		AddPart(TEXT("Shopfront"), CubeMesh, FVector(250.f, 120 - 394.f, 160.f), S(500, 8, 220), None, Glass);
		AddPart(TEXT("Door"), CubeMesh, FVector(-300.f, 120 - 394.f, 115.f), S(140, 10, 230), None, DoorWood);
		break;
	}
	}
}

void AIHBuildingActor::CollectMaterials()
{
	Mids.Reset();
	TArray<UPrimitiveComponent*> Prims;
	GetComponents<UPrimitiveComponent>(Prims);
	for (UPrimitiveComponent* Prim : Prims)
	{
		if (Prim == EchoMarker) continue;
		for (int32 i = 0; i < Prim->GetNumMaterials(); ++i)
		{
			UMaterialInterface* M = Prim->GetMaterial(i);
			if (!M) continue;
			UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(M);
			if (!Mid) Mid = Prim->CreateAndSetMaterialInstanceDynamicFromMaterial(i, M);
			if (Mid) Mids.Add(Mid);
		}
	}
}

void AIHBuildingActor::ApplyView(const FIHBuildingView& NewView)
{
	const bool bStageChanged = !bStageApplied || NewView.Stage != View.Stage || NewView.Generation != View.Generation;
	View = NewView;
	bHasView = true;
	if (!bBuilt) return;
	bStageApplied = true;
	if (bUsePlaceholder) UpdatePlaceholder();
	ApplyWear(View.Wear);
	EchoMarker->SetVisibility(View.bPastLifeHome);
	OnBuildingViewChanged(View, bStageChanged);
}

void AIHBuildingActor::ApplyWear(float Wear)
{
	CurrentWear = FMath::Clamp(Wear, 0.f, 1.f);
	for (UMaterialInstanceDynamic* Mid : Mids)
	{
		if (Mid) Mid->SetScalarParameterValue(WearParam, CurrentWear);
	}
	if (bUsePlaceholder)
	{
		// The placeholder can't read Wear, so it shows it in colour: faded and grimy.
		const float Grimy = FMath::SmoothStep(0.15f, 1.f, CurrentWear) * 0.7f;
		const float Bright = bHighlighted ? 1.2f : 1.f;
		for (int32 i = 0; i < Parts.Num(); ++i)
		{
			if (!Parts[i]) continue;
			FLinearColor C = FMath::Lerp(PartColors[i], Grime, Grimy) * Bright;
			C.A = 1.f;
			SetPartColor(Parts[i], C);
		}
		if (Roof && Kind == EIHBuildingKind::House)
		{
			// Sag the ridge as the house decays.
			Roof->SetRelativeRotation(FRotator(CurrentWear > 0.55f ? (CurrentWear - 0.55f) * 14.f : 0.f, 0.f, 45.f));
		}
	}
	OnWearChanged(CurrentWear);
}

void AIHBuildingActor::UpdatePlaceholder()
{
	const bool bLot = View.Stage == EIHBuildingStage::EmptyLot;
	const bool bRuin = View.Stage == EIHBuildingStage::Ruin;
	for (UStaticMeshComponent* Part : Parts)
	{
		if (!Part || Part == Lot) continue;
		Part->SetVisibility(!bLot);
		Part->SetCollisionEnabled(bLot ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	}
	for (UStaticMeshComponent* Part : RoofParts)
	{
		if (Part && !bLot) Part->SetVisibility(!bRuin);
	}
	if (Body)
	{
		if (BodyHeight <= 0.f) BodyHeight = Body->GetRelativeScale3D().Z * 100.f;
		const float Height = bRuin ? BodyHeight * 0.55f : BodyHeight;
		FVector Scale = Body->GetRelativeScale3D();
		Scale.Z = Height / 100.f;
		Body->SetRelativeScale3D(Scale);
		FVector Loc = Body->GetRelativeLocation();
		Loc.Z = Height * 0.5f;
		Body->SetRelativeLocation(Loc);
	}
	if (Lot)
	{
		const int32 Index = Parts.IndexOfByKey(Lot);
		if (Index != INDEX_NONE)
		{
			const bool bGreen = Kind == EIHBuildingKind::House || Kind == EIHBuildingKind::Cemetery;
			PartColors[Index] = bLot ? Dirt : (bGreen ? Lawn : Paving);
		}
	}
	// Closed workplaces and schools: boarded door.
	for (int32 i = 0; i < Parts.Num(); ++i)
	{
		if (Parts[i] && Parts[i]->GetFName() == TEXT("Door") && Kind != EIHBuildingKind::House)
		{
			PartColors[i] = View.bOpen ? DoorWood : Hex(0x3A2E26);
		}
	}
	if (Stones)
	{
		Stones->ClearInstances();
		const int32 Count = FMath::Min(View.Headstones, 48);
		const FVector2D Size = GetFootprint();
		for (int32 i = 0; i < Count; ++i)
		{
			const int32 Row = i / 8, Col = i % 8;
			const float X = -Size.X * 0.38f + Col * (Size.X * 0.62f / 7.f) + (Col >= 4 ? 120.f : 0.f);
			const float Y = Size.Y * 0.32f - Row * 170.f;
			const float Tilt = FMath::Frac(float(i) * 0.618f) * 8.f - 4.f;
			Stones->AddInstance(FTransform(FRotator(Tilt * CurrentWear * 2.f, 0, 0), FVector(X, Y, 45.f), FVector(0.55f, 0.14f, 0.9f)));
		}
	}
}

void AIHBuildingActor::SetHighlighted(bool bOn)
{
	if (bHighlighted == bOn) return;
	bHighlighted = bOn;
	ApplyWear(CurrentWear);
}

void AIHBuildingActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (EchoMarker->IsVisible())
	{
		const float T = GetWorld()->GetTimeSeconds();
		EchoMarker->SetRelativeLocation(FVector(0, 0, 1050.f + FMath::Sin(T * 1.6f) * 40.f + (Kind == EIHBuildingKind::TownHall ? 700.f : 0.f)));
		EchoMarker->SetRelativeRotation(FRotator(45.f, T * 40.f, 45.f));
	}
}

bool AIHBuildingActor::SetWindowGlow(FVector LocalPos, float Glow, FLinearColor Color, float MaxDistCm)
{
	// Measures to the window's BOUNDS CENTRE (kit pivots sit at the module's bottom-left-back
	// corner, ~220 cm from the glass), in instanced and plain static mesh components alike.
	const FVector WorldPos = GetActorTransform().TransformPosition(LocalPos);
	UStaticMeshComponent* Best = nullptr;
	int32 BestIndex = INDEX_NONE; // INDEX_NONE = a plain (non-instanced) component
	float BestDistSq = FMath::Square(MaxDistCm);
	TInlineComponentArray<UStaticMeshComponent*> Comps(this);
	for (UStaticMeshComponent* C : Comps)
	{
		const UStaticMesh* Mesh = C ? C->GetStaticMesh() : nullptr;
		if (!Mesh || !Mesh->GetName().Contains(TEXT("Window"))) continue;
		const FVector LocalCentre = Mesh->GetBounds().Origin;
		if (UInstancedStaticMeshComponent* ISM = Cast<UInstancedStaticMeshComponent>(C))
		{
			const int32 N = ISM->GetInstanceCount();
			for (int32 i = 0; i < N; ++i)
			{
				FTransform T;
				if (!ISM->GetInstanceTransform(i, T, /*bWorldSpace=*/true)) continue;
				const float D = FVector::DistSquared(T.TransformPosition(LocalCentre), WorldPos);
				if (D <= BestDistSq) { BestDistSq = D; Best = ISM; BestIndex = i; }
			}
		}
		else
		{
			const float D = FVector::DistSquared(C->GetComponentTransform().TransformPosition(LocalCentre), WorldPos);
			if (D <= BestDistSq) { BestDistSq = D; Best = C; BestIndex = INDEX_NONE; }
		}
	}
	if (!Best) return false;
	const float Data[5] = { 1.f, Glow, Color.R, Color.G, Color.B };
	if (UInstancedStaticMeshComponent* ISM = Cast<UInstancedStaticMeshComponent>(Best))
	{
		if (ISM->NumCustomDataFloats < 8) ISM->SetNumCustomDataFloats(8);
		for (int32 k = 0; k < 5; ++k) ISM->SetCustomDataValue(BestIndex, 3 + k, Data[k], /*bMarkRenderStateDirty=*/k == 4);
	}
	else
	{
		// Same slots as custom primitive data (the material's CustomPrimitiveData 3..7).
		for (int32 k = 0; k < 5; ++k) Best->SetCustomPrimitiveDataFloat(3 + k, Data[k]);
	}
	return true;
}
