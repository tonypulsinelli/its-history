#include "IHTownDirector.h"
#include "IHLightingAtmosphere.h"

#include "ItsHistory.h"
#include "IHBuildingActor.h"
#include "IHCharacter.h"
#include "IHDataAssets.h"
#include "IHSettings.h"
#include "IHSimSubsystem.h"
#include "IHAtmosphere.h"
#include "IHTownLayout.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Misc/PackageName.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"


const AIHTownDirector* AIHTownDirector::HooksOwner = nullptr;

namespace
{
	// Street geometry (cm). Rows of lots face a road on both sides; rows are
	// joined by cross streets at both ends.
	constexpr float RoadHalf = 420.f;
	constexpr float Sidewalk = 260.f;
	constexpr float LaneOffset = RoadHalf + Sidewalk * 0.5f; // walking lane from the road's centre line
	constexpr float RowSpacing = 4800.f;
	constexpr float RowLength = 17000.f;
	constexpr float LotGap = 140.f;
	constexpr float RowStartX = -RowLength * 0.5f;
	constexpr float CrossWestX = RowStartX - 700.f;
	constexpr float CrossEastX = RowStartX + RowLength + 700.f;
	constexpr int32 MaxRows = 8;

	const FName ColorParam(TEXT("Color"));

	FLinearColor Hex(uint32 Rgb)
	{
		return FLinearColor::FromSRGBColor(FColor((Rgb >> 16) & 0xff, (Rgb >> 8) & 0xff, Rgb & 0xff));
	}

	uint32 Hash2(uint32 A, uint32 B)
	{
		uint32 H = A * 2654435761u ^ (B + 0x9E3779B9u + (A << 6) + (A >> 2));
		H ^= H >> 16; H *= 0x7feb352du; H ^= H >> 15; H *= 0x846ca68bu; H ^= H >> 16;
		return H;
	}
	float Rand01(uint32 A, uint32 B) { return float(Hash2(A, B) & 0xFFFF) / 65535.f; }

	int32 RowOf(float Y) { return FMath::Clamp(FMath::RoundToInt(Y / RowSpacing), 0, MaxRows - 1); }
	float RoadY(int32 Row) { return Row * RowSpacing; }
	// The walking lane on the side of the road where Y lies.
	float LaneY(float Y)
	{
		const float R = RoadY(RowOf(Y));
		return Y >= R ? R + LaneOffset : R - LaneOffset;
	}
}

AIHTownDirector::AIHTownDirector()
{
	PrimaryActorTick.bCanEverTick = true;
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
}

AIHTownDirector* AIHTownDirector::Get(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return nullptr;
	for (TActorIterator<AIHTownDirector> It(World); It; ++It) return *It;
	return nullptr;
}

void AIHTownDirector::BeginPlay()
{
	Super::BeginPlay();
	Sim = UIHSimSubsystem::Get(this);
	const UIHSettings* S = UIHSettings::Get();
	BuildingKit = S->BuildingKit.IsNull() ? nullptr : S->BuildingKit.LoadSynchronous();
	CharacterKit = S->CharacterKit.IsNull() ? nullptr : S->CharacterKit.LoadSynchronous();
	Rows.SetNum(1);
	const bool bTerrain = StreamTerrain();
	BuildGround();
	if (bTerrain)
	{
		// The Landscape is the floor now (Z 0 = Wren Street); the flat placeholder meadow would z-fight with it.
		if (UActorComponent* Meadow = FindComponentByTag<UStaticMeshComponent>(TEXT("Meadow")))
		{
			Meadow->DestroyComponent();
		}
	}
	if (Sim)
	{
		Sim->OnStepped.AddDynamic(this, &AIHTownDirector::HandleStepped);
		Sim->OnPhaseChanged.AddDynamic(this, &AIHTownDirector::HandlePhaseChanged);
		Sim->OnTimeSkipResolved.AddDynamic(this, &AIHTownDirector::HandleTimeSkip);
		Sim->OnVerbDone.AddDynamic(this, &AIHTownDirector::HandleVerbDone);
		Sim->OnFocusChanged.AddDynamic(this, &AIHTownDirector::HandleFocusChanged);
		if (Sim->HasRun()) HandleStepped();
	}
	// Let planners (NPC life) ask where places are.
	TWeakObjectPtr<AIHTownDirector> Weak(this);
	HooksOwner = this;
	FIHWhereaboutsHooks::DoorOf = [Weak](int32 BuildingId, FVector& Out)
	{
		const AIHTownDirector* D = Weak.Get();
		if (!D || !D->Buildings.Contains(BuildingId)) return false;
		Out = D->DoorOf(BuildingId);
		return true;
	};
	FIHWhereaboutsHooks::LotOf = [Weak](int32 BuildingId, FTransform& Out)
	{
		const AIHTownDirector* D = Weak.Get();
		const FTransform* T = D ? D->Lots.Find(BuildingId) : nullptr;
		if (!T) return false;
		Out = *T;
		return true;
	};
}

void AIHTownDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	// Another director (level travel, a second PIE world) may have installed its own hooks since.
	if (HooksOwner == this)
	{
		FIHWhereaboutsHooks::DoorOf = nullptr;
		FIHWhereaboutsHooks::LotOf = nullptr;
		HooksOwner = nullptr;
	}
	if (Sim)
	{
		Sim->OnStepped.RemoveAll(this);
		Sim->OnPhaseChanged.RemoveAll(this);
		Sim->OnTimeSkipResolved.RemoveAll(this);
		Sim->OnVerbDone.RemoveAll(this);
		Sim->OnFocusChanged.RemoveAll(this);
	}
	Super::EndPlay(Reason);
}

// --- ground and streets ---------------------------------------------------

bool AIHTownDirector::StreamTerrain()
{
	static const TCHAR* TerrainLevel = TEXT("/Game/ItsHistory/Town/Levels/L_Town_Terrain");
	if (!FPackageName::DoesPackageExist(TerrainLevel)) return false;
	bool bOk = false;
	ULevelStreamingDynamic* Streamed = ULevelStreamingDynamic::LoadLevelInstance(GetWorld(), TerrainLevel, FVector::ZeroVector, FRotator::ZeroRotator, bOk);
	if (!bOk || !Streamed) return false;
	Streamed->SetShouldBeVisible(true);
	// Shots and the first frame need the ground under the town at once.
	GetWorld()->FlushLevelStreaming(EFlushLevelStreamingType::Full);
	UE_LOG(LogItsHistory, Display, TEXT("IH_TERRAIN streamed %s"), TerrainLevel);
	return true;
}

