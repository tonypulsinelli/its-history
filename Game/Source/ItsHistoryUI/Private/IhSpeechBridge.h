// Townsfolk speech for the HUD's bubbles (card UI-15). NPC life's
// UIHNpcLife::OnSpeech says who started a line; GetSpeech says whether they
// are still saying it. This remembers who has spoken and answers "who is
// talking now". Owned by UIhUISubsystem; private to the module.
#pragma once

#include "CoreMinimal.h"
#include "IHNpcLife.h"
#include "UObject/Object.h"

#include "IhSpeechBridge.generated.h"

struct FIhSpeakingNow;

UCLASS(Transient)
class UIhSpeechBridge : public UObject
{
	GENERATED_BODY()

public:
	void Start(UIHNpcLife* InNpc);
	void Stop();
	// Everyone heard lately who is still talking; drops the ones gone quiet.
	void Gather(TArray<FIhSpeakingNow>& Out);
	// A new run or the time-skip: forget who was talking.
	void Reset() { Speakers.Reset(); }

private:
	UFUNCTION() void HandleSpeech(int32 PersonId, const FIHNpcSpeech& Speech);

	UPROPERTY() TObjectPtr<UIHNpcLife> Npc;
	TSet<int32> Speakers;
};
