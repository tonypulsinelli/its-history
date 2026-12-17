#include "IHBuildPreview.h"

#include "IHBuildCamera.h"
#include "IHBuildKit.h"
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
#include "HAL/IConsoleManager.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UObjectIterator.h"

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
	// Kit meshes (BLD-04): state outlines, and where meshes sit.
	constexpr float ScaffoldBarCm = 8.f;     // scaffold frame around a piece under construction
	constexpr float OutlineBarCm = 3.f;      // remnant / past-life outline
	constexpr float SizeToleranceCm = 1.f;   // a mesh is scaled only when its footprint is off by more
	constexpr float RoomSlabCm = 20.f;       // SM_Floor_1x1 height
	constexpr float PlinthCm = 40.f;         // SM_Plinth_1x1: the ground storey's walking level (BuildingKit.md "Floors")
	// Kit meshes: the storey base (walking level, top of the floor, wall base) of a floor.
	// Ground = plinth top; each storey 300 above. Yard pieces stand on grade instead.
	float StoreyBaseZ(int32 Floor) { return PlinthCm + Floor * StoreyCm; }
	constexpr float BasementSlabCm = 10.f;   // SM_Basement_1x1's slab (kit_build.py b_basement)
	constexpr float RoofLiftCm = 120.f;      // roofs float above the top floor while building, as the blocks do
	constexpr float WallHangCm = 120.f;      // wall-mounted pieces shorter than WallHangBelowCm hang this high
	constexpr float WallHangBelowCm = 100.f; // (the poster); taller ones (height chart) stand on the floor
	const FName RuinStage(TEXT("ruin"));
	const FName EmptyLotStage(TEXT("empty_lot"));
	const FLinearColor RemnantLook = Hex(0x8B867C); // pencil grey
	const FLinearColor GhostOk = Hex(0x4FBF6A);
	const FLinearColor GhostNo = Hex(0xD0483C);
	const FLinearColor GhostPermit = Hex(0x2F7FD1); // ink blue: allowed once the permit comes through

	bool SameAction(const FIHBuildAction& A, const FIHBuildAction& B)
	{
		return A.Piece == B.Piece && A.X == B.X && A.Y == B.Y && A.Floor == B.Floor && A.Side == B.Side &&
		       A.Rotation == B.Rotation && A.Mark == B.Mark && A.bDemolish == B.bDemolish && A.PieceUid == B.PieceUid && A.bMove == B.bMove;
	}

	bool SameVerdict(const FIHBuildVerdict& A, const FIHBuildVerdict& B)
	{
		return A.bOk == B.bOk && A.Refusal == B.Refusal && A.Reason == B.Reason && A.Cost == B.Cost &&
		       A.BuildDays == B.BuildDays && A.bNeedsPermit == B.bNeedsPermit && A.PermitFee == B.PermitFee &&
		       A.PermitDays == B.PermitDays && A.bPermitPending == B.bPermitPending && A.Blocker == B.Blocker &&
		       A.PlacedUid == B.PlacedUid && A.AlsoRemoved == B.AlsoRemoved;
	}

	// ih.build.kitmeshes: 1 draws World art's kit meshes, 0 placeholder blocks only.
	void OnKitMeshesChanged(IConsoleVariable*)
	{
		if (!UObjectInitialized()) return; // set from an ini before UObjects exist
		for (TObjectIterator<AIHBuildPreview> It; It; ++It)
		{
			AIHBuildPreview* Preview = *It;
			if (IsValid(Preview) && !Preview->IsTemplate() && Preview->GetWorld())
			{
				Preview->Redraw();
			}
		}
	}

	TAutoConsoleVariable<int32> CVarKitMeshes(TEXT("ih.build.kitmeshes"), 1,
		TEXT("Build mode: 1 draws World art's kit meshes where they are imported, 0 placeholder blocks only."),
		FConsoleVariableDelegate::CreateStatic(&OnKitMeshesChanged), ECVF_Default);

	// ih.build.camera: 1 build mode takes the view with its own camera, 0 keeps the
	// player's. Read by each preview's tick (it ticks even while paused), so a
	// change applies on the next frame and needs no callback.
	TAutoConsoleVariable<int32> CVarBuildCamera(TEXT("ih.build.camera"), 1,
		TEXT("Build mode: 1 switches to the build camera (WASD pan, wheel zoom, Q/E turn, Home re-centre), 0 keeps the player's camera."),
		ECVF_Default);

	UEnhancedInputLocalPlayerSubsystem* InputSubsystemOf(const APlayerController* PC)
	{
		ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
		return LP ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LP) : nullptr;
	}

	// One warning per thing, per session.
	void WarnOnce(const FString& Key, const FString& Message)
	{
		static TSet<FString> Warned;
		if (Warned.Contains(Key)) return;
		Warned.Add(Key);
		UE_LOG(LogItsHistory, Warning, TEXT("Build kit: %s"), *Message);
	}

	// "SM_Plinth_1x1+SM_Floor_1x1" -> both ids; empty or "TBD:" -> none.
	TArray<FString> KitModuleIds(const FString& KitModule)
	{
		TArray<FString> Ids;
		KitModule.ParseIntoArray(Ids, TEXT("+"), true);
		for (FString& Id : Ids)
		{
			Id.TrimStartAndEndInline();
		}
		Ids.RemoveAll([](const FString& Id) { return Id.IsEmpty() || Id.StartsWith(TEXT("TBD")); });
		return Ids;
	}

	// Quarter turns of a module whose front (+X) faces the street (-Y) at plan rotation 0.
	int32 FacingTurns(int32 Rotation)
	{
		return ((3 + Rotation) % 4 + 4) % 4;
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
	Button(TEXT("IA_Build_Move"), EKeys::M, &AIHBuildPreview::OnMoveKey);
	Button(TEXT("IA_Build_Undo"), EKeys::Z, &AIHBuildPreview::OnUndoKey); // with Ctrl (checked in OnUndoKey)

	// The build camera's keys, in their own context (added in RefreshBuildCamera
	// while the camera is up, so with ih.build.camera 0 Slice's camera keys still
	// work). Same priority as ours: they shadow Slice's IA_Pan / IA_Rotate /
	// IA_Zoom on the same keys (actions consume their keys by default). Right and
	// middle drags are read from the mouse in TickBuildCamera, not mapped, so the
	// right button stays free for UI.
	BuildCameraContext = NewObject<UInputMappingContext>(this, MakeUniqueObjectName(this, UInputMappingContext::StaticClass(), TEXT("IMC_ItsHistoryBuildCamera")));
	auto CameraAction = [this](const TCHAR* Name, EInputActionValueType Type, ETriggerEvent Event, void (AIHBuildPreview::*Fn)(const FInputActionValue&))
	{
		UInputAction* A = NewObject<UInputAction>(this, MakeUniqueObjectName(this, UInputAction::StaticClass(), Name));
		A->ValueType = Type;
		A->bTriggerWhenPaused = true;
		BuildInputActions.Add(A);
		BuildInput->BindAction(A, Event, this, Fn);
		return A;
	};
	auto Negate = [this]() { return NewObject<UInputModifierNegate>(this); };
	auto Swizzle = [this]() { return NewObject<UInputModifierSwizzleAxis>(this); }; // X -> Y
	UInputAction* Pan = CameraAction(TEXT("IA_BuildCam_Pan"), EInputActionValueType::Axis2D, ETriggerEvent::Triggered, &AIHBuildPreview::OnCamPanKey);
	BuildCameraContext->MapKey(Pan, EKeys::D);
	BuildCameraContext->MapKey(Pan, EKeys::Right);
	BuildCameraContext->MapKey(Pan, EKeys::A).Modifiers.Add(Negate());
	BuildCameraContext->MapKey(Pan, EKeys::Left).Modifiers.Add(Negate());
	BuildCameraContext->MapKey(Pan, EKeys::W).Modifiers.Add(Swizzle());
	BuildCameraContext->MapKey(Pan, EKeys::Up).Modifiers.Add(Swizzle());
	{
		FEnhancedActionKeyMapping& M = BuildCameraContext->MapKey(Pan, EKeys::S);
		M.Modifiers.Add(Swizzle());
		M.Modifiers.Add(Negate());
	}
	{
		FEnhancedActionKeyMapping& M = BuildCameraContext->MapKey(Pan, EKeys::Down);
		M.Modifiers.Add(Swizzle());
		M.Modifiers.Add(Negate());
	}
	UInputAction* Wheel = CameraAction(TEXT("IA_BuildCam_Zoom"), EInputActionValueType::Axis1D, ETriggerEvent::Triggered, &AIHBuildPreview::OnCamZoomWheel);
	BuildCameraContext->MapKey(Wheel, EKeys::MouseWheelAxis);
	UInputAction* ZoomKeys = CameraAction(TEXT("IA_BuildCam_ZoomKeys"), EInputActionValueType::Axis1D, ETriggerEvent::Triggered, &AIHBuildPreview::OnCamZoomKeys);
	BuildCameraContext->MapKey(ZoomKeys, EKeys::Equals);
	BuildCameraContext->MapKey(ZoomKeys, EKeys::Add);
	BuildCameraContext->MapKey(ZoomKeys, EKeys::Hyphen).Modifiers.Add(Negate());
	BuildCameraContext->MapKey(ZoomKeys, EKeys::Subtract).Modifiers.Add(Negate());
	BuildCameraContext->MapKey(CameraAction(TEXT("IA_BuildCam_TurnLeft"), EInputActionValueType::Boolean, ETriggerEvent::Started, &AIHBuildPreview::OnCamTurnLeftKey), EKeys::Q);
	BuildCameraContext->MapKey(CameraAction(TEXT("IA_BuildCam_TurnRight"), EInputActionValueType::Boolean, ETriggerEvent::Started, &AIHBuildPreview::OnCamTurnRightKey), EKeys::E);
	BuildCameraContext->MapKey(CameraAction(TEXT("IA_BuildCam_Home"), EInputActionValueType::Boolean, ETriggerEvent::Started, &AIHBuildPreview::OnCamHomeKey), EKeys::Home);

	PC->PushInputComponent(BuildInput);
	EI->AddMappingContext(BuildInputContext, BuildInputPriority);
	// Building moves nothing: the controller ignores move input until we leave
	// (a counter in AController, so undone exactly once in RemoveLocalInput).
	PC->SetIgnoreMoveInput(true);
	bIgnoringMoveInput = true;

	bSavedShowMouseCursor = PC->ShouldShowMouseCursor();
	PC->SetShowMouseCursor(true);
	DrivenBy = PC;
	return true;
}

