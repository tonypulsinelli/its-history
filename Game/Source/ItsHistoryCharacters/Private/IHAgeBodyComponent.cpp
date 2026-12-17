// It's History, a game by Apoth/TP. Characters studio. See IHAgeBodyComponent.h.
#include "IHAgeBodyComponent.h"

#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "HAL/IConsoleManager.h"
#include "Engine/World.h"
#include "IHCharacter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "MaterialTypes.h"
#include "ReferenceSkeleton.h"

THIRD_PARTY_INCLUDES_START
#include "ItsHistoryCharacters/BodyProportions.h"
THIRD_PARTY_INCLUDES_END

DEFINE_LOG_CATEGORY_STATIC(LogIHAgeBody, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarIHAgeBody(
	TEXT("ih.chr.agebody"), 1,
	TEXT("1: children's bodies get child proportions (bigger head, shorter limbs) from body_bands (CHR-05). 0: off, the body as built."),
	ECVF_Default);

TAutoConsoleVariable<int32> CVarIHAgeBodyTint(
	TEXT("ih.chr.agebody.tint"), 1,
	TEXT("1: tint the shaped body's material 'Tint' parameter (where it has one) with the person's skin colour. 0: off."),
	ECVF_Default);

// Proportions differ from the adult body below this age (body_bands keys reach 1.0 at 18).
constexpr float kAdultAge = 18.f;
const FName kTintParam(TEXT("Tint"));
}

UIHAgeBodyComponent::UIHAgeBodyComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	// After animation, so the copied pose is this frame's.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	PrimaryComponentTick.TickInterval = 0.f;
}

bool UIHAgeBodyComponent::IsEnabledByCVar()
{
	return CVarIHAgeBody.GetValueOnGameThread() != 0;
}

UIHAgeBodyComponent* UIHAgeBodyComponent::EnsureOn(AIHCharacter* Character)
{
	if (!Character) return nullptr;
	if (UIHAgeBodyComponent* Existing = Character->FindComponentByClass<UIHAgeBodyComponent>()) return Existing;
	UIHAgeBodyComponent* Comp = NewObject<UIHAgeBodyComponent>(Character, TEXT("IHAgeBody"));
	Comp->RegisterComponent();
	return Comp;
}

void UIHAgeBodyComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	AIHCharacter* Owner = Cast<AIHCharacter>(GetOwner());
	USkeletalMeshComponent* Body = Owner ? Owner->GetMesh() : nullptr;
	const bool bLookValid = Owner && Owner->GetLook().bValid;
	const float Age = Owner ? Owner->GetPersonView().AgeYears : kAdultAge;
	// A leader-pose follower has no pose of its own to copy (Animation's leader-pose fallback).
	const bool bFollower = Body && Body->LeaderPoseComponent.IsValid();
	const bool bWant = IsEnabledByCVar() && Body && Body->GetSkinnedAsset() && !bFollower && bLookValid && Age < kAdultAge;
	if (!bWant)
	{
		if (Shaped) Teardown();
		return;
	}
	// The body changed under us (Animation rebuilt it, or a new mesh): start again.
	if (Shaped && (Source != Body || SourceAsset.Get() != Body->GetSkinnedAsset())) Teardown();
	if (!Shaped)
	{
		const UWorld* World = GetWorld();
		const double Now = World ? World->GetTimeSeconds() : 0.0;
		if (Now < RetryAfter) return;
		if (!Build(Body))
		{
			RetryAfter = Now + 5.0;
			return;
		}
	}
	Shape(Age);
	if (Shaped) ApplyTint();
}

