#include "IHInteriorsSubsystem.h"

#include "IHInteriorActor.h"
#include "IHInteriorProof.h"
#include "IHInteriorsLog.h"
#include "IHInteriorsSimBridge.h"

#include "IHBuildingActor.h"
#include "IHSimSubsystem.h"

THIRD_PARTY_INCLUDES_START
#include "ItsHistory/Simulation.h"
#include "ItsHistoryInteriors/Exterior.h"
#include "ItsHistoryInteriors/Runtime.h"
#include "ItsHistoryInteriors/Workplaces.h"
THIRD_PARTY_INCLUDES_END

#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

#ifndef IHI_BUILD_PIECES
#define IHI_BUILD_PIECES 0
#endif
#if IHI_BUILD_PIECES
#include "IHBuildPreview.h"
#include "IHBuildSubsystem.h"
#include "IHBuildTypes.h"
#endif

#include <string>
#include <utility>

namespace
{
	// INT-07: who is in now and the upkeep, from the sim bridge, onto the interior.
	void ApplyPresence(AIHInteriorActor& Interior, const ihint::SimBridge& Bridge, int32 Id)
	{
		const ihint::Presence P = Bridge.presence(Id);
		TArray<uint8> Stages;
		for (ihi::SleepStage S : P.stages) Stages.Add(uint8(S));
		Interior.SetPresence(P.people, Stages, float(P.upkeep));
	}

	std::string ToStd(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
	FString ToF(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }

	// First of the packaged copy (Content/ItsHistory/Core/Data/...) or the repo's Data/, as the
	// Build and Town loaders do. Raw bytes: the CSVs are UTF-8 and the parser takes UTF-8.
	bool LoadDataBytes(const FString& Relative, std::string& Out, FString& FoundAt)
	{
		const FString Candidates[] = {
			FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data") / Relative,
			FPaths::ProjectDir() / TEXT("../Data") / Relative,
		};
		for (const FString& C : Candidates)
		{
			TArray<uint8> Bytes;
			if (FPaths::FileExists(C) && FFileHelper::LoadFileToArray(Bytes, *C))
			{
				Out.assign(reinterpret_cast<const char*>(Bytes.GetData()), size_t(Bytes.Num()));
				// A Windows checkout may have CRLF line ends.
				std::string Clean;
				Clean.reserve(Out.size());
				for (char Ch : Out)
				{
					if (Ch != '\r') Clean.push_back(Ch);
				}
				Out = std::move(Clean);
				FoundAt = FPaths::ConvertRelativePathToFull(C);
				return true;
			}
		}
		return false;
	}
}

bool UIHInteriorsSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer)) return false;
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UIHInteriorsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadData();
}

void UIHInteriorsSubsystem::Deinitialize()
{
	Unbind();
	DestroyAll();
	Super::Deinitialize();
}

void UIHInteriorsSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Bind();
	Refresh(true);
	// INT-07 proof run (Interiors.md "Proof run"), as Lighting's subsystem spawns -ihlightproof.
	if (FParse::Param(FCommandLine::Get(), TEXT("ihintproof")))
	{
		InWorld.SpawnActor<AIHInteriorProof>(AIHInteriorProof::StaticClass(), FTransform::Identity);
	}
}

void UIHInteriorsSubsystem::Bind()
{
	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	Sim = GameInstance ? GameInstance->GetSubsystem<UIHSimSubsystem>() : nullptr;
	if (!Sim)
	{
		UE_LOG(LogItsHistoryInteriors, Warning, TEXT("No UIHSimSubsystem: interiors stay empty."));
		return;
	}
	Sim->OnStepped.AddUniqueDynamic(this, &UIHInteriorsSubsystem::HandleStepped);
	Sim->OnTimeSkipResolved.AddUniqueDynamic(this, &UIHInteriorsSubsystem::HandleTimeSkip);
	Sim->OnPhaseChanged.AddUniqueDynamic(this, &UIHInteriorsSubsystem::HandlePhaseChanged);
#if IHI_BUILD_PIECES
	if (UIHBuildSubsystem* Build = GameInstance->GetSubsystem<UIHBuildSubsystem>())
	{
		Build->OnPlanChanged.AddUniqueDynamic(this, &UIHInteriorsSubsystem::HandlePlanChanged);
	}
#endif
}

