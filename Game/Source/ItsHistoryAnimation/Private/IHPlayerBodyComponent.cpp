// It's History, a game by Apoth/TP. Animation studio (ANM-10, first playable).
// *** UNTESTED IN UE until the PC builds it.
#include "IHPlayerBodyComponent.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/Skeleton.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/IConsoleManager.h"
#include "IHAnimRouterComponent.h"
#include "IHCharacter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "IHLocoAnimInstance.h"
#include "IHLocomotionComponent.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogIHAnimBody, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarIHAnimBody(
	TEXT("ih.anim.body"), 1,
	TEXT("First-playable body (ANM-10): GASP's UEFN mannequin with idle/walk/run on the character. 0 off, 1 the player (default), 2 everyone."),
	ECVF_Default);
TAutoConsoleVariable<FString> CVarIdle(TEXT("ih.anim.body.idle"), TEXT(""), TEXT("Object path of the idle loop (empty: found by name)."), ECVF_Default);
TAutoConsoleVariable<FString> CVarWalk(TEXT("ih.anim.body.walk"), TEXT(""), TEXT("Object path of the walk loop (empty: found by name)."), ECVF_Default);
TAutoConsoleVariable<FString> CVarRun(TEXT("ih.anim.body.run"), TEXT(""), TEXT("Object path of the run loop (empty: found by name)."), ECVF_Default);
TAutoConsoleVariable<float> CVarWalkRef(TEXT("ih.anim.body.walkspeed"), 160.f, TEXT("cm/s at which the walk loop plays at rate 1."), ECVF_Default);
TAutoConsoleVariable<float> CVarRunRef(TEXT("ih.anim.body.runspeed"), 450.f, TEXT("cm/s at which the run loop plays at rate 1."), ECVF_Default);

const TCHAR* const kMesh = TEXT("/Game/ItsHistory/Animation/GASP/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin.SKM_UEFN_Mannequin");
const TCHAR* const kAnimRoot = TEXT("/Game/ItsHistory/Animation/GASP/Characters/UEFN_Mannequin/Animations");

bool GWarned = false;  // once per process

// ANM-13 umbrella from engine basic shapes (100 cm unit meshes, pivot at the centre):
// a thin shaft rising from the hand and a shallow dark canopy over the head.
const TCHAR* const kCylinder = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
const TCHAR* const kCone = TEXT("/Engine/BasicShapes/Cone.Cone");
const TCHAR* const kShapeMaterial = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");
const FName kHandSocket(TEXT("hand_r"));
const FName kUmbrella(TEXT("umbrella"));

enum class EKind { Idle, Walk, Run };

// Name score for a GASP clip (e.g. M_Neutral_Walk_Loop_F): <0 = not this kind.
float Score(const FString& Name, EKind Kind)
{
	TArray<FString> Tokens;
	Name.ParseIntoArray(Tokens, TEXT("_"));
	auto Has = [&Tokens](const TCHAR* T) { return Tokens.ContainsByPredicate([T](const FString& S) { return S.Equals(T, ESearchCase::IgnoreCase); }); };
	static const TCHAR* const Banned[] = {
		TEXT("B"), TEXT("L"), TEXT("R"), TEXT("LL"), TEXT("RR"), TEXT("BL"), TEXT("BR"), TEXT("FL"), TEXT("FR"),
		TEXT("Slope"), TEXT("Slopes"), TEXT("Crouch"), TEXT("Strafe"), TEXT("Start"), TEXT("Stop"), TEXT("Pivot"),
		TEXT("Turn"), TEXT("Lean"), TEXT("Leans"), TEXT("Circle"), TEXT("Stairs"), TEXT("Arc"), TEXT("Spin"),
		TEXT("Plant"), TEXT("Jump"), TEXT("Fall"), TEXT("Land"), TEXT("AO"), TEXT("Additive"), TEXT("Ragdoll"),
		TEXT("Look"), TEXT("Break"), TEXT("Injured"), TEXT("Sprint"), TEXT("To"), TEXT("Trans"), TEXT("Pose")};
	for (const TCHAR* B : Banned)
		if (Has(B)) return -1.f;
	float S = 0.f;
	switch (Kind)
	{
	case EKind::Idle:
		if (!Has(TEXT("Idle"))) return -1.f;
		if (Has(TEXT("Walk")) || Has(TEXT("Run"))) return -1.f;
		S += Has(TEXT("Loop")) ? 5.f : 0.f;
		S += Has(TEXT("Stand")) ? 3.f : 0.f;
		break;
	case EKind::Walk:
	case EKind::Run:
		if (!Has(Kind == EKind::Walk ? TEXT("Walk") : TEXT("Run")) || !Has(TEXT("Loop"))) return -1.f;
		S += Has(TEXT("F")) ? 5.f : 0.f;
		break;
	}
	S += Has(TEXT("Neutral")) ? 2.f : 0.f;
	S += Has(TEXT("Relaxed")) ? 1.f : 0.f;
	return S - 0.01f * Name.Len();  // shortest = plainest
}

