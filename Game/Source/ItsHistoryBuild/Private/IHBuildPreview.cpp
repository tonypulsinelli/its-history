#include "IHBuildPreview.h"

#include "IHBuildSubsystem.h"
#include "ItsHistorySim.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

using namespace IHBuildGrid;

namespace
{
	const FName ColorParam(TEXT("Color"));

	FLinearColor Hex(uint32 Rgb)
	{
		return FLinearColor::FromSRGBColor(FColor(uint8(Rgb >> 16), uint8(Rgb >> 8), uint8(Rgb)));
	}

	// Placeholder looks per category (warm "Lived-in Real" neutrals; the kit replaces them).
	FLinearColor LookFor(EIHBuildCategory C)
	{
		switch (C)
		{
		case EIHBuildCategory::Room:
		case EIHBuildCategory::UpperRoom: return Hex(0xC9B9A0);
		case EIHBuildCategory::Basement: return Hex(0x7D766B);
		case EIHBuildCategory::Wall: return Hex(0xE6DCCB);
		case EIHBuildCategory::Door: return Hex(0x7A4E32);
		case EIHBuildCategory::Window: return Hex(0x9FC3D6);
		case EIHBuildCategory::Stairs: return Hex(0x8C6A4A);
		case EIHBuildCategory::Roof: return Hex(0x6E3B2E);
		case EIHBuildCategory::Porch: return Hex(0xA77B52);
		case EIHBuildCategory::Pool: return Hex(0x3F9FC8);
		case EIHBuildCategory::Paving: return Hex(0xA8A29A);
		case EIHBuildCategory::Fence: return Hex(0xF2EEE6);
		case EIHBuildCategory::Garden: return Hex(0x5C4A36);
		case EIHBuildCategory::Tree: return Hex(0x4F7A3A);
		case EIHBuildCategory::Furniture: return Hex(0xB0694A);
		default: return Hex(0xCCCCCC);
		}
	}

	const FLinearColor ScaffoldLook = Hex(0xE0B040);
	const FLinearColor RemnantLook = Hex(0x8B867C); // pencil grey
	const FLinearColor GhostOk = Hex(0x4FBF6A);
	const FLinearColor GhostNo = Hex(0xD0483C);
	const FLinearColor GhostPermit = Hex(0x2F7FD1); // ink blue: allowed once the permit comes through

	bool SameAction(const FIHBuildAction& A, const FIHBuildAction& B)
	{
		return A.Piece == B.Piece && A.X == B.X && A.Y == B.Y && A.Floor == B.Floor && A.Side == B.Side &&
		       A.Rotation == B.Rotation && A.Mark == B.Mark && A.bDemolish == B.bDemolish && A.PieceUid == B.PieceUid;
	}

	bool SameVerdict(const FIHBuildVerdict& A, const FIHBuildVerdict& B)
	{
		return A.bOk == B.bOk && A.Refusal == B.Refusal && A.Reason == B.Reason && A.Cost == B.Cost &&
		       A.BuildDays == B.BuildDays && A.bNeedsPermit == B.bNeedsPermit && A.PermitFee == B.PermitFee &&
		       A.PermitDays == B.PermitDays && A.bPermitPending == B.bPermitPending && A.Blocker == B.Blocker &&
		       A.PlacedUid == B.PlacedUid && A.AlsoRemoved == B.AlsoRemoved;
	}
}

