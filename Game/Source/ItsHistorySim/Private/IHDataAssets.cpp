#include "IHDataAssets.h"
#include "IHBuildingActor.h"
#include "IHCharacter.h"

TSoftClassPtr<AIHBuildingActor> UIHBuildingKit::PickClass(const FIHBuildingView& View) const
{
	if (View.Kind == EIHBuildingKind::Workplace)
	{
		if (const TSoftClassPtr<AIHBuildingActor>* ByName = WorkplacesByName.Find(View.Name))
		{
			return *ByName;
		}
	}
	if (View.Kind == EIHBuildingKind::House && HouseVariants.Num() > 0)
	{
		// Seed and generation together: a rebuilt lot may get a different house.
		const uint32 Hash = HashCombine(GetTypeHash(View.AppearanceSeed), GetTypeHash(View.Generation));
		return HouseVariants[Hash % uint32(HouseVariants.Num())];
	}
	if (const TSoftClassPtr<AIHBuildingActor>* ByKind = Classes.Find(View.Kind))
	{
		return *ByKind;
	}
	return nullptr;
}

FIHGrade FIHGrade::Lerp(const FIHGrade& A, const FIHGrade& B, float Alpha)
{
	FIHGrade G = Alpha < 0.5f ? A : B;
	G.Saturation = FMath::Lerp(A.Saturation, B.Saturation, Alpha);
	G.Contrast = FMath::Lerp(A.Contrast, B.Contrast, Alpha);
	G.Tint = FMath::Lerp(A.Tint, B.Tint, Alpha);
	G.WhiteTemp = FMath::Lerp(A.WhiteTemp, B.WhiteTemp, Alpha);
	G.Vignette = FMath::Lerp(A.Vignette, B.Vignette, Alpha);
	G.FilmGrain = FMath::Lerp(A.FilmGrain, B.FilmGrain, Alpha);
	G.Bloom = FMath::Lerp(A.Bloom, B.Bloom, Alpha);
	G.LutIntensity = FMath::Lerp(A.LutIntensity, B.LutIntensity, Alpha);
	return G;
}

UIHEraLook::UIHEraLook()
{
	// Memory: warm, faded, grainy.
	TimeSkipGrade.Saturation = 0.45f;
	TimeSkipGrade.Contrast = 0.95f;
	TimeSkipGrade.Tint = FLinearColor(1.f, 0.9f, 0.74f);
	TimeSkipGrade.WhiteTemp = 4800.f;
	TimeSkipGrade.Vignette = 0.75f;
	TimeSkipGrade.FilmGrain = 0.35f;
	TimeSkipGrade.Bloom = 1.0f;
	// Death: the colour drains out.
	DyingGrade.Saturation = 0.1f;
	DyingGrade.Contrast = 1.1f;
	DyingGrade.Tint = FLinearColor(0.92f, 0.93f, 0.96f);
	DyingGrade.Vignette = 0.9f;
	DyingGrade.FilmGrain = 0.2f;
}

FIHGrade UIHEraLook::GradeForLife(int32 LifeNumber, int32 GapYears, int32 Year) const
{
	if (GapGrades.Num() == 0) return GradeForYear(Year);
	if (LifeNumber <= 1) return FirstLifeGrade;
	for (const FIHGapGrade& G : GapGrades)
	{
		if (GapYears >= G.MinGapYears && GapYears <= G.MaxGapYears) return G.Grade;
	}
	// Outside every band (e.g. a causal loop's zero-year gap): the nearest band.
	const FIHGapGrade* Best = &GapGrades[0];
	int32 BestDist = MAX_int32;
	for (const FIHGapGrade& G : GapGrades)
	{
		const int32 D = GapYears < G.MinGapYears ? G.MinGapYears - GapYears : GapYears - G.MaxGapYears;
		if (D < BestDist) { BestDist = D; Best = &G; }
	}
	return Best->Grade;
}

FIHGrade UIHEraLook::GradeForYear(int32 Year) const
{
	if (EraKeys.Num() == 0) return FIHGrade();
	if (Year <= EraKeys[0].Year) return EraKeys[0].Grade;
	for (int32 i = 1; i < EraKeys.Num(); ++i)
	{
		if (Year <= EraKeys[i].Year)
		{
			const float Span = float(FMath::Max(1, EraKeys[i].Year - EraKeys[i - 1].Year));
			return FIHGrade::Lerp(EraKeys[i - 1].Grade, EraKeys[i].Grade, float(Year - EraKeys[i - 1].Year) / Span);
		}
	}
	return EraKeys.Last().Grade;
}