UAnimSequenceBase* FindClip(EKind Kind, const FString& Override, const USkeleton* Skeleton, const TArray<FAssetData>& Pool)
{
	if (!Override.IsEmpty())
	{
		UAnimSequenceBase* Seq = LoadObject<UAnimSequenceBase>(nullptr, *Override);
		if (Seq && Seq->GetSkeleton() == Skeleton) return Seq;
		UE_LOG(LogIHAnimBody, Warning, TEXT("ih.anim.body: override %s %s; finding one by name"), *Override,
			Seq ? TEXT("is on another skeleton") : TEXT("not found"));
	}
	TArray<TPair<float, FSoftObjectPath>> Ranked;
	for (const FAssetData& A : Pool)
	{
		const float S = Score(A.AssetName.ToString(), Kind);
		if (S >= 0.f) Ranked.Emplace(S, A.GetSoftObjectPath());
	}
	Ranked.Sort([](const TPair<float, FSoftObjectPath>& X, const TPair<float, FSoftObjectPath>& Y) { return X.Key > Y.Key; });
	for (int32 i = 0; i < Ranked.Num() && i < 4; ++i)
	{
		UAnimSequenceBase* Seq = Cast<UAnimSequenceBase>(Ranked[i].Value.TryLoad());
		if (Seq && Seq->GetSkeleton() == Skeleton) return Seq;
	}
	return nullptr;
}

bool IsPeg(const UStaticMeshComponent* C)
{
	const FName N = C->GetFName();
	return N == TEXT("Body") || N == TEXT("Head") || N == TEXT("Hair");
}
}  // namespace

UIHPlayerBodyComponent::UIHPlayerBodyComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickInterval = 0.2f;  // who is the player, and the cvars
}

UIHPlayerBodyComponent* UIHPlayerBodyComponent::EnsureOn(AIHCharacter* Character)
{
	if (!Character) return nullptr;
	if (UIHPlayerBodyComponent* Existing = Character->FindComponentByClass<UIHPlayerBodyComponent>()) return Existing;
	UIHPlayerBodyComponent* C = NewObject<UIHPlayerBodyComponent>(Character, TEXT("IHPlayerBody"));
	C->RegisterComponent();
	return C;
}

FString UIHPlayerBodyComponent::DescribeClips() const
{
	return FString::Printf(TEXT("idle %s, walk %s, run %s"), *GetNameSafe(IdleClip), *GetNameSafe(WalkClip), *GetNameSafe(RunClip));
}

bool UIHPlayerBodyComponent::Wanted() const
{
	const int32 Mode = CVarIHAnimBody.GetValueOnGameThread();
	if (Mode <= 0 || UIHLocomotionComponent::IsEnabledByCVar()) return false;
	const AIHCharacter* Owner = Cast<AIHCharacter>(GetOwner());
	if (!Owner) return false;
	if (const UIHLocomotionComponent* Loco = Owner->FindComponentByClass<UIHLocomotionComponent>())
	{
		if (Loco->IsDriving()) return false;
	}
	return Mode >= 2 || Owner->GetPersonView().bIsPlayer;
}

void UIHPlayerBodyComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const bool bWant = Wanted();
	if (bWant && !bShowing && !bFailed)
	{
		if (!Show()) bFailed = true;
	}
	else if (!bWant && bShowing)
	{
		Hide();
	}
	if (!bWant) bFailed = false;  // retry after a toggle
	if (bShowing)
	{
		if (UIHLocoAnimInstance* Anim = Cast<UIHLocoAnimInstance>(Cast<AIHCharacter>(GetOwner())->GetMesh()->GetAnimInstance()))
		{
			Anim->WalkRefSpeed = CVarWalkRef.GetValueOnGameThread();
			Anim->RunRefSpeed = CVarRunRef.GetValueOnGameThread();
		}
		UpdateProp();
	}
}

