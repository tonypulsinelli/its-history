#include "IHCharacterLooks.h"

#include "IHSimSubsystem.h"
#include "Engine/GameInstance.h"

THIRD_PARTY_INCLUDES_START
#include "ItsHistoryCharacters/AgeMotion.h"
#include "ItsHistoryCharacters/Appearance.h"
#include "ItsHistoryCharacters/Lineage.h"
#include "ItsHistoryCharacters/MetaHuman.h"
THIRD_PARTY_INCLUDES_END

namespace
{
	FLinearColor ToLinear(const ihc::Color& C)
	{
		auto Byte = [](double V) { return uint8(FMath::Clamp(FMath::RoundToInt(V * 255.0), 0, 255)); };
		return FLinearColor::FromSRGBColor(FColor(Byte(C.r), Byte(C.g), Byte(C.b)));
	}

	EIHBodyBand ToBand(ihc::BodyBand B)
	{
		switch (B)
		{
		case ihc::BodyBand::Baby: return EIHBodyBand::Baby;
		case ihc::BodyBand::Toddler: return EIHBodyBand::Toddler;
		case ihc::BodyBand::Child: return EIHBodyBand::Child;
		case ihc::BodyBand::Teen: return EIHBodyBand::Teen;
		case ihc::BodyBand::Adult: return EIHBodyBand::Adult;
		}
		return EIHBodyBand::Adult;
	}

	// About four in-game days: looks are re-resolved no more often than this.
	constexpr float kAgeStepYears = 4.f / 365.f;
}

void UIHCharacterLooks::Deinitialize()
{
	Lineage.Reset();
	Cache.Reset();
	Super::Deinitialize();
}

UIHSimSubsystem* UIHCharacterLooks::GetSim() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetSubsystem<UIHSimSubsystem>() : nullptr;
}

void UIHCharacterLooks::ResetIfNewRun()
{
	const UIHSimSubsystem* Sim = GetSim();
	const int32 Run = Sim ? Sim->GetRunNumber() : -1;
	if (!Lineage || Run != LineageRun)
	{
		Lineage = MakeShared<ihc::Lineage>();
		Cache.Reset();
		LineageRun = Run;
	}
}

const ihc::Genome* UIHCharacterLooks::EnsureGenome(int32 PersonId)
{
	if (PersonId < 0) return nullptr;
	ResetIfNewRun();
	if (const ihc::Genome* Known = Lineage->find(PersonId)) return Known;
	UIHSimSubsystem* Sim = GetSim();
	FIHPersonView V;
	if (!Sim || !Sim->GetPerson(PersonId, V)) return nullptr;
	// Parents first, so the child inherits (the sim creates people in birth order,
	// so parents always have lower ids and this recursion ends).
	const int32 Mother = V.Mother < PersonId && EnsureGenome(V.Mother) ? V.Mother : ihc::kNoPerson;
	const int32 Father = V.Father < PersonId && EnsureGenome(V.Father) ? V.Father : ihc::kNoPerson;
	return &Lineage->add(PersonId, uint64(V.Seed), Mother, Father);
}

// Mirrors ihc::toMetaHuman's cut-offs (Libs/Characters/Private/MetaHuman.cpp); the library
// has no public age->band function yet. Keep the two in step.
EIHBodyBand UIHCharacterLooks::BodyBandForAge(float AgeYears)
{
	if (AgeYears < 1.f) return EIHBodyBand::Baby;
	if (AgeYears < 4.f) return EIHBodyBand::Toddler;
	if (AgeYears < 13.f) return EIHBodyBand::Child;
	if (AgeYears < 18.f) return EIHBodyBand::Teen;
	return EIHBodyBand::Adult;
}

FIHAgeMotionValues UIHCharacterLooks::AgeMotionFor(float AgeYears, float BodyMass, float Fitness)
{
	const ihc::Motion M = ihc::motionFor(ihc::defaultAgeMotion(), AgeYears, Fitness, BodyMass);
	FIHAgeMotionValues V;
	V.WalkSpeedScale = M.walkSpeedScale;
	V.StrideScale = M.strideScale;
	V.Stoop = M.stoop;
	V.ArmSwing = M.armSwing;
	V.Bounce = M.bounce;
	V.ToddleWobble = M.toddleWobble;
	V.IdleFidgetPerMin = M.idleFidgetPerMin;
	V.CanRun = M.canRun;
	return V;
}

bool UIHCharacterLooks::GetLook(int32 PersonId, FIHCharacterLook& Out)
{
	UIHSimSubsystem* Sim = GetSim();
	FIHPersonView V;
	return Sim && Sim->GetPerson(PersonId, V) && GetLookForView(V, Out);
}

bool UIHCharacterLooks::GetLookForView(const FIHPersonView& View, FIHCharacterLook& Out)
{
	ResetIfNewRun();
	if (const FCached* Hit = Cache.Find(View.Id))
	{
		if (FMath::Abs(Hit->AgeYears - View.AgeYears) < kAgeStepYears && BodyBandForAge(Hit->AgeYears) == BodyBandForAge(View.AgeYears))
		{
			Out = Hit->Look;
			return true;
		}
	}
	const ihc::Genome* G = EnsureGenome(View.Id);
	if (!G) return false;

	const ihc::Sex Sex = View.Sex == EIHSex::Male ? ihc::Sex::Male : ihc::Sex::Female;
	const ihc::Appearance A = ihc::resolve(*G, Sex, FMath::Max(0.0, double(View.AgeYears)), ihc::Lifestyle(), ihc::LookProfile::Natural);
	const ihc::MetaHumanLook M = ihc::toMetaHuman(A);

	FIHCharacterLook L;
	L.bValid = true;
	L.BodyBand = ToBand(M.bodyBand);
	L.HeightCm = float(A.heightCm);
	L.HeadsTall = float(A.headsTall);
	L.BodyMass = float(A.bodyMass);
	L.ShoulderWidth = float(A.shoulderWidth);
	L.HipWidth = float(A.hipWidth);
	L.Posture = float(A.posture);
	L.Skin = ToLinear(A.skin);
	L.Hair = ToLinear(A.hair);
	L.Eyes = ToLinear(A.eyeLeft);
	L.GreyFraction = float(A.greyFraction);
	L.Baldness = float(A.baldness);
	L.HairCurl = float(A.hairCurl);
	L.Wrinkles = float(A.wrinkles);
	L.FaceKey = int64(M.faceKey);

	FCached& C = Cache.FindOrAdd(View.Id);
	C.AgeYears = View.AgeYears;
	C.Look = L;
	Out = L;
	return true;
}

TArray<FString> UIHCharacterLooks::GetSharedFeatures(int32 PersonA, int32 PersonB)
{
	TArray<FString> Out;
	const ihc::Genome* A = EnsureGenome(PersonA);
	const ihc::Genome* B = EnsureGenome(PersonB);
	if (!A || !B) return Out;
	for (ihc::Feature F : ihc::sharedFeatures(*A, *B)) Out.Add(UTF8_TO_TCHAR(ihc::toString(F)));
	return Out;
}

float UIHCharacterLooks::GetResemblance(int32 PersonA, int32 PersonB)
{
	const ihc::Genome* A = EnsureGenome(PersonA);
	const ihc::Genome* B = EnsureGenome(PersonB);
	return A && B ? float(ihc::resemblance(*A, *B)) : 0.f;
}
