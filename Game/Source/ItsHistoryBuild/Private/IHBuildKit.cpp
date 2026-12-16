#include "IHBuildKit.h"

#include "ItsHistorySim.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	// Same order as UIHBuildSubsystem's data files: packaged copy, then the repo.
	FString FindKitJson()
	{
		const FString Candidates[] = {
			FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data/World/kit.json"),
			FPaths::ProjectDir() / TEXT("../Data/World/kit.json"),
		};
		for (const FString& C : Candidates)
		{
			if (FPaths::FileExists(C))
			{
				return FPaths::ConvertRelativePathToFull(C);
			}
		}
		return FString();
	}

	bool ReadVector(const TArray<TSharedPtr<FJsonValue>>& Values, FVector& Out)
	{
		if (Values.Num() != 3) return false;
		double V[3] = {0.0, 0.0, 0.0};
		for (int32 i = 0; i < 3; ++i)
		{
			if (!Values[i].IsValid() || !Values[i]->TryGetNumber(V[i])) return false;
		}
		Out = FVector(V[0], V[1], V[2]);
		return true;
	}
}

const FIHBuildKit& FIHBuildKit::Get()
{
	static FIHBuildKit Kit;
	static bool bLoaded = false;
	if (!bLoaded)
	{
		bLoaded = true;
		Kit.Load();
	}
	return Kit;
}

void FIHBuildKit::Load()
{
	const FString KitPath = FindKitJson();
	if (KitPath.IsEmpty())
	{
		UE_LOG(LogItsHistory, Warning, TEXT("Build kit: Data/World/kit.json not found; build mode draws placeholder blocks."));
		return;
	}
	TArray<FString> ModuleFiles;
	if (!LoadFile(KitPath, &ModuleFiles)) return;
	const FString Dir = FPaths::GetPath(KitPath);
	for (const FString& File : ModuleFiles)
	{
		LoadFile(Dir / File, nullptr);
	}
	UE_LOG(LogItsHistory, Log, TEXT("Build kit: %d modules from %s (+%d module files)"), Modules.Num(), *KitPath, ModuleFiles.Num());
}

bool FIHBuildKit::LoadFile(const FString& Path, TArray<FString>* OutModuleFiles)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		UE_LOG(LogItsHistory, Warning, TEXT("Build kit: can't read %s"), *Path);
		return false;
	}
	TSharedPtr<FJsonObject> Doc;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Doc) || !Doc.IsValid())
	{
		UE_LOG(LogItsHistory, Warning, TEXT("Build kit: %s is not valid JSON"), *Path);
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* Files = nullptr;
	if (OutModuleFiles && Doc->TryGetArrayField(TEXT("module_files"), Files))
	{
		for (const TSharedPtr<FJsonValue>& F : *Files)
		{
			FString Name;
			if (F.IsValid() && F->TryGetString(Name) && !Name.IsEmpty()) OutModuleFiles->Add(Name);
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!Doc->TryGetArrayField(TEXT("modules"), List)) return true;
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		const TSharedPtr<FJsonObject>* ObjPtr = nullptr;
		if (!V.IsValid() || !V->TryGetObject(ObjPtr) || !ObjPtr || !ObjPtr->IsValid()) continue;
		const FJsonObject& O = **ObjPtr;
		FIHBuildKitModule M;
		const TArray<TSharedPtr<FJsonValue>>* Size = nullptr;
		if (!O.TryGetStringField(TEXT("id"), M.Id) || M.Id.IsEmpty()) continue;
		if (!O.TryGetArrayField(TEXT("size"), Size) || !ReadVector(*Size, M.Size)) continue;
		double Grade = 0.0;
		if (O.TryGetNumberField(TEXT("grade_z"), Grade)) M.GradeZ = float(Grade);
		FString Mount;
		if (O.TryGetStringField(TEXT("mount"), Mount))
		{
			M.Mount = Mount == TEXT("edge") ? EIHBuildKitMount::Edge : Mount == TEXT("wall") ? EIHBuildKitMount::Wall : EIHBuildKitMount::None;
		}
		M.bCatalogSized = O.HasField(TEXT("catalog"));
		const TArray<TSharedPtr<FJsonValue>>* Variants = nullptr;
		if (O.TryGetArrayField(TEXT("variants"), Variants))
		{
			for (const TSharedPtr<FJsonValue>& Var : *Variants)
			{
				FString Name;
				if (Var.IsValid() && Var->TryGetString(Name)) M.Variants.Add(Name);
			}
		}
		const TSharedPtr<FJsonObject>* Sizes = nullptr;
		if (O.TryGetObjectField(TEXT("variant_sizes"), Sizes) && Sizes && Sizes->IsValid())
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Sizes)->Values)
			{
				const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
				FVector S;
				if (Pair.Value.IsValid() && Pair.Value->TryGetArray(Arr) && Arr && ReadVector(*Arr, S)) M.VariantSizes.Add(Pair.Key, S);
			}
		}
		const TSharedPtr<FJsonObject>* ByCatalog = nullptr;
		if (O.TryGetObjectField(TEXT("catalog_variant"), ByCatalog) && ByCatalog && ByCatalog->IsValid())
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*ByCatalog)->Values)
			{
				FString Name;
				if (Pair.Value.IsValid() && Pair.Value->TryGetString(Name)) M.CatalogVariant.Add(Pair.Key, Name);
			}
		}
		const FString Id = M.Id;
		Modules.Add(Id, MoveTemp(M)); // a later file wins, as in kitgen's merge
	}
	return true;
}

bool FIHBuildKit::Resolve(const FString& ModuleId, const FString& CatalogId, bool bRemnantLook, FIHBuildKitMesh& Out) const
{
	const FIHBuildKitModule* M = Find(ModuleId);
	if (!M) return false;
	FString Variant;
	if (const FString* ForPiece = M->CatalogVariant.Find(CatalogId)) Variant = *ForPiece;
	if (bRemnantLook)
	{
		// kit_build.json _remnant_rule: <id>_Remnant, or <id>_<Size>Remnant for sized variants.
		const FString Key = Variant.IsEmpty() ? FString(TEXT("remnant")) : Variant + TEXT("_remnant");
		if (!M->Variants.Contains(Key)) return false;
		Variant = Key;
	}
	const bool bBase = Variant.IsEmpty() || (M->Variants.Num() > 0 && Variant == M->Variants[0]);
	Out.Module = M;
	Out.MeshName = bBase ? M->Id : VariantMeshName(M->Id, Variant);
	const FVector* Sized = Variant.IsEmpty() ? nullptr : M->VariantSizes.Find(Variant);
	Out.Size = Sized ? *Sized : M->Size;
	Out.bRemnant = bRemnantLook;
	return true;
}

FString FIHBuildKit::VariantMeshName(const FString& ModuleId, const FString& Variant)
{
	// Python str.capitalize() per '_' part: first letter upper, the rest lower.
	TArray<FString> Parts;
	Variant.ParseIntoArray(Parts, TEXT("_"), true);
	FString Out = ModuleId + TEXT("_");
	for (const FString& P : Parts)
	{
		Out += P.Left(1).ToUpper() + P.Mid(1).ToLower();
	}
	return Out;
}

FString FIHBuildKit::MeshObjectPath(const FString& MeshName)
{
	return FString::Printf(TEXT("/Game/ItsHistory/World/Kit/%s.%s"), *MeshName, *MeshName);
}