void AIHTownDirector::BuildGround()
{
	auto Add = [this](const TCHAR* Name, UStaticMesh* Mesh, const FVector& Loc, const FVector& Scale, const FLinearColor& Color, bool bCollide)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, Name);
		C->SetupAttachment(Root);
		C->SetStaticMesh(Mesh);
		C->SetRelativeLocation(Loc);
		C->SetRelativeScale3D(Scale);
		if (bCollide) C->SetCollisionProfileName(TEXT("BlockAll"));
		else C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->RegisterComponent();
		if (BaseMaterial)
		{
			UMaterialInstanceDynamic* Mid = C->CreateAndSetMaterialInstanceDynamicFromMaterial(0, BaseMaterial);
			Mid->SetVectorParameterValue(ColorParam, Color);
		}
		return C;
	};

	// WLD-09: World's kit street tree (maple in an iron grate, seasonal leaves via MPC_ITH_World.Season).
	// Without the kit imported, the old trunk + sphere stand in. The kit mesh keeps its own slot materials,
	// so it does not go through Add (which overrides slot 0).
	UStaticMesh* TreeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/ItsHistory/World/Kit/SM_StreetTree_Maple.SM_StreetTree_Maple"), nullptr, LOAD_Quiet | LOAD_NoWarn);
	auto AddTree = [&](const FString& N, const FVector& At, const FVector& Outward, int32 Seed)
	{
		if (!TreeMesh)
		{
			Add(*(TEXT("TreeT") + N), CylinderMesh, At + FVector(0, 0, 110.f), FVector(0.22f, 0.22f, 2.2f), Hex(0x6A4B35), false);
			Add(*(TEXT("TreeC") + N), SphereMesh, At + FVector(0, 0, 320.f), FVector(2.4f, 2.4f, 2.6f), Hex(0x6E9A4F), false);
			return;
		}
		const float TS = 0.85f;                                           // downtown size, as dressgen
		const FRotator TR(0.f, float(((Seed % 360) + 360) % 360), 0.f);   // stable yaw per tree
		const FVector TAt = At + Outward * 60.f;                          // grate clears the curb
		UStaticMeshComponent* T = NewObject<UStaticMeshComponent>(this, *(TEXT("Tree") + N));
		T->SetupAttachment(Root);
		T->SetStaticMesh(TreeMesh);
		T->SetRelativeScale3D(FVector(TS));
		T->SetRelativeRotation(TR);
		T->SetRelativeLocation(TAt - TR.RotateVector(FVector(350.f, 350.f, 0.f) * TS)); // kit pivot is the corner
		T->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		T->RegisterComponent();
	};
	UE_LOG(LogItsHistory, Display, TEXT("IH_TREES %s"), TreeMesh ? TEXT("kit SM_StreetTree_Maple") : TEXT("primitives (kit not imported)"));

	const float SpanY = RowSpacing * (MaxRows + 2);
	// Meadow under everything: the walkable floor.
	Add(TEXT("Ground"), CubeMesh, FVector(0, SpanY * 0.5f - RowSpacing, -50.f), FVector(800.f, SpanY / 100.f + 200.f, 1.f), Hex(0x7E9F62), true)->ComponentTags.Add(TEXT("Meadow"));

	const FLinearColor Asphalt = Hex(0x4B4A4F);
	const FLinearColor Kerb = Hex(0xD8D1C2);
	const FLinearColor Paint = Hex(0xF2E8C8);

	// The Town studio's street graph (Data/Town/roads.json) replaces the slice's rows.
	const UGameInstance* GI = GetGameInstance();
	const UIHTownLayout* Layout = GI ? GI->GetSubsystem<UIHTownLayout>() : nullptr;
	if (Layout && Layout->GetRoadEdges().Num() > 0)
	{
		BuildLayoutRoads(*Layout, Add, AddTree, Asphalt, Kerb, Paint);
		return;
	}

	for (int32 Row = 0; Row < MaxRows; ++Row)
	{
		const float Y = RoadY(Row);
		Add(*FString::Printf(TEXT("Road%d"), Row), CubeMesh, FVector(0, Y, 1.f), FVector((RowLength + 1600.f) / 100.f, RoadHalf * 2.f / 100.f, 0.02f), Asphalt, false);
		Add(*FString::Printf(TEXT("WalkN%d"), Row), CubeMesh, FVector(0, Y + RoadHalf + Sidewalk * 0.5f, 3.f), FVector((RowLength + 1600.f) / 100.f, Sidewalk / 100.f, 0.06f), Kerb, false);
		Add(*FString::Printf(TEXT("WalkS%d"), Row), CubeMesh, FVector(0, Y - RoadHalf - Sidewalk * 0.5f, 3.f), FVector((RowLength + 1600.f) / 100.f, Sidewalk / 100.f, 0.06f), Kerb, false);

		// Centre-line dashes.
		UInstancedStaticMeshComponent* Dashes = NewObject<UInstancedStaticMeshComponent>(this, *FString::Printf(TEXT("Dashes%d"), Row));
		Dashes->SetupAttachment(Root);
		Dashes->SetStaticMesh(CubeMesh);
		Dashes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Dashes->SetCastShadow(false);
		Dashes->RegisterComponent();
		if (BaseMaterial) Dashes->CreateAndSetMaterialInstanceDynamicFromMaterial(0, BaseMaterial)->SetVectorParameterValue(ColorParam, Paint);
		for (float X = RowStartX - 600.f; X < RowStartX + RowLength + 600.f; X += 600.f)
		{
			Dashes->AddInstance(FTransform(FRotator::ZeroRotator, FVector(X, Y, 4.f), FVector(2.6f, 0.14f, 0.02f)));
		}

		// Lamps and street trees on both pavements.
		for (int32 i = 0; i * 1700.f < RowLength + 400.f; ++i)
		{
			const float X = RowStartX + i * 1700.f;
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const float Sy = Y + (Side == 0 ? 1.f : -1.f) * (RoadHalf + 40.f);
				const bool bLamp = (i + Side) % 2 == 0;
				if (bLamp)
				{
					Add(*FString::Printf(TEXT("Pole%d_%d_%d"), Row, i, Side), CylinderMesh, FVector(X, Sy, 220.f), FVector(0.12f, 0.12f, 4.4f), Hex(0x2D3436), false);
					UStaticMeshComponent* Globe = Add(*FString::Printf(TEXT("Globe%d_%d_%d"), Row, i, Side), SphereMesh, FVector(X, Sy, 450.f), FVector(0.4f), Hex(0xFFF1C9), false);
					Globe->SetCastShadow(false);
					LampGlobes.Add(Globe);
					UPointLightComponent* L = NewObject<UPointLightComponent>(this, *FString::Printf(TEXT("Lamp%d_%d_%d"), Row, i, Side));
					L->SetupAttachment(Root);
					L->SetRelativeLocation(FVector(X, Sy, 430.f));
					L->SetMobility(EComponentMobility::Movable);
					L->SetIntensityUnits(ELightUnits::Candelas);
					L->SetIntensity(0.f);
					L->SetAttenuationRadius(1400.f);
					L->SetLightColor(FLinearColor(1.f, 0.78f, 0.5f));
					L->SetCastShadows(false);
					L->RegisterComponent();
					Lamps.Add(L);
					LampGlobeIndex.Add(LampGlobes.Num() - 1);
				}
				else
				{
					AddTree(FString::Printf(TEXT("%d_%d_%d"), Row, i, Side), FVector(X, Sy, 0.f), FVector(0, Side == 0 ? 1.f : -1.f, 0), Row * 7919 + i * 104729 + Side * 37);
				}
			}
		}
	}
	// Cross streets at both ends join the rows.
	for (float X : { CrossWestX, CrossEastX })
	{
		Add(*FString::Printf(TEXT("Cross%d"), int32(X)), CubeMesh, FVector(X, RowSpacing * (MaxRows - 1) * 0.5f, 1.5f),
			FVector(RoadHalf * 2.f / 100.f, (RowSpacing * (MaxRows - 1) + RoadHalf * 2.f) / 100.f, 0.02f), Asphalt, false);
	}
}