AIHBuildPreview::AIHBuildPreview()
{
	// Ticks only while it drives itself from the local player (see Setup).
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Ghost = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ghost"));
	Ghost->SetupAttachment(Root);
	Ghost->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ghost->SetCastShadow(false);
	Ghost->SetVisibility(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	CubeMesh = Cube.Object;
	BaseMaterial = Mat.Object;
	if (CubeMesh) Ghost->SetStaticMesh(CubeMesh);
}

void AIHBuildPreview::Setup(UIHBuildSubsystem* InOwner, int32 InBuildingId)
{
	BuildOwner = InOwner;
	BuildingId = InBuildingId;
	if (BuildOwner)
	{
		LotCells = BuildOwner->GetLotCells(BuildingId);
		BuildOwner->OnPlanChanged.AddDynamic(this, &AIHBuildPreview::HandlePlanChanged);
	}
	if (BaseMaterial)
	{
		GhostMid = UMaterialInstanceDynamic::Create(BaseMaterial, this);
		Ghost->SetMaterial(0, GhostMid);
	}
	Rebuild();
	SetDriveFromLocalPlayer(bDriveFromLocalPlayer);
}

void AIHBuildPreview::EndPlay(const EEndPlayReason::Type Reason)
{
	RemoveLocalInput();
	if (IsValid(BuildOwner))
	{
		BuildOwner->OnPlanChanged.RemoveDynamic(this, &AIHBuildPreview::HandlePlanChanged);
	}
	Super::EndPlay(Reason);
}

// --- driving from the local player ----------------------------------------------

void AIHBuildPreview::SetDriveFromLocalPlayer(bool bOn)
{
	bDriveFromLocalPlayer = bOn;
	bLeaveRequested = false;
	if (bOn)
	{
		InstallLocalInput(); // retried each tick until a local controller exists
	}
	else
	{
		RemoveLocalInput();
	}
	SetActorTickEnabled(bOn);
}

APlayerController* AIHBuildPreview::FindLocalController() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetFirstLocalPlayerController(GetWorld()) : nullptr;
}

bool AIHBuildPreview::InstallLocalInput()
{
	APlayerController* PC = FindLocalController();
	if (DrivenBy.IsValid() && DrivenBy.Get() == PC) return true;
	RemoveLocalInput();
	ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
	UEnhancedInputLocalPlayerSubsystem* EI = LP ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LP) : nullptr;
	if (!EI) return false;

	// Built in code, like Slice's IMC_ItsHistorySlice and UI's IMC_ItsHistoryUI.
	BuildInputContext = NewObject<UInputMappingContext>(this, MakeUniqueObjectName(this, UInputMappingContext::StaticClass(), TEXT("IMC_ItsHistoryBuild")));
	BuildInput = NewObject<UEnhancedInputComponent>(this, MakeUniqueObjectName(this, UEnhancedInputComponent::StaticClass(), TEXT("IHBuildInput")));
	BuildInput->RegisterComponent();
	auto Button = [this](const TCHAR* Name, const FKey& Key, void (AIHBuildPreview::*Fn)(const FInputActionValue&))
	{
		UInputAction* A = NewObject<UInputAction>(this, MakeUniqueObjectName(this, UInputAction::StaticClass(), Name));
		A->ValueType = EInputActionValueType::Boolean;
		A->bTriggerWhenPaused = true;
		BuildInputActions.Add(A);
		BuildInputContext->MapKey(A, Key);
		BuildInput->BindAction(A, ETriggerEvent::Started, this, Fn);
		return A;
	};
	// Left mouse is consumed here, so Slice's click (walk / focus) waits until build mode ends.
	// Clicks on UI widgets never reach Enhanced Input. Esc stays UI's back action.
	Button(TEXT("IA_Build_Confirm"), EKeys::LeftMouseButton, &AIHBuildPreview::OnConfirmKey);
	Button(TEXT("IA_Build_Rotate"), EKeys::R, &AIHBuildPreview::OnRotateKey);
	Button(TEXT("IA_Build_FloorUp"), EKeys::PageUp, &AIHBuildPreview::OnFloorUpKey);
	Button(TEXT("IA_Build_FloorDown"), EKeys::PageDown, &AIHBuildPreview::OnFloorDownKey);
	Button(TEXT("IA_Build_Demolish"), EKeys::Delete, &AIHBuildPreview::OnDemolishKey);
	Button(TEXT("IA_Build_Leave"), EKeys::B, &AIHBuildPreview::OnLeaveKey);
	PC->PushInputComponent(BuildInput);
	EI->AddMappingContext(BuildInputContext, BuildInputPriority);

	bSavedShowMouseCursor = PC->ShouldShowMouseCursor();
	PC->SetShowMouseCursor(true);
	DrivenBy = PC;
	return true;
}

