// It's History, a game by Apoth/TP. Animation studio.
#include "IHAnimCatalogSubsystem.h"

#include "Animation/AnimSequenceBase.h"
#include "Animation/Skeleton.h"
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
			// ANM-04: copies on the ANM-10 body's UEFN mannequin (FindClipOnSkeleton finds them).
			TEXT("/Game/ItsHistory/Animation/Retargeted/UEFN/Mixamo"),
			TEXT("/Game/ItsHistory/Animation/Retargeted/UEFN/UAL"),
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

UAnimSequenceBase* UIHAnimCatalogSubsystem::FindClip(FName RowId, FName StageToken, EIHAnimRole Role)
{
	return FindClipOnSkeleton(RowId, StageToken, Role, nullptr);
}

UAnimSequenceBase* UIHAnimCatalogSubsystem::FindClipOnSkeleton(FName RowId, FName StageToken, EIHAnimRole Role, const USkeleton* Skeleton)
{
	if (RowId.IsNone()) return nullptr;
	const bool bPartner = Role == EIHAnimRole::Partner;
	const FString Row = RowId.ToString(), StageStr = StageToken.ToString();
	const FName Key(*FString::Printf(TEXT("%s__%s%s%s%s"), *Row, *StageStr, bPartner ? TEXT("__b") : TEXT(""),
		Skeleton ? TEXT("@") : TEXT(""), Skeleton ? *Skeleton->GetPathName() : TEXT("")));
	if (const TObjectPtr<UAnimSequenceBase>* Hit = ClipCache.Find(Key))
	{
		if (*Hit) return Hit->Get();
	}
	if (ClipMisses.Contains(Key)) return nullptr;

	// Side b of a paired/group row has its own clip; only a solo row may reuse side a's.
	// Without the catalog we can't tell a solo row from a paired one: return null
	// (uncached, so it resolves once the catalog loads) rather than borrow side a.
	if (bPartner && !Catalog.IsValid()) return nullptr;
	bool bPairedRow = false;
	if (bPartner)
	{
		const ihanim::Row* CatRow = Catalog->find(std::string(TCHAR_TO_UTF8(*Row)));
		bPairedRow = CatRow && CatRow->sync != ihanim::Sync::Solo;
	}
	TArray<FString> Names;
	auto AddNames = [&Names, &StageToken, &StageStr](const FString& Base)
	{
		if (!StageToken.IsNone()) Names.Add(FString::Printf(TEXT("AM_IH_%s__%s"), *Base, *StageStr));
		Names.Add(FString::Printf(TEXT("AM_IH_%s"), *Base));
		if (!StageToken.IsNone()) Names.Add(FString::Printf(TEXT("AS_IH_%s__%s"), *Base, *StageStr));
		Names.Add(FString::Printf(TEXT("AS_IH_%s"), *Base));
	};
	if (bPartner) AddNames(Row + TEXT("__b"));
	if (!bPartner || !bPairedRow) AddNames(Row);
	for (const FString& Folder : ClipFolders)
	{
		// Plain FindClip is for the characters' own rig: the body-only UEFN copies need a skeleton.
		if (!Skeleton && Folder.Contains(TEXT("/Retargeted/UEFN/"))) continue;
		for (const FString& Name : Names)
		{
			const FString Path = FString::Printf(TEXT("%s/%s.%s"), *Folder, *Name, *Name);
			UAnimSequenceBase* Clip = LoadObject<UAnimSequenceBase>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (Clip && Skeleton && Clip->GetSkeleton() != Skeleton) Clip = nullptr;  // other rig: keep looking
			if (Clip)
			{
				ClipCache.Add(Key, Clip);
				return Clip;
			}
		}
	}
	// Misses are cached, so this logs once per row/stage for the game instance.
	if (bPartner && bPairedRow)
	{
		UE_LOG(LogIHAnim, Warning, TEXT("No partner (__b) clip for paired row %s at %s (FindClip returns null)"), *Row, *StageStr);
	}
	ClipMisses.Add(Key);
	return nullptr;
}
