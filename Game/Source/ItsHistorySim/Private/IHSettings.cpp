#include "IHSettings.h"

UIHSettings::UIHSettings()
{
	SecondsPerWeek = { 11.f, 16.6f, 22.f };
	SpeedMultipliers = { 1.f, 4.f, 20.f, 120.f };
}

float UIHSettings::GetSecondsPerWeek() const
{
	const int32 Index = int32(LifePreset);
	const float Value = SecondsPerWeek.IsValidIndex(Index) ? SecondsPerWeek[Index] : 16.6f;
	return FMath::Max(0.01f, Value);
}

float UIHSettings::GetSpeedMultiplier(EIHSpeed Speed) const
{
	if (Speed == EIHSpeed::Paused) return 0.f;
	const int32 Index = int32(Speed) - 1;
	return SpeedMultipliers.IsValidIndex(Index) ? FMath::Max(0.f, SpeedMultipliers[Index]) : 1.f;
}
