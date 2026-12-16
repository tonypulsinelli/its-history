#include "IHTownLayout.h"

#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogIHTown, Log, All);

namespace
{
	TSharedPtr<FJsonObject> ReadJson(const FString& Path)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path))
		{
			UE_LOG(LogIHTown, Warning, TEXT("Town data missing: %s"), *Path);
			return nullptr;
		}
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			UE_LOG(LogIHTown, Warning, TEXT("Town data did not parse: %s"), *Path);
			return nullptr;
		}
		return Root;
	}

	double Num(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, double Default = 0.0)
	{
		double V = Default;
		O->TryGetNumberField(Key, V);
		return V;
	}

	FString Str(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		FString V;
		O->TryGetStringField(Key, V);
		return V;
	}

	bool Bool(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		bool V = false;
		O->TryGetBoolField(Key, V);
		return V;
	}

	// [x, y] or [x, y, z] -> FVector (missing components are 0).
	FVector Vec(const TArray<TSharedPtr<FJsonValue>>* A)
	{
		FVector V = FVector::ZeroVector;
		if (!A) return V;
		for (int32 i = 0; i < FMath::Min(3, A->Num()); ++i)
		{
			V[i] = (*A)[i]->AsNumber();
		}
		return V;
	}

	FVector VecField(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		O->TryGetArrayField(Key, A);
		return Vec(A);
	}

	FAutoConsoleCommandWithWorld CmdReload(
		TEXT("ih.town.reload"), TEXT("Reload Data/Town lots, roads and levels"),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
			if (UIHTownLayout* Layout = GI ? GI->GetSubsystem<UIHTownLayout>() : nullptr)
			{
				Layout->Reload();
			}
		}));
}

void UIHTownLayout::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Reload();
}

FString UIHTownLayout::FindDataDir() const
{
	// Packaged builds stage Content/ItsHistory/Core/Data (DefaultGame.ini); in the
	// editor and on the PC runner the repo's own Data/Town sits next to Game/.
	const FString Candidates[] = {
		FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data/Town"),
		FPaths::ProjectDir() / TEXT("../Data/Town"),
	};
	for (const FString& C : Candidates)
	{
		if (FPaths::FileExists(C / TEXT("lots.json")))
		{
			return FPaths::ConvertRelativePathToFull(C);
		}
	}
	return FString();
}

void UIHTownLayout::Reload()
{
	Lots.Reset();
	LotByAddress.Reset();
	Districts.Reset();
	RoadNodes.Reset();
	RoadEdges.Reset();
	DataDir = FindDataDir();
	if (DataDir.IsEmpty())
	{
		UE_LOG(LogIHTown, Warning, TEXT("Data/Town/lots.json not found; buildings use the town director's rows."));
		return;
	}
	LoadLots(DataDir);
	LoadLevels(DataDir);
	LoadRoads(DataDir);
	UE_LOG(LogIHTown, Log, TEXT("Town layout: %d lots, %d districts, %d road edges from %s"),
		Lots.Num(), Districts.Num(), RoadEdges.Num(), *DataDir);
}

bool UIHTownLayout::LoadLots(const FString& Dir)
{
	const TSharedPtr<FJsonObject> Root = ReadJson(Dir / TEXT("lots.json"));
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!Root.IsValid() || !Root->TryGetArrayField(TEXT("lots"), List)) return false;
	Lots.Reserve(List->Num());
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		const TSharedPtr<FJsonObject>* ObjPtr = nullptr;
		if (!V.IsValid() || !V->TryGetObject(ObjPtr)) continue;
		const TSharedPtr<FJsonObject>& O = *ObjPtr;
		FIHTownLot Lot;
		Lot.Address = Str(O, TEXT("address"));
		if (Lot.Address.IsEmpty()) continue;
		Lot.Kind = FName(*Str(O, TEXT("kind")));
		Lot.Zoning = FName(*Str(O, TEXT("zoning")));
		Lot.Street = FName(*Str(O, TEXT("street")));
		Lot.District = FName(*Str(O, TEXT("district")));
		const FString Landmark = Str(O, TEXT("landmark"));
		Lot.Landmark = Landmark.IsEmpty() ? NAME_None : FName(*Landmark);
		Lot.bSim = Bool(O, TEXT("sim"));
		Lot.bReserve = Bool(O, TEXT("reserve"));
		Lot.bWrenStreet = Bool(O, TEXT("wren_street"));

		const TSharedPtr<FJsonObject>* T = nullptr;
		if (O->TryGetObjectField(TEXT("transform"), T))
		{
			const FVector Loc = VecField(*T, TEXT("location"));
			const double Yaw = Num(*T, TEXT("yaw"));
			Lot.Transform = FTransform(FRotator(0.0, Yaw, 0.0), Loc);
		}
		const FVector Fp = VecField(O, TEXT("footprint"));
		Lot.Footprint = FVector2D(Fp.X, Fp.Y);
		const TSharedPtr<FJsonObject>* P = nullptr;
		if (O->TryGetObjectField(TEXT("parcel"), P))
		{
			const FVector C = VecField(*P, TEXT("centre"));
			Lot.ParcelCentre = FVector(C.X, C.Y, Lot.Transform.GetLocation().Z);
			const FVector S = VecField(*P, TEXT("size"));
			Lot.ParcelSize = FVector2D(S.X, S.Y);
			Lot.ParcelSlope = float(Num(*P, TEXT("slope")));
		}
		if (LotByAddress.Contains(Lot.Address))
		{
			UE_LOG(LogIHTown, Warning, TEXT("Duplicate town address %s; keeping the first."), *Lot.Address);
			continue;
		}
		LotByAddress.Add(Lot.Address, Lots.Num());
		Lots.Add(MoveTemp(Lot));
	}
	return Lots.Num() > 0;
}