void AIHBuildPreview::RemoveLocalInput()
{
	if (APlayerController* PC = DrivenBy.Get())
	{
		ULocalPlayer* LP = PC->GetLocalPlayer();
		UEnhancedInputLocalPlayerSubsystem* EI = LP ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LP) : nullptr;
		if (EI && BuildInputContext)
		{
			EI->RemoveMappingContext(BuildInputContext);
		}
		if (BuildInput)
		{
			PC->PopInputComponent(BuildInput);
		}
		PC->SetShowMouseCursor(bSavedShowMouseCursor);
	}
	if (BuildInput)
	{
		BuildInput->DestroyComponent();
	}
	BuildInput = nullptr;
	BuildInputContext = nullptr;
	BuildInputActions.Reset();
	DrivenBy.Reset();
}

void AIHBuildPreview::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bDriveFromLocalPlayer) return;
	if (bLeaveRequested)
	{
		// Destroys this actor; done here rather than inside input dispatch.
		bLeaveRequested = false;
		if (IsValid(BuildOwner))
		{
			BuildOwner->EndBuildMode();
		}
		return;
	}
	if (!InstallLocalInput()) return;
	APlayerController* PC = DrivenBy.Get();
	FVector Origin, Direction;
	if (PC && PC->DeprojectMousePositionToWorld(Origin, Direction))
	{
		// Skip the verdict when the mouse hasn't moved on the lot.
		const float Z = FloorHeight(WorkingFloor);
		if (!FMath::IsNearlyZero(Direction.Z))
		{
			const float T = (Z - Origin.Z) / Direction.Z;
			const FVector Local = GetActorTransform().InverseTransformPosition(Origin + Direction * T);
			if (T >= 0.f && (!bHasCursor || !Local.Equals(CursorLocal, 1.f)))
			{
				AimFromRay(Origin, Direction);
			}
		}
	}
}

void AIHBuildPreview::OnConfirmKey(const FInputActionValue&)
{
	if (!bGhostShown) return;
	const FIHBuildVerdict V = Confirm();
	if (!V.bOk && V.Refusal != NAME_None)
	{
		UE_LOG(LogItsHistory, Log, TEXT("Build: %s (%s)"), *V.Reason, *V.Refusal.ToString());
	}
}

void AIHBuildPreview::OnRotateKey(const FInputActionValue&) { Rotate(1); }
void AIHBuildPreview::OnFloorUpKey(const FInputActionValue&) { SetFloor(WorkingFloor + 1); }
void AIHBuildPreview::OnFloorDownKey(const FInputActionValue&) { SetFloor(WorkingFloor - 1); }
void AIHBuildPreview::OnDemolishKey(const FInputActionValue&) { SetDemolishTool(); }
void AIHBuildPreview::OnLeaveKey(const FInputActionValue&) { bLeaveRequested = true; }

void AIHBuildPreview::SendCursor(const FIHBuildAction& Shown)
{
	if (bCursorSent && SameAction(Shown, SentAction) && SameVerdict(CursorVerdict, SentVerdict)) return;
	bCursorSent = true;
	SentAction = Shown;
	SentVerdict = CursorVerdict;
	OnCursorChanged.Broadcast(SentAction, SentVerdict);
	if (IsValid(BuildOwner))
	{
		BuildOwner->OnBuildCursorChanged.Broadcast(SentAction, SentVerdict);
	}
}

void AIHBuildPreview::HandlePlanChanged(int32 InBuildingId)
{
	if (InBuildingId != BuildingId) return;
	Rebuild();
	RefreshCursor();
}

float AIHBuildPreview::FloorHeight(int32 Floor) const
{
	return GetActorLocation().Z + Floor * StoreyCm;
}

FVector AIHBuildPreview::CellMin(int32 X, int32 Y, int32 Floor) const
{
	// Lot centred on the actor: x along the street (+X), y from the street back (+Y).
	return FVector(-LotCells.X * CellCm * 0.5f + X * CellCm, -LotCells.Y * CellCm * 0.5f + Y * CellCm, Floor * StoreyCm);
}

