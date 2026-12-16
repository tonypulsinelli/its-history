// It's History, a game by Apoth/TP. Animation studio.
// *** UNTESTED IN UE until the PC builds it.
#include "IHAnimRouterComponent.h"

#include "Animation/AnimSequenceBase.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "IHAnimCatalogSubsystem.h"
#include "IHCharacter.h"
#include "IHLocomotionComponent.h"
#include "Kismet/GameplayStatics.h"

#include "Lib/IHAnimInclude.h"
IH_ANIM_BEGIN
#include "ItsHistoryAnimation/Catalog.h"
#include "ItsHistoryAnimation/Router.h"
IH_ANIM_END

DEFINE_LOG_CATEGORY_STATIC(LogIHAnimRouter, Log, All);

namespace
{
constexpr float kAdultReferenceHeightCm = 172.f;  // AIHCharacter::PlaceholderHeightCm

EIHAnimStage ToUE(ihanim::Stage S) { return static_cast<EIHAnimStage>(static_cast<uint8>(S)); }
EIHAnimLayer ToUE(ihanim::Layer L) { return static_cast<EIHAnimLayer>(static_cast<uint8>(L)); }
EIHAnimSync ToUE(ihanim::Sync S) { return static_cast<EIHAnimSync>(static_cast<uint8>(S)); }
EIHAnimGait ToUE(ihanim::GaitKind G) { return static_cast<EIHAnimGait>(static_cast<uint8>(G)); }
EIHAnimTier ToUE(ihanim::Tier T) { return static_cast<EIHAnimTier>(static_cast<uint8>(T)); }
EIHAnimCut ToUE(ihanim::Cut C) { return static_cast<EIHAnimCut>(static_cast<uint8>(C)); }
EIHAnimHeightBand ToUE(ihanim::HeightBand B)
{
	return B == ihanim::HeightBand::Count ? EIHAnimHeightBand::Same : static_cast<EIHAnimHeightBand>(static_cast<uint8>(B));
}
FName ToName(const std::string& S) { return S.empty() ? NAME_None : FName(UTF8_TO_TCHAR(S.c_str())); }
std::string ToStd(FName N) { return N.IsNone() ? std::string() : std::string(TCHAR_TO_UTF8(*N.ToString())); }

ihanim::Stage StageOf(const AIHCharacter& C) { return ihanim::stageForAge(C.GetPersonView().AgeYears); }

float HeightCmOf(const AIHCharacter& C)
{
	const FIHCharacterLook& Look = C.GetLook();
	return Look.bValid ? Look.HeightCm : kAdultReferenceHeightCm * AIHCharacter::StageScale(C.GetPersonView().Stage);
}

bool MapDeath(EIHDeathKind K, ihanim::DeathKind& Out)
{
	switch (K)
	{
	case EIHDeathKind::Illness: Out = ihanim::DeathKind::Illness; return true;
	case EIHDeathKind::OldAge: Out = ihanim::DeathKind::OldAge; return true;
	case EIHDeathKind::Childbirth: Out = ihanim::DeathKind::Childbirth; return true;
	case EIHDeathKind::Accident: Out = ihanim::DeathKind::Accident; return true;
	case EIHDeathKind::Killed: Out = ihanim::DeathKind::Killed; return true;
	case EIHDeathKind::Suicide: Out = ihanim::DeathKind::Suicide; return true;
	default: return false;
	}
}
}  // namespace

UIHAnimRouterComponent::UIHAnimRouterComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

UIHAnimRouterComponent* UIHAnimRouterComponent::EnsureOn(AIHCharacter* Character)
{
	if (!Character) return nullptr;
	if (UIHAnimRouterComponent* Existing = Character->FindComponentByClass<UIHAnimRouterComponent>()) return Existing;
	UIHAnimRouterComponent* Router = NewObject<UIHAnimRouterComponent>(Character, TEXT("IHAnimRouter"));
	Router->RegisterComponent();
	return Router;
}

UIHAnimCatalogSubsystem* UIHAnimRouterComponent::Catalog() const
{
	const UWorld* World = GetWorld();
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UIHAnimCatalogSubsystem>() : nullptr;
}

void UIHAnimRouterComponent::BeginPlay()
{
	Super::BeginPlay();
	// ih.anim.mm 1: Motion Matching locomotion (ANM-03), off by default. Read once here;
	// turning it on later adds the component through the cvar's change callback.
	if (UIHLocomotionComponent::IsEnabledByCVar()) UIHLocomotionComponent::EnsureOn(Cast<AIHCharacter>(GetOwner()));
	Resolve();
}

void UIHAnimRouterComponent::SetMood(FName InMood, float InIntensity)
{
	Mood = InMood.IsNone() ? FName(TEXT("neutral")) : InMood;
	MoodIntensity = FMath::Clamp(InIntensity, 0.f, 1.f);
	Resolve();
}