void UIHInteriorsSubsystem::Unbind()
{
	if (Sim)
	{
		Sim->OnStepped.RemoveDynamic(this, &UIHInteriorsSubsystem::HandleStepped);
		Sim->OnTimeSkipResolved.RemoveDynamic(this, &UIHInteriorsSubsystem::HandleTimeSkip);
		Sim->OnPhaseChanged.RemoveDynamic(this, &UIHInteriorsSubsystem::HandlePhaseChanged);
	}
#if IHI_BUILD_PIECES
	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	if (UIHBuildSubsystem* Build = GameInstance ? GameInstance->GetSubsystem<UIHBuildSubsystem>() : nullptr)
	{
		Build->OnPlanChanged.RemoveDynamic(this, &UIHInteriorsSubsystem::HandlePlanChanged);
	}
#endif
	Sim = nullptr;
}

bool UIHInteriorsSubsystem::LoadData()
{
	ihi::Data Fresh;
	std::string Error;
	FString FirstAt;
	for (const std::string& Name : ihi::fileNames())
	{
		std::string Text;
		FString At;
		if (!LoadDataBytes(TEXT("Interiors/") + ToF(Name), Text, At))
		{
			UE_LOG(LogItsHistoryInteriors, Error, TEXT("Data/Interiors/%s not found (packaged: Content/ItsHistory/Core/Data/Interiors). Interiors stay empty."), *ToF(Name));
			bDataLoaded = false;
			return false;
		}
		if (FirstAt.IsEmpty()) FirstAt = FPaths::GetPath(At);
		if (!ihi::parseFile(Name, Text, Fresh, Error))
		{
			UE_LOG(LogItsHistoryInteriors, Error, TEXT("Data/Interiors: %s"), *ToF(Error));
			bDataLoaded = false;
			return false;
		}
	}
	Data = std::move(Fresh);
	bDataLoaded = true;
	UE_LOG(LogItsHistoryInteriors, Log, TEXT("Interiors data from %s: %d rooms, %d slots, %d props, %d clutter rules, %d windows, %d doors."), *FirstAt,
		int32(Data.rooms.size()), int32(Data.slots.size()), int32(Data.props.size()), int32(Data.clutter.size()),
		int32(Data.windows.size()), int32(Data.doors.size()));
	if (!HouseRecipe.IsEmpty() && !ihi::hasRecipe(Data, ToStd(HouseRecipe)))
	{
		UE_LOG(LogItsHistoryInteriors, Warning, TEXT("HouseRecipe '%s' has no rooms in rooms.csv: houses stay empty."), *HouseRecipe);
	}
	// INT-08: doors.csv's cross-file checks (loadDir runs them headless). Logged; the doors still load.
	{
		std::string DoorError;
		if (!ihi::checkDoors(Data, DoorError))
		{
			UE_LOG(LogItsHistoryInteriors, Warning, TEXT("%s"), *ToF(DoorError));
		}
	}
	// loadDir checks this headless; the game reads file by file, so check it here too.
	for (const ihi::RecipeRow& Row : Data.recipes)
	{
		if (Row.recipe != "-" && !ihi::hasRecipe(Data, Row.recipe))
		{
			UE_LOG(LogItsHistoryInteriors, Warning, TEXT("recipes.csv: %s/%s names recipe '%s', which rooms.csv doesn't have: those stay empty."),
				*ToF(Row.kind), *ToF(Row.workplace), *ToF(Row.recipe));
		}
	}
	return true;
}

bool UIHInteriorsSubsystem::ReloadData()
{
	PropMeshes.Reset(); // pick up meshes imported since
	const bool bOk = LoadData();
	Refresh(true);
	return bOk;
}

UStaticMesh* UIHInteriorsSubsystem::FindPropMesh(FName PropId)
{
	if (const TObjectPtr<UStaticMesh>* Found = PropMeshes.Find(PropId))
	{
		return *Found;
	}
	const FString Name = TEXT("SM_INT_") + PropId.ToString();
	const FString Package = PropMeshFolder / Name;
	UStaticMesh* Mesh = nullptr;
	// Checked first so a prop INT-02 hasn't made yet costs no load warning, once.
	if (FPackageName::DoesPackageExist(Package))
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, *(Package + TEXT(".") + Name));
	}
	PropMeshes.Add(PropId, Mesh);
	return Mesh;
}