UInstancedStaticMeshComponent* AIHBuildPreview::Group(const FLinearColor& Color)
{
	for (int32 i = 0; i < GroupColors.Num(); ++i)
	{
		if (GroupColors[i].Equals(Color, 0.001f)) return Groups[i];
	}
	UInstancedStaticMeshComponent* G = NewObject<UInstancedStaticMeshComponent>(this);
	G->SetupAttachment(Root);
	G->SetStaticMesh(CubeMesh);
	G->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	G->SetNumCustomDataFloats(1); // Wear, for kit materials
	if (BaseMaterial)
	{
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(BaseMaterial, this);
		Mid->SetVectorParameterValue(ColorParam, Color);
		G->SetMaterial(0, Mid);
	}
	G->RegisterComponent();
	Groups.Add(G);
	GroupColors.Add(Color);
	return G;
}

void AIHBuildPreview::AddBlock(const FLinearColor& Color, const FVector& Min, const FVector& Max, float Wear)
{
	if (!CubeMesh) return;
	const FVector Size = (Max - Min).ComponentMax(FVector(1.f));
	const FTransform T(FRotator::ZeroRotator, (Min + Max) * 0.5f, Size / 100.f); // the engine cube is 100 cm
	UInstancedStaticMeshComponent* G = Group(Color);
	const int32 Index = G->AddInstance(T);
	G->SetCustomDataValue(Index, 0, Wear, true);
}

void AIHBuildPreview::PieceBox(const FIHBuildPieceView& P, FVector& Min, FVector& Max) const
{
	const bool bTurned = (P.Rotation & 1) != 0;
	const int32 W = bTurned ? P.Size.Y : P.Size.X;
	const int32 D = bTurned ? P.Size.X : P.Size.Y;
	const FVector C = CellMin(P.X, P.Y, P.Floor);
	switch (P.Category)
	{
	case EIHBuildCategory::Room:
	case EIHBuildCategory::UpperRoom:
	case EIHBuildCategory::Basement:
		Min = C + FVector(5.f, 5.f, 0.f);
		Max = C + FVector(CellCm - 5.f, CellCm - 5.f, 20.f); // floor slab: walls stay open, Sims-style cutaway
		return;
	case EIHBuildCategory::Wall:
	case EIHBuildCategory::Door:
	case EIHBuildCategory::Window:
	case EIHBuildCategory::Fence:
	{
		const float H = P.Category == EIHBuildCategory::Fence ? 100.f : (P.Category == EIHBuildCategory::Window ? 150.f : StoreyCm);
		const float Z0 = P.Category == EIHBuildCategory::Window ? 90.f : 0.f;
		const float T = P.Category == EIHBuildCategory::Fence ? 10.f : 20.f;
		switch (P.Side)
		{
		case EIHBuildSide::N: Min = C + FVector(0.f, CellCm - T * 0.5f, Z0); Max = C + FVector(CellCm, CellCm + T * 0.5f, Z0 + H); return;
		case EIHBuildSide::S: Min = C + FVector(0.f, -T * 0.5f, Z0); Max = C + FVector(CellCm, T * 0.5f, Z0 + H); return;
		case EIHBuildSide::E: Min = C + FVector(CellCm - T * 0.5f, 0.f, Z0); Max = C + FVector(CellCm + T * 0.5f, CellCm, Z0 + H); return;
		default: Min = C + FVector(-T * 0.5f, 0.f, Z0); Max = C + FVector(T * 0.5f, CellCm, Z0 + H); return;
		}
	}
	case EIHBuildCategory::Stairs:
		Min = C + FVector(100.f, 20.f, 0.f);
		Max = C + FVector(200.f, CellCm - 20.f, StoreyCm * 0.5f);
		return;
	case EIHBuildCategory::Pool:
		Min = C + FVector(10.f, 10.f, -2.f);
		Max = C + FVector(W * CellCm - 10.f, D * CellCm - 10.f, 4.f);
		return;
	case EIHBuildCategory::Porch:
	case EIHBuildCategory::Paving:
	case EIHBuildCategory::Garden:
		Min = C;
		Max = C + FVector(W * CellCm, D * CellCm, P.Category == EIHBuildCategory::Porch ? 40.f : 6.f);
		return;
	case EIHBuildCategory::Tree:
		Min = C + FVector(120.f, 120.f, 0.f);
		Max = C + FVector(180.f, 180.f, 450.f);
		return;
	case EIHBuildCategory::Furniture:
	{
		// Furniture X/Y are 50 cm units from the lot corner.
		const FVector F(-LotCells.X * CellCm * 0.5f + P.X * SubCm, -LotCells.Y * CellCm * 0.5f + P.Y * SubCm, P.Floor * StoreyCm + 20.f);
		Min = F + FVector(5.f, 5.f, 0.f);
		Max = F + FVector(W * SubCm - 5.f, D * SubCm - 5.f, 80.f);
		return;
	}
	default:
		Min = Max = C;
		return;
	}
}