void UIHAnimRouterComponent::SetPartner(AIHCharacter* InPartner)
{
	Partner = InPartner;
	Resolve();
}

void UIHAnimRouterComponent::SetCaneOverride(bool bUseOverride, bool bHasCane)
{
	bCaneOverride = bUseOverride;
	bCaneValue = bHasCane;
	Resolve();
}

void UIHAnimRouterComponent::SetAgeMotion(float WalkSpeedScale, float Stoop, float ArmSwing)
{
	AgeWalkSpeedScale = FMath::Clamp(WalkSpeedScale, 0.1f, 2.f);
	AgeStoop = FMath::Clamp(Stoop, 0.f, 1.f);
	AgeArmSwing = FMath::Clamp(ArmSwing, 0.f, 1.f);
	Resolve();
}

void UIHAnimRouterComponent::Refresh()
{
	Resolve();
}

float UIHAnimRouterComponent::CameraDistanceCm() const
{
	if (DistanceOverrideCm >= 0.f) return DistanceOverrideCm;
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const AActor* Owner = GetOwner();
	return (Cam && Owner) ? FVector::Dist(Cam->GetCameraLocation(), Owner->GetActorLocation()) : 0.f;
}

void UIHAnimRouterComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	SinceResolve += DeltaTime;
	const double Hz = ihanim::updateHzFor(static_cast<ihanim::Tier>(static_cast<uint8>(State.Tier)));
	if (Hz <= 0.0)
	{
		// Off-lot: check twice a second whether they came back into view.
		if (SinceResolve >= 0.5f) Resolve();
		return;
	}
	const float Period = 1.f / float(Hz);
	if (SinceResolve + 0.001f >= Period)
	{
		const float Carry = FMath::Fmod(SinceResolve, Period);
		Resolve();
		SinceResolve = Carry < Period * 0.5f ? Carry : 0.f;
	}
}

