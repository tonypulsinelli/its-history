// Spawns the VFX director in every game world (not the editor's own worlds).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "IHVfxSubsystem.generated.h"

class AIHVfxDirector;

UCLASS()
class ITSHISTORYVFX_API UIHVfxSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	UFUNCTION(BlueprintPure, Category = "ItsHistory|VFX")
	AIHVfxDirector* GetDirector() const { return Director; }

private:
	UPROPERTY(Transient) TObjectPtr<AIHVfxDirector> Director;
};