void AIHBuildPreview::Rebuild()
{
	for (UInstancedStaticMeshComponent* G : Groups)
	{
		if (G) G->ClearInstances();
	}
	if (!BuildOwner) return;
	LotCells = BuildOwner->GetLotCells(BuildingId);

	// The lot's edge, faintly, so the player can see how far they may build.
	const FLinearColor Edge = RemnantLook;
	const float W = LotCells.X * CellCm, D = LotCells.Y * CellCm;
	AddBlock(Edge, FVector(-W * 0.5f, -D * 0.5f, 0.f), FVector(W * 0.5f, -D * 0.5f + 6.f, 4.f), 0.f);
	AddBlock(Edge, FVector(-W * 0.5f, D * 0.5f - 6.f, 0.f), FVector(W * 0.5f, D * 0.5f, 4.f), 0.f);
	AddBlock(Edge, FVector(-W * 0.5f, -D * 0.5f, 0.f), FVector(-W * 0.5f + 6.f, D * 0.5f, 4.f), 0.f);
	AddBlock(Edge, FVector(W * 0.5f - 6.f, -D * 0.5f, 0.f), FVector(W * 0.5f, D * 0.5f, 4.f), 0.f);

	int32 TopFloor = -2;
	const TArray<FIHBuildPieceView> Pieces = BuildOwner->GetPieces(BuildingId);
	for (const FIHBuildPieceView& P : Pieces)
	{
		if (P.Category == EIHBuildCategory::Surface) continue; // tints, drawn by the kit later
		if (P.Category == EIHBuildCategory::Roof) continue;    // drawn once over the top floor below
		if (!P.bRemnant && (P.Category == EIHBuildCategory::Room || P.Category == EIHBuildCategory::UpperRoom))
			TopFloor = FMath::Max(TopFloor, P.Floor);
		FVector Min, Max;
		PieceBox(P, Min, Max);
		FLinearColor Look = LookFor(P.Category);
		if (P.bRemnant) Look = RemnantLook;
		else if (P.bUnderConstruction) Look = ScaffoldLook;
		else if (P.bBuiltByPastSelf) Look = IHColors::EchoAmber; // only the player sees this
		AddBlock(Look, Min, Max, P.Wear);
	}
	// Roof: a thin slab over every room on the top floor, lifted out of the way while building.
	for (const FIHBuildPieceView& P : Pieces)
	{
		if (P.Category != EIHBuildCategory::Roof || P.bRemnant) continue;
		for (const FIHBuildPieceView& R : Pieces)
		{
			if (R.bRemnant || R.Floor != TopFloor) continue;
			if (R.Category != EIHBuildCategory::Room && R.Category != EIHBuildCategory::UpperRoom) continue;
			const FVector C = CellMin(R.X, R.Y, R.Floor + 1) + FVector(0.f, 0.f, 120.f);
			AddBlock(LookFor(EIHBuildCategory::Roof), C, C + FVector(CellCm, CellCm, 12.f), P.Wear);
		}
	}
}

void AIHBuildPreview::SetTool(const FString& Piece)
{
	CursorAction.bDemolish = false;
	CursorAction.Piece = Piece;
	RefreshCursor();
}

void AIHBuildPreview::SetDemolishTool()
{
	CursorAction.bDemolish = true;
	CursorAction.Piece.Reset();
	RefreshCursor();
}

void AIHBuildPreview::Rotate(int32 QuarterTurns)
{
	CursorAction.Rotation = ((CursorAction.Rotation + QuarterTurns) % 4 + 4) % 4;
	RefreshCursor();
}

void AIHBuildPreview::SetFloor(int32 Floor)
{
	WorkingFloor = FMath::Clamp(Floor, -1, 3);
	CursorAction.Floor = WorkingFloor;
	RefreshCursor();
}