UStaticMesh* UIHInteriorsSubsystem::GetCubeMesh()
{
	if (!CubeMesh)
	{
		CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	}
	return CubeMesh;
}

void UIHInteriorsSubsystem::DestroyAll()
{
	for (auto& It : Interiors)
	{
		if (It.Value) It.Value->Destroy();
	}
	Interiors.Reset();
	DressedOn.Reset();
	Signatures.Reset();
}

void UIHInteriorsSubsystem::AddPlayerFurniture(int32 BuildingId, ihi::House& House) const
{
#if IHI_BUILD_PIECES
	// Build mode's furniture empties the slot under it (House::blocked). Read through the Build
	// module's public API, never by creating a plan: no plan yet means nothing was placed.
	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	const UIHBuildSubsystem* Build = GameInstance ? GameInstance->GetSubsystem<UIHBuildSubsystem>() : nullptr;
	if (!Build || !Build->FindPlan(BuildingId)) return;
	const FIntPoint Lot = Build->GetLotCells(BuildingId);
	const double LotX = double(Lot.X) * IHBuildGrid::CellCm, LotY = double(Lot.Y) * IHBuildGrid::CellCm;
	for (const FIHBuildPieceView& P : Build->GetPieces(BuildingId))
	{
		if (P.Category != EIHBuildCategory::Furniture || P.bRemnant) continue;
		// Same box as AIHBuildPreview::PieceBox: 50 cm units from the lot's corner; odd turns swap w and d.
		const bool bTurned = (P.Rotation & 1) != 0;
		const int32 W = bTurned ? P.Size.Y : P.Size.X;
		const int32 D = bTurned ? P.Size.X : P.Size.Y;
		ihi::Blocked B;
		B.floor = P.Floor;
		B.box.x0 = -LotX * 0.5 + double(P.X) * IHBuildGrid::SubCm;
		B.box.y0 = -LotY * 0.5 + double(P.Y) * IHBuildGrid::SubCm;
		B.box.x1 = B.box.x0 + double(W) * IHBuildGrid::SubCm;
		B.box.y1 = B.box.y0 + double(D) * IHBuildGrid::SubCm;
		House.blocked.push_back(B);
	}
#else
	(void)BuildingId;
	(void)House;
#endif
}

