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
#include "IHCharacterLooks.h"
#include "IHLocomotionComponent.h"
#include "IHPlayerBodyComponent.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"

#include "Lib/IHAnimInclude.h"
IH_ANIM_BEGIN
#include "ItsHistoryAnimation/AgeMotion.h"
#include "ItsHistoryAnimation/Catalog.h"
#include "ItsHistoryAnimation/Router.h"
IH_ANIM_END

DEFINE_LOG_CATEGORY_STATIC(LogIHAnimRouter, Log, All);

namespace
{
// ANM-12 proof: move the PLAYER as if this age (years; <0 = off). Motion only: stage,
// size and clips still follow the sim. For PC shots of child/teen/elder movement.
TAutoConsoleVariable<float> CVarAgeOverride(
	TEXT("ih.anim.age.override"), -1.f,
	TEXT("ANM-12: the player moves (stoop, stride, bounce, arm swing) as if this many years old. <0 = off (default)."),
	ECVF_Default);

// Refill automatic age motion when age moves more than about a week, or body mass shifts.
constexpr float kAutoAgeStepYears = 7.f / 365.f;

constexpr float kAdultReferenceHeightCm = 172.f;  // AIHCharacter::PlaceholderHeightCm

EIHAnimStage ToUE(ihanim::Stage S) { return static_cast<EIHAnimStage>(static_cast<uint8>(S)); }
EIHAnimLayer ToUE(ihanim::Layer L) { return static_cast<EIHAnimLayer>(static_cast<uint8>(L)); }
EIHAnimSync ToUE(ihanim::Sync S) { return static_cast<EIHAnimSync>(static_cast<uint8>(S)); }
EIHAnimRole ToUE(ihanim::Role R) { return R == ihanim::Role::Partner ? EIHAnimRole::Partner : EIHAnimRole::Initiator; }
EIHAnimGait ToUE(ihanim::GaitKind G) { return static_cast<EIHAnimGait>(static_cast<uint8>(G)); }
EIHAnimTier ToUE(ihanim::Tier T) { return static_cast<EIHAnimTier>(static_cast<uint8>(T)); }
EIHAnimCut ToUE(ihanim::Cut C) { return static_cast<EIHAnimCut>(static_cast<uint8>(C)); }
EIHAnimHeightBand ToUE(ihanim::HeightBand B)
{
	return B == ihanim::HeightBand::Count ? EIHAnimHeightBand::Same : static_cast<EIHAnimHeightBand>(static_cast<uint8>(B));
}
FName ToName(const std::string& S) { return S.empty() ? NAME_None : FName(UTF8_TO_TCHAR(S.c_str())); }
std::string ToStd(FName N) { return N.IsNone() ? std::string() : std::string(TCHAR_TO_UTF8(*N.ToString())); }

ihanim::AgeMotionIn ToLib(const FIHAgeMotion& M)
{
	ihanim::AgeMotionIn In;
	In.walkSpeedScale = M.WalkSpeedScale;
	In.strideScale = M.StrideScale;
	In.stoop = M.Stoop;
	In.armSwing = M.ArmSwing;
	In.bounce = M.Bounce;
	In.toddleWobble = M.ToddleWobble;
	In.idleFidgetPerMin = M.IdleFidgetPerMin;
	In.canRun = M.bCanRun;
	In.posture = M.Posture;
	In.preferCrawl = M.bPreferCrawl;
	return In;
}

// The body values the AnimBP reads (everything but speed, gait, bCanRun and bCrawl).
void CopyBody(const ihanim::AgeGait& G, FIHAnimState& Out)
{
	Out.StrideScale = float(G.strideScale);
	Out.Stoop = float(G.stoop);
	Out.ArmSwing = float(G.armSwing);
	Out.Bounce = float(G.bounce);
	Out.ToddleWobble = float(G.toddleWobble);
	Out.IdleFidgetPerMin = float(G.idleFidgetPerMin);
	Out.PlayRateScale = float(G.playRateScale);
}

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
	// ANM-10 first-playable body (ih.anim.body, player by default); it decides itself when to show.
	UIHPlayerBodyComponent::EnsureOn(Cast<AIHCharacter>(GetOwner()));
	if (AIHCharacter* Owner = Cast<AIHCharacter>(GetOwner()))
	{
		Owner->OnInteractionPartnerChanged.AddUniqueDynamic(this, &UIHAnimRouterComponent::HandleInteractionPartner);
		// A verb already running when this router attached (late attach, streaming in).
		if (AIHCharacter* Current = Owner->GetInteractionPartner())
		{
			HandleInteractionPartner(Current, Owner->IsInteractionInitiator());
			return; // SetPartner resolved
		}
	}
	Resolve();
}

void UIHAnimRouterComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AIHCharacter* Owner = Cast<AIHCharacter>(GetOwner()))
		Owner->OnInteractionPartnerChanged.RemoveDynamic(this, &UIHAnimRouterComponent::HandleInteractionPartner);
	Super::EndPlay(EndPlayReason);
}

void UIHAnimRouterComponent::HandleInteractionPartner(AIHCharacter* InPartner, bool bInitiator)
{
	SetPartner(InPartner, bInitiator ? EIHAnimRole::Initiator : EIHAnimRole::Partner);
}

void UIHAnimRouterComponent::SetMood(FName InMood, float InIntensity)
{
	Mood = InMood.IsNone() ? FName(TEXT("neutral")) : InMood;
	MoodIntensity = FMath::Clamp(InIntensity, 0.f, 1.f);
	Resolve();
}

void UIHAnimRouterComponent::SetPartner(AIHCharacter* InPartner, EIHAnimRole InRole)
{
	Partner = InPartner;
	PartnerRole = InPartner ? InRole : EIHAnimRole::Initiator;
	Resolve();
}

void UIHAnimRouterComponent::SetHeldProp(FName InProp)
{
	if (HeldProp == InProp) return;
	HeldProp = InProp;
	State.HeldProp = InProp;
	Resolve();
}

void UIHAnimRouterComponent::SetCaneOverride(bool bUseOverride, bool bHasCane)
{
	bCaneOverride = bUseOverride;
	bCaneValue = bHasCane;
	Resolve();
}

void UIHAnimRouterComponent::SetAgeMotionFull(const FIHAgeMotion& Motion)
{
	bAgeMotionExternal = true;
	ApplyAgeMotion(Motion);
	Resolve();
}

void UIHAnimRouterComponent::UpdateAutoAgeMotion(const AIHCharacter& Owner)
{
	if (bAgeMotionExternal) return;
	const FIHPersonView& Person = Owner.GetPersonView();
	const float Override = CVarAgeOverride.GetValueOnGameThread();
	const float Age = (Person.bIsPlayer && Override >= 0.f) ? Override : Person.AgeYears;
	if (!FMath::IsFinite(Age)) return;
	const FIHCharacterLook& Look = Owner.GetLook();
	const float Mass = (Look.bValid && FMath::IsFinite(Look.BodyMass)) ? FMath::Clamp(Look.BodyMass, 0.f, 1.f) : 0.5f;
	if (bAgeMotionSet && FMath::Abs(Age - AutoAgeYears) < kAutoAgeStepYears && FMath::Abs(Mass - AutoBodyMass) < 0.02f) return;
	AutoAgeYears = Age;
	AutoBodyMass = Mass;
	const FIHAgeMotionValues V = UIHCharacterLooks::AgeMotionFor(Age, Mass, 0.5f);
	FIHAgeMotion M;
	M.WalkSpeedScale = V.WalkSpeedScale;
	M.StrideScale = V.StrideScale;
	M.Stoop = V.Stoop;
	M.ArmSwing = V.ArmSwing;
	M.Bounce = V.Bounce;
	M.ToddleWobble = V.ToddleWobble;
	M.IdleFidgetPerMin = V.IdleFidgetPerMin;
	M.bCanRun = V.CanRun > 0.f;
	// The override poses another age: the real look's posture would stoop an "8 year old".
	const bool bOverride = Person.bIsPlayer && Override >= 0.f;
	M.Posture = (!bOverride && Look.bValid && FMath::IsFinite(Look.Posture)) ? FMath::Clamp(Look.Posture, 0.f, 1.f) : 0.f;
	ApplyAgeMotion(M);
}

void UIHAnimRouterComponent::ApplyAgeMotion(const FIHAgeMotion& Motion)
{
	AgeMotion = Motion;
	bAgeMotionSet = true;
	// Body values don't depend on stage or speed: work them out once here, so Resolve
	// (and the Motion Matching-off path) only copies them.
	const ihanim::AgeGait Body = ihanim::desiredGait(ihanim::Gait{}, ihanim::Stage::Adult, 1.0, ToLib(Motion), 0.0, false);
	AgeMotion.WalkSpeedScale = FMath::IsFinite(Motion.WalkSpeedScale) ? FMath::Clamp(Motion.WalkSpeedScale, 0.f, 2.f) : 1.f;
	AgeBody = FIHAnimState();
	CopyBody(Body, AgeBody);
}

