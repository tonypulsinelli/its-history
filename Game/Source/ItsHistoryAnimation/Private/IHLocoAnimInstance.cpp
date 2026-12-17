// It's History, a game by Apoth/TP. Animation studio (ANM-10).
// *** UNTESTED IN UE until the PC builds it.
#include "IHLocoAnimInstance.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/Skeleton.h"
#include "Engine/World.h"
#include "AnimationRuntime.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "IHAnimRouterComponent.h"

namespace
{
constexpr float kEps = 0.01f;
constexpr float kActivityFadePerSec = 4.f;  // 0.25 s in and out

TAutoConsoleVariable<int32> CVarActivity(
	TEXT("ih.anim.activity"), 1,
	TEXT("ANM-04: play the router's activity clip on the native body when one exists on its skeleton (1, default); 0 = locomotion only."),
	ECVF_Default);

TAutoConsoleVariable<int32> CVarAgePose(
	TEXT("ih.anim.agepose"), 1,
	TEXT("ANM-12 age layer on the native body: 1 = stoop, arm swing, stride rate, bounce, wobble (default); 0 = plain GASP loops."),
	ECVF_Default);

// Age layer tuning (mesh component space: the UEFN mannequin faces +Y, Z up).
constexpr float kAdultArmSwing = 0.65f;   // age_motion.json at 30: GASP's own swing
constexpr float kAdultBounce = 0.45f;     // ditto: only extra bounce is added
constexpr float kMaxStoopDeg = 42.f;      // spine pitch at Stoop 1
constexpr float kMaxWobbleDeg = 7.f;      // pelvis roll at ToddleWobble 1
constexpr float kMaxExtraBounceCm = 6.f;  // pelvis lift at (Bounce - adult) = 1
const FVector kLateral(1.f, 0.f, 0.f);    // pitch axis; negative angle bends forward (+Y)
const FVector kForward(0.f, 1.f, 0.f);    // roll axis

struct FBoneDelta
{
	const TCHAR* Name;
	float Stoop;   // share of the stoop angle (negative = counter-rotate: the head comes back up, ~15% droop left)
	float Wobble;  // share of the wobble roll
};
const FBoneDelta kAgeBones[] = {
	{TEXT("pelvis"), 0.f, 1.f},
	{TEXT("spine_01"), 0.10f, -0.35f},
	{TEXT("spine_02"), 0.18f, -0.25f},
	{TEXT("spine_03"), 0.24f, 0.f},
	{TEXT("spine_04"), 0.26f, 0.f},
	{TEXT("spine_05"), 0.22f, 0.f},
	{TEXT("neck_01"), -0.50f, -0.2f},
	{TEXT("head"), -0.35f, -0.2f},
};
const TCHAR* const kArmBones[] = {
	TEXT("clavicle_l"), TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"),
	TEXT("clavicle_r"), TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"),
};

FCompactPoseBoneIndex FindBone(const FBoneContainer& BC, const TCHAR* Name)
{
	const int32 MeshIdx = BC.GetPoseBoneIndexForBoneName(FName(Name));
	return MeshIdx == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : BC.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIdx));
}

