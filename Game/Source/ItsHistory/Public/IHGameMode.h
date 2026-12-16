// Boots the slice on any level, including an empty one: spawns the
// atmosphere (if the level has no sun of its own) and the town director,
// then starts a run. -ihshots runs the scripted shot director and quits.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "IHGameMode.generated.h"

UCLASS()
class ITSHISTORY_API AIHGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AIHGameMode();

protected:
	virtual void BeginPlay() override;
};