bool UIHAgeBodyComponent::Build(USkeletalMeshComponent* Body)
{
	AActor* Owner = GetOwner();
	USkinnedAsset* Asset = Body->GetSkinnedAsset();
	if (!Owner || !Asset) return false;

	UPoseableMeshComponent* P = NewObject<UPoseableMeshComponent>(Owner, MakeUniqueObjectName(Owner, UPoseableMeshComponent::StaticClass(), TEXT("IHAgeBodyMesh")));
	P->SetupAttachment(Body);   // identity under the body: follows it wherever Animation parents it
	P->SetSkinnedAssetAndUpdate(Asset, true);
	P->SetCastShadow(Body->CastShadow);
	for (int32 i = 0; i < Body->GetNumMaterials(); ++i)
	{
		P->SetMaterial(i, Body->GetMaterial(i));
	}
	P->RegisterComponent();
	P->AddTickPrerequisiteComponent(Body);
	AddTickPrerequisiteComponent(Body);

	// Joints by factor (names shared by the MetaHuman body and the UE5 mannequin).
	Joints.Reset();
	struct FFactor { const char* Name; float* Value; };
	const FFactor Factors[] = { {"trunk", &Trunk}, {"leg", &Leg}, {"arm", &Arm}, {"shoulder", &Shoulder}, {"head", &Head}, {"hand", &Hand} };
	for (const FFactor& F : Factors)
	{
		for (int32 Kind = 0; Kind < 2; ++Kind)
		{
			const bool bScale = Kind == 1;
			for (const char* Joint : ihc::jointsFor(F.Name, !bScale))
			{
				const int32 Index = P->GetBoneIndex(FName(ANSI_TO_TCHAR(Joint)));
				if (Index != INDEX_NONE) Joints.Add({ Index, F.Value, bScale });
			}
		}
	}
	if (Joints.Num() == 0)
	{
		UE_LOG(LogIHAgeBody, Warning, TEXT("ih.chr.agebody: %s has none of the body_bands joints; leaving the body as is."), *Asset->GetName());
		P->DestroyComponent();
		return false;
	}

	// Leg length the leg factor shortens (one side; both sides match).
	RefLegCm = 0.f;
	const TArray<FTransform>& Ref = Asset->GetRefSkeleton().GetRefBonePose();
	for (const TCHAR* Seg : { TEXT("calf_l"), TEXT("foot_l") })
	{
		const int32 Index = P->GetBoneIndex(FName(Seg));
		if (Ref.IsValidIndex(Index)) RefLegCm += Ref[Index].GetTranslation().Size();
	}

	Shaped = P;
	Source = Body;
	SourceAsset = Asset;
	bSourceWasVisible = Body->IsVisible();
	OldTickOption = uint8(Body->VisibilityBasedAnimTickOption);
	// Keep the hidden body animating: the copy reads its pose every frame.
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Body->SetVisibility(false, false);
	AppliedSkin = FLinearColor(-1.f, -1.f, -1.f, -1.f);
	return true;
}

void UIHAgeBodyComponent::Shape(float AgeYears)
{
	const ihc::BodyProportions B = ihc::bodyProportionsFor(AgeYears);
	Trunk = B.trunk; Leg = B.leg; Arm = B.arm; Shoulder = B.shoulder; Head = B.head; Hand = B.hand;

	if (Source->GetBoneSpaceTransforms().Num() != Shaped->BoneSpaceTransforms.Num())
	{
		if (!bWarnedMismatch)
		{
			bWarnedMismatch = true;
			UE_LOG(LogIHAgeBody, Warning, TEXT("ih.chr.agebody: %s pose has %d bones, the copy %d; not shaping (retry in 5 s)."),
				*GetNameSafe(GetOwner()), Source->GetBoneSpaceTransforms().Num(), Shaped->BoneSpaceTransforms.Num());
		}
		Teardown();   // nothing safe to copy; Build retries in a few seconds
		const UWorld* World = GetWorld();
		RetryAfter = (World ? World->GetTimeSeconds() : 0.0) + 5.0;
		return;
	}
	Shaped->CopyPoseFromSkeletalComponent(Source);
	TArray<FTransform>& Local = Shaped->BoneSpaceTransforms;
	for (const FJoint& J : Joints)
	{
		if (!Local.IsValidIndex(J.Index)) continue;
		FTransform& T = Local[J.Index];
		if (J.bScale) T.SetScale3D(T.GetScale3D() * *J.Factor);
		else T.SetTranslation(T.GetTranslation() * *J.Factor);
	}
	Shaped->RefreshBoneTransforms();
	// Shorter legs: lower the shaped body so the feet stay on the ground.
	Shaped->SetRelativeLocation(FVector(0.f, 0.f, -(1.f - Leg) * RefLegCm));
}

void UIHAgeBodyComponent::ApplyTint()
{
	const AIHCharacter* Owner = Cast<AIHCharacter>(GetOwner());
	if (!Owner || CVarIHAgeBodyTint.GetValueOnGameThread() == 0) return;
	const FLinearColor Skin = Owner->GetLook().Skin;
	if (Skin.Equals(AppliedSkin, 0.002f)) return;
	AppliedSkin = Skin;
	for (int32 i = 0; i < Shaped->GetNumMaterials(); ++i)
	{
		UMaterialInterface* Mat = Shaped->GetMaterial(i);
		FLinearColor Current;
		if (!Mat || !Mat->GetVectorParameterValue(FHashedMaterialParameterInfo(kTintParam), Current)) continue;
		UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(Mat);
		if (!Mid) Mid = Shaped->CreateDynamicMaterialInstance(i, Mat);
		if (Mid) Mid->SetVectorParameterValue(kTintParam, Skin);
	}
}

void UIHAgeBodyComponent::Teardown()
{
	if (IsValid(Source))
	{
		Source->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption(OldTickOption);
		Source->SetVisibility(bSourceWasVisible, false);
		RemoveTickPrerequisiteComponent(Source);
	}
	if (IsValid(Shaped))
	{
		Shaped->DestroyComponent();
	}
	Shaped = nullptr;
	Source = nullptr;
	SourceAsset.Reset();
	Joints.Reset();
}

void UIHAgeBodyComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Shaped) Teardown();
	Super::EndPlay(Reason);
}