// ANM-13 umbrella hold: right arm raised forward, forearm up, hand about shoulder height in front.
constexpr float kUmbrellaUpperDeg = 45.f;   // upperarm_r swing forward from the idle pose
constexpr float kUmbrellaLowerDeg = 80.f;   // lowerarm_r bend up
constexpr float kPropFadePerSec = 3.f;
const TCHAR* const kRightArm[] = {TEXT("clavicle_r"), TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r")};

// Component-space rotation of a bone, from its local chain.
FQuat ComponentRotation(const FCompactPose& Pose, FCompactPoseBoneIndex I)
{
	FQuat R = FQuat::Identity;
	while (I.IsValid())
	{
		R = Pose[I].GetRotation() * R;
		I = Pose.GetParentBoneIndex(I);
	}
	return R;
}

double LengthOf(const UAnimSequenceBase* Seq)
{
	return Seq ? FMath::Max(double(Seq->GetPlayLength()), 0.05) : 1.0;
}

// One looping clip at Time into Out, root bone pinned to its reference pose (the
// capsule moves the actor; GASP's loops carry root motion on the root bone).
void SampleInto(const UAnimSequenceBase* Seq, double Time, FPoseContext& Out)
{
	if (!Seq)
	{
		Out.ResetToRefPose();
		return;
	}
	FAnimationPoseData Data(Out);
	Seq->GetAnimationPose(Data, FAnimExtractContext(FMath::Fmod(FMath::Max(Time, 0.0), LengthOf(Seq)), false));
	if (Out.Pose.GetNumBones() > 0)
	{
		const FCompactPoseBoneIndex Root(0);
		Out.Pose[Root] = Out.Pose.GetBoneContainer().GetRefPoseTransform(Root);
	}
}

void BlendInto(FPoseContext& A, FPoseContext& B, float WeightOfA, FPoseContext& Out)
{
	FAnimationPoseData DA(A), DB(B), DOut(Out);
	FAnimationRuntime::BlendTwoPosesTogether(DA, DB, WeightOfA, DOut);
}

struct FIHLocoProxy : public FAnimInstanceProxy
{
	explicit FIHLocoProxy(UAnimInstance* InInstance) : FAnimInstanceProxy(InInstance) {}

	// Copied on the game thread (PreUpdate).
	const UAnimSequenceBase* Idle = nullptr;
	const UAnimSequenceBase* Walk = nullptr;
	const UAnimSequenceBase* Run = nullptr;
	float Speed = 0.f;
	float WalkRef = 160.f;
	float RunRef = 450.f;
	// ANM-12 age layer, copied from the router's FIHAnimState.
	bool bAgePose = false;
	float Stoop = 0.f;
	float ArmSwing = kAdultArmSwing;
	float Bounce = kAdultBounce;
	float Wobble = 0.f;
	float PlayRateScale = 1.f;
	// ANM-13 held prop, copied from the router.
	bool bUmbrellaIn = false;
	float UmbrellaWeight = 0.f;  // worker side
	// ANM-04 activity clip, copied from the router.
	const UAnimSequenceBase* ActivityIn = nullptr;
	float ActivityRate = 1.f;

	// Worker-side state.
	const UAnimSequenceBase* ActivityPlaying = nullptr;  // fading in, held, or fading out
	double ActivityTime = 0.0;
	float ActivityWeight = 0.f;
	float SmoothSpeed = 0.f;
	double IdleTime = 0.0;
	double Phase = 0.0;      // 0..1 through the walk/run cycle (both kept in step)
	float MoveWeight = 0.f;  // idle -> locomotion
	float RunWeight = 0.f;   // walk -> run

protected:
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override
	{
		FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
		const UIHLocoAnimInstance* A = CastChecked<UIHLocoAnimInstance>(InAnimInstance);
		Idle = A->Idle;
		Walk = A->Walk;
		Run = A->Run;
		WalkRef = FMath::Max(A->WalkRefSpeed, 10.f);
		RunRef = FMath::Max(A->RunRefSpeed, WalkRef + 10.f);
		float S = 0.f;
		if (const AActor* Owner = A->GetOwningActor())
		{
			FVector V = Owner->GetVelocity();
			V.Z = 0.f;
			// Children are the whole figure scaled down: read their speed at adult size.
			S = V.Size() / FMath::Max(float(Owner->GetActorScale3D().Z), 0.1f);
		}
		Speed = S;

		UIHLocoAnimInstance* Mut = CastChecked<UIHLocoAnimInstance>(InAnimInstance);
		if (!Mut->bLookedForRouter)
		{
			Mut->bLookedForRouter = true;
			if (const AActor* Owner = Mut->GetOwningActor()) Mut->Router = Owner->FindComponentByClass<UIHAnimRouterComponent>();
		}
		const UIHAnimRouterComponent* R = Mut->Router.Get();
		// ANM-04: the router's activity row on this skeleton.
		FName Key;
		if (R && CVarActivity.GetValueOnGameThread() != 0)
		{
			const FIHAnimState& AS = R->GetAnimState();
			if (AS.bValid && !AS.bLocomotion && !AS.RowId.IsNone())
				Key = FName(*FString::Printf(TEXT("%s/%d/%d"), *AS.RowId.ToString(), int32(AS.ClipStage), int32(AS.Role)));
		}
		const UWorld* World = Mut->GetWorld();
		const double Now = World ? World->GetTimeSeconds() : 0.0;
		if (Key != Mut->ActivityKey || (!Key.IsNone() && !Mut->Activity && Now >= Mut->ActivityRetryAt))
		{
			Mut->ActivityKey = Key;
			Mut->Activity = Key.IsNone() ? nullptr : R->GetActivityClipFor(Mut->CurrentSkeleton);
			Mut->ActivityRetryAt = Now + 2.0;  // misses are cached by the catalog: a retry is cheap
		}
		ActivityIn = Mut->Activity;
		bUmbrellaIn = R && R->GetAnimState().HeldProp == FName(TEXT("umbrella"));
		const float ActRate = R ? R->GetAnimState().PlayRate : 1.f;
		ActivityRate = (FMath::IsFinite(ActRate) && ActRate > 0.f) ? FMath::Clamp(ActRate, 0.25f, 3.f) : 1.f;
		bAgePose = R && CVarAgePose.GetValueOnGameThread() != 0;
		if (bAgePose)
		{
			const FIHAnimState& St = R->GetAnimState();
			auto Unit = [](float V, float Def) { return FMath::IsFinite(V) ? FMath::Clamp(V, 0.f, 1.f) : Def; };
			Stoop = Unit(St.Stoop, 0.f);
			ArmSwing = Unit(St.ArmSwing, kAdultArmSwing);
			Bounce = Unit(St.Bounce, kAdultBounce);
			Wobble = Unit(St.ToddleWobble, 0.f);
			PlayRateScale = FMath::IsFinite(St.PlayRateScale) ? FMath::Clamp(St.PlayRateScale, 0.6f, 1.6f) : 1.f;
		}
		else
		{
			Stoop = 0.f;
			ArmSwing = kAdultArmSwing;
			Bounce = kAdultBounce;
			Wobble = 0.f;
			PlayRateScale = 1.f;
		}
	}

	virtual void Update(float DeltaSeconds) override
	{
		FAnimInstanceProxy::Update(DeltaSeconds);
		const float Dt = FMath::Clamp(DeltaSeconds, 0.f, 0.25f);
		SmoothSpeed = FMath::FInterpTo(SmoothSpeed, Speed, Dt, 8.f);
		const float S = SmoothSpeed;
		IdleTime += Dt;
		MoveWeight = Walk ? FMath::Clamp((S - 8.f) / FMath::Max(WalkRef * 0.5f - 8.f, 1.f), 0.f, 1.f) : 0.f;
		RunWeight = (Walk && Run) ? FMath::Clamp((S - WalkRef) / (RunRef - WalkRef), 0.f, 1.f) : 0.f;
		const float RefSpeed = FMath::Lerp(WalkRef, RunRef, RunWeight);
		// ANM-12: shorter strides at the same speed = more steps (PlayRateScale, 1 for adults).
		const float Rate = FMath::Clamp(S / RefSpeed, 0.6f, 1.6f) * PlayRateScale;
		const double Cycle = FMath::Lerp(LengthOf(Walk), Run ? LengthOf(Run) : LengthOf(Walk), double(RunWeight));
		if (MoveWeight > 0.f) Phase = FMath::Fmod(Phase + Dt * Rate / Cycle, 1.0);

		// Activity: fade the old clip out before the new one comes in (no pop between rows).
		if (ActivityIn != ActivityPlaying)
		{
			ActivityWeight = FMath::Max(ActivityWeight - Dt * kActivityFadePerSec, 0.f);
			if (ActivityWeight <= 0.f)
			{
				ActivityPlaying = ActivityIn;
				ActivityTime = 0.0;
			}
		}
		else if (ActivityPlaying)
		{
			ActivityWeight = FMath::Min(ActivityWeight + Dt * kActivityFadePerSec, 1.f);
		}
		if (ActivityPlaying) ActivityTime += Dt * ActivityRate;
		UmbrellaWeight = FMath::Clamp(UmbrellaWeight + (bUmbrellaIn ? Dt : -Dt) * kPropFadePerSec, 0.f, 1.f);
	}

	void EvalLoco(FPoseContext& Out)
	{
		if (!Walk)
		{
			SampleInto(Idle, IdleTime, Out);
			return;
		}
		if (!Run || RunWeight <= kEps)
		{
			SampleInto(Walk, Phase * LengthOf(Walk), Out);
			return;
		}
		if (RunWeight >= 1.f - kEps)
		{
			SampleInto(Run, Phase * LengthOf(Run), Out);
			return;
		}
		FPoseContext W(this), R(this);
		SampleInto(Walk, Phase * LengthOf(Walk), W);
		SampleInto(Run, Phase * LengthOf(Run), R);
		BlendInto(W, R, 1.f - RunWeight, Out);
	}

	// ANM-12: age on top of the sampled pose. Arms first (toward the idle pose), then
	// stoop, wobble and bounce as component-space deltas on the spine chain.
	void ApplyAge(FPoseContext& Out)
	{
		if (!bAgePose || Out.Pose.GetNumBones() == 0) return;
		FCompactPose& Pose = Out.Pose;
		const FBoneContainer& BC = Pose.GetBoneContainer();

		// Less arm swing than GASP's adult walk: pull the arms toward the idle pose.
		// (Never over an activity clip: its arms are the point.)
		const float Damp = FMath::Clamp(1.f - ArmSwing / kAdultArmSwing, 0.f, 0.85f) * MoveWeight * (1.f - ActivityWeight);
		if (Damp > kEps && Idle)
		{
			FPoseContext I(this);
			SampleInto(Idle, IdleTime, I);
			for (const TCHAR* Name : kArmBones)
			{
				const FCompactPoseBoneIndex B = FindBone(BC, Name);
				if (!B.IsValid()) continue;
				FTransform& T = Pose[B];
				T.SetRotation(FQuat::Slerp(T.GetRotation(), I.Pose[B].GetRotation(), Damp).GetNormalized());
			}
		}

		const float Step = float(FMath::Sin(2.0 * PI * Phase));  // one sway per stride cycle
		const float StoopRad = FMath::DegreesToRadians(Stoop * kMaxStoopDeg);
		const float WobbleRad = FMath::DegreesToRadians(Wobble * kMaxWobbleDeg) *
			FMath::Lerp(0.35f * float(FMath::Sin(IdleTime * 1.7)), Step, MoveWeight);
		if (StoopRad > 1e-4f || FMath::Abs(WobbleRad) > 1e-4f)
		{
			// Parent rotations from the unmodified pose first, then apply: L' = P^-1 * Q * P * L.
			constexpr int32 N = UE_ARRAY_COUNT(kAgeBones);
			TArray<FCompactPoseBoneIndex, TInlineAllocator<N>> Idx;
			TArray<FQuat, TInlineAllocator<N>> Parent;
			for (int32 K = 0; K < N; ++K)
			{
				const FCompactPoseBoneIndex B = FindBone(BC, kAgeBones[K].Name);
				const FCompactPoseBoneIndex P = B.IsValid() ? Pose.GetParentBoneIndex(B) : FCompactPoseBoneIndex(INDEX_NONE);
				Idx.Add(B);
				Parent.Add(P.IsValid() ? ComponentRotation(Pose, P) : FQuat::Identity);
			}
			for (int32 K = 0; K < N; ++K)
			{
				if (!Idx[K].IsValid()) continue;
				const FQuat Q = FQuat(kForward, WobbleRad * kAgeBones[K].Wobble) * FQuat(kLateral, -StoopRad * kAgeBones[K].Stoop);
				FTransform& T = Pose[Idx[K]];
				T.SetRotation((Parent[K].Inverse() * Q * Parent[K] * T.GetRotation()).GetNormalized());
			}
		}

		// Children bounce more than GASP's adult walk: lift the pelvis twice per cycle.
		const float Extra = FMath::Max(Bounce - kAdultBounce, 0.f) * kMaxExtraBounceCm * MoveWeight;
		if (Extra > 0.01f)
		{
			const FCompactPoseBoneIndex Pelvis = FindBone(BC, TEXT("pelvis"));
			if (Pelvis.IsValid())
			{
				const float Lift = Extra * 0.5f * (1.f - float(FMath::Cos(4.0 * PI * Phase)));
				const FCompactPoseBoneIndex P = Pose.GetParentBoneIndex(Pelvis);
				const FQuat PR = P.IsValid() ? ComponentRotation(Pose, P) : FQuat::Identity;
				Pose[Pelvis].AddToTranslation(PR.Inverse().RotateVector(FVector(0.f, 0.f, Lift)));
			}
		}
	}

	// ANM-13: right arm holds an umbrella up (the body component puts the mesh in hand_r).
	// From the idle pose (no swing), swing the upper arm forward and bend the forearm up,
	// as component-space pitches about the lateral axis (same convention as the stoop).
	void ApplyProp(FPoseContext& Out)
	{
		if (UmbrellaWeight <= kEps || Out.Pose.GetNumBones() == 0) return;
		FCompactPose& Pose = Out.Pose;
		const FBoneContainer& BC = Pose.GetBoneContainer();
		if (Idle)
		{
			FPoseContext I(this);
			SampleInto(Idle, IdleTime, I);
			for (const TCHAR* Name : kRightArm)
			{
				const FCompactPoseBoneIndex B = FindBone(BC, Name);
				if (!B.IsValid()) continue;
				Pose[B].SetRotation(FQuat::Slerp(Pose[B].GetRotation(), I.Pose[B].GetRotation(), UmbrellaWeight).GetNormalized());
			}
		}
		const FCompactPoseBoneIndex Upper = FindBone(BC, TEXT("upperarm_r"));
		const FCompactPoseBoneIndex Lower = FindBone(BC, TEXT("lowerarm_r"));
		if (!Upper.IsValid() || !Lower.IsValid()) return;
		// Parents from the unmodified chain first (as ApplyAge), then apply.
		const FCompactPoseBoneIndex UP = Pose.GetParentBoneIndex(Upper);
		const FQuat PUpper = UP.IsValid() ? ComponentRotation(Pose, UP) : FQuat::Identity;
		const FQuat PLower = ComponentRotation(Pose, Pose.GetParentBoneIndex(Lower));
		// Positive pitch about +X swings a hanging arm (-Z) toward +Y, the mannequin's forward.
		const FQuat QU(kLateral, FMath::DegreesToRadians(kUmbrellaUpperDeg) * UmbrellaWeight);
		const FQuat QL(kLateral, FMath::DegreesToRadians(kUmbrellaLowerDeg) * UmbrellaWeight);
		Pose[Upper].SetRotation((PUpper.Inverse() * QU * PUpper * Pose[Upper].GetRotation()).GetNormalized());
		Pose[Lower].SetRotation((PLower.Inverse() * QL * PLower * Pose[Lower].GetRotation()).GetNormalized());
	}

	void EvalBase(FPoseContext& Output)
	{
		if (!Idle || MoveWeight >= 1.f - kEps)
		{
			EvalLoco(Output);
			return;
		}
		if (MoveWeight <= kEps)
		{
			SampleInto(Idle, IdleTime, Output);
			return;
		}
		FPoseContext I(this), L(this);
		SampleInto(Idle, IdleTime, I);
		EvalLoco(L);
		BlendInto(I, L, 1.f - MoveWeight, Output);
	}

	virtual bool Evaluate(FPoseContext& Output) override
	{
		if (!Idle && !Walk && !ActivityPlaying)
		{
			Output.ResetToRefPose();
			return true;
		}
		if (ActivityPlaying && ActivityWeight >= 1.f - kEps)
		{
			SampleInto(ActivityPlaying, ActivityTime, Output);
		}
		else if (!ActivityPlaying || ActivityWeight <= kEps)
		{
			EvalBase(Output);
		}
		else
		{
			FPoseContext Base(this), Act(this);
			EvalBase(Base);
			SampleInto(ActivityPlaying, ActivityTime, Act);
			BlendInto(Base, Act, 1.f - ActivityWeight, Output);
		}
		// Age shapes activities too (an elder's stoop stays while they sit or talk).
		ApplyAge(Output);
		ApplyProp(Output);
		return true;
	}
};
}  // namespace

void UIHLocoAnimInstance::SetClips(UAnimSequenceBase* InIdle, UAnimSequenceBase* InWalk, UAnimSequenceBase* InRun)
{
	Idle = InIdle;
	Walk = InWalk;
	Run = InRun;
}

FAnimInstanceProxy* UIHLocoAnimInstance::CreateAnimInstanceProxy()
{
	return new FIHLocoProxy(this);
}

void UIHLocoAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete static_cast<FIHLocoProxy*>(InProxy);
}