void UIHAnimRouterComponent::SetAgeMotion(float WalkSpeedScale, float Stoop, float ArmSwing)
{
	FIHAgeMotion M;
	M.WalkSpeedScale = FMath::Clamp(WalkSpeedScale, 0.1f, 2.f);
	M.Stoop = Stoop;
	M.ArmSwing = ArmSwing;
	SetAgeMotionFull(M);
}

UAnimSequenceBase* UIHAnimRouterComponent::GetActivityClipFor(const USkeleton* Skeleton) const
{
	if (!Skeleton || !State.bValid || State.bLocomotion || State.RowId.IsNone()) return nullptr;
	UIHAnimCatalogSubsystem* Sub = Catalog();
	if (!Sub) return nullptr;
	const ihanim::Stage ClipStage = static_cast<ihanim::Stage>(static_cast<uint8>(State.ClipStage));
	return Sub->FindClipOnSkeleton(State.RowId, FName(UTF8_TO_TCHAR(ihanim::toString(ClipStage))), State.Role, Skeleton);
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

	UpdateAutoAgeMotion(*Owner);
	const FIHPersonView& Person = Owner->GetPersonView();
	const FIHCharacterLook& Look = Owner->GetLook();
	const ihanim::Stage Stage = StageOf(*Owner);
	const float HeightCm = HeightCmOf(*Owner);
	const bool bHasCane = bCaneOverride ? bCaneValue : (Stage == ihanim::Stage::Elder && Look.bValid && Look.Posture >= 0.7f);
	const std::string MoodStr = ToStd(Mood);

	FIHAnimState Next;
	Next.Stage = ToUE(Stage);
	Next.WalkSpeedScale = AgeMotion.WalkSpeedScale;
	Next.StrideScale = AgeBody.StrideScale;
	// max(ihc::Motion stoop, the look's posture): also right for callers that leave Posture 0.
	// Since ANM-12 the router fills age motion itself, so posture always joins (except while
	// ih.anim.age.override poses the player at another age). desiredGait also maxes posture.
	const bool bAgeOverride = Person.bIsPlayer && !bAgeMotionExternal && CVarAgeOverride.GetValueOnGameThread() >= 0.f;
	Next.Stoop = (bAgeMotionSet || bMotionMatchingActive) && !bAgeOverride
		? FMath::Max(AgeBody.Stoop, Look.bValid && FMath::IsFinite(Look.Posture) ? FMath::Clamp(Look.Posture, 0.f, 1.f) : 0.f)
		: AgeBody.Stoop;
	Next.ArmSwing = AgeBody.ArmSwing;
	Next.Bounce = AgeBody.Bounce;
	Next.ToddleWobble = AgeBody.ToddleWobble;
	Next.IdleFidgetPerMin = AgeBody.IdleFidgetPerMin;
	Next.PlayRateScale = AgeBody.PlayRateScale;
	Next.bMotionMatching = bMotionMatchingActive;
	Next.HeldProp = HeldProp;
	const bool bHero = Person.bIsPlayer || (Partner.IsValid() && Partner->GetPersonView().bIsPlayer);
	const bool bVisible = !Owner->IsIndoors() && !Owner->IsHidden();
	const float Relationship = FMath::Clamp(FMath::Max(Person.Familiarity, Person.AffinityToPlayer), 0.f, 1.f);
	Next.Tier = ToUE(ihanim::tierFor(bHero, bVisible, CameraDistanceCm() / 100.0, Relationship));

	// Leg scale ~ height vs the adult reference (children's exact leg factors live in
	// the character body bands; height tracks them closely).
	const double LegScale = FMath::Clamp(HeightCm / kAdultReferenceHeightCm, 0.3f, 1.3f);
	if (bMotionMatchingActive)
	{
		// Desired speed (Motion Matching only), from the director's pace.
		float Requested = RequestedSpeedCmS;
		if (Requested < 0.f)
		{
			const UCharacterMovementComponent* Move = Owner->GetCharacterMovement();
			Requested = Move ? Move->MaxWalkSpeed : 0.f;
		}
		// ANM-05: the director's pace capped at this person's gait (walk_mps x legScale x
		// WalkSpeedScale; babies crawl or cruise), jog/run only when canRun and gait.csv allow.
		const ihanim::AgeGait Age = ihanim::desiredGait(*Cat, Stage, LegScale, ToLib(AgeMotion), Requested / 100.0, bHasCane);
		Next.DesiredSpeedCmS = float(Age.desiredSpeed * 100.0);
		Next.bCanRun = Age.canJog || Age.canRun;
		Next.bCrawl = Age.crawl;
	}
	else
	{
		// Motion Matching off: no desiredGait call, only two flags from a table lookup.
		const ihanim::Gait& G = Cat->gait(Stage);
		Next.bCanRun = AgeMotion.bCanRun && !bHasCane && (G.jog > 0.0 || G.run > 0.0);
		Next.bCrawl = !(AgeMotion.WalkSpeedScale > 0.f) || (Stage == ihanim::Stage::Baby && AgeMotion.bPreferCrawl);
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
		bool bHoldIdle = false;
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
			if (PartnerRole == EIHAnimRole::Partner)
			{
				// Side b plays the row the initiator resolved, so both halves match.
				// Rebuild the initiator's view of the pair and let the lib derive side b
				// (ihanim::partnerIntent), so the UE path and the lib cannot drift.
				const UIHAnimRouterComponent* Other = P->FindComponentByClass<UIHAnimRouterComponent>();
				const FIHAnimState* OtherState = Other ? &Other->GetAnimState() : nullptr;
				if (!OtherState || !OtherState->bValid || OtherState->bLocomotion)
				{
					// The initiator has not resolved an activity yet: hold idle rather than
					// play our own ActivityAnim as side b. Its Resolve() re-resolves us.
					bHoldIdle = true;
				}
				else if (OtherState->bIdle || OtherState->Sync != EIHAnimSync::Solo)
				{
					ihanim::Intent Init;
					Init.stage = In.partnerStage;
					Init.heightCm = In.partnerHeightCm;
					Init.hasPartner = true;
					Init.partnerStage = Stage;
					Init.partnerHeightCm = HeightCm;
					ihanim::Resolution InitRes;
					// bIdle on an activity: the initiator was refused, so side b is refused too.
					InitRes.ok = !OtherState->bIdle && !OtherState->RowId.IsNone();
					InitRes.row = InitRes.ok ? ToStd(OtherState->RowId) : std::string();
					In = ihanim::partnerIntent(Init, InitRes, MoodStr, MoodIntensity);
					In.hasCane = bHasCane;
				}
				// A solo row on the initiator: no side b, this person plays its own activity.
			}
		}
		Next.bLocomotion = false;
		Next.bIdle = false;
		if (!bHoldIdle) R = ihanim::resolve(*Cat, In);
		if (!R.ok)
		{
			// Nothing fits, or a content rule refused the only fit: stand in the stage idle.
			if (!bHoldIdle && !bWarnedRefused)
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
	Next.Role = ToUE(R.role);
	Next.MoodTag = ToName(R.mmTag);
	Next.BodyAdditiveRow = ToName(R.bodyAdditive);
	Next.BodyAdditiveWeight = float(R.additiveWeight);
	// The planner's face id wins over the mood's default face.
	Next.FaceRow = Owner->ActivityFace.IsNone() ? ToName(R.face) : Owner->ActivityFace;
	Next.HeightBand = ToUE(R.band);
	Next.bExactBand = R.exactBand;
	Next.TimeoutSeconds = float(R.timeoutS);

	if (Next.RowId != State.RowId || Next.ClipStage != State.ClipStage || Next.Role != State.Role)
	{
		CurrentClip = Next.bValid ? Sub->FindClip(Next.RowId, FName(UTF8_TO_TCHAR(ihanim::toString(R.clipStage))), Next.Role) : nullptr;
	}
	const bool bPairChanged = Next.RowId != State.RowId || Next.bValid != State.bValid || Next.Role != State.Role
		|| Next.bIdle != State.bIdle || Next.bLocomotion != State.bLocomotion;
	State = Next;

	// The initiator's row changed: side b must follow now, not at its next tick.
	// The guard stops two routers from re-resolving each other in a loop.
	static bool GNotifyingPartner = false;
	if (bPairChanged && PartnerRole == EIHAnimRole::Initiator && !GNotifyingPartner)
	{
		if (AIHCharacter* P = Partner.Get())
		{
			if (UIHAnimRouterComponent* Other = P->FindComponentByClass<UIHAnimRouterComponent>())
			{
				if (Other != this && Other->PartnerRole == EIHAnimRole::Partner)
				{
					GNotifyingPartner = true;
					Other->Resolve();
					GNotifyingPartner = false;
				}
			}
		}
	}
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
