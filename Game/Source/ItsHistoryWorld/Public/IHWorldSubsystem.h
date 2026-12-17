// WLD-10: spawns World art's runtime pieces in game worlds. A game by Apoth/TP.
// Today: AIHStreetDressing (off with ih.world.dressing 0 or -ihnodressing).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "IHWorldSubsystem.generated.h"

class AIHStreetDressing;

UCLASS()
class ITSHISTORYWORLD_API UIHWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	UFUNCTION(BlueprintPure, Category = "ItsHistory|World")
	AIHStreetDressing* GetStreetDressing() const { return Dressing; }

private:
	UPROPERTY(Transient) TObjectPtr<AIHStreetDressing> Dressing;
};
