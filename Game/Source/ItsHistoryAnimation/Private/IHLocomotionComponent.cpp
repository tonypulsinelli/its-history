// It's History, a game by Apoth/TP. Animation studio (ANM-03).
// *** UNTESTED IN UE until the PC builds it.
#include "IHLocomotionComponent.h"

#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "IHAnimRouterComponent.h"
#include "IHCharacter.h"

DEFINE_LOG_CATEGORY_STATIC(LogIHAnimMM, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarIHAnimMM(
	TEXT("ih.anim.mm"), 0,
	TEXT("1: Motion Matching locomotion (ANM-03): a hidden GASP mannequin drives each person's MetaHuman body. 0: off (default)."),
	ECVF_Default);

// Defaults: GASP as migrated by ith_anim_migrate.py, and our retarget AnimBP from
// ith_anim_mm_setup.py (SourceArt/Animation/Tools/tests/test_mm.py keeps these in step).
const TCHAR* const kDriverMesh = TEXT("/Game/ItsHistory/Animation/GASP/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin.SKM_UEFN_Mannequin");
const TCHAR* const kDriverAnimClass = TEXT("/Game/ItsHistory/Animation/GASP/Blueprints/SandboxCharacter_CMC_ABP.SandboxCharacter_CMC_ABP_C");
const TCHAR* const kBodyAnimClass = TEXT("/Game/ItsHistory/Animation/MM/ABP_IH_MM_MetaHumanRetarget.ABP_IH_MM_MetaHumanRetarget_C");
const TCHAR* const kBodyMesh = TEXT("/MetaHumanCharacter/Body/IdentityTemplate/SKM_Body.SKM_Body");

bool GWarnedMissing = false;  // log once per process, not once per person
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

void UIHLocomotionComponent::SetAgeMotion(float WalkSpeedScale, float Stoop, float ArmSwing)
{
	if (UIHAnimRouterComponent* R = Router()) R->SetAgeMotion(WalkSpeedScale, Stoop, ArmSwing);
}

void UIHLocomotionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const bool bWant = bForceEnable || IsEnabledByCVar();
	if (!bWant)
	{
		if (Driver) Teardown();
		bFailed = false;  // toggling the cvar retries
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
	if (!Body->GetSkeletalMeshAsset()) Body->SetSkeletalMeshAsset(BMesh);

	// Driver sits where the body sat; the body goes under it (Retarget Pose From Mesh's
	// "Use Attached Parent" reads the driver as the parent).
	OldBodyParent = Body->GetAttachParent();
	OldBodySocket = Body->GetAttachSocketName();
	OldBodyRelative = Body->GetRelativeTransform();
	OldBodyAnimClass = Body->GetAnimClass();

	USkeletalMeshComponent* D = NewObject<USkeletalMeshComponent>(Owner, TEXT("IHMMDriver"));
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
	D->SetRelativeTransform(OldBodyRelative);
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
		Body->SetAnimInstanceClass(OldBodyAnimClass);
	}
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