template <typename FAddFn, typename FTreeFn>
void AIHTownDirector::BuildLayoutRoads(const UIHTownLayout& Layout, FAddFn& Add, FTreeFn& AddTree, const FLinearColor& Asphalt, const FLinearColor& Kerb, const FLinearColor& Paint)
{
	UInstancedStaticMeshComponent* Dashes = NewObject<UInstancedStaticMeshComponent>(this, TEXT("LayoutDashes"));
	Dashes->SetupAttachment(Root);
	Dashes->SetStaticMesh(CubeMesh);
	Dashes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Dashes->SetCastShadow(false);
	Dashes->RegisterComponent();
	if (BaseMaterial) Dashes->CreateAndSetMaterialInstanceDynamicFromMaterial(0, BaseMaterial)->SetVectorParameterValue(ColorParam, Paint);

	int32 Segments = 0;
	for (const FIHRoadEdge& E : Layout.GetRoadEdges())
	{
		const float Width = E.Width > 0.f ? E.Width : RoadHalf * 2.f;
		const float Walk = E.Sidewalk > 0.f ? E.Sidewalk : Sidewalk;
		float Along = 0.f; // distance along the edge, so lamps keep their spacing across bends
		for (int32 i = 0; i + 1 < E.Shape.Num(); ++i)
		{
			const FVector A = E.Shape[i];
			const FVector B = E.Shape[i + 1];
			const FVector D = B - A;
			const float Len = D.Size2D();
			if (Len < 1.f) continue;
			const FRotator Rot(FMath::RadiansToDegrees(FMath::Atan2(D.Z, Len)), FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)), 0.f);
			const FVector Dir2(D.X / Len, D.Y / Len, 0.f);
			const FVector Side(-Dir2.Y, Dir2.X, 0.f);
			const FVector Mid = (A + B) * 0.5f;
			const FString Tag = FString::Printf(TEXT("%d_%d"), E.Id, i);
			auto Strip = [&](const TCHAR* Kind, const FVector& Loc, float W, float ZUp, float Thick, const FLinearColor& C)
			{
				UStaticMeshComponent* M = Add(*FString::Printf(TEXT("%s%s"), Kind, *Tag), CubeMesh, Loc + FVector(0, 0, ZUp), FVector((D.Size() + W * 0.25f) / 100.f, W / 100.f, Thick), C, false);
				M->SetRelativeRotation(Rot);
				return M;
			};
			if (E.bPedestrianOnly)
			{
				Strip(TEXT("Path"), Mid, Width, 2.f, 0.04f, Kerb);
			}
			else
			{
				Strip(TEXT("Road"), Mid, Width, 1.f, 0.02f, Asphalt);
				Strip(TEXT("WalkL"), Mid + Side * (Width + Walk) * 0.5f, Walk, 3.f, 0.06f, Kerb);
				Strip(TEXT("WalkR"), Mid - Side * (Width + Walk) * 0.5f, Walk, 3.f, 0.06f, Kerb);
				for (float t = 300.f; t < Len; t += 600.f)
				{
					const FVector P = A + D * (t / Len);
					Dashes->AddInstance(FTransform(Rot, P + FVector(0, 0, 4.f), FVector(2.6f, 0.14f, 0.02f)));
				}
			}
			// Lamps and street trees, alternating along both pavements.
			const float Edge = Width * 0.5f + 40.f;
			for (float t = FMath::Fmod(1700.f - FMath::Fmod(Along, 1700.f), 1700.f); t < Len; t += 1700.f)
			{
				const int32 k = FMath::RoundToInt((Along + t) / 1700.f);
				const FVector P = A + D * (t / Len);
				for (int32 S = 0; S < 2; ++S)
				{
					const FVector At = P + Side * (S == 0 ? Edge : -Edge);
					const FString N = FString::Printf(TEXT("%s_%d_%d"), *Tag, k, S);
					if ((k + S) % 2 == 0)
					{
						Add(*(TEXT("Pole") + N), CylinderMesh, At + FVector(0, 0, 220.f), FVector(0.12f, 0.12f, 4.4f), Hex(0x2D3436), false);
						UStaticMeshComponent* Globe = Add(*(TEXT("Globe") + N), SphereMesh, At + FVector(0, 0, 450.f), FVector(0.4f), Hex(0xFFF1C9), false);
						Globe->SetCastShadow(false);
						LampGlobes.Add(Globe);
						// Real lights only near Wren Street: hundreds of movable lights across the valley cost too much.
						if (FVector2D(At).Size() <= NeighbourhoodRadius * 1.5f)
						{
							UPointLightComponent* L = NewObject<UPointLightComponent>(this, *(TEXT("Lamp") + N));
							L->SetupAttachment(Root);
							L->SetRelativeLocation(At + FVector(0, 0, 430.f));
							L->SetMobility(EComponentMobility::Movable);
							L->SetIntensityUnits(ELightUnits::Candelas);
							L->SetIntensity(0.f);
							L->SetAttenuationRadius(1400.f);
							L->SetLightColor(FLinearColor(1.f, 0.78f, 0.5f));
							L->SetCastShadows(false);
							L->RegisterComponent();
							Lamps.Add(L);
							LampGlobeIndex.Add(LampGlobes.Num() - 1);
						}
					}
					else if (!E.bPedestrianOnly)
					{
						AddTree(N, At, Side * (S == 0 ? 1.f : -1.f), k * 7919 + S * 104729 + E.Id * 31);
					}
				}
			}
			Along += Len;
			++Segments;
		}
	}
	UE_LOG(LogItsHistory, Display, TEXT("IH_ROADS %d edges, %d segments, %d lamps lit"), Layout.GetRoadEdges().Num(), Segments, Lamps.Num());
}

bool AIHTownDirector::GetOverviewView(FVector& OutFocus, float& OutPitch, float& OutDistance) const
{
	// Town's levels.json gives each district a camera; frame Wren Street's district.
	const UGameInstance* GI = GetGameInstance();
	const UIHTownLayout* Layout = GI ? GI->GetSubsystem<UIHTownLayout>() : nullptr;
	if (Layout)
	{
		FName Home;
		for (const FIHTownLot& L : Layout->GetLots()) { if (L.bWrenStreet) { Home = L.District; break; } }
		for (const FIHTownDistrict& D : Layout->GetDistricts())
		{
			if (D.Id != Home || D.CameraHeight <= 0.f || D.CameraPitch >= -5.f) continue;
			OutFocus = D.CameraAnchor;
			OutPitch = D.CameraPitch;
			// Town's heights assume a wide lens; ours is 40 degrees, so pull back to show the same ground.
			OutDistance = OverviewLensScale * D.CameraHeight / FMath::Sin(FMath::DegreesToRadians(-D.CameraPitch));
			return true;
		}
	}
	OutFocus = TownCentre;
	OutPitch = -36.f;
	OutDistance = TownExtent * 1.15f;
	return false;
}

FTransform AIHTownDirector::LotTransform(int32 BuildingId, const FString& Address, EIHBuildingKind Kind, const FVector2D& Footprint)
{
	if (const FTransform* Found = Lots.Find(BuildingId)) return *Found;

	// The Town studio's plan (Data/Town/lots.json) places every address it knows;
	// anything it doesn't know falls back to the slice's rows below.
	if (const UGameInstance* GI = GetGameInstance())
	{
		if (const UIHTownLayout* Layout = GI->GetSubsystem<UIHTownLayout>())
		{
			FTransform Planned;
			FVector2D PlannedFootprint;
			if (!Address.IsEmpty() && Layout->FindLot(Address, Planned, PlannedFootprint))
			{
				Lots.Add(BuildingId, Planned);
				return Planned;
			}
		}
	}

	// Civic buildings take the north side of the first row (Wren Street);
	// homes fill both sides, row by row. Assigned in id order, once.
	const bool bCivic = Kind != EIHBuildingKind::House;
	int32 Row = 0;
	bool bNorth = true;
	for (;; )
	{
		if (!Rows.IsValidIndex(Row)) Rows.SetNum(Row + 1);
		FRowCursor& C = Rows[Row];
		if (bCivic)
		{
			if (C.North + Footprint.X <= RowLength || Row == MaxRows - 1) { bNorth = true; break; }
		}
		else
		{
			// The emptier side first, so the street fills evenly.
			bNorth = C.North < C.South;
			const float Used = bNorth ? C.North : C.South;
			if (Used + Footprint.X <= RowLength) break;
			const float Other = bNorth ? C.South : C.North;
			if (Other + Footprint.X <= RowLength) { bNorth = !bNorth; break; }
			if (Row == MaxRows - 1) break;
		}
		++Row;
	}
	FRowCursor& C = Rows[Row];
	float& Cursor = bNorth ? C.North : C.South;
	const float X = RowStartX + Cursor + Footprint.X * 0.5f;
	Cursor += Footprint.X + LotGap;
	const float Y = RoadY(Row) + (bNorth ? 1.f : -1.f) * (RoadHalf + Sidewalk + Footprint.Y * 0.5f + 20.f);
	// Doors face the road: local -Y toward the street.
	const FTransform T(FRotator(0.f, bNorth ? 0.f : 180.f, 0.f), FVector(X, Y, 0.f));
	Lots.Add(BuildingId, T);
	return T;
}

