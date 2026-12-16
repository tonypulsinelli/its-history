// Spawns the light proof (-ihlightproof) in game worlds. Nothing else yet.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "IHLightingWorldSubsystem.generated.h"

UCLASS()
class ITSHISTORYLIGHTING_API UIHLightingWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
};
