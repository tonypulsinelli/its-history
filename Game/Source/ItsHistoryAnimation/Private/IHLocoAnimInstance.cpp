// It's History, a game by Apoth/TP. Animation studio (ANM-10).
// *** UNTESTED IN UE until the PC builds it.
#include "IHLocoAnimInstance.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "GameFramework/Actor.h"

namespace
{
constexpr float kEps = 0.01f;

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

	// Worker-side state.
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
		const float Rate = FMath::Clamp(S / RefSpeed, 0.6f, 1.6f);
		const double Cycle = FMath::Lerp(LengthOf(Walk), Run ? LengthOf(Run) : LengthOf(Walk), double(RunWeight));
		if (MoveWeight > 0.f) Phase = FMath::Fmod(Phase + Dt * Rate / Cycle, 1.0);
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

	virtual bool Evaluate(FPoseContext& Output) override
	{
		if (!Idle && !Walk)
		{
			Output.ResetToRefPose();
			return true;
		}
		if (!Idle || MoveWeight >= 1.f - kEps)
		{
			EvalLoco(Output);
			return true;
		}
		if (MoveWeight <= kEps)
		{
			SampleInto(Idle, IdleTime, Output);
			return true;
		}
		FPoseContext I(this), L(this);
		SampleInto(Idle, IdleTime, I);
		EvalLoco(L);
		BlendInto(I, L, 1.f - MoveWeight, Output);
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