void AIHBuildPreview::RemoveLocalInput()
{
	ReleaseBuildCamera(); // gives the view back (and removes BuildCameraContext)
	if (APlayerController* PC = DrivenBy.Get())
	{
		ULocalPlayer* LP = PC->GetLocalPlayer();
		UEnhancedInputLocalPlayerSubsystem* EI = LP ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LP) : nullptr;
		if (EI && BuildInputContext)
		{
			EI->RemoveMappingContext(BuildInputContext);
		}
		if (bIgnoringMoveInput)
		{
			PC->SetIgnoreMoveInput(false);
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
	BuildCameraContext = nullptr;
	BuildInputActions.Reset();
	DrivenBy.Reset();
	bIgnoringMoveInput = false;
	CamPanInput = FVector2D::ZeroVector;
	CamZoomKeysInput = 0.f;
	bHadLastMouse = false;
}

// --- build camera ----------------------------------------------------------------

FVector2D AIHBuildPreview::LotHalfExtent() const
{
	return FVector2D(LotCells.X * CellCm * 0.5f, LotCells.Y * CellCm * 0.5f);
}

void AIHBuildPreview::RefreshBuildCamera()
{
	APlayerController* PC = DrivenBy.Get();
	const bool bWant = bDriveFromLocalPlayer && PC && CVarBuildCamera.GetValueOnGameThread() != 0;
	if (!bWant)
	{
		ReleaseBuildCamera();
		return;
	}
	if (IsValid(BuildCamera)) return;
	UWorld* World = GetWorld();
	if (!World) return;
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// Location and yaw only: the camera places itself in Tick (from the lot transform).
	const FTransform At(GetActorRotation(), GetActorLocation());
	BuildCamera = World->SpawnActor<AIHBuildCamera>(AIHBuildCamera::StaticClass(), At, Params);
	if (!BuildCamera) return;
	BuildCamera->SetLot(GetActorTransform(), LotHalfExtent());
	BuildCamera->SetFloorHeight(StoreyBaseZ(WorkingFloor));
	BuildCamera->Recentre();
	BuildCamera->TakeView(PC, BuildCameraBlendSeconds);
	UEnhancedInputLocalPlayerSubsystem* EI = InputSubsystemOf(PC);
	if (EI && BuildCameraContext && !bCameraContextAdded)
	{
		EI->AddMappingContext(BuildCameraContext, BuildInputPriority);
		bCameraContextAdded = true;
	}
	bHadLastMouse = false;
}

void AIHBuildPreview::ReleaseBuildCamera()
{
	if (bCameraContextAdded)
	{
		UEnhancedInputLocalPlayerSubsystem* EI = InputSubsystemOf(DrivenBy.Get());
		if (EI && BuildCameraContext)
		{
			EI->RemoveMappingContext(BuildCameraContext);
		}
		bCameraContextAdded = false;
	}
	if (IsValid(BuildCamera))
	{
		BuildCamera->ReleaseView(BuildCameraBlendSeconds); // blends back, then destroys itself
	}
	BuildCamera = nullptr;
}

void AIHBuildPreview::TickBuildCamera(APlayerController* PC, float DeltaSeconds)
{
	float MX = 0.f, MY = 0.f;
	const bool bHaveMouse = PC && PC->GetMousePosition(MX, MY);
	const FVector2D Mouse(MX, MY);
	if (IsValid(BuildCamera))
	{
		BuildCamera->Pan(CamPanInput, DeltaSeconds);
		if (!FMath::IsNearlyZero(CamZoomKeysInput))
		{
			BuildCamera->Zoom(CamZoomKeysInput * 3.f * DeltaSeconds); // about three notches a second
		}
		// Right-drag orbits and tilts, middle-drag pans (as Slice's camera does).
		// Slice's controller reads the same drags for its own camera pawn, which
		// is out of sight meanwhile.
		if (PC && bHaveMouse && bHadLastMouse)
		{
			const FVector2D Delta = Mouse - LastMouse;
			if (PC->IsInputKeyDown(EKeys::RightMouseButton))
			{
				BuildCamera->Orbit(Delta.X * 0.25f, -Delta.Y * 0.15f);
			}
			else if (PC->IsInputKeyDown(EKeys::MiddleMouseButton))
			{
				BuildCamera->PanPixels(Delta);
			}
		}
	}
	CamPanInput = FVector2D::ZeroVector;
	CamZoomKeysInput = 0.f;
	LastMouse = Mouse;
	bHadLastMouse = bHaveMouse;
}

void AIHBuildPreview::SetBuildCameraZoom(float Alpha01)
{
	if (IsValid(BuildCamera)) BuildCamera->SetZoomAlpha(Alpha01);
}

float AIHBuildPreview::GetBuildCameraZoom() const
{
	return IsValid(BuildCamera) ? BuildCamera->GetZoomAlpha() : 0.f;
}

void AIHBuildPreview::RotateBuildCamera(int32 Steps)
{
	if (IsValid(BuildCamera)) BuildCamera->RotateSteps(Steps);
}

void AIHBuildPreview::RecentreBuildCamera()
{
	if (IsValid(BuildCamera)) BuildCamera->Recentre();
}

void AIHBuildPreview::OnCamPanKey(const FInputActionValue& Value) { CamPanInput = Value.Get<FVector2D>(); }
void AIHBuildPreview::OnCamZoomKeys(const FInputActionValue& Value) { CamZoomKeysInput = Value.Get<float>(); }
void AIHBuildPreview::OnCamZoomWheel(const FInputActionValue& Value)
{
	// One step per notch; wheel up zooms in.
	if (IsValid(BuildCamera)) BuildCamera->Zoom(FMath::Sign(Value.Get<float>()));
}
void AIHBuildPreview::OnCamTurnLeftKey(const FInputActionValue&) { RotateBuildCamera(-1); }
void AIHBuildPreview::OnCamTurnRightKey(const FInputActionValue&) { RotateBuildCamera(1); }
void AIHBuildPreview::OnCamHomeKey(const FInputActionValue&) { RecentreBuildCamera(); }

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
	RefreshBuildCamera();
	TickBuildCamera(PC, DeltaSeconds);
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
void AIHBuildPreview::OnMoveKey(const FInputActionValue&) { SetMoveTool(); }

void AIHBuildPreview::OnUndoKey(const FInputActionValue&)
{
	const APlayerController* PC = DrivenBy.Get();
	if (!PC || !(PC->IsInputKeyDown(EKeys::LeftControl) || PC->IsInputKeyDown(EKeys::RightControl))) return;
	if (BuildOwner) BuildOwner->UndoLastEdit(); // HandlePlanChanged redraws and drops a carried piece that's gone
}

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
	if (CursorAction.bMove && BuildOwner)
	{
		// An undo (from any caller) may have taken away the piece being carried.
		bool bStillThere = false;
		for (const FIHBuildPieceView& P : BuildOwner->GetPieces(BuildingId)) bStillThere |= P.Uid == CursorAction.PieceUid && P.Piece == CursorAction.Piece;
		if (!bStillThere)
		{
			SetMoveTool();
			return;
		}
	}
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

void AIHBuildPreview::Redraw()
{
	Rebuild();
	RefreshCursor();
}

void AIHBuildPreview::Rebuild()
{
	for (UInstancedStaticMeshComponent* G : Groups)
	{
		if (G) G->ClearInstances();
	}
	for (UInstancedStaticMeshComponent* G : KitGroups)
	{
		if (G) G->ClearInstances();
	}
	if (!BuildOwner) return;
	LotCells = BuildOwner->GetLotCells(BuildingId);
	if (IsValid(BuildCamera)) BuildCamera->SetLot(GetActorTransform(), LotHalfExtent());

	// The lot's edge, faintly, so the player can see how far they may build.
	const FLinearColor Edge = RemnantLook;
	const float W = LotCells.X * CellCm, D = LotCells.Y * CellCm;
	AddBlock(Edge, FVector(-W * 0.5f, -D * 0.5f, 0.f), FVector(W * 0.5f, -D * 0.5f + 6.f, 4.f), 0.f);
	AddBlock(Edge, FVector(-W * 0.5f, D * 0.5f - 6.f, 0.f), FVector(W * 0.5f, D * 0.5f, 4.f), 0.f);
	AddBlock(Edge, FVector(-W * 0.5f, -D * 0.5f, 0.f), FVector(-W * 0.5f + 6.f, D * 0.5f, 4.f), 0.f);
	AddBlock(Edge, FVector(W * 0.5f - 6.f, -D * 0.5f, 0.f), FVector(W * 0.5f, D * 0.5f, 4.f), 0.f);

	const bool bKit = CVarKitMeshes.GetValueOnGameThread() != 0 && FIHBuildKit::Get().Num() > 0;
	const TArray<FIHBuildPieceView> Pieces = BuildOwner->GetPieces(BuildingId);

	// The top floor (for the roof), and where furniture on kit meshes stands:
	// a room's slab, the basement's slab, else the floor's own level.
	int32 TopFloor = -2;
	TMap<FIntVector, float> FloorTops;
	for (const FIHBuildPieceView& P : Pieces)
	{
		const bool bRoom = P.Category == EIHBuildCategory::Room || P.Category == EIHBuildCategory::UpperRoom;
		if (!P.bRemnant && bRoom) TopFloor = FMath::Max(TopFloor, P.Floor);
		if (!bRoom && P.Category != EIHBuildCategory::Basement) continue;
		float Top = StoreyBaseZ(P.Floor) + (P.Floor == 0 ? 1.f : 0.f); // ground floor sits 1 cm proud of the plinth
		if (P.Category == EIHBuildCategory::Basement)
		{
			const TArray<FString> Ids = KitModuleIds(P.KitModule);
			const FIHBuildKitModule* M = Ids.Num() > 0 ? FIHBuildKit::Get().Find(Ids[0]) : nullptr;
			if (M && M->GradeZ > 0.f) Top = -M->GradeZ + BasementSlabCm; // the basement hangs from grade
		}
		const bool bTurned = (P.Rotation & 1) != 0;
		const int32 Pw = bTurned ? P.Size.Y : P.Size.X, Pd = bTurned ? P.Size.X : P.Size.Y;
		for (int32 Dx = 0; Dx < Pw; ++Dx)
		{
			for (int32 Dy = 0; Dy < Pd; ++Dy)
			{
				FloorTops.Add(FIntVector(P.X + Dx, P.Y + Dy, P.Floor), Top);
			}
		}
	}

	for (const FIHBuildPieceView& P : Pieces)
	{
		if (P.Category == EIHBuildCategory::Surface) continue; // tints, drawn by the kit later
		if (P.Category == EIHBuildCategory::Roof) continue;    // drawn once over the top floor below
		FVector Min, Max;
		if (bKit && DrawKitPiece(P, FloorTops, Min, Max))
		{
			// The mesh shows the piece and its Wear; what it can't show is an outline.
			if (P.bRemnant) AddOutline(RemnantLook, Min, Max, OutlineBarCm);
			else if (P.bUnderConstruction) AddOutline(ScaffoldLook, Min, Max, ScaffoldBarCm);
			else if (P.bBuiltByPastSelf) AddOutline(IHColors::EchoAmber, Min, Max, OutlineBarCm); // only the player sees this
			continue;
		}
		PieceBox(P, Min, Max);
		FLinearColor Look = LookFor(P.Category);
		if (P.bRemnant) Look = RemnantLook;
		else if (P.bUnderConstruction) Look = ScaffoldLook;
		else if (P.bBuiltByPastSelf) Look = IHColors::EchoAmber; // only the player sees this
		AddBlock(Look, Min, Max, P.Wear);
	}
	// Roof: over every room on the top floor, lifted out of the way while building.
	for (const FIHBuildPieceView& P : Pieces)
	{
		if (P.Category != EIHBuildCategory::Roof || P.bRemnant) continue;
		for (const FIHBuildPieceView& R : Pieces)
		{
			if (R.bRemnant || R.Floor != TopFloor) continue;
			if (R.Category != EIHBuildCategory::Room && R.Category != EIHBuildCategory::UpperRoom) continue;
			if (bKit && DrawKitRoof(P, R, TopFloor)) continue;
			const FVector C = CellMin(R.X, R.Y, R.Floor + 1) + FVector(0.f, 0.f, RoofLiftCm);
			AddBlock(LookFor(EIHBuildCategory::Roof), C, C + FVector(CellCm, CellCm, 12.f), P.Wear);
		}
	}
}

// --- kit meshes (BLD-04) ----------------------------------------------------------
//
// Plan space: cells from the lot's street-side corner, +X along the street,
// +Y away from it (CellMin). Module space (Data/World/kit.json): X out of the
// front, Y along it, pivot bottom-left-back. A module turned by Q quarter
// turns (yaw Q * 90) has its front along (1,0), (0,1), (-1,0), (0,-1) for
// Q = 0..3. Placement puts the pivot on the corner of the piece's footprint
// that is at the back and on the left, so the mesh covers the footprint.
//
// - Footprint pieces (rooms, basement, stairs, porch, pool, paving, garden,
//   trees) and furniture: plan rotation 0 faces the street (Q 3, like the
//   building kit's facade row), each rotation turns a quarter more. Catalog
//   w runs along module Y, d along module X (kit_build.json), so the
//   footprint is the same box PieceBox() spans. Furniture backs onto the
//   footprint's back edge.
// - Edge pieces (wall, door, window, fence, hedge, garden wall): centred on
//   their cell edge, front facing out of the cell (N Q1, E Q0, S Q3, W Q2),
//   module X = thickness.
// - Z: the floor's level; below-grade modules at grade - grade_z (basement
//   from floor 0's level, pool from its own); furniture on the slab under it.
// - Composites ("A+B"): the first module is the main mesh; the others go at
//   the same transform, except SM_Plinth_*, a foundation, which goes under it.
// - Scaled only along axes the kit promises to match the catalog (Y always;
//   X for kit_build.json modules that aren't edge or wall mounted), and only
//   when off by more than 1 cm (logged once per mesh).

bool AIHBuildPreview::DrawKitPiece(const FIHBuildPieceView& P, const TMap<FIntVector, float>& FloorTops, FVector& Min, FVector& Max)
{
	const TArray<FString> Ids = KitModuleIds(P.KitModule);
	if (Ids.Num() == 0) return false;
	const FIHBuildKit& Kit = FIHBuildKit::Get();
	// kit_build.json _remnant_rule: remnants, and pieces at ruin or empty_lot, use the remnant mesh where there is one.
	const bool bRemnantLook = P.bRemnant || P.WearStage == RuinStage || P.WearStage == EmptyLotStage;
	auto Pick = [this, &Kit, &P, bRemnantLook](const FString& Id, FIHBuildKitMesh& Out) -> UStaticMesh*
	{
		if (bRemnantLook && Kit.Resolve(Id, P.Piece, true, Out))
		{
			if (UStaticMesh* Found = LoadKitMesh(Out.MeshName)) return Found;
		}
		if (!Kit.Resolve(Id, P.Piece, false, Out))
		{
			WarnOnce(Id, FString::Printf(TEXT("%s (piece %s) isn't in Data/World/kit.json; drawing a block."), *Id, *P.Piece));
			return nullptr;
		}
		return LoadKitMesh(Out.MeshName);
	};

	FIHBuildKitMesh Main;
	UStaticMesh* MainMesh = Pick(Ids[0], Main);
	if (!MainMesh) return false;
	const FIHBuildKitModule& Mod = *Main.Module;

	const bool bTurned = (P.Rotation & 1) != 0;
	const int32 Pw = bTurned ? P.Size.Y : P.Size.X;
	const int32 Pd = bTurned ? P.Size.X : P.Size.Y;
	const FVector C = CellMin(P.X, P.Y, P.Floor);
	FVector BoxMin, BoxMax;
	float BaseZ = P.Floor * StoreyCm;
	int32 Turns = FacingTurns(P.Rotation);
	bool bEdge = false;
	switch (P.Category)
	{
	case EIHBuildCategory::Wall:
	case EIHBuildCategory::Door:
	case EIHBuildCategory::Window:
	case EIHBuildCategory::Fence:
	{
		bEdge = true;
		if (P.Category != EIHBuildCategory::Fence) BaseZ = StoreyBaseZ(P.Floor); // fences stand on grade
		const float T = Main.Size.X * 0.5f;
		switch (P.Side)
		{
		case EIHBuildSide::N: Turns = 1; BoxMin = C + FVector(0.f, CellCm - T, 0.f); BoxMax = C + FVector(CellCm, CellCm + T, 0.f); break;
		case EIHBuildSide::E: Turns = 0; BoxMin = C + FVector(CellCm - T, 0.f, 0.f); BoxMax = C + FVector(CellCm + T, CellCm, 0.f); break;
		case EIHBuildSide::W: Turns = 2; BoxMin = C + FVector(-T, 0.f, 0.f); BoxMax = C + FVector(T, CellCm, 0.f); break;
		default: Turns = 3; BoxMin = C + FVector(0.f, -T, 0.f); BoxMax = C + FVector(CellCm, T, 0.f); break;
		}
		break;
	}
	case EIHBuildCategory::Furniture:
	{
		// Furniture X/Y are 50 cm units from the lot corner, 6 to a cell.
		BoxMin = FVector(-LotCells.X * CellCm * 0.5f + P.X * SubCm, -LotCells.Y * CellCm * 0.5f + P.Y * SubCm, 0.f);
		BoxMax = BoxMin + FVector(Pw * SubCm, Pd * SubCm, 0.f);
		const int32 PerCell = FMath::RoundToInt(CellCm / SubCm);
		const float* Top = FloorTops.Find(FIntVector(FMath::DivideAndRoundDown(P.X, PerCell), FMath::DivideAndRoundDown(P.Y, PerCell), P.Floor));
		BaseZ = Top ? *Top : P.Floor * StoreyCm;
		if (Mod.Mount == EIHBuildKitMount::Wall && Main.Size.Z < WallHangBelowCm) BaseZ += WallHangCm;
		break;
	}
	default:
	{
		BoxMin = C;
		BoxMax = C + FVector(Pw * CellCm, Pd * CellCm, 0.f);
		if (P.Category == EIHBuildCategory::Stairs || P.Category == EIHBuildCategory::UpperRoom) BaseZ = StoreyBaseZ(P.Floor);
		if (Mod.GradeZ > 0.f)
		{
			const float Grade = P.Floor < 0 ? 0.f : P.Floor * StoreyCm; // a basement hangs from floor 0's level
			BaseZ = Grade - Mod.GradeZ;
		}
		break;
	}
	}

	const bool bComposite = Ids.Num() > 1;
	FBox Placed(ForceInit);
	for (int32 i = 0; i < Ids.Num(); ++i)
	{
		FIHBuildKitMesh Part = Main;
		UStaticMesh* PartMesh = MainMesh;
		if (i > 0)
		{
			PartMesh = Pick(Ids[i], Part);
			if (!PartMesh) continue; // a missing extra is left out; the main mesh still stands
		}
		const FIHBuildKitModule& PartMod = *Part.Module;
		const bool bFitX = !bEdge && PartMod.bCatalogSized && PartMod.Mount == EIHBuildKitMount::None;
		// Y only where the kit promises it matches the catalog (catalog-sized or edge/wall mounted),
		// so small props like a 30 cm mailbox on a 50 cm unit aren't stretched.
		const bool bFitY = PartMod.bCatalogSized || PartMod.Mount != EIHBuildKitMount::None;
		// Rooms (World's BuildingKit.md "Floors"): the plinth stands on grade (0..40) on the
		// ground storey; the 20 cm floor goes at plinth - 19 there (1 cm proud, inside the
		// plinth), and at storey base - 20 upstairs, so its top is the walking level.
		float Z = BaseZ;
		if (PartMod.Id.StartsWith(TEXT("SM_Plinth")))
		{
			Z = P.Floor <= 0 ? 0.f : StoreyBaseZ(P.Floor) - PlinthCm;
		}
		else if (PartMod.Id.StartsWith(TEXT("SM_Floor")))
		{
			Z = P.Floor == 0 ? PlinthCm - (RoomSlabCm - 1.f) : StoreyBaseZ(P.Floor) - RoomSlabCm;
		}
		(void)bComposite;
		Placed += AddKitInstance(PartMesh, Part.Size, Turns, BoxMin, BoxMax, Z, bFitX, bFitY, P.Wear, Part.MeshName, PartMod.bCentrePivot);
	}
	if (!Placed.IsValid) return false;
	Min = Placed.Min;
	Max = Placed.Max;
	return true;
}

bool AIHBuildPreview::DrawKitRoof(const FIHBuildPieceView& Roof, const FIHBuildPieceView& Room, int32 TopFloor)
{
	const TArray<FString> Ids = KitModuleIds(Roof.KitModule);
	if (Ids.Num() == 0) return false;
	FIHBuildKitMesh M;
	if (!FIHBuildKit::Get().Resolve(Ids[0], Roof.Piece, false, M))
	{
		WarnOnce(Ids[0], FString::Printf(TEXT("%s (piece %s) isn't in Data/World/kit.json; drawing a block."), *Ids[0], *Roof.Piece));
		return false;
	}
	UStaticMesh* RoofMesh = LoadKitMesh(M.MeshName);
	if (!RoofMesh) return false;
	const FVector C = CellMin(Room.X, Room.Y, TopFloor + 1);
	AddKitInstance(RoofMesh, M.Size, FacingTurns(Roof.Rotation), C, C + FVector(CellCm, CellCm, 0.f), StoreyBaseZ(TopFloor + 1) + RoofLiftCm,
		false, true, Roof.Wear, M.MeshName);
	return true;
}

UStaticMesh* AIHBuildPreview::LoadKitMesh(const FString& MeshName)
{
	const FName Key(*MeshName);
	if (const TObjectPtr<UStaticMesh>* Cached = KitMeshCache.Find(Key))
	{
		return Cached->Get();
	}
	// Synchronous, once per mesh per build mode: a lot uses a few dozen small meshes.
	// NoWarn | Quiet: a mesh World art hasn't imported yet is one warning below, not a log flood.
	const FString Path = FIHBuildKit::MeshObjectPath(MeshName);
	UStaticMesh* Loaded = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	KitMeshCache.Add(Key, Loaded);
	if (!Loaded)
	{
		WarnOnce(MeshName, FString::Printf(TEXT("%s isn't imported (%s); drawing a block."), *Path,
			MeshName.StartsWith(TEXT("SM_INT_")) ? TEXT("Interiors: Game/Scripts/ith_int_props.py") : TEXT("run SourceArt/World/Editor/ith_import_kit.py")));
	}
	return Loaded;
}

UInstancedStaticMeshComponent* AIHBuildPreview::KitGroup(UStaticMesh* Mesh)
{
	for (int32 i = 0; i < KitGroupMeshes.Num(); ++i)
	{
		if (KitGroupMeshes[i] == Mesh) return KitGroups[i];
	}
	UInstancedStaticMeshComponent* G = NewObject<UInstancedStaticMeshComponent>(this);
	G->SetupAttachment(Root);
	G->SetStaticMesh(Mesh); // keeps the mesh's MI_ITH_<Slot> materials
	G->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	G->SetNumCustomDataFloats(1); // Wear, for kit materials
	G->RegisterComponent();
	KitGroups.Add(G);
	KitGroupMeshes.Add(Mesh);
	return G;
}

FBox AIHBuildPreview::AddKitInstance(UStaticMesh* Mesh, const FVector& ModuleSize, int32 QuarterTurns, const FVector& BoxMin,
                                     const FVector& BoxMax, float BaseZ, bool bFitX, bool bFitY, float Wear, const FString& MeshName,
                                     bool bCentrePivot)
{
	static const int32 FrontX[4] = {1, 0, -1, 0};
	static const int32 FrontY[4] = {0, 1, 0, -1};
	const int32 Q = (QuarterTurns % 4 + 4) % 4;
	const int32 Fx = FrontX[Q], Fy = FrontY[Q]; // module +X in plan space
	const int32 Rx = -Fy, Ry = Fx;              // module +Y in plan space
	const float AlongFront = Fx != 0 ? BoxMax.X - BoxMin.X : BoxMax.Y - BoxMin.Y;
	const float AlongSide = Rx != 0 ? BoxMax.X - BoxMin.X : BoxMax.Y - BoxMin.Y;
	FVector Scale(1.f, 1.f, 1.f);
	if (bFitX && ModuleSize.X > 1.f && FMath::Abs(ModuleSize.X - AlongFront) > SizeToleranceCm) Scale.X = AlongFront / ModuleSize.X;
	if (bFitY && ModuleSize.Y > 1.f && FMath::Abs(ModuleSize.Y - AlongSide) > SizeToleranceCm) Scale.Y = AlongSide / ModuleSize.Y;
	if (Scale.X != 1.f || Scale.Y != 1.f)
	{
		WarnOnce(MeshName + TEXT("#scale"), FString::Printf(TEXT("%s is %.0f x %.0f cm but its plan footprint is %.0f x %.0f; scaled to fit."),
			*MeshName, ModuleSize.X, ModuleSize.Y, AlongFront, AlongSide));
	}
	if (bCentrePivot)
	{
		// Interiors' props: pivot at the footprint centre, base at z 0. Stand it
		// in the middle of its catalog footprint (never stretched: bFit* are off).
		const FVector Centre((BoxMin.X + BoxMax.X) * 0.5, (BoxMin.Y + BoxMax.Y) * 0.5, BaseZ);
		const FTransform C(FRotator(0.f, Q * 90.f, 0.f), Centre, Scale);
		UInstancedStaticMeshComponent* CG = KitGroup(Mesh);
		const int32 CIndex = CG->AddInstance(C);
		CG->SetCustomDataValue(CIndex, 0, Wear, true);
		const FVector Half(ModuleSize.X * 0.5, ModuleSize.Y * 0.5, 0.0);
		return FBox(-Half, FVector(Half.X, Half.Y, ModuleSize.Z)).TransformBy(C);
	}
	// Pivot (bottom-left-back) on the footprint corner at the back and on the left.
	const float PivotX = (Fx + Rx) > 0 ? BoxMin.X : BoxMax.X;
	const float PivotY = (Fy + Ry) > 0 ? BoxMin.Y : BoxMax.Y;
	const FTransform T(FRotator(0.f, Q * 90.f, 0.f), FVector(PivotX, PivotY, BaseZ), Scale);
	UInstancedStaticMeshComponent* G = KitGroup(Mesh);
	const int32 Index = G->AddInstance(T);
	G->SetCustomDataValue(Index, 0, Wear, true);
	return FBox(FVector::ZeroVector, ModuleSize).TransformBy(T);
}

void AIHBuildPreview::AddOutline(const FLinearColor& Color, const FVector& Min, const FVector& Max, float Thickness)
{
	// The box's twelve edges as thin bars (the mesh inside stays visible).
	const float H = Thickness * 0.5f;
	const double Xs[2] = {Min.X, Max.X};
	const double Ys[2] = {Min.Y, Max.Y};
	const double Zs[2] = {Min.Z, Max.Z};
	for (int32 i = 0; i < 2; ++i)
	{
		for (int32 j = 0; j < 2; ++j)
		{
			AddBlock(Color, FVector(Min.X - H, Ys[i] - H, Zs[j] - H), FVector(Max.X + H, Ys[i] + H, Zs[j] + H), 0.f);
			AddBlock(Color, FVector(Xs[i] - H, Min.Y - H, Zs[j] - H), FVector(Xs[i] + H, Max.Y + H, Zs[j] + H), 0.f);
			AddBlock(Color, FVector(Xs[i] - H, Ys[j] - H, Min.Z - H), FVector(Xs[i] + H, Ys[j] + H, Max.Z + H), 0.f);
		}
	}
}

void AIHBuildPreview::SetTool(const FString& Piece)
{
	bPickingToMove = false;
	CursorAction.bMove = false;
	CursorAction.PieceUid = 0;
	CursorAction.bDemolish = false;
	CursorAction.Piece = Piece;
	RefreshCursor();
}

void AIHBuildPreview::SetMoveTool()
{
	// Picking reuses the demolish tool's "piece under the cursor".
	bPickingToMove = true;
	CursorAction.bMove = false;
	CursorAction.bDemolish = true;
	CursorAction.Piece.Reset();
	RefreshCursor();
}

void AIHBuildPreview::SetDemolishTool()
{
	bPickingToMove = false;
	CursorAction.bMove = false;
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
	// The camera's focus rises or sinks to the storey being worked on.
	if (IsValid(BuildCamera)) BuildCamera->SetFloorHeight(StoreyBaseZ(WorkingFloor));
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

	if (bPickingToMove)
	{
		// Can this piece be picked up? Ask for a move onto its own spot.
		FIHBuildAction Probe;
		Probe.bMove = true;
		Probe.PieceUid = CursorAction.PieceUid;
		Probe.Piece = Shape.Piece;
		Probe.X = Shape.X;
		Probe.Y = Shape.Y;
		Probe.Floor = Shape.Floor;
		Probe.Side = Shape.Side;
		Probe.Rotation = Shape.Rotation;
		CursorVerdict = BuildOwner->CheckAction(Probe);
	}
	else
	{
		CursorVerdict = BuildOwner->CheckAction(CursorAction);
	}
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
	if (bPickingToMove)
	{
		// Pick up the piece under the cursor, if it can move.
		const FIHBuildVerdict Pick = CursorVerdict;
		if (!Pick.bOk || CursorAction.PieceUid <= 0) return Pick;
		for (const FIHBuildPieceView& P : BuildOwner->GetPieces(BuildingId))
		{
			if (P.Uid != CursorAction.PieceUid) continue;
			bPickingToMove = false;
			CursorAction.bDemolish = false;
			CursorAction.bMove = true;
			CursorAction.Piece = P.Piece;
			CursorAction.Rotation = P.Rotation;
			CursorAction.Mark.Reset();
			RefreshCursor();
			return Pick;
		}
		return Pick;
	}
	const FIHBuildVerdict V = BuildOwner->DoAction(CursorAction);
	if (V.bOk && CursorAction.bMove)
	{
		SetMoveTool(); // put down: back to picking
		return V;
	}
	RefreshCursor();
	return V;
}