// --- buildings ------------------------------------------------------------

AIHBuildingActor* AIHTownDirector::SpawnBuilding(const FIHBuildingView& View)
{
	UClass* Class = AIHBuildingActor::StaticClass();
	if (BuildingKit)
	{
		const TSoftClassPtr<AIHBuildingActor> Soft = BuildingKit->PickClass(View);
		if (!Soft.IsNull())
		{
			if (UClass* Loaded = Soft.LoadSynchronous()) Class = Loaded;
		}
	}
	const AIHBuildingActor* Cdo = Class->GetDefaultObject<AIHBuildingActor>();
	// The CDO's footprint ignores Kind for subclasses that override it; base class uses Kind.
	FVector2D Footprint = Cdo->GetFootprint();
	{
		// Base-class footprint depends on Kind, which the CDO doesn't have.
		AIHBuildingActor* Probe = const_cast<AIHBuildingActor*>(Cdo);
		const EIHBuildingKind Saved = Probe->Kind;
		Probe->Kind = View.Kind;
		Footprint = Probe->GetFootprint();
		Probe->Kind = Saved;
	}
	const FTransform T = LotTransform(View.Id, View.Name, View.Kind, Footprint);
	AIHBuildingActor* B = GetWorld()->SpawnActorDeferred<AIHBuildingActor>(Class, T, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!B) return nullptr;
	B->Kind = View.Kind;
	B->ApplyView(View);
	B->FinishSpawning(T);
	Buildings.Add(View.Id, B);

	// Frame the town. With Town's whole-valley lot plan the buildings spread over ~100 km^2, which
	// reads as empty grass from above, so the overview frames the neighbourhood around Wren Street
	// (its centre line is the origin) and falls back to every lot when none are near it.
	FBox Near(ForceInit), All(ForceInit);
	for (const TPair<int32, FTransform>& Lot : Lots)
	{
		const FVector L = Lot.Value.GetLocation();
		All += L;
		if (FVector2D(L).Size() <= NeighbourhoodRadius) Near += L;
	}
	const FBox& Box = Near.IsValid ? Near : All;
	TownCentre = Box.GetCenter();
	TownExtent = FMath::Clamp(float(Box.GetExtent().Size2D()), 4000.f, NeighbourhoodRadius);
	return B;
}

void AIHTownDirector::SyncBuildings(bool bForce)
{
	if (!Sim || !Sim->HasRun() || Sim->GetPhase() == EIHPhase::TimeSkip) return;
	for (const FIHBuildingView& View : Sim->GetBuildings())
	{
		TObjectPtr<AIHBuildingActor>* Found = Buildings.Find(View.Id);
		AIHBuildingActor* B = Found ? Found->Get() : nullptr;
		if (!B)
		{
			SpawnBuilding(View);
			continue;
		}
		const FIHBuildingView& Old = B->GetView();
		const bool bChanged = bForce || Old.Stage != View.Stage || Old.Generation != View.Generation || Old.bOpen != View.bOpen ||
			Old.bPastLifeHome != View.bPastLifeHome || Old.bPlayerHome != View.bPlayerHome || Old.Headstones != View.Headstones ||
			FMath::Abs(Old.Wear - View.Wear) > 0.004f || Old.Residents != View.Residents || Old.Records != View.Records;
		if (!bChanged) continue;
		if (Old.Generation != View.Generation && BuildingKit && View.Kind == EIHBuildingKind::House)
		{
			// Rebuilt lot: the new house may be a different design.
			B->Destroy();
			Buildings.Remove(View.Id);
			SpawnBuilding(View);
			continue;
		}
		B->ApplyView(View);
	}
}

FVector AIHTownDirector::DoorOf(int32 BuildingId) const
{
	if (const TObjectPtr<AIHBuildingActor>* B = Buildings.Find(BuildingId))
	{
		if (*B) return (*B)->GetDoorLocation();
	}
	if (const TObjectPtr<AIHBuildingActor>* Hall = Sim ? Buildings.Find(Sim->GetTownHall()) : nullptr)
	{
		if (*Hall) return (*Hall)->GetDoorLocation();
	}
	return TownCentre;
}

FVector AIHTownDirector::StreetPointNear(const FVector& Location, float Jitter, uint32 Seed) const
{
	FVector Pavement;
	if (FIHWhereaboutsHooks::PavementNear && FIHWhereaboutsHooks::PavementNear(Location, (Rand01(Seed, 11) - 0.5f) * 2.f * Jitter, Pavement)) return Pavement;
	return FVector(Location.X + (Rand01(Seed, 11) - 0.5f) * 2.f * Jitter, LaneY(Location.Y) + (Rand01(Seed, 12) - 0.5f) * Sidewalk * 0.6f, Location.Z);
}

// Pavement route between two points: along the lane, across a cross street
// when the rows differ, across the road when the sides differ.
static TArray<FVector> Route(const FVector& From, const FVector& To)
{
	TArray<FVector> P;
	if (FIHWhereaboutsHooks::RouteProvider && FIHWhereaboutsHooks::RouteProvider(From, To, P) && P.Num() > 0) return P;
	P.Reset();
	const float FromLane = LaneY(From.Y), ToLane = LaneY(To.Y);
	const int32 FromRow = RowOf(From.Y), ToRow = RowOf(To.Y);
	const float Z = To.Z;
	P.Add(FVector(From.X, FromLane, Z));
	if (FromRow != ToRow)
	{
		const float Mid = (From.X + To.X) * 0.5f;
		const float CrossX = FMath::Abs(Mid - CrossWestX) < FMath::Abs(Mid - CrossEastX) ? CrossWestX : CrossEastX;
		P.Add(FVector(CrossX, FromLane, Z));
		P.Add(FVector(CrossX, ToLane, Z));
	}
	else if (!FMath::IsNearlyEqual(FromLane, ToLane, 1.f))
	{
		// Cross the road where you are.
		P.Add(FVector(From.X, ToLane, Z));
	}
	P.Add(FVector(To.X, ToLane, Z));
	P.Add(To);
	return P;
}

// The point Alpha (0..1) of the way along a route, by length.
static FVector PointAlong(const TArray<FVector>& P, float Alpha)
{
	if (P.Num() == 0) return FVector::ZeroVector;
	float Total = 0.f;
	for (int32 i = 1; i < P.Num(); ++i) Total += FVector::Dist(P[i - 1], P[i]);
	float Left = FMath::Clamp(Alpha, 0.f, 1.f) * Total;
	for (int32 i = 1; i < P.Num(); ++i)
	{
		const float Len = FVector::Dist(P[i - 1], P[i]);
		if (Left <= Len && Len > 0.f) return FMath::Lerp(P[i - 1], P[i], Left / Len);
		Left -= Len;
	}
	return P.Last();
}