bool UIHTownLayout::LoadLevels(const FString& Dir)
{
	const TSharedPtr<FJsonObject> Root = ReadJson(Dir / TEXT("levels.json"));
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!Root.IsValid() || !Root->TryGetArrayField(TEXT("districts"), List)) return false;
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		const TSharedPtr<FJsonObject>* ObjPtr = nullptr;
		if (!V.IsValid() || !V->TryGetObject(ObjPtr)) continue;
		const TSharedPtr<FJsonObject>& O = *ObjPtr;
		FIHTownDistrict D;
		D.Id = FName(*Str(O, TEXT("id")));
		D.Name = Str(O, TEXT("name"));
		// "/Game/ItsHistory/Town/Levels/LI_Town_Downtown" -> object path "...LI_Town_Downtown.LI_Town_Downtown"
		const FString Package = Str(O, TEXT("level"));
		if (!Package.IsEmpty())
		{
			D.Level = FSoftObjectPath(Package + TEXT(".") + FPackageName::GetShortName(Package));
		}
		const TSharedPtr<FJsonObject>* Cam = nullptr;
		if (O->TryGetObjectField(TEXT("camera"), Cam))
		{
			D.CameraAnchor = VecField(*Cam, TEXT("anchor"));
			D.CameraHeight = float(Num(*Cam, TEXT("height")));
			D.CameraPitch = float(Num(*Cam, TEXT("pitch")));
		}
		Districts.Add(MoveTemp(D));
	}
	return Districts.Num() > 0;
}

bool UIHTownLayout::LoadRoads(const FString& Dir)
{
	const TSharedPtr<FJsonObject> Root = ReadJson(Dir / TEXT("roads.json"));
	if (!Root.IsValid()) return false;
	const TArray<TSharedPtr<FJsonValue>>* Nodes = nullptr;
	if (Root->TryGetArrayField(TEXT("nodes"), Nodes))
	{
		for (const TSharedPtr<FJsonValue>& V : *Nodes)
		{
			const TSharedPtr<FJsonObject>* ObjPtr = nullptr;
			if (!V.IsValid() || !V->TryGetObject(ObjPtr)) continue;
			const TSharedPtr<FJsonObject>& O = *ObjPtr;
			FIHRoadNode N;
			N.Id = int32(Num(O, TEXT("id"), -1));
			N.Location = VecField(O, TEXT("location"));
			const FString Control = Str(O, TEXT("control"));
			N.Control = Control.IsEmpty() ? NAME_None : FName(*Control);
			N.bCrosswalks = Bool(O, TEXT("crosswalks"));
			const TArray<TSharedPtr<FJsonValue>>* Stop = nullptr;
			if (O->TryGetArrayField(TEXT("stopFor"), Stop))
			{
				for (const TSharedPtr<FJsonValue>& S : *Stop) N.StopFor.Add(FName(*S->AsString()));
			}
			RoadNodes.Add(MoveTemp(N));
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* Edges = nullptr;
	if (Root->TryGetArrayField(TEXT("edges"), Edges))
	{
		for (const TSharedPtr<FJsonValue>& V : *Edges)
		{
			const TSharedPtr<FJsonObject>* ObjPtr = nullptr;
			if (!V.IsValid() || !V->TryGetObject(ObjPtr)) continue;
			const TSharedPtr<FJsonObject>& O = *ObjPtr;
			FIHRoadEdge E;
			E.Id = int32(Num(O, TEXT("id"), -1));
			E.Street = FName(*Str(O, TEXT("street")));
			E.Name = Str(O, TEXT("name"));
			E.From = int32(Num(O, TEXT("from"), -1));
			E.To = int32(Num(O, TEXT("to"), -1));
			E.RoadClass = FName(*Str(O, TEXT("class")));
			E.Width = float(Num(O, TEXT("width")));
			E.Sidewalk = float(Num(O, TEXT("sidewalk")));
			E.Lanes = int32(Num(O, TEXT("lanes")));
			E.SpeedKph = float(Num(O, TEXT("speedKph")));
			E.bPedestrianOnly = Bool(O, TEXT("pedestrianOnly"));
			const FString EdgeControl = Str(O, TEXT("control"));
			E.Control = EdgeControl.IsEmpty() ? NAME_None : FName(*EdgeControl);
			const TArray<TSharedPtr<FJsonValue>>* Shape = nullptr;
			if (O->TryGetArrayField(TEXT("shape"), Shape))
			{
				for (const TSharedPtr<FJsonValue>& P : *Shape)
				{
					const TArray<TSharedPtr<FJsonValue>>* Pt = nullptr;
					if (P.IsValid() && P->TryGetArray(Pt)) E.Shape.Add(Vec(Pt));
				}
			}
			RoadEdges.Add(MoveTemp(E));
		}
	}
	return RoadEdges.Num() > 0;
}

bool UIHTownLayout::GetLot(const FString& Address, FIHTownLot& OutLot) const
{
	if (const int32* Index = LotByAddress.Find(Address))
	{
		OutLot = Lots[*Index];
		return true;
	}
	return false;
}

bool UIHTownLayout::FindLot(const FString& Address, FTransform& OutT, FVector2D& OutFootprint) const
{
	if (const int32* Index = LotByAddress.Find(Address))
	{
		const FIHTownLot& Lot = Lots[*Index];
		OutT = Lot.Transform;
		OutFootprint = Lot.Footprint;
		return true;
	}
	return false;
}

FSoftObjectPath UIHTownLayout::GetDistrictLevel(FName District) const
{
	for (const FIHTownDistrict& D : Districts)
	{
		if (D.Id == District) return D.Level;
	}
	return FSoftObjectPath();
}