void AIHBuildPreview::SetMark(const FString& Mark)
{
	CursorAction.Mark = Mark;
	RefreshCursor();
}

bool AIHBuildPreview::AimFromRay(const FVector& Origin, const FVector& Direction)
{
	const float Z = FloorHeight(WorkingFloor);
	if (FMath::IsNearlyZero(Direction.Z)) return false;
	const float T = (Z - Origin.Z) / Direction.Z;
	if (T < 0.f) return false;
	AimAt(Origin + Direction * T);
	return true;
}

void AIHBuildPreview::AimAt(const FVector& WorldPoint)
{
	CursorLocal = GetActorTransform().InverseTransformPosition(WorldPoint);
	bHasCursor = true;
	RefreshCursor();
}

void AIHBuildPreview::RefreshCursor()
{
	if (!BuildOwner || !bHasCursor || (CursorAction.Piece.IsEmpty() && !CursorAction.bDemolish))
	{
		Ghost->SetVisibility(false);
		bGhostShown = false;
		CursorVerdict = FIHBuildVerdict();
		SendCursor(FIHBuildAction());
		return;
	}
	// Position on the lot, from its street-side corner.
	const float Lx = CursorLocal.X + LotCells.X * CellCm * 0.5f;
	const float Ly = CursorLocal.Y + LotCells.Y * CellCm * 0.5f;
	const int32 Cx = FMath::FloorToInt(Lx / CellCm), Cy = FMath::FloorToInt(Ly / CellCm);

	const ihb::Catalog& Cat = BuildOwner->GetCatalogData();
	const int32 Di = CursorAction.bDemolish ? -1 : Cat.find(TCHAR_TO_UTF8(*CursorAction.Piece));
	const EIHBuildCategory Category = Di >= 0 ? EIHBuildCategory(uint8(Cat.pieces[size_t(Di)].category)) : EIHBuildCategory::Furniture;

	FIHBuildPieceView Shape;
	if (CursorAction.bDemolish)
	{
		// The piece under the cursor on the working floor. Smaller things win:
		// furniture, then walls/doors/windows/fences near their edge, then
		// stairs and surfaces, then rooms and the rest.
		CursorAction.PieceUid = 0;
		CursorAction.Floor = WorkingFloor;
		const int32 Sx = FMath::FloorToInt(Lx / SubCm), Sy = FMath::FloorToInt(Ly / SubCm);
		const float Fx = Lx / CellCm, Fy = Ly / CellCm; // cursor in cell units
		constexpr float EdgeReach = 0.3f;              // of a cell, either side of the edge
		int32 BestRank = 99;
		for (const FIHBuildPieceView& P : BuildOwner->GetPieces(BuildingId))
		{
			if (P.Floor != WorkingFloor || P.bRemnant) continue;
			const bool bTurned = (P.Rotation & 1) != 0;
			const int32 W = bTurned ? P.Size.Y : P.Size.X, D = bTurned ? P.Size.X : P.Size.Y;
			int32 Rank = 99;
			if (P.Category == EIHBuildCategory::Furniture)
			{
				if (Sx >= P.X && Sx < P.X + W && Sy >= P.Y && Sy < P.Y + D) Rank = 0;
			}
			else if (P.Side != EIHBuildSide::None)
			{
				// An edge is reachable from both cells it separates.
				bool bNear = false;
				switch (P.Side)
				{
				case EIHBuildSide::S: bNear = FMath::Abs(Fy - P.Y) < EdgeReach && Fx >= P.X && Fx < P.X + 1; break;
				case EIHBuildSide::N: bNear = FMath::Abs(Fy - (P.Y + 1)) < EdgeReach && Fx >= P.X && Fx < P.X + 1; break;
				case EIHBuildSide::W: bNear = FMath::Abs(Fx - P.X) < EdgeReach && Fy >= P.Y && Fy < P.Y + 1; break;
				case EIHBuildSide::E: bNear = FMath::Abs(Fx - (P.X + 1)) < EdgeReach && Fy >= P.Y && Fy < P.Y + 1; break;
				default: break;
				}
				if (bNear) Rank = 1;
			}
			else if (Cx >= P.X && Cx < P.X + W && Cy >= P.Y && Cy < P.Y + D)
			{
				Rank = (P.Category == EIHBuildCategory::Stairs || P.Category == EIHBuildCategory::Surface) ? 2 : 3;
			}
			if (Rank < BestRank)
			{
				BestRank = Rank;
				CursorAction.PieceUid = P.Uid;
				Shape = P;
			}
		}
		if (CursorAction.PieceUid == 0)
		{
			Ghost->SetVisibility(false);
			bGhostShown = false;
			CursorVerdict = FIHBuildVerdict();
			SendCursor(FIHBuildAction());
			return;
		}
	}
	else
	{
		const bool bEdge = Category == EIHBuildCategory::Wall || Category == EIHBuildCategory::Door ||
		                   Category == EIHBuildCategory::Window || Category == EIHBuildCategory::Fence;
		if (Category == EIHBuildCategory::Furniture)
		{
			CursorAction.X = FMath::FloorToInt(Lx / SubCm);
			CursorAction.Y = FMath::FloorToInt(Ly / SubCm);
		}
		else
		{
			CursorAction.X = Cx;
			CursorAction.Y = Cy;
		}
		CursorAction.Side = EIHBuildSide::None;
		if (bEdge)
		{
			// The nearest edge of the cell under the cursor.
			const float Fx = Lx / CellCm - Cx, Fy = Ly / CellCm - Cy;
			const float DS = Fy, DN = 1.f - Fy, DW = Fx, DE = 1.f - Fx;
			const float Best = FMath::Min(FMath::Min(DS, DN), FMath::Min(DW, DE));
			CursorAction.Side = Best == DS ? EIHBuildSide::S : Best == DN ? EIHBuildSide::N : Best == DW ? EIHBuildSide::W : EIHBuildSide::E;
		}
		// Ground-only and basement pieces have a fixed floor; the rest use the working floor.
		CursorAction.Floor = WorkingFloor;
		if (Category == EIHBuildCategory::Room || Category == EIHBuildCategory::Porch || Category == EIHBuildCategory::Pool ||
		    Category == EIHBuildCategory::Paving || Category == EIHBuildCategory::Garden || Category == EIHBuildCategory::Tree ||
		    Category == EIHBuildCategory::Fence)
		{
			CursorAction.Floor = 0;
		}
		else if (Category == EIHBuildCategory::Basement)
		{
			CursorAction.Floor = -1;
		}
		Shape.Category = Category;
		Shape.X = CursorAction.X;
		Shape.Y = CursorAction.Y;
		Shape.Floor = CursorAction.Floor;
		Shape.Side = CursorAction.Side;
		Shape.Rotation = CursorAction.Rotation;
		Shape.Size = Di >= 0 ? FIntPoint(Cat.pieces[size_t(Di)].w, Cat.pieces[size_t(Di)].d) : FIntPoint(1, 1);
	}

	CursorVerdict = BuildOwner->CheckAction(CursorAction);
	FVector Min, Max;
	if (Shape.Category == EIHBuildCategory::Roof)
	{
		Min = CellMin(0, 0, 0);
		Max = CellMin(LotCells.X, LotCells.Y, 0) + FVector(0.f, 0.f, 10.f);
	}
	else
	{
		PieceBox(Shape, Min, Max);
	}
	Max.Z = FMath::Max(Max.Z, Min.Z + 30.f); // keep flat pieces visible as a ghost
	Ghost->SetRelativeLocation((Min + Max) * 0.5f);
	Ghost->SetRelativeScale3D((Max - Min).ComponentMax(FVector(1.f)) / 100.f);
	if (GhostMid)
	{
		const bool bPermitOnly = CursorVerdict.Refusal == FName(TEXT("NeedsPermit"));
		GhostMid->SetVectorParameterValue(ColorParam, CursorVerdict.bOk ? GhostOk : bPermitOnly ? GhostPermit : GhostNo);
	}
	Ghost->SetVisibility(true);
	bGhostShown = true;
	SendCursor(CursorAction);
}

FIHBuildVerdict AIHBuildPreview::Confirm()
{
	if (!BuildOwner) return FIHBuildVerdict();
	const FIHBuildVerdict V = BuildOwner->DoAction(CursorAction);
	RefreshCursor();
	return V;
}