void UIHAnimRouterComponent::Resolve()
{
	SinceResolve = 0.f;
	const AIHCharacter* Owner = Cast<AIHCharacter>(GetOwner());
	UIHAnimCatalogSubsystem* Sub = Catalog();
	const ihanim::Catalog* Cat = Sub ? Sub->GetCatalog() : nullptr;
	if (!Owner || !Cat)
	{
		State.bValid = false;
		CurrentClip = nullptr;
		return;
	}

	const FIHPersonView& Person = Owner->GetPersonView();
	const FIHCharacterLook& Look = Owner->GetLook();
	const ihanim::Stage Stage = StageOf(*Owner);
	const float HeightCm = HeightCmOf(*Owner);
	const bool bHasCane = bCaneOverride ? bCaneValue : (Stage == ihanim::Stage::Elder && Look.bValid && Look.Posture >= 0.7f);
	const std::string MoodStr = ToStd(Mood);

	FIHAnimState Next;
	Next.Stage = ToUE(Stage);
	Next.WalkSpeedScale = AgeWalkSpeedScale;
	Next.Stoop = AgeStoop;
	Next.ArmSwing = AgeArmSwing;
	Next.bMotionMatching = bMotionMatchingActive;
	const bool bHero = Person.bIsPlayer || (Partner.IsValid() && Partner->GetPersonView().bIsPlayer);
	const bool bVisible = !Owner->IsIndoors() && !Owner->IsHidden();
	const float Relationship = FMath::Clamp(FMath::Max(Person.Familiarity, Person.AffinityToPlayer), 0.f, 1.f);
	Next.Tier = ToUE(ihanim::tierFor(bHero, bVisible, CameraDistanceCm() / 100.0, Relationship));

	// Leg scale ~ height vs the adult reference (children's exact leg factors live in
	// the character body bands; height tracks them closely).
	const double LegScale = FMath::Clamp(HeightCm / kAdultReferenceHeightCm, 0.3f, 1.3f);
	if (bMotionMatchingActive)
	{
		// Desired top speed (Motion Matching only): what the director asks x the age scale,
		// capped by the stage's gait.
		float Requested = RequestedSpeedCmS;
		if (Requested < 0.f)
		{
			const UCharacterMovementComponent* Move = Owner->GetCharacterMovement();
			Requested = Move ? Move->MaxWalkSpeed : 0.f;
		}
		const ihanim::GaitChoice Top = ihanim::chooseGait(*Cat, Stage, Requested * AgeWalkSpeedScale / 100.0, LegScale, MoodStr, bHasCane);
		Next.DesiredSpeedCmS = float(Top.cappedSpeed * 100.0);
	}

	ihanim::Resolution R;
	if (Owner->ActivityAnim.IsNone())
	{
		// Locomotion from speed.
		const double Speed = Owner->GetVelocity().Size2D() / 100.0;
		const ihanim::GaitChoice G = ihanim::chooseGait(*Cat, Stage, Speed, LegScale, MoodStr, bHasCane);
		Next.bLocomotion = true;
		Next.bIdle = G.idle;
		Next.Gait = ToUE(G.gait);
		Next.PlayRate = float(G.playRate);
		ihanim::Intent In;
		In.verb = G.row;
		In.stage = Stage;
		In.mood = MoodStr;
		In.moodIntensity = MoodIntensity;
		In.hasCane = bHasCane;
		R = ihanim::resolve(*Cat, In);
	}
	else
	{
		ihanim::Intent In;
		In.verb = ToStd(Owner->ActivityAnim);
		In.stage = Stage;
		In.mood = MoodStr;
		In.moodIntensity = MoodIntensity;
		In.hasCane = bHasCane;
		In.heightCm = HeightCm;
		if (const AIHCharacter* P = Partner.Get())
		{
			In.hasPartner = true;
			In.partnerStage = StageOf(*P);
			In.partnerHeightCm = HeightCmOf(*P);
		}
		Next.bLocomotion = false;
		Next.bIdle = false;
		R = ihanim::resolve(*Cat, In);
		if (!R.ok)
		{
			// Nothing fits, or a content rule refused the only fit: stand in the stage idle.
			if (!bWarnedRefused)
			{
				UE_LOG(LogIHAnimRouter, Verbose, TEXT("%s: %s"), *GetNameSafe(Owner), UTF8_TO_TCHAR(R.why.c_str()));
				bWarnedRefused = true;
			}
			ihanim::Intent Idle;
			Idle.verb = "idle_stand";
			Idle.stage = Stage;
			Idle.mood = MoodStr;
			Idle.moodIntensity = MoodIntensity;
			Idle.hasCane = bHasCane;
			R = ihanim::resolve(*Cat, Idle);
			Next.bIdle = true;
		}
	}

	Next.bValid = R.ok;
	Next.RowId = ToName(R.row);
	Next.ClipStage = ToUE(R.clipStage);
	Next.bExactStage = R.exactStage;
	Next.Layer = ToUE(R.layer);
	Next.Sync = ToUE(R.sync);
	Next.MoodTag = ToName(R.mmTag);
	Next.BodyAdditiveRow = ToName(R.bodyAdditive);
	Next.BodyAdditiveWeight = float(R.additiveWeight);
	// The planner's face id wins over the mood's default face.
	Next.FaceRow = Owner->ActivityFace.IsNone() ? ToName(R.face) : Owner->ActivityFace;
	Next.HeightBand = ToUE(R.band);
	Next.bExactBand = R.exactBand;
	Next.TimeoutSeconds = float(R.timeoutS);

	if (Next.RowId != State.RowId || Next.ClipStage != State.ClipStage)
	{
		CurrentClip = Next.bValid ? Sub->FindClip(Next.RowId, FName(UTF8_TO_TCHAR(ihanim::toString(R.clipStage)))) : nullptr;
	}
	State = Next;
}

FIHAnimDeathPlan UIHAnimRouterComponent::MakeDeathPlan(EIHDeathKind Kind, bool bInBed) const
{
	FIHAnimDeathPlan Out;
	const AIHCharacter* Owner = Cast<AIHCharacter>(GetOwner());
	UIHAnimCatalogSubsystem* Sub = Catalog();
	const ihanim::Catalog* Cat = Sub ? Sub->GetCatalog() : nullptr;
	ihanim::DeathKind K;
	if (!Owner || !Cat || !MapDeath(Kind, K))
	{
		// Still never show anything: a plain fade that hides the body.
		FIHAnimDeathStep Step;
		Step.Cut = EIHAnimCut::Fade;
		Out.Steps.Add(Step);
		Out.bShowSupportCard = Kind == EIHDeathKind::Suicide;
		return Out;
	}
	const ihanim::Stage Stage = StageOf(*Owner);
	const ihanim::DeathPlan Plan = ihanim::deathPlan(*Cat, K, Stage, bInBed);
	const FName StageToken(UTF8_TO_TCHAR(ihanim::toString(Stage)));
	for (const ihanim::DeathStep& S : Plan.steps)
	{
		FIHAnimDeathStep Step;
		Step.RowId = ToName(S.row);
		Step.Cut = ToUE(S.cut);
		Step.bHideBody = S.hideBody;
		Step.Clip = Step.RowId.IsNone() ? nullptr : Sub->FindClip(Step.RowId, StageToken);
		Out.Steps.Add(Step);
	}
	Out.bShowSupportCard = Plan.showSupportCard;
	return Out;
}
