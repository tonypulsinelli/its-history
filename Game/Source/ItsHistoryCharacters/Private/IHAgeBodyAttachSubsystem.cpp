// It's History, a game by Apoth/TP. Characters studio.
#include "IHAgeBodyAttachSubsystem.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "IHAgeBodyComponent.h"
#include "IHCharacter.h"

bool UIHAgeBodyAttachSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UIHAgeBodyAttachSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	for (TActorIterator<AIHCharacter> It(&InWorld); It; ++It)
	{
		UIHAgeBodyComponent::EnsureOn(*It);
	}
	SpawnHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this, &UIHAgeBodyAttachSubsystem::OnActorSpawned));
}

void UIHAgeBodyAttachSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->RemoveOnActorSpawnedHandler(SpawnHandle);
	}
	SpawnHandle.Reset();
	Super::Deinitialize();
}

void UIHAgeBodyAttachSubsystem::OnActorSpawned(AActor* Actor)
{
	if (AIHCharacter* Character = Cast<AIHCharacter>(Actor))
	{
		UIHAgeBodyComponent::EnsureOn(Character);
	}
}
