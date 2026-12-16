// It's History, a game by Apoth/TP. Animation studio (ANM-03).
// *** UNTESTED IN UE until the PC builds it.
#include "IHLocomotionComponent.h"

#include "Animation/AnimInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "IHAnimRouterComponent.h"
#include "IHCharacter.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogIHAnimMM, Log, All);

namespace
{
void OnIHAnimMMChanged(IConsoleVariable* Var);

// Read by UIHLocomotionComponent's tick (at most once per tick) and once per router
// BeginPlay; turning it on at runtime adds the component through OnIHAnimMMChanged.
TAutoConsoleVariable<int32> CVarIHAnimMM(
	TEXT("ih.anim.mm"), 0,
	TEXT("1: Motion Matching locomotion (ANM-03): a hidden GASP mannequin drives each person's MetaHuman body. 0: off (default)."),
	FConsoleVariableDelegate::CreateStatic(&OnIHAnimMMChanged),
	ECVF_Default);

// Defaults: GASP as migrated by ith_anim_migrate.py, and our retarget AnimBP from
// ith_anim_mm_setup.py (SourceArt/Animation/Tools/tests/test_mm.py keeps these in step).
const TCHAR* const kDriverMesh = TEXT("/Game/ItsHistory/Animation/GASP/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin.SKM_UEFN_Mannequin");
// Our copy of GASP's driver AnimBP; GASP's original is the logged fallback when the copy is missing.
const TCHAR* const kDriverAnimClass = TEXT("/Game/ItsHistory/Animation/MM/ABP_IH_MM_Driver.ABP_IH_MM_Driver_C");
const TCHAR* const kGaspDriverAnimClass = TEXT("/Game/ItsHistory/Animation/GASP/Blueprints/SandboxCharacter_CMC_ABP.SandboxCharacter_CMC_ABP_C");
const TCHAR* const kBodyAnimClass = TEXT("/Game/ItsHistory/Animation/MM/ABP_IH_MM_MetaHumanRetarget.ABP_IH_MM_MetaHumanRetarget_C");
const TCHAR* const kBodyMesh = TEXT("/MetaHumanCharacter/Body/IdentityTemplate/SKM_Body.SKM_Body");

bool GWarnedMissing = false;  // log once per process, not once per person
bool GWarnedDriverFallback = false;

// AIHCharacter's wooden-peg placeholder parts (its default subobject names).
bool IsPlaceholderPart(const UStaticMeshComponent* C)
{
	const FName N = C->GetFName();
	return N == TEXT("Body") || N == TEXT("Head") || N == TEXT("Hair");
}

void OnIHAnimMMChanged(IConsoleVariable* Var)
{
	if (!Var || Var->GetInt() == 0) return;  // off: each component tears itself down on its next tick
	for (TObjectIterator<UIHAnimRouterComponent> It; It; ++It)
	{
		UIHAnimRouterComponent* R = *It;
		if (!IsValid(R) || R->IsTemplate() || !R->IsRegistered() || !R->HasBegunPlay()) continue;
		const UWorld* World = R->GetWorld();
		if (!World || !World->IsGameWorld()) continue;
		UIHLocomotionComponent::EnsureOn(Cast<AIHCharacter>(R->GetOwner()));
	}
}
}  // namespace

UIHLocomotionComponent::UIHLocomotionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickInterval = 0.1f;  // speed feed and the cvar check; the anim graphs tick themselves
	DriverMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(kDriverMesh));
	DriverAnimClass = TSoftClassPtr<UAnimInstance>(FSoftObjectPath(kDriverAnimClass));
	BodyAnimClass = TSoftClassPtr<UAnimInstance>(FSoftObjectPath(kBodyAnimClass));
	BodyMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(kBodyMesh));
}

bool UIHLocomotionComponent::IsEnabledByCVar()
{
	return CVarIHAnimMM.GetValueOnGameThread() != 0;
}

UIHLocomotionComponent* UIHLocomotionComponent::EnsureOn(AIHCharacter* Character)
{
	if (!Character) return nullptr;
	if (UIHLocomotionComponent* Existing = Character->FindComponentByClass<UIHLocomotionComponent>()) return Existing;
	UIHLocomotionComponent* Loco = NewObject<UIHLocomotionComponent>(Character, TEXT("IHLocomotion"));
	Loco->RegisterComponent();
	return Loco;
}

UIHAnimRouterComponent* UIHLocomotionComponent::Router() const
{
	const AActor* Owner = GetOwner();
	return Owner ? Owner->FindComponentByClass<UIHAnimRouterComponent>() : nullptr;
}

void UIHLocomotionComponent::SetAgeMotionFull(const FIHAgeMotion& Motion)
{
	if (UIHAnimRouterComponent* R = Router()) R->SetAgeMotionFull(Motion);
}