void UIHPlayerBodyComponent::UpdateProp()
{
	AIHCharacter* Owner = Cast<AIHCharacter>(GetOwner());
	const UIHAnimRouterComponent* Router = Owner ? Owner->FindComponentByClass<UIHAnimRouterComponent>() : nullptr;
	const bool bWant = Router && Router->GetHeldProp() == kUmbrella;
	if (!bWant)
	{
		RemoveProp();
		return;
	}
	// The hand that is actually drawn: Characters' age body (UIHAgeBodyComponent) hides the
	// mesh and draws a reshaped poseable copy with child proportions; follow that one.
	USceneComponent* Hand = nullptr;
	TInlineComponentArray<UPoseableMeshComponent*> Copies(Owner);
	for (UPoseableMeshComponent* P : Copies)
	{
		if (P && P->IsVisible() && P->DoesSocketExist(kHandSocket)) { Hand = P; break; }
	}
	USkeletalMeshComponent* Body = Owner->GetMesh();
	if (!Hand && Body && Body->IsVisible() && Body->DoesSocketExist(kHandSocket)) Hand = Body;
	if (!Hand)
	{
		RemoveProp();  // no visible hand: no floating umbrella
		return;
	}
	if (PropRoot)
	{
		if (PropRoot->GetAttachParent() != Hand) PropRoot->AttachToComponent(Hand, FAttachmentTransformRules::SnapToTargetIncludingScale, kHandSocket);
		PropRoot->SetUsingAbsoluteRotation(true);
		PropRoot->SetWorldRotation(FRotator::ZeroRotator);
		return;
	}
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, kCylinder);
	UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, kCone);
	if (!Cylinder || !Cone) return;

	PropRoot = NewObject<USceneComponent>(Owner);  // unnamed: a re-shown umbrella never clashes with one awaiting GC
	PropRoot->SetupAttachment(Hand, kHandSocket);
	PropRoot->SetUsingAbsoluteRotation(true);  // stays upright whatever the hand does
	PropRoot->RegisterComponent();
	PropRoot->SetWorldRotation(FRotator::ZeroRotator);

	UMaterialInstanceDynamic* Mat = nullptr;
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, kShapeMaterial))
	{
		Mat = UMaterialInstanceDynamic::Create(Base, PropRoot);
		Mat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.05f, 0.07f, 0.12f));  // dark navy
	}
	auto Part = [&](UStaticMesh* Mesh, const FVector& Loc, const FVector& Scale)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
		C->SetStaticMesh(Mesh);
		C->SetupAttachment(PropRoot);
		C->SetRelativeLocation(Loc);
		C->SetRelativeScale3D(Scale);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(true);
		if (Mat) C->SetMaterial(0, Mat);
		C->RegisterComponent();
		PropParts.Add(C);
	};
	// Shaft 85 cm from just below the hand; canopy 100 cm wide, 30 cm deep, over it.
	Part(Cylinder, FVector(0.f, 0.f, 37.f), FVector(0.025f, 0.025f, 0.85f));
	Part(Cone, FVector(0.f, 0.f, 82.f), FVector(1.f, 1.f, 0.3f));
}

void UIHPlayerBodyComponent::RemoveProp()
{
	for (UStaticMeshComponent* C : PropParts)
	{
		if (C) C->DestroyComponent();
	}
	PropParts.Reset();
	if (PropRoot) PropRoot->DestroyComponent();
	PropRoot = nullptr;
}

void UIHPlayerBodyComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (bShowing) Hide();
	Super::EndPlay(Reason);
}