void UIHInteriorsSubsystem::Refresh(bool bForce, int32 OnlyBuilding)
{
	UWorld* World = GetWorld();
	if (!bEnabled || !bDataLoaded || !Sim || !World) return;
	// Null before a run and while the time-skip worker owns the sim: try again when it's back.
	const ih::Simulation* S = Sim->GetSimulation();
	if (!S)
	{
		if (bForce) bPendingAll = true;
		return;
	}
	if (Sim->GetRunNumber() != LastRun)
	{
		DestroyAll(); // ids are reused by a new run
		LastRun = Sim->GetRunNumber();
		bForce = true;
		OnlyBuilding = -1;
	}

	TMap<int32, AIHBuildingActor*> Buildings;
	for (TActorIterator<AIHBuildingActor> It(World); It; ++It)
	{
		if (It->GetSimId() >= 0) Buildings.Add(It->GetSimId(), *It);
	}
	TArray<int32> Ids;
	Buildings.GetKeys(Ids);
	Ids.Sort();

	const ihint::SimBridge Bridge(S->world());
	const std::string HouseOverride = ToStd(HouseRecipe);
	const float Hour = CurrentHour();
	const FIHInteriorLampSettings Lamps = MakeLampSettings();

	TSet<int32> Keep;
	int32 Dressed = 0;
	for (int32 Id : Ids)
	{
		if (OnlyBuilding >= 0 && Id != OnlyBuilding)
		{
			Keep.Add(Id);
			continue;
		}
		AIHBuildingActor* Building = Buildings[Id];
		if (!Bridge.exists(Id)) continue;
		// Which recipe (Data/Interiors/recipes.csv): by the sim's BuildingKind and Building::name.
		const std::string Kind = Bridge.kindId(Id);
		const std::string Name = Bridge.name(Id);
		const bool bHouse = Bridge.isHouse(Id);
		if (!bHouse && !bDressWorkplaces) continue;
		const ihi::RecipeRow* Row = ihi::recipeRow(Data, Kind, Name);
		std::string Recipe = ihi::recipeFor(Data, Kind, Name);
		if (bHouse && !HouseOverride.empty()) Recipe = ihi::hasRecipe(Data, HouseOverride) ? HouseOverride : std::string();
		FIHBuildingView View;
		if (Recipe.empty() || !Sim->GetBuilding(Id, View)) continue;
		Keep.Add(Id);

		const uint64 Signature = ihi::mixStr(Bridge.signature(Id, int(View.Stage)), Recipe);
		AIHInteriorActor* Interior = Interiors.FindRef(Id);
		const bool bSameBuilding = Interior && DressedOn.FindRef(Id).Get() == Building;
		if (!bForce && bSameBuilding && Signatures.FindRef(Id) == Signature)
		{
			ApplyPresence(*Interior, Bridge, Id); // no re-dress, but bedtimes, staff and upkeep move on
			continue;
		}

		ihi::House House;
		House.recipe = Recipe;
		if (!Bridge.fill(Id, Data.tuning, House, Row)) continue;
		AddPlayerFurniture(Id, House);
		const ihi::Result Result = ihi::dress(Data, House);

		if (!Interior)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			// No fixed Params.Name: a new run destroys and respawns interiors, and a destroyed actor keeps
			// its name in the level until GC, so a fixed name is fatal ("Cannot generate unique name").
			Interior = World->SpawnActor<AIHInteriorActor>(AIHInteriorActor::StaticClass(), Building->GetActorTransform(), Params);
			if (!Interior) continue;
#if WITH_EDITOR
			Interior->SetActorLabel(FString::Printf(TEXT("IHInterior_%d"), Id));
#endif
			Interiors.Add(Id, Interior);
		}
		if (!bSameBuilding)
		{
			// The building actor's pivot is the lot's ground centre, front door facing -Y: the dresser's space.
			Interior->AttachToActor(Building, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			DressedOn.Add(Id, Building);
		}
		Interior->SimKind = ToF(Kind);
		Interior->SimName = ToF(Name);
		Interior->ApplyDress(Id, ToF(Recipe), Result, Data, ihi::resultHash(Result, House), *this, Lamps, bHouse ? nullptr : Row);
		if (bOpeningHours) Interior->SetClockHour(Hour);
		ApplyPresence(*Interior, Bridge, Id);
		Interior->UpdateRoomLight(true);
		Signatures.Add(Id, Signature);
		++Dressed;
		OnInteriorDressed.Broadcast(Id);
	}

	// Buildings whose actor is gone (or that lost their recipe).
	TArray<int32> Gone;
	for (auto& It : Interiors)
	{
		if (!Keep.Contains(It.Key)) Gone.Add(It.Key);
	}
	for (int32 Id : Gone)
	{
		if (AIHInteriorActor* Interior = Interiors.FindRef(Id)) Interior->Destroy();
		Interiors.Remove(Id);
		DressedOn.Remove(Id);
		Signatures.Remove(Id);
	}
	if (OnlyBuilding < 0) bPendingAll = false;
	if (Dressed > 0)
	{
		UE_LOG(LogItsHistoryInteriors, Verbose, TEXT("Dressed %d interior(s)%s."), Dressed, bForce ? TEXT(" (full)") : TEXT(""));
	}
}

void UIHInteriorsSubsystem::ReDressAll()
{
	Refresh(true);
}

bool UIHInteriorsSubsystem::ReDressBuilding(int32 BuildingId)
{
	if (BuildingId < 0) return false;
	Refresh(true, BuildingId);
	return Interiors.Contains(BuildingId);
}

TArray<FIHInteriorRecord> UIHInteriorsSubsystem::GetReadableRecordsInHouse(int32 BuildingId) const
{
	const AIHInteriorActor* Interior = Interiors.FindRef(BuildingId);
	return Interior ? Interior->GetRecords() : TArray<FIHInteriorRecord>();
}

