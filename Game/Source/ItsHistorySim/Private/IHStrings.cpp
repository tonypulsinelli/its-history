#include "IHStrings.h"

#include "ItsHistorySim.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	FIHStrings& Instance()
	{
		static FIHStrings S;
		return S;
	}
	bool GLoaded = false;

	FAutoConsoleCommand CmdReload(TEXT("ih.strings.reload"), TEXT("Reload Data/Narrative/ui_strings.json"),
		FConsoleCommandDelegate::CreateLambda([]() { FIHStrings::Reload(); }));
}

const FIHStrings& FIHStrings::Get()
{
	if (!GLoaded)
	{
		GLoaded = true;
		Instance().Load();
	}
	return Instance();
}

void FIHStrings::Reload()
{
	GLoaded = true;
	Instance().Load();
}

void FIHStrings::Load()
{
	Entries.Reset();
	Path.Reset();
	const FString Candidates[] = {
		FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data/Narrative/ui_strings.json"),
		FPaths::ProjectDir() / TEXT("../Data/Narrative/ui_strings.json"),
	};
	FString Json;
	for (const FString& C : Candidates)
	{
		if (FPaths::FileExists(C) && FFileHelper::LoadFileToString(Json, *C))
		{
			Path = FPaths::ConvertRelativePathToFull(C);
			break;
		}
	}
	if (Path.IsEmpty())
	{
		UE_LOG(LogItsHistory, Warning, TEXT("ui_strings.json not found; using built-in placeholder text."));
		return;
	}
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		UE_LOG(LogItsHistory, Warning, TEXT("ui_strings.json at %s did not parse."), *Path);
		return;
	}
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!Root->TryGetArrayField(TEXT("strings"), List)) return;
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		const TSharedPtr<FJsonObject>* Obj = nullptr;
		if (!V.IsValid() || !V->TryGetObject(Obj)) continue;
		FString Id;
		if (!(*Obj)->TryGetStringField(TEXT("id"), Id)) continue;
		TArray<FString> Variants;
		FString One;
		const TArray<TSharedPtr<FJsonValue>>* Many = nullptr;
		if ((*Obj)->TryGetStringField(TEXT("text"), One)) Variants.Add(One);
		else if ((*Obj)->TryGetArrayField(TEXT("text"), Many))
		{
			for (const TSharedPtr<FJsonValue>& T : *Many)
			{
				FString S;
				if (T.IsValid() && T->TryGetString(S)) Variants.Add(S);
			}
		}
		if (Variants.Num() > 0) Entries.Add(Id, MoveTemp(Variants));
	}
	UE_LOG(LogItsHistory, Log, TEXT("Loaded %d UI strings from %s"), Entries.Num(), *Path);
}

FString FIHStrings::Fill(const FString& Template, const TMap<FString, FString>& Args)
{
	FString Out;
	Out.Reserve(Template.Len() + 16);
	int32 i = 0;
	while (i < Template.Len())
	{
		const TCHAR Ch = Template[i];
		if (Ch == TEXT('{'))
		{
			int32 Close = INDEX_NONE;
			for (int32 j = i + 1; j < Template.Len(); ++j)
			{
				if (Template[j] == TEXT('}')) { Close = j; break; }
				if (Template[j] == TEXT('{')) break;
			}
			if (Close != INDEX_NONE)
			{
				const FString Key = Template.Mid(i + 1, Close - i - 1);
				if (const FString* Val = Args.Find(Key))
				{
					Out += *Val;
					i = Close + 1;
					continue;
				}
			}
		}
		Out.AppendChar(Ch);
		++i;
	}
	return Out;
}

FString FIHStrings::Text(const FString& Id, const FString& Fallback, const TMap<FString, FString>& Args, uint32 Pick) const
{
	const TArray<FString>* V = Entries.Find(Id);
	const FString& T = (V && V->Num() > 0) ? (*V)[Pick % uint32(V->Num())] : Fallback;
	return Fill(T, Args);
}

uint32 FIHStrings::PickFor(int32 RunSeed, int32 LifeNumber, const FString& Id)
{
	// FNV-1a over the id, mixed with seed and life: stable across platforms and runs.
	uint32 H = 2166136261u;
	for (TCHAR C : Id) { H ^= uint32(C); H *= 16777619u; }
	H ^= uint32(RunSeed) * 2654435761u;
	H ^= uint32(LifeNumber) * 40503u;
	H ^= H >> 15;
	return H;
}
