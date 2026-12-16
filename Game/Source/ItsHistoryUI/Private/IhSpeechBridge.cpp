#include "IhSpeechBridge.h"

#include "IhUISubsystem.h"

void UIhSpeechBridge::Start(UIHNpcLife* InNpc)
{
	Npc = InNpc;
	if (Npc)
	{
		Npc->OnSpeech.AddUniqueDynamic(this, &UIhSpeechBridge::HandleSpeech);
	}
}

void UIhSpeechBridge::Stop()
{
	if (Npc)
	{
		Npc->OnSpeech.RemoveDynamic(this, &UIhSpeechBridge::HandleSpeech);
	}
	Npc = nullptr;
	Speakers.Reset();
}

void UIhSpeechBridge::HandleSpeech(int32 PersonId, const FIHNpcSpeech& /*Speech*/)
{
	if (PersonId >= 0)
	{
		Speakers.Add(PersonId);
	}
}

void UIhSpeechBridge::Gather(TArray<FIhSpeakingNow>& Out)
{
	Out.Reset();
	if (!Npc)
	{
		Speakers.Reset();
		return;
	}
	// GetSpeech may broadcast OnSpeech (a turn's words made on first ask), which
	// adds to Speakers: walk a copy.
	const TArray<int32> Ids = Speakers.Array();
	for (const int32 Id : Ids)
	{
		FIHNpcSpeech Speech;
		if (!Npc->GetSpeech(Id, Speech) || Speech.Line.IsEmpty())
		{
			Speakers.Remove(Id); // quiet again; OnSpeech adds them back next time
			continue;
		}
		FIhSpeakingNow& Now = Out.AddDefaulted_GetRef();
		Now.PersonId = Id;
		Now.Line = Speech.Line;
		Now.ToPerson = Speech.ToPerson;
		Now.Topic = Speech.Topic;
	}
}