// --- people ---------------------------------------------------------------

AIHCharacter* AIHTownDirector::FindCharacter(int32 PersonId) const
{
	if (PlayerCharacter && PlayerCharacter->GetSimId() == PersonId) return PlayerCharacter;
	const TObjectPtr<AIHCharacter>* C = People.Find(PersonId);
	return C ? C->Get() : nullptr;
}

AIHBuildingActor* AIHTownDirector::FindBuilding(int32 BuildingId) const
{
	const TObjectPtr<AIHBuildingActor>* B = Buildings.Find(BuildingId);
	return B ? B->Get() : nullptr;
}

AIHCharacter* AIHTownDirector::SpawnPerson(const FIHPersonView& View, const FVector& At)
{
	UClass* Class = AIHCharacter::StaticClass();
	if (CharacterKit)
	{
		if (const TSoftClassPtr<AIHCharacter>* Soft = CharacterKit->Classes.Find(View.Stage))
		{
			if (UClass* Loaded = Soft->LoadSynchronous()) Class = Loaded;
		}
	}
	// Spawned at full capsule height; ApplyPersonView then scales it and lowers it to the ground.
	const FTransform T(FRotator::ZeroRotator, At + FVector(0, 0, 85.f + 4.f));
	AIHCharacter* C = GetWorld()->SpawnActorDeferred<AIHCharacter>(Class, T, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!C) return nullptr;
	C->ApplyPersonView(View);
	C->FinishSpawning(T);
	return C;
}

void AIHTownDirector::DespawnPerson(int32 PersonId)
{
	if (TObjectPtr<AIHCharacter>* C = People.Find(PersonId))
	{
		if (*C) (*C)->Destroy();
		People.Remove(PersonId);
	}	IndoorDoor.Remove(PersonId);
	GoingIn.Remove(PersonId);
}

void AIHTownDirector::ClearPeople()
{
	for (TPair<int32, TObjectPtr<AIHCharacter>>& P : People)
	{
		if (P.Value) P.Value->Destroy();
	}
	People.Reset();
	Agendas.Reset();
	IndoorDoor.Reset();
	GoingIn.Reset();
	EngagedUntil.Reset();
	if (PlayerCharacter)
	{
		PlayerCharacter->Destroy();
		PlayerCharacter = nullptr;
	}
	bHasPendingVerb = false;
}

float AIHTownDirector::CurrentHour() const
{
	if (HourOverride >= 0.f) return HourOverride;
	return Sim ? Sim->GetDate().Hour : 12.f;
}

void AIHTownDirector::SetHourOverride(float Hour)
{
	HourOverride = Hour;
	for (TActorIterator<AIHAtmosphere> It(GetWorld()); It; ++It) It->SetHourOverride(Hour);
}

void AIHTownDirector::SyncPlayer()
{
	if (!Sim || Sim->GetPhase() == EIHPhase::TimeSkip) return;
	const int32 Me = Sim->GetPlayerPerson();
	FIHPersonView View;
	if (Me < 0 || !Sim->GetPerson(Me, View) || !View.bAlive)
	{
		return; // keep the last body on screen through the death beat
	}
	if (PlayerCharacter && PlayerCharacter->GetSimId() != Me)
	{
		PlayerCharacter->Destroy();
		PlayerCharacter = nullptr;
	}
	if (PlayerCharacter && PlayerCharacter->GetPersonView().Stage != View.Stage && CharacterKit && CharacterKit->Classes.Contains(View.Stage))
	{
		// A new life stage may use a different character class.
		const FVector At = PlayerCharacter->GetActorLocation() - FVector(0, 0, PlayerCharacter->GetSimpleCollisionHalfHeight());
		PlayerCharacter->Destroy();
		PlayerCharacter = SpawnPerson(View, At);
		return;
	}
	if (!PlayerCharacter)
	{
		DespawnPerson(Me);
		const FVector Door = DoorOf(View.Home);
		PlayerCharacter = SpawnPerson(View, Door);
		return;
	}
	PlayerCharacter->ApplyPersonView(View);
}

void AIHTownDirector::MovePlayerTo(const FVector& Location)
{
	bHasPendingVerb = false;
	if (!PlayerCharacter || !Sim || Sim->GetPhase() != EIHPhase::Living) return;
	if (PlayerCharacter->GetPersonView().Stage == EIHLifeStage::Infant) return;
	PlayerCharacter->MoveAlong(Route(PlayerCharacter->GetActorLocation(), FVector(Location.X, Location.Y, 0.f)));
}

void AIHTownDirector::RequestVerb(const FIHVerbOption& Verb)
{
	if (!PlayerCharacter || !Sim) return;
	PendingVerb = Verb;
	bHasPendingVerb = true;
	FVector Spot = PlayerCharacter->GetActorLocation();
	if (Verb.Target >= 0)
	{
		if (AIHCharacter* Other = FindCharacter(Verb.Target))
		{
			Other->StopMoving();
			Other->FaceTowards(PlayerCharacter->GetActorLocation());
			EngagedUntil.Add(Verb.Target, GetWorld()->GetTimeSeconds() + 8.f);
			Spot = Other->GetActorLocation();
		}
	}
	else if (Verb.Building >= 0)
	{
		Spot = DoorOf(Verb.Building);
	}
	Spot.Z = 0.f;
	PendingVerbSpot = Spot;
	const FVector Here = PlayerCharacter->GetActorLocation();
	if (FVector::Dist2D(Here, Spot) > 160.f && PlayerCharacter->GetPersonView().Stage != EIHLifeStage::Infant)
	{
		PlayerCharacter->MoveAlong(Route(Here, Spot), 110.f);
	}
}

void AIHTownDirector::UpdatePendingVerb()
{
	if (!bHasPendingVerb || !PlayerCharacter || !Sim) return;
	if (Sim->GetPhase() != EIHPhase::Living)
	{
		bHasPendingVerb = false;
		return;
	}
	// Follow a target who is still walking.
	if (PendingVerb.Target >= 0)
	{
		if (AIHCharacter* Other = FindCharacter(PendingVerb.Target))
		{
			PendingVerbSpot = Other->GetActorLocation();
		}
	}
	const float Dist = FVector::Dist2D(PlayerCharacter->GetActorLocation(), PendingVerbSpot);
	const bool bClose = Dist <= 170.f || PlayerCharacter->GetPersonView().Stage == EIHLifeStage::Infant;
	if (!bClose)
	{
		if (!PlayerCharacter->IsMoving()) PlayerCharacter->MoveTo(PendingVerbSpot, 110.f);
		return;
	}
	bHasPendingVerb = false;
	PlayerCharacter->StopMoving();
	PlayerCharacter->FaceTowards(PendingVerbSpot);
	ClearInteractionPair();
	if (PendingVerb.Target >= 0)
	{
		if (AIHCharacter* Other = FindCharacter(PendingVerb.Target))
		{
			PairA = PlayerCharacter;
			PairB = Other;
			PlayerCharacter->SetInteractionPartner(Other, true);
			Other->SetInteractionPartner(PlayerCharacter, false);
			PairClearAt = GetWorld()->GetTimeSeconds() + 6.f; // HandleVerbDone shortens it
		}
	}
	Sim->DoVerb(PendingVerb);
}