TArray<FIHInteriorRecord> UIHInteriorsSubsystem::GetHiddenRecordsInHouse(int32 BuildingId) const
{
	TArray<FIHInteriorRecord> Out = GetReadableRecordsInHouse(BuildingId);
	Out.RemoveAll([](const FIHInteriorRecord& R) { return !R.bHidden; });
	return Out;
}

AIHInteriorActor* UIHInteriorsSubsystem::GetInterior(int32 BuildingId) const
{
	return Interiors.FindRef(BuildingId);
}

void UIHInteriorsSubsystem::SetLampsOn(bool bOn)
{
	bLampsOn = bOn;
	for (auto& It : Interiors)
	{
		if (It.Value) It.Value->SetLampsOn(bOn);
	}
}

float UIHInteriorsSubsystem::CurrentHour() const
{
	// GetDate() is safe while the sim can't be read (a default date): noon then, so nothing goes dark.
	return (Sim && Sim->GetSimulation()) ? Sim->GetDate().Hour : 12.f;
}

void UIHInteriorsSubsystem::UpdateOpeningHours()
{
	if (!bOpeningHours) return;
	const float Hour = CurrentHour();
	for (auto& It : Interiors)
	{
		if (It.Value) It.Value->SetClockHour(Hour);
	}
}

FIHInteriorLampSettings UIHInteriorsSubsystem::MakeLampSettings() const
{
	FIHInteriorLampSettings Lamps;
	Lamps.MaxLamps = MaxLampsPerHouse;
	Lamps.CeilingCandela = CeilingLightCandela;
	Lamps.LampCandela = LampCandela;
	Lamps.Radius = LampRadius;
	Lamps.bCastShadows = bLampShadows;
	Lamps.bOn = bLampsOn;
	Lamps.bRoomLight = bRoomLightFromLighting;
	Lamps.SmallLampShare = SmallLampShare;
	Lamps.bWindowLights = bWindowLights;
	Lamps.WindowCandela = WindowLightCandela;
	Lamps.SunPatchBoost = SunPatchBoost;
	Lamps.WindowRadius = WindowLightRadius;
	Lamps.WindowDrawDistance = WindowLightDrawDistance;
	Lamps.bWindowShadows = bWindowLightShadows;
	Lamps.bTvLights = bTvLights;
	Lamps.TvCandela = TvCandela;
	Lamps.TvRadius = TvRadius;
	Lamps.FlickerInterval = FlickerInterval;
	Lamps.HourStep = RoomLightHourStep;
	Lamps.bWindowGlow = bWindowGlow;
	Lamps.GlassGlowEpsilon = GlassGlowEpsilon;
	Lamps.GlassMatchDistCm = GlassMatchDistCm;
	Lamps.bPorchLights = bPorchLights;
	Lamps.PorchOutCm = PorchOutCm;
	Lamps.PorchUpCm = PorchUpCm;
	Lamps.PorchRadius = PorchRadius;
	Lamps.bPorchShadows = bPorchShadows;
	return Lamps;
}

void UIHInteriorsSubsystem::RefreshRoomLights()
{
	for (auto& It : Interiors)
	{
		if (It.Value) It.Value->UpdateRoomLight(true);
	}
}

void UIHInteriorsSubsystem::HandleStepped()
{
	Refresh(bPendingAll);
	UpdateOpeningHours();
	// INT-07: Refresh gave every interior who is in now; each re-asks Lighting once its clock moved.
	for (auto& It : Interiors)
	{
		if (It.Value) It.Value->UpdateRoomLight(false);
	}
}

void UIHInteriorsSubsystem::HandleTimeSkip(const FIHTimeSkipView& Skip)
{
	// The years of the gap were simulated: Wear jumped everywhere, so every house.
	(void)Skip;
	Refresh(true);
}

void UIHInteriorsSubsystem::HandlePhaseChanged(EIHPhase NewPhase, EIHPhase OldPhase)
{
	// A fresh run goes Boot -> Living (or Ended); a skip that couldn't be read resolves into Reborn.
	if (OldPhase == EIHPhase::Boot || (bPendingAll && NewPhase != EIHPhase::TimeSkip))
	{
		Refresh(true);
	}
}

void UIHInteriorsSubsystem::HandlePlanChanged(int32 BuildingId)
{
	if (Interiors.Contains(BuildingId)) Refresh(true, BuildingId);
}
