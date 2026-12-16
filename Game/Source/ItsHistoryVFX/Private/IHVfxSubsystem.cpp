#include "IHVfxSubsystem.h"

#include "IHVfxDirector.h"
#include "Engine/World.h"

void UIHVfxSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!InWorld.IsGameWorld() || Director) return;
	FActorSpawnParameters P;
	P.Name = TEXT("IHVfxDirector");
	P.ObjectFlags |= RF_Transient;
	Director = InWorld.SpawnActor<AIHVfxDirector>(P);
}