bool UIHPlayerBodyComponent::Show()
{
	AIHCharacter* Owner = Cast<AIHCharacter>(GetOwner());
	USkeletalMeshComponent* Body = Owner ? Owner->GetMesh() : nullptr;
	if (!Body) return false;

	USkeletalMesh* Mesh = Body->GetSkeletalMeshAsset();
	const bool bAssign = Mesh == nullptr;
	if (bAssign) Mesh = LoadObject<USkeletalMesh>(nullptr, kMesh);
	const USkeleton* Skeleton = Mesh ? Mesh->GetSkeleton() : nullptr;
	if (!Skeleton)
	{
		if (!GWarned) UE_LOG(LogIHAnimBody, Warning, TEXT("ih.anim.body: no mesh (%s): keeping the pegs"), kMesh);
		GWarned = true;
		return false;
	}

	if (!IdleClip && !WalkClip)
	{
		TArray<FAssetData> Pool;
		IAssetRegistry& AR = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		FARFilter Filter;
		Filter.PackagePaths.Add(FName(kAnimRoot));
		Filter.bRecursivePaths = true;
		Filter.ClassPaths.Add(UAnimSequence::StaticClass()->GetClassPathName());
		AR.GetAssets(Filter, Pool);
		IdleClip = FindClip(EKind::Idle, CVarIdle.GetValueOnGameThread(), Skeleton, Pool);
		WalkClip = FindClip(EKind::Walk, CVarWalk.GetValueOnGameThread(), Skeleton, Pool);
		RunClip = FindClip(EKind::Run, CVarRun.GetValueOnGameThread(), Skeleton, Pool);
		UE_LOG(LogIHAnimBody, Log, TEXT("ih.anim.body: %d clips under %s; %s"), Pool.Num(), kAnimRoot, *DescribeClips());
	}
	if (!IdleClip && !WalkClip)
	{
		if (!GWarned) UE_LOG(LogIHAnimBody, Warning, TEXT("ih.anim.body: no idle or walk loop for %s: keeping the pegs"), *GetNameSafe(Skeleton));
		GWarned = true;
		return false;
	}

	if (bAssign)
	{
		Body->SetSkeletalMeshAsset(Mesh);
		// ACharacter's mesh sits at the capsule centre: feet on the capsule bottom, face +X
		// (the mannequin faces +Y), sized to the peg figure's height (the actor scale does the rest).
		const UCapsuleComponent* Capsule = Owner->GetCapsuleComponent();
		const float Half = Capsule ? Capsule->GetUnscaledCapsuleHalfHeight() : 85.f;
		const float MeshHeight = FMath::Max(float(Mesh->GetImportedBounds().BoxExtent.Z) * 2.f, 50.f);
		const float S = FMath::Clamp(2.f * Half / MeshHeight, 0.5f, 1.5f);
		Body->SetRelativeTransform(FTransform(FRotator(0.f, -90.f, 0.f), FVector(0.f, 0.f, -Half), FVector(S)));
		Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		bAssignedMesh = true;
	}
	Body->SetVisibility(true);
	Body->SetAnimInstanceClass(UIHLocoAnimInstance::StaticClass());
	UIHLocoAnimInstance* Anim = Cast<UIHLocoAnimInstance>(Body->GetAnimInstance());
	if (!Anim)
	{
		if (!GWarned) UE_LOG(LogIHAnimBody, Warning, TEXT("ih.anim.body: anim instance did not start"));
		GWarned = true;
		Hide();
		return false;
	}
	Anim->SetClips(IdleClip, WalkClip, RunClip);
	Anim->WalkRefSpeed = CVarWalkRef.GetValueOnGameThread();
	Anim->RunRefSpeed = CVarRunRef.GetValueOnGameThread();

	HiddenPegs.Reset();
	if (Owner->bUsePlaceholder)
	{
		TInlineComponentArray<UStaticMeshComponent*> Parts(Owner);
		for (UStaticMeshComponent* P : Parts)
		{
			if (P && IsPeg(P) && P->IsVisible())
			{
				P->SetVisibility(false);
				HiddenPegs.Add(P);
			}
		}
	}
	bShowing = true;
	UE_LOG(LogIHAnimBody, Log, TEXT("%s: body on (%s)"), *GetNameSafe(Owner), *DescribeClips());
	return true;
}

void UIHPlayerBodyComponent::Hide()
{
	AIHCharacter* Owner = Cast<AIHCharacter>(GetOwner());
	// Motion Matching (ih.anim.mm turned on at runtime) may already have taken this body over:
	// then the mesh is its to restore, not ours.
	const UIHLocomotionComponent* Loco = Owner ? Owner->FindComponentByClass<UIHLocomotionComponent>() : nullptr;
	const bool bTakenOver = Loco && Loco->IsDriving();
	if (USkeletalMeshComponent* Body = (Owner && !bTakenOver) ? Owner->GetMesh() : nullptr)
	{
		if (Cast<UIHLocoAnimInstance>(Body->GetAnimInstance()))
		{
			Body->SetAnimInstanceClass(nullptr);
		}
		if (bAssignedMesh)
		{
			Body->SetSkeletalMeshAsset(nullptr);
			Body->SetRelativeTransform(FTransform::Identity);
		}
	}
	for (const TWeakObjectPtr<UStaticMeshComponent>& P : HiddenPegs)
	{
		if (UStaticMeshComponent* Part = P.Get(); Part && !bTakenOver) Part->SetVisibility(true);  // MM keeps them hidden
	}
	HiddenPegs.Reset();
	RemoveProp();
	bAssignedMesh = false;
	bShowing = false;
}