void UIHLocomotionComponent::SetAgeMotion(float WalkSpeedScale, float Stoop, float ArmSwing)
{
	if (UIHAnimRouterComponent* R = Router()) R->SetAgeMotion(WalkSpeedScale, Stoop, ArmSwing);
}

void UIHLocomotionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const bool bWant = bForceEnable || IsEnabledByCVar();  // the one cvar read per tick
	if (!bWant)
	{
		if (Driver) Teardown();
		bFailed = false;  // toggling the cvar retries
		return;
	}
	// An activity (ActivityAnim, played by the body's own AnimBP) or a montage owns the
	// body: give it back with its own AnimBP, and rebuild once it ends.
	const AIHCharacter* Owner = Cast<AIHCharacter>(GetOwner());
	bool bBusy = Owner && !Owner->ActivityAnim.IsNone();
	if (!bBusy && !Driver && Owner)
	{
		const USkeletalMeshComponent* Body = Owner->GetMesh();
		const UAnimInstance* BodyAnim = Body ? Body->GetAnimInstance() : nullptr;
		bBusy = BodyAnim && BodyAnim->IsAnyMontagePlaying();
	}
	if (bBusy)
	{
		if (Driver) Teardown();
		return;
	}
	if (!Driver && !bFailed && !Build()) bFailed = true;
	if (Driver) FeedSpeed();
}

void UIHLocomotionComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Driver) Teardown();
	Super::EndPlay(Reason);
}

bool UIHLocomotionComponent::Build()
{
	AIHCharacter* Owner = Cast<AIHCharacter>(GetOwner());
	USkeletalMeshComponent* Body = Owner ? Owner->GetMesh() : nullptr;
	if (!Body) return false;

	USkeletalMesh* DMesh = DriverMesh.LoadSynchronous();
	UClass* DClass = DriverAnimClass.LoadSynchronous();
	if (!DClass && DriverAnimClass.ToSoftObjectPath() == FSoftObjectPath(kDriverAnimClass))
	{
		// Our copy isn't there yet (ith_anim_mm_setup not run): GASP's original, logged.
		DClass = TSoftClassPtr<UAnimInstance>(FSoftObjectPath(kGaspDriverAnimClass)).LoadSynchronous();
		if (DClass && !GWarnedDriverFallback)
		{
			GWarnedDriverFallback = true;
			UE_LOG(LogIHAnimMM, Warning, TEXT("ih.anim.mm: %s missing, using GASP's original %s. Run ith_anim_mm_setup."),
				kDriverAnimClass, kGaspDriverAnimClass);
		}
	}
	UClass* BClass = BodyAnimClass.LoadSynchronous();
	USkeletalMesh* BMesh = Body->GetSkeletalMeshAsset() ? Body->GetSkeletalMeshAsset() : BodyMesh.LoadSynchronous();
	if (!DMesh || !DClass || !BMesh || (!BClass && !bLeaderPoseFallback))
	{
		if (!GWarnedMissing)
		{
			GWarnedMissing = true;
			UE_LOG(LogIHAnimMM, Warning,
				TEXT("ih.anim.mm: Motion Matching off, assets missing (driver mesh %s, driver AnimBP %s, body mesh %s, retarget AnimBP %s). Run ith_anim_mm_setup."),
				DMesh ? TEXT("ok") : *DriverMesh.ToString(), DClass ? TEXT("ok") : *DriverAnimClass.ToString(),
				BMesh ? TEXT("ok") : *BodyMesh.ToString(), BClass ? TEXT("ok") : *BodyAnimClass.ToString());
		}
		return false;
	}
	// Remember the body as it was, for Teardown.
	OldBodyParent = Body->GetAttachParent();
	OldBodySocket = Body->GetAttachSocketName();
	OldBodyRelative = Body->GetRelativeTransform();
	OldBodyAnimClass = Body->GetAnimClass();
	OldBodyAnimMode = Body->GetAnimationMode();

	// Driver sits where the body sat; the body goes under it (Retarget Pose From Mesh's
	// "Use Attached Parent" reads the driver as the parent).
	FTransform DriverRelative = OldBodyRelative;
	bAssignedBodyMesh = !Body->GetSkeletalMeshAsset();
	if (bAssignedBodyMesh)
	{
		// AIHCharacter has no skeletal mesh: ACharacter's Mesh sits at the capsule centre,
		// yaw 0. Feet on the capsule bottom; MetaHuman (and the UEFN mannequin) face +Y.
		Body->SetSkeletalMeshAsset(BMesh);
		const UCapsuleComponent* Capsule = Owner->GetCapsuleComponent();
		const float HalfHeight = Capsule ? Capsule->GetUnscaledCapsuleHalfHeight() : 0.f;
		DriverRelative = FTransform(FRotator(0.f, -90.f, 0.f), FVector(0.f, 0.f, -HalfHeight));
	}
	// The wooden pegs would show through the MetaHuman: hide them while we drive.
	HiddenPlaceholders.Reset();
	if (Owner->bUsePlaceholder)
	{
		TInlineComponentArray<UStaticMeshComponent*> Parts(Owner);
		for (UStaticMeshComponent* P : Parts)
		{
			if (P && IsPlaceholderPart(P) && P->IsVisible())
			{
				P->SetVisibility(false);
				HiddenPlaceholders.Add(P);
			}
		}
	}

	USkeletalMeshComponent* D = NewObject<USkeletalMeshComponent>(
		Owner, MakeUniqueObjectName(Owner, USkeletalMeshComponent::StaticClass(), TEXT("IHMMDriver")));
	D->SetSkeletalMeshAsset(DMesh);
	D->SetAnimInstanceClass(DClass);
	D->SetHiddenInGame(true);
	D->SetCastShadow(false);
	D->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	D->SetGenerateOverlapEvents(false);
	// Hidden meshes skip their pose by default; the body needs it every frame.
	D->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	if (USceneComponent* Parent = OldBodyParent.Get())
	{
		D->SetupAttachment(Parent, OldBodySocket);
	}
	D->SetRelativeTransform(DriverRelative);
	D->RegisterComponent();
	Driver = D;

	Body->AttachToComponent(D, FAttachmentTransformRules::KeepRelativeTransform);
	Body->SetRelativeTransform(FTransform::Identity);
	Body->AddTickPrerequisiteComponent(D);
	if (BClass)
	{
		Body->SetAnimInstanceClass(BClass);
	}
	else
	{
		Body->SetLeaderPoseComponent(D);
	}
	if (UIHAnimRouterComponent* R = Router()) R->SetMotionMatchingActive(true);
	UE_LOG(LogIHAnimMM, Log, TEXT("%s: Motion Matching on (%s -> %s)"), *GetNameSafe(Owner), *GetNameSafe(DClass),
		BClass ? *GetNameSafe(BClass) : TEXT("leader pose"));
	return true;
}

