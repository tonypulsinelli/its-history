#include "IHGameMode.h"

#include "ItsHistory.h"
#include "IHAtmosphere.h"
#include "IHCameraPawn.h"
#include "IHDebugHUD.h"
#include "IHPlayerController.h"
#include "IHSettings.h"
#include "IHShotDirector.h"
#include "IHSimSubsystem.h"
#include "IHTownDirector.h"

#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"

AIHGameMode::AIHGameMode()
{
	DefaultPawnClass = AIHCameraPawn::StaticClass();
	PlayerControllerClass = AIHPlayerController::StaticClass();
	HUDClass = AIHDebugHUD::StaticClass();
}

void AIHGameMode::BeginPlay()
{
	Super::BeginPlay();
	UWorld* World = GetWorld();

	// A level made by the world-art studio brings its own sky; an empty level gets ours.
	bool bHasSky = false;
	for (TActorIterator<AIHAtmosphere> It(World); It; ++It) bHasSky = true;
	for (TActorIterator<ADirectionalLight> It(World); It; ++It) bHasSky = true;
	if (!bHasSky)
	{
		const UIHSettings* S = UIHSettings::Get();
		UClass* AtmosphereClass = AIHAtmosphere::StaticClass();
		if (!S->AtmosphereClass.IsNull())
		{
			if (UClass* Custom = S->AtmosphereClass.LoadSynchronous()) AtmosphereClass = Custom;
		}
		World->SpawnActor<AIHAtmosphere>(AtmosphereClass, FTransform::Identity);
	}
	if (!AIHTownDirector::Get(this))
	{
		World->SpawnActor<AIHTownDirector>(AIHTownDirector::StaticClass(), FTransform::Identity);
	}

	const bool bShots = FParse::Param(FCommandLine::Get(), TEXT("ihshots")) || FParse::Param(FCommandLine::Get(), TEXT("ihsmoke"));
	if (UIHSimSubsystem* Sim = UIHSimSubsystem::Get(this))
	{
		// Shots use a fixed town unless -ihseed= says otherwise.
		const bool bSeedGiven = FCString::Strifind(FCommandLine::Get(), TEXT("-ihseed=")) != nullptr;
		Sim->StartNewRun(bShots && !bSeedGiven ? 1 : 0);
	}
	if (bShots)
	{
		World->SpawnActor<AIHShotDirector>(AIHShotDirector::StaticClass(), FTransform::Identity);
	}
	UE_LOG(LogItsHistory, Log, TEXT("It's History slice started (%s)."), *UIHSettings::Get()->CreatorCredit);
}