void AIHTownDirector::ClearInteractionPair()
{
	if (AIHCharacter* A = PairA.Get()) A->SetInteractionPartner(nullptr, true);
	if (AIHCharacter* B = PairB.Get()) B->SetInteractionPartner(nullptr, false);
	PairA.Reset();
	PairB.Reset();
	PairClearAt = -1.f;
}

void AIHTownDirector::HandleVerbDone(const FIHVerbOption& Verb, const FIHVerbResult& Result)
{
	if (PlayerCharacter) PlayerCharacter->PlayReaction(Verb.Verb, Result.bSuccess);
	if (Verb.Target >= 0)
	{
		if (AIHCharacter* Other = FindCharacter(Verb.Target))
		{
			Other->PlayReaction(Verb.Verb, Result.bSuccess);
			EngagedUntil.Add(Verb.Target, GetWorld()->GetTimeSeconds() + 3.f);
			if (PairB.Get() == Other) PairClearAt = GetWorld()->GetTimeSeconds() + 3.f;
		}
	}
}

void AIHTownDirector::HandleFocusChanged(const FIHFocus& Focus)
{
	for (TPair<int32, TObjectPtr<AIHCharacter>>& P : People)
	{
		if (P.Value) P.Value->SetHighlighted(Focus.Kind == EIHFocusKind::Person && Focus.Id == P.Key);
	}
	for (TPair<int32, TObjectPtr<AIHBuildingActor>>& B : Buildings)
	{
		if (B.Value) B.Value->SetHighlighted(Focus.Kind == EIHFocusKind::Building && Focus.Id == B.Key);
	}
}

void AIHTownDirector::UpdatePeople(float DeltaSeconds)
{
	if (!Sim || Sim->GetPhase() == EIHPhase::TimeSkip || !Sim->HasRun()) return;
	const float Hour = CurrentHour();
	const FIHDate Date = Sim->GetDate();
	const float Now = GetWorld()->GetTimeSeconds();
	const int32 Me = Sim->GetPlayerPerson();
	const FIHFocus Focus = Sim->GetFocus();
	const UIHSettings* S = UIHSettings::Get();
	// Walk faster when the clock runs faster, so commutes still land.
	const float Pace = FMath::Clamp(S->GetSpeedMultiplier(Sim->GetEffectiveSpeed()), 1.f, 5.f);

	struct FWant { int32 Id; FVector From; FVector To; bool bIndoorGoal; int32 Priority; float Alpha = -1.f; }; // Alpha >= 0: From is the walk's start, spawn part-way
	TArray<FWant> Wants;
	Whereabouts.Reset();
	WalkSpeedMul.Reset();
	const int32 Hall = Sim->GetTownHall();
	const int32 Cemetery = Sim->GetCemetery();
	TArray<int32> Places;
	for (const TPair<int32, TObjectPtr<AIHBuildingActor>>& B : Buildings)
	{
		if (B.Value && B.Value->GetView().Stage != EIHBuildingStage::EmptyLot) Places.Add(B.Key);
	}
	Places.Sort();

	for (int32 Id : Sim->GetLivingPeople())
	{
		if (Id == Me) continue;
		FIHPersonView P;
		if (!Sim->GetPerson(Id, P) || P.Stage == EIHLifeStage::Infant) continue;

		// NPC life's planner, when its module is loaded; the simple agenda below otherwise.
		FIHWhereabouts WA;
		if (FIHWhereaboutsHooks::Provider && FIHWhereaboutsHooks::Provider(P, Date, Hour, WA))
		{
			Whereabouts.Add(Id, WA);
			const bool bEngagedNow = EngagedUntil.FindRef(Id) > Now;
			if (!WA.bOutdoors && !bEngagedNow) continue;
			const int32 HomeId = P.Home >= 0 ? P.Home : Hall;
			const uint32 WSeed = Hash2(uint32(Id), uint32(Date.DayIndex) + 91u);
			FWant W{ Id, FVector::ZeroVector, FVector::ZeroVector, false, 0 };
			if (WA.bOutdoors)
			{
				W.bIndoorGoal = WA.bTravelling && WA.bEntersPlace && WA.Place >= 0 && WA.Place < FIHWhereabouts::LandmarkIdBase;
				W.To = W.bIndoorGoal ? DoorOf(WA.Place) : PlaceSpot(WA.Place, HomeId, WA, WSeed);
				FIHWhereabouts FromWA;
				FromWA.LandmarkLocation = WA.FromLandmarkLocation;
				const FVector FromSpot = WA.bTravelling ? PlaceSpot(WA.FromPlace, HomeId, FromWA, WSeed + 3u) : W.To;
				W.From = FromSpot;
				if (WA.bTravelling) W.Alpha = FMath::Clamp(WA.TravelAlpha, 0.f, 1.f); // spawned part-way along the real walk
			}
			W.Priority = WA.Priority + (Focus.Kind == EIHFocusKind::Person && Focus.Id == Id ? 100 : 0) + (bEngagedNow ? 50 : 0) +
				(P.bRemembersPastSelf || P.bDescendantOfPastSelf ? 20 : 0) + (P.Familiarity > 0.2f ? 10 : 0) + (P.Home == Sim->GetPlayerLife().Home ? 10 : 0) +
				(FindCharacter(Id) ? 15 : 0); // already on screen: don't pop out as the camera moves
			WalkSpeedMul.Add(Id, FMath::Clamp(WA.WalkSpeedMul, 0.2f, 3.f));
			Wants.Add(W);
			continue;
		}

		FAgenda& A = Agendas.FindOrAdd(Id);
		if (A.Day != Date.DayIndex)
		{
			A.Day = Date.DayIndex;
			const uint32 Seed = Hash2(uint32(Id), uint32(Date.DayIndex));
			const bool bWorks = P.Workplace >= 0;
			A.LeaveHome = bWorks ? 7.2f + Rand01(Seed, 1) * 1.4f : 9.5f + Rand01(Seed, 1) * 3.f;
			A.LeaveWork = bWorks ? (P.Stage == EIHLifeStage::Adult ? 16.f : 14.8f) + Rand01(Seed, 2) * 1.5f : A.LeaveHome + 1.5f + Rand01(Seed, 2) * 2.f;
			const bool bOut = Rand01(Seed, 3) < (P.Stage == EIHLifeStage::Elder ? 0.15f : 0.4f);
			A.EveningOut = bOut ? 18.3f + Rand01(Seed, 4) * 1.5f : -1.f;
			A.EveningBack = bOut ? A.EveningOut + 1.2f + Rand01(Seed, 5) * 1.6f : -1.f;
			A.EveningPlace = Places.Num() > 0 ? Places[Hash2(Seed, 6) % uint32(Places.Num())] : Hall;
			if (Rand01(Seed, 7) < 0.15f && Cemetery >= 0) A.EveningPlace = Cemetery;
		}

		const int32 Home = P.Home >= 0 ? P.Home : Hall;
		const int32 Day = P.Workplace >= 0 ? P.Workplace : A.EveningPlace; // non-workers stroll somewhere
		const float Walk = 1.6f;
		FWant W{ Id, FVector::ZeroVector, FVector::ZeroVector, true, 0 };
		bool bOutside = false;
		const uint32 Seed = Hash2(uint32(Id), uint32(A.Day) + 77u);
		if (Hour >= A.LeaveHome && Hour < A.LeaveHome + Walk)
		{
			bOutside = true; W.From = DoorOf(Home); W.To = DoorOf(Day); W.bIndoorGoal = P.Workplace >= 0;
			if (!W.bIndoorGoal) W.To = StreetPointNear(W.To, 500.f, Seed);
		}
		else if (Hour >= A.LeaveHome + Walk && Hour < A.LeaveWork && P.Workplace < 0)
		{
			bOutside = true; W.From = DoorOf(Day); W.To = StreetPointNear(DoorOf(Day), 500.f, Seed); W.bIndoorGoal = false;
		}
		else if (Hour >= A.LeaveWork && Hour < A.LeaveWork + Walk)
		{
			bOutside = true; W.From = DoorOf(Day); W.To = DoorOf(Home); W.bIndoorGoal = true;
		}
		else if (A.EveningOut >= 0.f && Hour >= A.EveningOut && Hour < A.EveningBack)
		{
			bOutside = true; W.From = DoorOf(Home); W.To = StreetPointNear(DoorOf(A.EveningPlace), 350.f, Seed + 1u); W.bIndoorGoal = false;
		}
		else if (A.EveningOut >= 0.f && Hour >= A.EveningBack && Hour < A.EveningBack + Walk)
		{
			bOutside = true; W.From = DoorOf(A.EveningPlace); W.To = DoorOf(Home); W.bIndoorGoal = true;
		}
		const bool bEngaged = EngagedUntil.FindRef(Id) > Now;
		if (!bOutside && !bEngaged) continue;
		W.Priority = (Focus.Kind == EIHFocusKind::Person && Focus.Id == Id ? 100 : 0) + (bEngaged ? 50 : 0) +
			(P.bRemembersPastSelf || P.bDescendantOfPastSelf ? 20 : 0) + (P.Familiarity > 0.2f ? 10 : 0) + (P.Home == Sim->GetPlayerLife().Home ? 10 : 0);
		if (!bOutside) { W.To = FVector::ZeroVector; W.bIndoorGoal = false; }
		Wants.Add(W);
	}

	Wants.StableSort([](const FWant& A, const FWant& B) { return A.Priority > B.Priority; });
	if (Wants.Num() > MaxVisiblePeople) Wants.SetNum(MaxVisiblePeople);

	TSet<int32> Keep;
	for (const FWant& W : Wants)
	{
		Keep.Add(W.Id);
		AIHCharacter* C = FindCharacter(W.Id);
		const bool bEngaged = EngagedUntil.FindRef(W.Id) > Now;
		if (!C)
		{
			if (bEngaged || W.To.IsZero()) continue;
			FIHPersonView P;
			Sim->GetPerson(W.Id, P);
			const FVector SpawnAt = W.Alpha >= 0.f ? PointAlong(Route(W.From, W.To), W.Alpha) : W.From;
			C = SpawnPerson(P, SpawnAt);
			if (!C) continue;
			People.Add(W.Id, C);
			C->MoveAlong(Route(SpawnAt, W.To), W.bIndoorGoal ? 70.f : 40.f);
		}
		C->SetPace(Pace * WalkSpeedMul.FindRef(W.Id, 1.f));
		GoingIn.Remove(W.Id); // wanted outdoors again
		if (W.bIndoorGoal) IndoorDoor.Add(W.Id, W.To); else IndoorDoor.Remove(W.Id);
		if (bEngaged) continue; // a reaction owns the activity until it lapses
		if (const FIHWhereabouts* WA = Whereabouts.Find(W.Id)) C->SetActivity(WA->AnimId, WA->FaceAnimId);
		else C->SetActivity(NAME_None, NAME_None);
		const FVector Goal = C->GetMoveGoal();
		if (!W.To.IsZero() && FVector::Dist2D(Goal, W.To) > 200.f)
		{
			C->MoveAlong(Route(C->GetActorLocation(), W.To), W.bIndoorGoal ? 70.f : 40.f);
		}
		else if (!C->IsMoving() && W.bIndoorGoal && FVector::Dist2D(C->GetActorLocation(), W.To) < 150.f)
		{
			// At the door. If the plan still has them on the way (early arrival, paused clock, a shot's
			// HourOverride), wait there; removing them now would respawn them part-way every few seconds.
			const FIHWhereabouts* WA = Whereabouts.Find(W.Id);
			if (!(WA && WA->bTravelling)) Keep.Remove(W.Id); // went inside
		}
	}
	TArray<int32> Gone;
	for (const TPair<int32, TObjectPtr<AIHCharacter>>& P : People)
	{
		if (Keep.Contains(P.Key)) continue;
		AIHCharacter* C = P.Value;
		const FVector* Door = IndoorDoor.Find(P.Key);
		if (C && Door && !C->IsIndoors() && EngagedUntil.FindRef(P.Key) <= Now)
		{
			// The plan says they're inside, but the actor is still walking to that door: let it arrive.
			const bool bAtDoor = !C->IsMoving() && FVector::Dist2D(C->GetActorLocation(), *Door) < 150.f;
			FGoingIn* G = GoingIn.Find(P.Key);
			if (!G)
			{
				G = &GoingIn.Add(P.Key, FGoingIn{*Door, Now + WalkInGraceSeconds});
				if (!bAtDoor && FVector::Dist2D(C->GetMoveGoal(), *Door) > 200.f) C->MoveAlong(Route(C->GetActorLocation(), *Door), 70.f);
			}
			if (!bAtDoor && Now < G->Until) continue; // still walking in
		}
		Gone.Add(P.Key);
	}
	for (int32 Id : Gone) { DespawnPerson(Id); ReactedTo.Remove(Id); EngagedUntil.Remove(Id); }
	UpdateReactions();

	// Refresh looks occasionally (ageing, echo rings).
	for (TPair<int32, TObjectPtr<AIHCharacter>>& P : People)
	{
		FIHPersonView V;
		if (P.Value && Sim->GetPerson(P.Key, V)) P.Value->ApplyPersonView(V);
	}
	(void)DeltaSeconds;
}