void UIHLocomotionComponent::Teardown()
{
	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Body = Owner ? Owner->GetMesh() : nullptr;
	if (Body)
	{
		Body->SetLeaderPoseComponent(nullptr);
		if (Driver) Body->RemoveTickPrerequisiteComponent(Driver);
		if (USceneComponent* Parent = OldBodyParent.Get())
		{
			Body->AttachToComponent(Parent, FAttachmentTransformRules::KeepRelativeTransform, OldBodySocket);
		}
		Body->SetRelativeTransform(OldBodyRelative);
		if (bAssignedBodyMesh) Body->SetSkeletalMeshAsset(nullptr);  // back to the pegs
		if (OldBodyAnimMode == EAnimationMode::AnimationBlueprint)
		{
			Body->SetAnimInstanceClass(OldBodyAnimClass);
		}
		else
		{
			Body->SetAnimInstanceClass(nullptr);
			Body->SetAnimationMode(OldBodyAnimMode);
		}
	}
	for (const TWeakObjectPtr<UStaticMeshComponent>& P : HiddenPlaceholders)
	{
		if (UStaticMeshComponent* Part = P.Get()) Part->SetVisibility(true);
	}
	HiddenPlaceholders.Reset();
	bAssignedBodyMesh = false;
	if (Driver) Driver->DestroyComponent();
	Driver = nullptr;
	if (Owner && LastWrittenSpeed >= 0.f && BaseMaxWalkSpeed >= 0.f)
	{
		if (UCharacterMovementComponent* Move = Owner->GetCharacterMovement())
		{
			if (Move->MaxWalkSpeed == LastWrittenSpeed) Move->MaxWalkSpeed = BaseMaxWalkSpeed;
		}
	}
	BaseMaxWalkSpeed = LastWrittenSpeed = -1.f;
	if (UIHAnimRouterComponent* R = Router())
	{
		R->SetRequestedSpeedCmS(-1.f);
		R->SetMotionMatchingActive(false);
	}
}

void UIHLocomotionComponent::FeedSpeed()
{
	AIHCharacter* Owner = Cast<AIHCharacter>(GetOwner());
	UCharacterMovementComponent* Move = Owner ? Owner->GetCharacterMovement() : nullptr;
	UIHAnimRouterComponent* R = Router();
	if (!Move || !R) return;
	// The director owns MaxWalkSpeed (SetPace). Anything we didn't write is its new request.
	if (Move->MaxWalkSpeed != LastWrittenSpeed) BaseMaxWalkSpeed = Move->MaxWalkSpeed;
	R->SetRequestedSpeedCmS(BaseMaxWalkSpeed);
	if (!bApplySpeedToMovement) return;
	const float Desired = R->GetAnimState().DesiredSpeedCmS;
	if (Desired > 0.f)
	{
		Move->MaxWalkSpeed = Desired;
		LastWrittenSpeed = Desired;
	}
}
