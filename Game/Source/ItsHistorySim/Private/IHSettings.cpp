#include "IHSettings.h"

UIHSettings::UIHSettings()
{
	SpeedMultipliers = { 1.f, 4.f, 20.f, 120.f };
}

FString UIHSettings::GetPresetName() const
{
	return PresetName(LifePreset);
}

FString UIHSettings::PresetName(EIHLifePreset Preset)
{
	switch (Preset)
	{
	case EIHLifePreset::Brisk: return TEXT("Brisk");
	case EIHLifePreset::Unhurried: return TEXT("Unhurried");
	case EIHLifePreset::Demo: return TEXT("Demo");
	default: return TEXT("Standard");
	}
}

float UIHSettings::GetSpeedMultiplier(EIHSpeed Speed) const
{
	if (Speed == EIHSpeed::Paused) return 0.f;
	const int32 Index = int32(Speed) - 1;
	return SpeedMultipliers.IsValidIndex(Index) ? FMath::Max(0.f, SpeedMultipliers[Index]) : 1.f;
}