FVector AIHTownDirector::PlaceSpot(int32 Place, int32 Home, const FIHWhereabouts& W, uint32 Seed) const
{
	FVector Spot;
	if (Place >= FIHWhereabouts::LandmarkIdBase) Spot = W.LandmarkLocation;
	else if (Place == INDEX_NONE) Spot = StreetPointNear(DoorOf(Home), 500.f, Seed);
	else Spot = W.GatheringSize > 0 ? DoorOf(Place) : StreetPointNear(DoorOf(Place), 350.f, Seed);
	if (W.GatheringSize > 0)
	{
		// A ring around the spot, one slot each, wider for bigger groups.
		const float Angle = 2.f * PI * float(W.GatheringSlot) / float(FMath::Max(W.GatheringSize, 1));
		const float Radius = 120.f + 25.f * FMath::Min(W.GatheringSize, 24);
		Spot += FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.f);
	}
	return Spot;
}

void AIHTownDirector::UpdateReactions()
{
	if (!FIHWhereaboutsHooks::ReactionProvider || !PlayerCharacter || !Sim) return;
	const FVector Me = PlayerCharacter->GetActorLocation();
	const float R = FIHWhereaboutsHooks::ReactionRadiusCm;
	for (TPair<int32, TObjectPtr<AIHCharacter>>& P : People)
	{
		AIHCharacter* C = P.Value;
		if (!C || C->IsIndoors()) continue;
		const float Dist = FVector::Dist2D(C->GetActorLocation(), Me);
		if (Dist > R * 1.5f) { ReactedTo.Remove(P.Key); continue; }
		if (Dist > R || ReactedTo.Contains(P.Key)) continue;
		ReactedTo.Add(P.Key);
		FIHReaction Re;
		if (!FIHWhereaboutsHooks::ReactionProvider(C->GetPersonView(), Dist, Re)) continue;
		C->ReactToPlayer(Re, Me);
		// Hold their walk for the reaction (engaged people aren't re-routed).
		const float Hold = FMath::Max(Re.LookSeconds, (Re.bApproach || Re.KeepAwayCm > Dist) ? 4.f : 0.f);
		if (Hold > 0.f) EngagedUntil.Add(P.Key, FMath::Max(EngagedUntil.FindRef(P.Key), GetWorld()->GetTimeSeconds() + Hold));
		if (Re.bApproach)
		{
			const FVector Dir = (C->GetActorLocation() - Me).GetSafeNormal2D();
			C->MoveAlong({ Me + Dir * 160.f }, 40.f);
		}
		else if (Re.KeepAwayCm > Dist)
		{
			const FVector Dir = (C->GetActorLocation() - Me).GetSafeNormal2D();
			C->MoveAlong({ Me + Dir * Re.KeepAwayCm }, 40.f);
		}
	}
}

