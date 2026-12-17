// WLD-10: spawns World art's runtime pieces in game worlds. A game by Apoth/TP.
#include "IHWorldSubsystem.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "IHStreetDressing.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

static TAutoConsoleVariable<int32> CVarWorldDressing(
	TEXT("ih.world.dressing"), 1,
	TEXT("World art street dressing (kit props along streets and lots): 1 = on, 0 = off. Read when a game world begins play."));

void UIHWorldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (CVarWorldDressing.GetValueOnGameThread() == 0 || FParse::Param(FCommandLine::Get(), TEXT("ihnodressing"))) return;
	FActorSpawnParameters Params;
	Params.Name = TEXT("IHStreetDressing");
	Params.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Dressing = InWorld.SpawnActor<AIHStreetDressing>(AIHStreetDressing::StaticClass(), FTransform::Identity, Params);
}
