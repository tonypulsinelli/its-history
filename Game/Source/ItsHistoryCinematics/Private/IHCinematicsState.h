// Libs/Cinematics state held by UIHCinematicsSubsystem (private to the module).
#pragma once

#include "CoreMinimal.h"

THIRD_PARTY_INCLUDES_START
#include <algorithm>
#include "ItsHistoryCinematics/Birth.h"
#include "ItsHistoryCinematics/Death.h"
#include "ItsHistoryCinematics/Milestone.h"
#include "ItsHistoryCinematics/TimeSkip.h"
THIRD_PARTY_INCLUDES_END

struct FIHCinematicsState
{
	ihcine::SkipTuning Tuning = ihcine::defaultSkipTuning();
	ihcine::SkipInput Input;
	ihcine::SkipPlan Plan;

	ihcine::DeathTuning DeathTuning = ihcine::defaultDeathTuning();
	ihcine::BirthTuning BirthTuning = ihcine::defaultBirthTuning();
	ihcine::MilestoneTuning MilestoneTuning = ihcine::defaultMilestoneTuning();
	ihcine::DeathPlan Death;
	ihcine::BirthPlan Birth;
	ihcine::MilestonePlan Milestone;
};

namespace IHCine
{
	inline ihcine::Vec3 ToV(const FVector& V) { return ihcine::Vec3{V.X, V.Y, V.Z}; }
	inline FVector ToF(const ihcine::Vec3& V) { return FVector(V.x, V.y, V.z); }
}