void AIHTownDirector::UpdateLamps()
{
	float Night = 0.f;
	for (TActorIterator<AIHAtmosphere> It(GetWorld()); It; ++It) { Night = It->GetNightAlpha(); break; }
	const float On = FMath::SmoothStep(0.2f, 0.7f, Night);
	const AIHLightingAtmosphere* Lgt = AIHLightingAtmosphere::Get(this);
	if (!Lgt)
	{
		// Without Lighting's atmosphere: the slice's own white 900 cd, all at once.
		for (UPointLightComponent* L : Lamps)
		{
			if (!L) continue;
			L->SetIntensity(On * 900.f);
			L->SetLightColor(FLinearColor::White);
		}
		for (UStaticMeshComponent* G : LampGlobes)
		{
			if (UMaterialInstanceDynamic* Mid = G ? Cast<UMaterialInstanceDynamic>(G->GetMaterial(0)) : nullptr)
			{
				Mid->SetVectorParameterValue(ColorParam, FMath::Lerp(Hex(0xE8E2D0), FLinearColor(6.f, 4.2f, 2.2f), On));
			}
		}
		return;
	}

	// LGT-06/17: every lamp (one per globe, LampId = globe index) has its own photocell,
	// strikes pink and warms to sodium, and run-down towns have dead and cycling lamps.
	if (LampIds.Num() != LampGlobes.Num())
	{
		LampIds.Reset(LampGlobes.Num());
		for (int32 i = 0; i < LampGlobes.Num(); ++i) LampIds.Add(i);
	}
	const float Upkeep = Sim ? Sim->GetTownUpkeep() : 1.f;
	TArray<FIHStreetLamp> LampStates;
	Lgt->EvaluateStreetLamps(LampIds, Upkeep, LampStates);
	const float Now = GetWorld()->GetTimeSeconds();
	auto Cycle = [Now](const FIHStreetLamp& S, int32 Id)
	{
		// End-of-life sodium: on for most of the period, out, then a dim pink restrike.
		if (!S.bCycling || S.CyclePeriodSec <= 0.f) return 1.f;
		const float Phase = FMath::Frac(Now / S.CyclePeriodSec + float(Id) * 0.618f);
		if (Phase > 0.82f) return 0.f;
		return FMath::Lerp(0.15f, 1.f, FMath::Clamp(Phase / 0.3f, 0.f, 1.f));
	};
	for (int32 i = 0; i < LampGlobes.Num() && i < LampStates.Num(); ++i)
	{
		UStaticMeshComponent* G = LampGlobes[i];
		if (UMaterialInstanceDynamic* Mid = G ? Cast<UMaterialInstanceDynamic>(G->GetMaterial(0)) : nullptr)
		{
			const FIHStreetLamp& S = LampStates[i];
			const float Lit = S.Globe * Cycle(S, i);
			Mid->SetVectorParameterValue(ColorParam, FMath::Lerp(Hex(0xE8E2D0), S.Color * 6.f, Lit));
		}
	}
	for (int32 k = 0; k < Lamps.Num() && k < LampGlobeIndex.Num(); ++k)
	{
		UPointLightComponent* L = Lamps[k];
		const int32 i = LampGlobeIndex[k];
		if (!L || !LampStates.IsValidIndex(i)) continue;
		const FIHStreetLamp& S = LampStates[i];
		L->SetIntensity(S.Candela * Cycle(S, i));
		L->SetLightColor(S.Color);
	}
}

// --- events ---------------------------------------------------------------

void AIHTownDirector::HandleStepped()
{
	if (Buildings.Num() == 0) SyncBuildings(true);
	SyncPlayer();
}

void AIHTownDirector::HandlePhaseChanged(EIHPhase NewPhase, EIHPhase OldPhase)
{
	if (NewPhase == EIHPhase::TimeSkip)
	{
		ClearPeople();
	}
	if (NewPhase == EIHPhase::Living && OldPhase == EIHPhase::Boot)
	{
		ClearPeople();
		for (TPair<int32, TObjectPtr<AIHBuildingActor>>& B : Buildings)
		{
			if (B.Value) B.Value->Destroy();
		}
		Buildings.Reset();
		Lots.Reset();
		Rows.Reset();
		Rows.SetNum(1);
		SyncBuildings(true);
		SyncPlayer();
	}
	if (NewPhase == EIHPhase::Reborn || NewPhase == EIHPhase::Living)
	{
		bAnimatingSkip = false;
		SyncBuildings(true);
		SyncPlayer();
	}
}

void AIHTownDirector::HandleTimeSkip(const FIHTimeSkipView& InSkip)
{
	Skip = InSkip;
	bAnimatingSkip = Skip.ConditionBefore.Num() > 0;
	bSkipStagesApplied = false;
	WearAfter.Reset();
	if (Sim)
	{
		for (const FIHBuildingView& View : Sim->GetBuildings()) WearAfter.Add(View.Id, View.Wear);
	}
}

void AIHTownDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Sim || !Sim->HasRun()) return;

	if (bAnimatingSkip && Sim->GetPhase() == EIHPhase::TimeSkip)
	{
		// Decay (or repair) plays out across the sequence; new stages land halfway.
		const float A = FMath::SmoothStep(0.f, 1.f, Sim->GetPhaseAlpha());
		if (!bSkipStagesApplied && A >= 0.5f)
		{
			bSkipStagesApplied = true;
			for (const FIHBuildingView& View : Sim->GetBuildings())
			{
				AIHBuildingActor* B = FindBuilding(View.Id);
				if (!B) { SpawnBuilding(View); continue; }
				B->ApplyView(View);
			}
		}
		for (const TPair<int32, float>& Before : Skip.ConditionBefore)
		{
			AIHBuildingActor* B = FindBuilding(Before.Key);
			const float* To = WearAfter.Find(Before.Key);
			if (!B || !To) continue;
			const float From = FMath::Clamp(1.f - Before.Value / 100.f, 0.f, 1.f);
			B->ApplyWear(FMath::Lerp(From, *To, A));
		}
		return;
	}

	BuildingRefreshTimer -= DeltaSeconds;
	if (BuildingRefreshTimer <= 0.f)
	{
		BuildingRefreshTimer = 0.5f;
		SyncBuildings(false);
		SyncPlayer();
	}
	PeopleTimer -= DeltaSeconds;
	if (PeopleTimer <= 0.f)
	{
		PeopleTimer = 0.25f;
		UpdatePeople(DeltaSeconds);
	}
	UpdatePendingVerb();
	if (PairClearAt >= 0.f && (GetWorld()->GetTimeSeconds() >= PairClearAt || bHasPendingVerb || (Sim && Sim->GetPhase() != EIHPhase::Living)))
	{
		ClearInteractionPair();
	}
	UpdateLamps();
}
