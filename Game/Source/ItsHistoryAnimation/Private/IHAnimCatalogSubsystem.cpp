// It's History, a game by Apoth/TP. Animation studio.
#include "IHAnimCatalogSubsystem.h"

#include "Animation/AnimSequenceBase.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include "Lib/IHAnimInclude.h"
IH_ANIM_BEGIN
#include "ItsHistoryAnimation/Catalog.h"
IH_ANIM_END

DEFINE_LOG_CATEGORY_STATIC(LogIHAnim, Log, All);

namespace
{
// Packaged: Content/ItsHistory/Core/Data/<Sub>/<File>. Editor: also <repo>/Data/<Sub>/<File>.
bool ReadData(const TCHAR* Sub, const TCHAR* File, std::string& Out, FString& Tried)
{
	const FString Candidates[] = {
		FPaths::Combine(FPaths::ProjectContentDir(), TEXT("ItsHistory/Core/Data"), Sub, File),
		FPaths::Combine(FPaths::ProjectDir(), TEXT(".."), TEXT("Data"), Sub, File),
	};
	for (const FString& Path : Candidates)
	{
		FString Text;
		if (FFileHelper::LoadFileToString(Text, *Path))
		{
			const FTCHARToUTF8 Utf8(*Text);
			Out.assign(Utf8.Get(), Utf8.Length());
			return true;
		}
		Tried += Path + TEXT(" ");
	}
	return false;
}
}  // namespace

void UIHAnimCatalogSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (ClipFolders.Num() == 0)
	{
		ClipFolders = {
			TEXT("/Game/ItsHistory/Animation/Montages"),
			TEXT("/Game/ItsHistory/Animation/Retargeted/GASP"),
			TEXT("/Game/ItsHistory/Animation/Retargeted/Mixamo"),
			TEXT("/Game/ItsHistory/Animation/Retargeted/UAL"),
			TEXT("/Game/ItsHistory/Animation/Retargeted/100STYLE"),
			TEXT("/Game/ItsHistory/Animation/Keyframed"),
		};
	}

	struct FStep { const TCHAR* Sub; const TCHAR* File; bool (ihanim::Catalog::*Fn)(const std::string&, std::string&); };
	const FStep Steps[] = {
		{TEXT("Characters"), TEXT("animations.csv"), &ihanim::Catalog::loadAnimations},
		{TEXT("Animation"), TEXT("sources.csv"), &ihanim::Catalog::loadSources},
		{TEXT("Animation"), TEXT("verb_alias.csv"), &ihanim::Catalog::loadAliases},
		{TEXT("Animation"), TEXT("mood_map.csv"), &ihanim::Catalog::loadMoods},
		{TEXT("Animation"), TEXT("height_bands.csv"), &ihanim::Catalog::loadHeightBands},
		{TEXT("Animation"), TEXT("gait.csv"), &ihanim::Catalog::loadGait},
	};
	TSharedPtr<ihanim::Catalog> Loaded = MakeShared<ihanim::Catalog>();
	for (const FStep& S : Steps)
	{
		std::string Text, Error;
		FString Tried;
		if (!ReadData(S.Sub, S.File, Text, Tried))
		{
			LoadError = FString::Printf(TEXT("cannot read %s (tried %s)"), S.File, *Tried);
			break;
		}
		if (!((*Loaded).*(S.Fn))(Text, Error))
		{
			LoadError = UTF8_TO_TCHAR(Error.c_str());
			break;
		}
	}
	if (LoadError.IsEmpty())
	{
		Catalog = MoveTemp(Loaded);
		UE_LOG(LogIHAnim, Log, TEXT("Animation catalogue: %d rows"), int32(Catalog->rows().size()));
	}
	else
	{
		UE_LOG(LogIHAnim, Error, TEXT("Animation catalogue failed: %s"), *LoadError);
	}
}

void UIHAnimCatalogSubsystem::Deinitialize()
{
	Catalog.Reset();
	ClipCache.Reset();
	ClipMisses.Reset();
	Super::Deinitialize();
}

const ihanim::Catalog* UIHAnimCatalogSubsystem::GetCatalog() const
{
	return Catalog.Get();
}

UAnimSequenceBase* UIHAnimCatalogSubsystem::FindClip(FName RowId, FName StageToken)
{
	if (RowId.IsNone()) return nullptr;
	const FName Key(*FString::Printf(TEXT("%s__%s"), *RowId.ToString(), *StageToken.ToString()));
	if (const TWeakObjectPtr<UAnimSequenceBase>* Hit = ClipCache.Find(Key))
	{
		if (Hit->IsValid()) return Hit->Get();
	}
	if (ClipMisses.Contains(Key)) return nullptr;

	const FString Row = RowId.ToString(), StageStr = StageToken.ToString();
	TArray<FString> Names;
	if (!StageToken.IsNone()) Names.Add(FString::Printf(TEXT("AM_IH_%s__%s"), *Row, *StageStr));
	Names.Add(FString::Printf(TEXT("AM_IH_%s"), *Row));
	if (!StageToken.IsNone()) Names.Add(FString::Printf(TEXT("AS_IH_%s__%s"), *Row, *StageStr));
	Names.Add(FString::Printf(TEXT("AS_IH_%s"), *Row));
	for (const FString& Folder : ClipFolders)
	{
		for (const FString& Name : Names)
		{
			const FString Path = FString::Printf(TEXT("%s/%s.%s"), *Folder, *Name, *Name);
			if (UAnimSequenceBase* Clip = LoadObject<UAnimSequenceBase>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				ClipCache.Add(Key, Clip);
				return Clip;
			}
		}
	}
	ClipMisses.Add(Key);
	return nullptr;
}
