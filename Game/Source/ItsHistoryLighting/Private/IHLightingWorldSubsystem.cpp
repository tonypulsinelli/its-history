#include "IHLightingWorldSubsystem.h"

#include "IHLightProof.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void UIHLightingWorldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (FParse::Param(FCommandLine::Get(), TEXT("ihlightproof")))
	{
		InWorld.SpawnActor<AIHLightProof>(AIHLightProof::StaticClass(), FTransform::Identity);
	}
}
