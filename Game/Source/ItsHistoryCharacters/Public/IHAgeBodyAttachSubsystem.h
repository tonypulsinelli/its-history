// Gives every AIHCharacter in a game world a UIHAgeBodyComponent by listening
// for spawned actors (no change to the town director needed).
// It's History, a game by Apoth/TP. Characters studio.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "IHAgeBodyAttachSubsystem.generated.h"

UCLASS()
class ITSHISTORYCHARACTERS_API UIHAgeBodyAttachSubsystem : public UWorldSubsystem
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
