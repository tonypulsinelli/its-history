// Gives every AIHCharacter in a game world an animation router, without any
// change to the town director: it listens for spawned actors.
// It's History, a game by Apoth/TP. *** UNTESTED IN UE until the PC builds it.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "IHAnimAttachSubsystem.generated.h"

UCLASS()
class ITSHISTORYANIMATION_API UIHAnimAttachSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

private:
	void OnActorSpawned(AActor* Actor);
	FDelegateHandle SpawnHandle;
};
