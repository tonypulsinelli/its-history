// It's History, a game by Apoth/TP. Animation studio.
#include "IHAnimAttachSubsystem.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "IHAnimRouterComponent.h"
#include "IHCharacter.h"

bool UIHAnimAttachSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

void UIHAnimAttachSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	for (TActorIterator<AIHCharacter> It(&InWorld); It; ++It)
	{
		UIHAnimRouterComponent::EnsureOn(*It);
	}
	SpawnHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this, &UIHAnimAttachSubsystem::OnActorSpawned));
}

void UIHAnimAttachSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->RemoveOnActorSpawnedHandler(SpawnHandle);
	}
	SpawnHandle.Reset();
	Super::Deinitialize();
}

void UIHAnimAttachSubsystem::OnActorSpawned(AActor* Actor)
{
	if (AIHCharacter* Character = Cast<AIHCharacter>(Actor))
	{
		UIHAnimRouterComponent::EnsureOn(Character);
	}
}
