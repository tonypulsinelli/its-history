// It's History, a game by Apoth/TP. Vehicles and traffic studio.
#include "IHVehiclesSubsystem.h"
#include "IHNpcLife.h"
#include "Engine/GameInstance.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "IHAtmosphere.h"
#include "IHSimSubsystem.h"
#include "IHTypes.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SoftObjectPtr.h"
#include "UObject/EnumProperty.h"
#include "UObject/UnrealType.h"

#include "Lib/IHVehInclude.h"
IH_VEH_BEGIN
#include "ItsHistory/Simulation.h"
#include "ItsHistory/World.h"
#include "ItsHistoryVehicles/Roads.h"
#include "ItsHistoryVehicles/Traffic.h"
#include "ItsHistoryVehicles/Vehicles.h"
// Libs/Vehicles/Adapters/FromSim.h (header-only): ihveh::Town from ih::World.
#include "FromSim.h"
#include "VehJson.h"
#define IH_VEH_HAS_FROMSIM 1
IH_VEH_END

#include <map>
#include <string>
#include <utility>
#include <vector>

DEFINE_LOG_CATEGORY(LogIHVehicles);

// Everything from Libs/Vehicles lives here, out of the UHT-parsed header. Held by
// pointer and never moved: ihveh::Traffic keeps pointers to Config, Roads and Fleet.
struct FIHVehState
{
	ihveh::Config Config = ihveh::defaultConfig();
	ihveh::Roads Roads;          // metres
	ihveh::Town Town;
	std::map<std::string, std::string> Districts; // lots.json address -> district (pickups in the outskirts)
	ihveh::Fleet Fleet;
	ihveh::Traffic Traffic;
	ihveh::Conditions Cond;
	int32 NumTrips = 0;
	bool bTraffic = false;     // Traffic was reset with this Config, Roads and Fleet
	bool bMeshes = false;      // UIHVehiclesSubsystem::Meshes were made for this Config

	// Per model (same index as Config.models).
	TArray<FVector> ModelScale; // placeholder cube: the model's size in metres (the cube is 1 m); real mesh: 1
	TArray<FVector> ModelOffset; // cm, in the vehicle's frame: moves the mesh so its ground centre sits on the lane point
	TArray<TArray<FTransform>> Xf; // transforms last sent, per instance

	// Per fleet vehicle.
	TArray<int32> InstanceOf;  // instance index in Meshes[model], INDEX_NONE = not drawn
	TArray<float> Custom;      // NumCustomData floats last sent

	TWeakObjectPtr<AIHAtmosphere> Atmosphere;
};

namespace
{
FString ReadData(const FString& Studio, const FString& File)
{
	// The editor reads the repo copy first so ih.veh.reload picks up edits without a
	// build; packaged games only have the staged copy.
	const FString Staged = FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data") / Studio / File;
	const FString Repo = FPaths::ProjectDir() / TEXT("../Data") / Studio / File;
#if WITH_EDITOR
	const FString Candidates[] = { Repo, Staged };
#else
	const FString Candidates[] = { Staged, Repo };
#endif
	for (const FString& C : Candidates)
	{
		FString Text;
		if (FPaths::FileExists(C) && FFileHelper::LoadFileToString(Text, *C)) return Text;
	}
	return FString();
}

std::string Utf8(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }

FString Str(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }

FVector Cm(const ihveh::Pt& P, double LiftCm = 0.0)
{
	return FVector(P.x * 100.0, P.y * 100.0, P.z * 100.0 + LiftCm);
}

// "/Game/ItsHistory/Vehicles/SM_X.SM_X", "/Game/ItsHistory/Vehicles/SM_X" or
// "Game/Content/ItsHistory/Vehicles/SM_X(.uasset)" -> an object path.
FString MeshObjectPath(const FString& In)
{
	FString P = In.TrimStartAndEnd().Replace(TEXT("\\"), TEXT("/"));
	if (P.IsEmpty()) return P;
	if (P.EndsWith(TEXT(".uasset"))) P = P.LeftChop(7);
	if (P.StartsWith(TEXT("Game/Content/"))) P = TEXT("/Game/") + P.RightChop(13);
	else if (P.StartsWith(TEXT("Content/"))) P = TEXT("/Game/") + P.RightChop(8);
	else if (!P.StartsWith(TEXT("/"))) P = TEXT("/") + P;
	if (!P.Contains(TEXT("."))) P += TEXT(".") + FPackageName::GetShortName(P);
	return P;
}

// VEH-04: the Vehicles wear material (SourceArt/Vehicles/Editor/ith_veh_materials.py).
enum class EVehPart : uint8 { Body, Trim, Glass, Tyre, Lights, Num };
const TCHAR* const VehPartMI[] = {
	TEXT("/Game/ItsHistory/Vehicles/Materials/MI_ITH_Vehicle_Body.MI_ITH_Vehicle_Body"),
	TEXT("/Game/ItsHistory/Vehicles/Materials/MI_ITH_Vehicle_Trim.MI_ITH_Vehicle_Trim"),
	TEXT("/Game/ItsHistory/Vehicles/Materials/MI_ITH_Vehicle_Glass.MI_ITH_Vehicle_Glass"),
	TEXT("/Game/ItsHistory/Vehicles/Materials/MI_ITH_Vehicle_Tyre.MI_ITH_Vehicle_Tyre"),
	TEXT("/Game/ItsHistory/Vehicles/Materials/MI_ITH_Vehicle_Lights.MI_ITH_Vehicle_Lights"),
};
bool bLoggedMissingVehMI = false;

// Which vehicle part a mesh slot shows, or Num to keep the mesh's own material.
// World's kit cars (kit_street.json, kit_street.py _car_common) have no "Body" slot:
// their painted tub, roof and pillars are "Trim", bumpers/grille/hubs "Metal", tyres
// "Ground", windows and headlights "Glass", tail lamps "Sign", the wagon's wood panel
// "Wall" (kept: World's wood). Meshes of our own name a "Body"/"Paint" slot; then
// Trim means trim.
EVehPart VehPartForSlot(const FString& SlotIn, bool bHasBodySlot)
{
	FString Slot = SlotIn;
	int32 Us = INDEX_NONE;
	if (Slot.FindChar(TEXT('_'), Us)) Slot = Slot.Left(Us); // importers may add a suffix
	auto Is = [&Slot](const TCHAR* Name) { return Slot.Equals(Name, ESearchCase::IgnoreCase); };
	if (Is(TEXT("Body")) || Is(TEXT("Paint"))) return EVehPart::Body;
	if (Is(TEXT("Trim"))) return bHasBodySlot ? EVehPart::Trim : EVehPart::Body;
	if (Is(TEXT("Metal")) || Is(TEXT("Chrome"))) return EVehPart::Trim;
	if (Is(TEXT("Glass")) || Is(TEXT("Window"))) return EVehPart::Glass;
	if (Is(TEXT("Ground")) || Is(TEXT("Tyre")) || Is(TEXT("Tire")) || Is(TEXT("Wheel"))) return EVehPart::Tyre;
	if (Is(TEXT("Sign")) || Is(TEXT("Light")) || Is(TEXT("Lights")) || Is(TEXT("Lamp"))) return EVehPart::Lights;
	return EVehPart::Num;
}

// Puts MI_ITH_Vehicle_* on a vehicle HISM by slot name (placeholder cube: slot 0 = Body).
// Leaves the mesh's materials alone when the instances are not in the project yet.
void ApplyVehicleMaterials(UHierarchicalInstancedStaticMeshComponent* C, UStaticMesh* Mesh, bool bPlaceholder)
{
	if (!C || !Mesh) return;
	UMaterialInterface* MI[int32(EVehPart::Num)] = {};
	bool bAll = true;
	for (int32 p = 0; p < int32(EVehPart::Num); ++p)
	{
		MI[p] = LoadObject<UMaterialInterface>(nullptr, VehPartMI[p], nullptr, LOAD_NoWarn | LOAD_Quiet);
		bAll = bAll && MI[p] != nullptr;
	}
	if (!bAll)
	{
		if (!bLoggedMissingVehMI)
		{
			bLoggedMissingVehMI = true;
			UE_LOG(LogIHVehicles, Log, TEXT("IH_VEH: MI_ITH_Vehicle_* not found (run Game/Scripts/ith_veh_materials.py); vehicles keep their mesh materials."));
		}
		return;
	}
	if (bPlaceholder)
	{
		C->SetMaterial(0, MI[int32(EVehPart::Body)]);
		return;
	}
	const TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
	bool bHasBody = false;
	for (const FStaticMaterial& S : Slots)
	{
		FString Name = S.MaterialSlotName.ToString();
		int32 Us = INDEX_NONE;
		if (Name.FindChar(TEXT('_'), Us)) Name = Name.Left(Us);
		bHasBody = bHasBody || Name.Equals(TEXT("Body"), ESearchCase::IgnoreCase) || Name.Equals(TEXT("Paint"), ESearchCase::IgnoreCase);
	}
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		const EVehPart Part = VehPartForSlot(Slots[i].MaterialSlotName.ToString(), bHasBody);
		if (Part != EVehPart::Num) C->SetMaterial(i, MI[int32(Part)]);
	}
}

TAutoConsoleVariable<int32> CVarDebug(TEXT("ih.veh.debug"), 0,
	TEXT("1: draw the Vehicles studio's lanes (green, one-lane bridge orange), junction controls, kerb spots (blue) and driveways (yellow)."));

UIHVehiclesSubsystem* SubsystemFor(UWorld* World)
{
	return World ? World->GetSubsystem<UIHVehiclesSubsystem>() : nullptr;
}

FAutoConsoleCommandWithWorldAndArgs GStatsCmd(
	TEXT("ih.veh.stats"), TEXT("Log the town's vehicles by role, wear stage and driving mode."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (UIHVehiclesSubsystem* Veh = SubsystemFor(World)) Veh->LogStats();
	}));

FAutoConsoleCommandWithWorldAndArgs GFreezeCmd(
	TEXT("ih.veh.freeze"), TEXT("ih.veh.freeze [0/1]: stop traffic where it is (no argument toggles)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UIHVehiclesSubsystem* Veh = SubsystemFor(World))
		{
			Veh->SetFrozen(Args.Num() > 0 ? FCString::Atoi(*Args[0]) != 0 : !Veh->IsFrozen());
			UE_LOG(LogIHVehicles, Display, TEXT("IH_VEH: traffic %s."), Veh->IsFrozen() ? TEXT("frozen") : TEXT("running"));
		}
	}));

FAutoConsoleCommandWithWorldAndArgs GReloadCmd(
	TEXT("ih.veh.reload"), TEXT("Reload Data/Vehicles and Data/Town and rebuild the fleet and the day's traffic."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (UIHVehiclesSubsystem* Veh = SubsystemFor(World)) Veh->Reload();
	}));
} // namespace

UIHVehiclesSubsystem* UIHVehiclesSubsystem::Get(const UObject* WorldContext)
{
	return SubsystemFor(WorldContext ? WorldContext->GetWorld() : nullptr);
}

void UIHVehiclesSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	State = MakeShared<FIHVehState>();
}

void UIHVehiclesSubsystem::Deinitialize()
{
	bBegun = false;
	bDataOk = false;
	Meshes.Reset();
	Holder = nullptr;
	State.Reset();
	Super::Deinitialize();
}

void UIHVehiclesSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!InWorld.IsGameWorld()) return;
	bBegun = true;
	LoadData();
}

TStatId UIHVehiclesSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UIHVehiclesSubsystem, STATGROUP_Tickables);
}

bool UIHVehiclesSubsystem::IsTickable() const
{
	return !IsTemplate() && bBegun && bDataOk && State.IsValid();
}

UWorld* UIHVehiclesSubsystem::GetTickableGameObjectWorld() const
{
	return GetWorld();
}

void UIHVehiclesSubsystem::Reload()
{
	if (!bBegun) return;
	LoadData();
}

void UIHVehiclesSubsystem::LoadData()
{
	// A fresh state: Traffic's pointers into the old Config/Roads/Fleet go with it.
	State = MakeShared<FIHVehState>();
	FIHVehState& S = *State;
	BuiltDay = -1;
	BuiltRun = -1;
	bDataOk = false;
	for (UHierarchicalInstancedStaticMeshComponent* C : Meshes)
	{
		if (C) C->DestroyComponent();
	}
	Meshes.Reset();

	std::string Err;
	const FString ConfigText = ReadData(TEXT("Vehicles"), TEXT("vehicles.json"));
	if (ConfigText.IsEmpty())
	{
		UE_LOG(LogIHVehicles, Warning, TEXT("IH_VEH: Data/Vehicles/vehicles.json not found; using built-in defaults."));
	}
	else if (!ihveh::loadConfig(Utf8(ConfigText), S.Config, Err))
	{
		UE_LOG(LogIHVehicles, Warning, TEXT("IH_VEH: vehicles.json rejected (%s); using built-in defaults."), *Str(Err));
		S.Config = ihveh::defaultConfig();
	}
	if (S.Config.models.empty())
	{
		UE_LOG(LogIHVehicles, Warning, TEXT("IH_VEH: no vehicle models; no traffic."));
		return;
	}

	const FString RoadsText = ReadData(TEXT("Town"), TEXT("roads.json"));
	const FString LotsText = ReadData(TEXT("Town"), TEXT("lots.json"));
	if (RoadsText.IsEmpty())
	{
		UE_LOG(LogIHVehicles, Warning, TEXT("IH_VEH: Data/Town/roads.json not found; no traffic."));
		return;
	}
	if (LotsText.IsEmpty())
	{
		UE_LOG(LogIHVehicles, Warning, TEXT("IH_VEH: Data/Town/lots.json not found; no driveways, household cars park at the kerb."));
	}
	ihveh::RoadsOptions Opt;
	Opt.kerbSpotM = S.Config.traffic.kerbSpotM;
	Opt.kerbSpotJunctionGapM = S.Config.traffic.kerbSpotJunctionGapM;
	Opt.drivewayOffsetM = S.Config.traffic.drivewayOffsetM;
	Err.clear();
	S.Districts.clear();
	{
		ihveh::json::Value Lots;
		std::string JErr;
		if (!LotsText.IsEmpty() && ihveh::json::parse(Utf8(LotsText), Lots, JErr))
		{
			if (const ihveh::json::Value* Arr = Lots.get("lots"))
			{
				for (const ihveh::json::Value& L : Arr->items)
				{
					const ihveh::json::Value* A = L.get("address");
					const ihveh::json::Value* D = L.get("district");
					if (A && D) S.Districts[A->s] = D->s;
				}
			}
		}
	}
	if (!ihveh::loadRoads(Utf8(RoadsText), Utf8(LotsText), Opt, S.Roads, Err))
	{
		UE_LOG(LogIHVehicles, Warning, TEXT("IH_VEH: Data/Town roads unreadable (%s); no traffic."), *Str(Err));
		S.Roads = ihveh::Roads();
		return;
	}
	if (S.Roads.empty())
	{
		UE_LOG(LogIHVehicles, Warning, TEXT("IH_VEH: Data/Town/roads.json has no drivable lanes; no traffic."));
		return;
	}
	bDataOk = true;
	UE_LOG(LogIHVehicles, Log, TEXT("IH_VEH: %d models, %d paints, %d lanes, %d nodes, %d kerb spots, %d driveways."),
		int32(S.Config.models.size()), int32(S.Config.paints.size()), int32(S.Roads.lanes.size()), int32(S.Roads.nodes.size()),
		int32(S.Roads.kerb.size()), int32(S.Roads.driveways.size()));
	BuildMeshes();
}

void UIHVehiclesSubsystem::BuildMeshes()
{
	FIHVehState& S = *State;
	if (S.bMeshes) return;
	UWorld* World = GetWorld();
	if (!World) return;
	if (!Holder)
	{
		FActorSpawnParameters P;
		P.Name = TEXT("IHVehicles");
		P.ObjectFlags |= RF_Transient;
		Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, P);
		if (!Holder) return;
		USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("Root"));
		Root->SetMobility(EComponentMobility::Movable);
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
		bVisible = true;
	}

	UStaticMesh* Cube = nullptr;
	const int32 NumModels = int32(S.Config.models.size());
	S.ModelScale.SetNum(NumModels);
	S.ModelOffset.SetNum(NumModels);
	S.Xf.SetNum(NumModels);
	Meshes.SetNum(NumModels);
	int32 Placeholders = 0;
	for (int32 m = 0; m < NumModels; ++m)
	{
		const ihveh::Model& Model = S.Config.models[size_t(m)];
		UStaticMesh* Mesh = nullptr;
		const FString Path = MeshObjectPath(Str(Model.mesh));
		if (!Path.IsEmpty())
		{
			Mesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(Path)).LoadSynchronous();
			if (!Mesh) UE_LOG(LogIHVehicles, Warning, TEXT("IH_VEH: model %s: mesh %s not found; drawing a box."), *Str(Model.id), *Path);
		}
		if (Mesh)
		{
			// Real meshes: nose along +X, cm. Any pivot works (World's kit cars pivot at
			// bottom-left-back): the bounds put the body's ground centre on the lane point.
			const FBox B = Mesh->GetBoundingBox();
			S.ModelScale[m] = FVector::OneVector;
			S.ModelOffset[m] = FVector(-B.GetCenter().X, -B.GetCenter().Y, -B.Min.Z);
		}
		else
		{
			if (!Cube) Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
			Mesh = Cube;
			// The engine cube is 100 cm with its pivot at the centre.
			S.ModelScale[m] = FVector(Model.lengthM, Model.widthM, Model.heightM);
			S.ModelOffset[m] = FVector(0.0, 0.0, Model.heightM * 50.0);
			++Placeholders;
		}
		UHierarchicalInstancedStaticMeshComponent* C = NewObject<UHierarchicalInstancedStaticMeshComponent>(Holder);
		C->SetupAttachment(Holder->GetRootComponent());
		C->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(Mesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetNumCustomDataFloats(NumCustomData);
		ApplyVehicleMaterials(C, Mesh, Mesh == Cube);
		C->RegisterComponent();
		Meshes[m] = C;
	}
	S.bMeshes = true;
	if (Placeholders > 0)
	{
		UE_LOG(LogIHVehicles, Log, TEXT("IH_VEH: %d of %d models drawn as placeholder boxes (no mesh yet)."), Placeholders, NumModels);
	}
}

void UIHVehiclesSubsystem::SetVisible(bool bInVisible)
{
	if (bVisible == bInVisible || !Holder) return;
	bVisible = bInVisible;
	Holder->SetActorHiddenInGame(!bInVisible);
}

float UIHVehiclesSubsystem::ClockHour(const UIHSimSubsystem& Sim) const
{
	// The atmosphere's hour honours shot overrides (SetHourOverride); else the sim clock.
	if (const AIHAtmosphere* A = State->Atmosphere.Get()) return A->GetHour();
	return Sim.GetDate().Hour;
}

void UIHVehiclesSubsystem::ReadConditions(int32 Week)
{
	FIHVehState& S = *State;
	ihveh::Conditions C;
	C.season = (Week / 13) & 3; // one played day = one season (same rule as NPC life)
	AIHAtmosphere* A = S.Atmosphere.Get();
	if (!A)
	{
		for (TActorIterator<AIHAtmosphere> It(GetWorld()); It; ++It)
		{
			A = *It;
			break;
		}
		S.Atmosphere = A;
	}
	if (A)
	{
		C.night = A->GetNightAlpha();
		C.rain = A->Wet;
		C.snow = A->Snow;
		// The Lighting studio's atmosphere (AIHLightingAtmosphere) publishes its
		// FIHLightState as the UPROPERTY "State": read it by reflection so this module
		// needs no dependency on ItsHistoryLighting.
		const FStructProperty* Prop = FindFProperty<FStructProperty>(A->GetClass(), TEXT("State"));
		if (Prop && Prop->Struct && Prop->Struct->GetFName() == FName(TEXT("IHLightState")))
		{
			const void* Light = Prop->ContainerPtrToValuePtr<void>(A);
			auto Read = [Prop, Light](const TCHAR* Name, double& Out)
			{
				if (const FFloatProperty* F = FindFProperty<FFloatProperty>(Prop->Struct, Name))
				{
					Out = double(F->GetPropertyValue_InContainer(Light));
				}
			};
			Read(TEXT("Rain"), C.rain);
			Read(TEXT("Snow"), C.snow);
			Read(TEXT("Fog"), C.fog);
			Read(TEXT("NightAlpha"), C.night);
			if (const FEnumProperty* E = FindFProperty<FEnumProperty>(Prop->Struct, TEXT("SeasonIndex")))
			{
				if (const FNumericProperty* N = E->GetUnderlyingProperty())
				{
					C.season = int(N->GetSignedIntPropertyValue(E->ContainerPtrToValuePtr<void>(Light))) & 3;
				}
			}
		}
	}
	C.rain = FMath::Clamp(C.rain, 0.0, 1.0);
	C.snow = FMath::Clamp(C.snow, 0.0, 1.0);
	C.fog = FMath::Clamp(C.fog, 0.0, 1.0);
	C.night = FMath::Clamp(C.night, 0.0, 1.0);
	S.Cond = C;
}

void UIHVehiclesSubsystem::SetConditions(const FIHVehConditions& In)
{
	bConditionsOverride = true;
	if (!State) return;
	ihveh::Conditions C;
	C.season = FMath::Clamp(In.Season, 0, 3);
	C.rain = FMath::Clamp(double(In.Rain), 0.0, 1.0);
	C.snow = FMath::Clamp(double(In.Snow), 0.0, 1.0);
	C.fog = FMath::Clamp(double(In.Fog), 0.0, 1.0);
	C.night = FMath::Clamp(double(In.Night), 0.0, 1.0);
	State->Cond = C;
	if (State->bTraffic) State->Traffic.setConditions(C);
}

void UIHVehiclesSubsystem::SetObstacles(const TArray<FVector>& PositionsCm, float RadiusCm)
{
	if (!State || !State->bTraffic) return;
	std::vector<ihveh::Obstacle> Obs;
	Obs.reserve(size_t(PositionsCm.Num()));
	for (const FVector& P : PositionsCm)
	{
		ihveh::Obstacle O;
		O.pos.x = P.X / 100.0;
		O.pos.y = P.Y / 100.0;
		O.pos.z = P.Z / 100.0;
		O.radius = FMath::Max(0.0, double(RadiusCm) / 100.0);
		Obs.push_back(O);
	}
	State->Traffic.setObstacles(std::move(Obs));
}

bool UIHVehiclesSubsystem::Rebuild(const FIHDate& Date, UIHSimSubsystem& Sim)
{
	ih::Simulation* Simulation = Sim.GetSimulation();
	if (!Simulation) return false;
	const double T0 = FPlatformTime::Seconds();
	FIHVehState& S = *State;
	const ih::World& W = Simulation->world();
	PullNpcDrives(Date.DayIndex);
#if IH_VEH_HAS_FROMSIM
	S.Town = ihveh::fromsim::town(S.Config, W, &S.Districts);
#else
	(void)W;
	S.Town = ihveh::Town();
	S.Town.worldSeed = uint64_t(uint32(Sim.GetSeed()));
	S.Town.year = Date.Year;
	if (!bWarnedNoSim)
	{
		UE_LOG(LogIHVehicles, Warning, TEXT("IH_VEH: Libs/Vehicles/Adapters/FromSim.h missing; no household cars (town fleet and visitors only)."));
		bWarnedNoSim = true;
	}
#endif
	S.Fleet = ihveh::buildFleet(S.Config, S.Town);
	std::vector<ihveh::Trip> Trips = ihveh::planTrips(S.Config, S.Roads, S.Town, S.Fleet, int64_t(Date.DayIndex), S.Cond);
	if (NpcDrivesDay == Date.DayIndex && NpcDrives.Num() > 0)
	{
		std::vector<ihveh::NpcDrive> Drives;
		Drives.reserve(size_t(NpcDrives.Num()));
		for (const FIHVehNpcDrive& D : NpcDrives)
		{
			if (D.PersonId < 0) continue;
			ihveh::NpcDrive N;
			N.person = uint64_t(D.PersonId) + 1;
			N.from = Utf8(D.FromName);
			N.to = Utf8(D.ToName);
			N.departHour = double(D.DepartHour);
			N.bike = D.bBike;
			static const FName WorkName(TEXT("Work"));
			static const FName SchoolName(TEXT("School"));
			static const FName HomeName(TEXT("AtHome"));
			static const FName SleepName(TEXT("Sleep"));
			N.purpose = D.Purpose == WorkName ? ihveh::Purpose::Commute
				: D.Purpose == SchoolName ? ihveh::Purpose::School
				: (D.Purpose == HomeName || D.Purpose == SleepName) ? ihveh::Purpose::Return
				: ihveh::Purpose::Errand;
			Drives.push_back(N);
		}
		Trips = ihveh::mergeNpcDrives(S.Config, S.Roads, S.Fleet, std::move(Trips), Drives);
	}
	S.NumTrips = int32(Trips.size());
	S.Traffic = ihveh::Traffic();
	S.Traffic.reset(S.Config, S.Roads, S.Fleet, std::move(Trips), double(ClockHour(Sim)), S.Cond);
	S.bTraffic = true;
	BuiltDay = Date.DayIndex;
	BuiltRun = Sim.GetRunNumber();
	BuildInstances();
	UE_LOG(LogIHVehicles, Log, TEXT("IH_VEH: played day %d (year %d, season %d): %d vehicles (%d household, %d abandoned), %d trips, %.1f ms."),
		Date.DayIndex, S.Town.year, S.Cond.season, int32(S.Fleet.vehicles.size()), S.Fleet.count(ihveh::Role::Household),
		S.Fleet.count(ihveh::Role::Abandoned), S.NumTrips, (FPlatformTime::Seconds() - T0) * 1000.0);
	return true;
}

void UIHVehiclesSubsystem::BuildInstances()
{
	BuildMeshes();
	FIHVehState& S = *State;
	const int32 NumVeh = int32(S.Fleet.vehicles.size());
	S.InstanceOf.Init(INDEX_NONE, NumVeh);
	S.Custom.Init(-1.f, NumVeh * NumCustomData);
	for (int32 m = 0; m < Meshes.Num(); ++m)
	{
		if (Meshes[m]) Meshes[m]->ClearInstances();
		S.Xf[m].Reset();
	}
	for (int32 i = 0; i < NumVeh; ++i)
	{
		const int32 m = S.Fleet.vehicles[size_t(i)].model;
		if (!Meshes.IsValidIndex(m) || !Meshes[m]) continue;
		S.InstanceOf[i] = Meshes[m]->AddInstance(FTransform::Identity);
		S.Xf[m].Add(FTransform::Identity);
	}
	UpdateInstances(true);
}

void UIHVehiclesSubsystem::UpdateInstances(bool bForce)
{
	FIHVehState& S = *State;
	if (!S.bTraffic) return;
	const std::vector<ihveh::VehicleState>& States = S.Traffic.states();
	const int32 NumVeh = FMath::Min(int32(S.Fleet.vehicles.size()), S.InstanceOf.Num());
	TArray<TArray<FTransform>> NewXf;
	NewXf.SetNum(Meshes.Num());
	for (int32 m = 0; m < Meshes.Num(); ++m) NewXf[m] = S.Xf[m];
	TArray<bool> CustomDirty;
	CustomDirty.Init(false, Meshes.Num());

	for (int32 i = 0; i < NumVeh; ++i)
	{
		const int32 Inst = S.InstanceOf[i];
		if (Inst == INDEX_NONE) continue;
		const ihveh::Vehicle& V = S.Fleet.vehicles[size_t(i)];
		const int32 m = V.model;
		UHierarchicalInstancedStaticMeshComponent* C = Meshes[m];
		if (!C || !NewXf[m].IsValidIndex(Inst)) continue;

		FTransform T(FRotator::ZeroRotator, FVector::ZeroVector, FVector::ZeroVector); // hidden
		bool bHeadlights = false;
		bool bBraking = false;
		if (size_t(i) < States.size())
		{
			const ihveh::VehicleState& St = States[size_t(i)];
			// Visitors wait off the map until their trip; don't draw them there.
			const bool bOffMap = S.Traffic.offMap(uint32_t(i));
			if (!bOffMap)
			{
				FVector Dir(St.dirX, St.dirY, St.dirZ);
				if (Dir.IsNearlyZero()) Dir = FVector::ForwardVector;
				const FRotator Rot = Dir.Rotation();
				T = FTransform(Rot, Cm(St.pos) + Rot.RotateVector(S.ModelOffset[m]), S.ModelScale[m]);
			}
			bHeadlights = St.headlights;
			bBraking = St.braking;
		}
		NewXf[m][Inst] = T;

		ihveh::Rgb Paint;
		if (V.paint >= 0 && size_t(V.paint) < S.Config.paints.size()) Paint = S.Config.paints[size_t(V.paint)].color;
		// World art's slot rule: [0] is Wear in every instanced master; paint goes
		// in linear (converted here from the data's sRGB).
		const FLinearColor Lin = FLinearColor::FromSRGBColor(FColor(
			uint8(FMath::Clamp(Paint.r, 0.0, 1.0) * 255.0 + 0.5),
			uint8(FMath::Clamp(Paint.g, 0.0, 1.0) * 255.0 + 0.5),
			uint8(FMath::Clamp(Paint.b, 0.0, 1.0) * 255.0 + 0.5)));
		const float Data[NumCustomData] = {
			float(FMath::Clamp(V.wear / 100.0, 0.0, 1.0)),
			Lin.R, Lin.G, Lin.B,
			float(FMath::Clamp(V.dirt, 0.0, 1.0)),
			bHeadlights ? 1.f : 0.f,
			bBraking ? 1.f : 0.f,
			V.onBlocks ? 1.f : 0.f
		};
		float* Sent = &S.Custom[i * NumCustomData];
		for (int32 k = 0; k < NumCustomData; ++k)
		{
			if (Sent[k] == Data[k]) continue;
			Sent[k] = Data[k];
			C->SetCustomDataValue(Inst, k, Data[k], false);
			CustomDirty[m] = true;
		}
	}

	for (int32 m = 0; m < Meshes.Num(); ++m)
	{
		UHierarchicalInstancedStaticMeshComponent* C = Meshes[m];
		if (!C) continue;
		bool bMoved = bForce;
		for (int32 k = 0; !bMoved && k < NewXf[m].Num(); ++k)
		{
			bMoved = !NewXf[m][k].Equals(S.Xf[m][k], 0.1);
		}
		if (bMoved && NewXf[m].Num() > 0)
		{
			C->BatchUpdateInstancesTransforms(0, NewXf[m], true, true, true);
			S.Xf[m] = MoveTemp(NewXf[m]);
		}
		else if (CustomDirty[m])
		{
			C->MarkRenderStateDirty();
		}
	}
}

void UIHVehiclesSubsystem::Tick(float DeltaTime)
{
	if (!State) return;
	UIHSimSubsystem* Sim = UIHSimSubsystem::Get(GetWorld());
	if (!Sim || !Sim->HasRun())
	{
		SetVisible(false);
		return;
	}
	const EIHPhase Phase = Sim->GetPhase();
	if (Phase == EIHPhase::TimeSkip || Phase == EIHPhase::Boot)
	{
		// Years pass: the next life gets a new fleet (older cars, new owners).
		SetVisible(false);
		BuiltDay = -1;
		return;
	}
	FIHVehState& S = *State;
	const FIHDate Date = Sim->GetDate();
	if (!bConditionsOverride) ReadConditions(Date.Week);
	if (BuiltDay != Date.DayIndex || BuiltRun != Sim->GetRunNumber())
	{
		if (!Rebuild(Date, *Sim)) return;
	}
	else if (!bConditionsOverride)
	{
		S.Traffic.setConditions(S.Cond);
	}
	SetVisible(true);
	if (!bFrozen)
	{
		// Long hitches (loading, breakpoints) would make cars jump: cap the step.
		S.Traffic.step(double(FMath::Clamp(DeltaTime, 0.f, 0.25f)), double(ClockHour(*Sim)));
	}
	UpdateInstances(false);
	if (CVarDebug.GetValueOnGameThread() != 0) DrawDebug();
}

void UIHVehiclesSubsystem::DrawDebug() const
{
	UWorld* World = GetWorld();
	if (!World || !State) return;
	const FIHVehState& S = *State;
	for (const ihveh::Lane& L : S.Roads.lanes)
	{
		const FColor Col = L.shared ? FColor::Orange : FColor::Green;
		const size_t N = L.pts.size();
		for (size_t k = 1; k < N; ++k)
		{
			if (k + 1 == N)
			{
				DrawDebugDirectionalArrow(World, Cm(L.pts[k - 1], 40.0), Cm(L.pts[k], 40.0), 150.f, Col, false, -1.f, 0, 6.f);
			}
			else
			{
				DrawDebugLine(World, Cm(L.pts[k - 1], 40.0), Cm(L.pts[k], 40.0), Col, false, -1.f, 0, 6.f);
			}
		}
	}
	for (const ihveh::Node& N : S.Roads.nodes)
	{
		FColor Col;
		switch (N.control)
		{
		case ihveh::Control::Signal: Col = FColor::Red; break;
		case ihveh::Control::BlinkingYellow: Col = FColor::Yellow; break;
		case ihveh::Control::StopAllWay: Col = FColor::Magenta; break;
		case ihveh::Control::StopMinor: Col = FColor::Purple; break;
		default: continue;
		}
		DrawDebugPoint(World, Cm(N.pos, 80.0), 18.f, Col, false, -1.f, 0);
	}
	auto Spot = [World](const ihveh::ParkingSpot& P, const FColor& Col)
	{
		const FVector At = Cm(P.pos, 30.0);
		DrawDebugPoint(World, At, 10.f, Col, false, -1.f, 0);
		DrawDebugLine(World, At, At + FVector(P.dirX, P.dirY, 0.0) * 200.0, Col, false, -1.f, 0, 3.f);
	};
	for (const ihveh::ParkingSpot& P : S.Roads.kerb) Spot(P, FColor::Blue);
	for (const ihveh::ParkingSpot& P : S.Roads.driveways) Spot(P, FColor::Yellow);
}

void UIHVehiclesSubsystem::PullNpcDrives(int32 DayIndex)
{
	// NPC life's journeys for today (it plans the day itself if nobody asked yet).
	// A caller that pushed drives for this day with SetNpcDrives wins.
	if (NpcDrivesDay == DayIndex && bNpcDrivesPushed) return;
	UWorld* World = GetWorld();
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	UIHNpcLife* Npc = GI ? GI->GetSubsystem<UIHNpcLife>() : nullptr;
	if (!Npc) return;
	TArray<FIHNpcJourney> Journeys;
	Npc->GetJourneys(Journeys);
	static const FName DriveName(TEXT("Drive"));
	static const FName BikeName(TEXT("Bike"));
	TArray<FIHVehNpcDrive> Drives;
	for (const FIHNpcJourney& J : Journeys)
	{
		if (J.Mode != DriveName && J.Mode != BikeName) continue;
		if (J.FromName.IsEmpty() || J.ToName.IsEmpty() || J.FromName == J.ToName) continue; // 0 m steps
		if (J.Mode == DriveName && J.CarAtName == J.ToName) continue;                        // car already there
		FIHVehNpcDrive D;
		D.PersonId = J.PersonId;
		// NPC-14: a driver may first walk back to the car. The car leaves from
		// where it waits (CarAtName) when they get in (BoardHour).
		const bool bCar = J.Mode == DriveName && !J.CarAtName.IsEmpty();
		D.FromName = bCar ? J.CarAtName : J.FromName;
		D.ToName = J.ToName;
		D.DepartHour = J.Mode == DriveName ? J.BoardHour : J.DepartHour;
		D.bBike = J.Mode == BikeName;
		D.Purpose = J.Purpose;
		Drives.Add(D);
	}
	NpcDrives = MoveTemp(Drives);
	NpcDrivesDay = DayIndex;
	bNpcDrivesPushed = false;
	UE_LOG(LogIHVehicles, Log, TEXT("IH_VEH: played day %d: %d NPC drives and rides from NPC life."), DayIndex, NpcDrives.Num());
}

void UIHVehiclesSubsystem::SetNpcDrives(int32 DayIndex, const TArray<FIHVehNpcDrive>& Drives)
{
	NpcDrives = Drives;
	NpcDrivesDay = DayIndex;
	bNpcDrivesPushed = true;
	if (BuiltDay == DayIndex) BuiltDay = -1; // re-plan the rest of today on the next tick
}

void UIHVehiclesSubsystem::GetAudibleVehicles(const FVector& ListenerCm, float RadiusCm, TArray<FIHAudibleVehicle>& Out) const
{
	Out.Reset();
	if (!State || !bVisible) return;
	const FIHVehState& S = *State;
	if (!S.bTraffic) return;
	const std::vector<ihveh::VehicleState>& States = S.Traffic.states();
	const float R2 = RadiusCm * RadiusCm;
	for (size_t i = 0; i < States.size() && i < S.Fleet.vehicles.size(); ++i)
	{
		const ihveh::VehicleState& St = States[i];
		if (St.mode == ihveh::VehicleState::Mode::Parked || S.Traffic.offMap(uint32_t(i))) continue;
		const FVector Loc = Cm(St.pos);
		if (FVector::DistSquared(Loc, ListenerCm) > R2) continue;
		const ihveh::Vehicle& V = S.Fleet.vehicles[i];
		FIHAudibleVehicle A;
		A.Id = int32(i);
		if (V.model >= 0 && size_t(V.model) < S.Config.models.size())
			A.Family = FName(UTF8_TO_TCHAR(S.Config.models[size_t(V.model)].engineSound.c_str()));
		A.LocationCm = Loc;
		A.SpeedMps = float(St.speed);
		A.bBraking = St.braking;
		A.Mode = uint8(St.mode);
		A.Wear = float(FMath::Clamp(V.wear / 100.0, 0.0, 1.0));
		A.Horns = int32(St.horns);
		Out.Add(A);
	}
	Out.Sort([&ListenerCm](const FIHAudibleVehicle& A, const FIHAudibleVehicle& B)
	{
		return FVector::DistSquared(A.LocationCm, ListenerCm) < FVector::DistSquared(B.LocationCm, ListenerCm);
	});
}

FIHVehicleStats UIHVehiclesSubsystem::GetStats() const
{
	FIHVehicleStats Out;
	Out.ByRole.Init(0, int32(ihveh::Role::Count));
	if (!State) return Out;
	const FIHVehState& S = *State;
	Out.PlayedDay = BuiltDay;
	Out.Vehicles = int32(S.Fleet.vehicles.size());
	Out.Moving = S.bTraffic ? S.Traffic.movingCount() : 0;
	Out.Trips = S.NumTrips;
	Out.Lanes = int32(S.Roads.lanes.size());
	for (int32 r = 0; r < int32(ihveh::Role::Count); ++r) Out.ByRole[r] = S.Fleet.count(ihveh::Role(r));
	return Out;
}

void UIHVehiclesSubsystem::LogStats() const
{
	if (!State || !bDataOk)
	{
		UE_LOG(LogIHVehicles, Display, TEXT("IH_VEH: no traffic (data missing; see earlier warnings)."));
		return;
	}
	const FIHVehState& S = *State;
	UE_LOG(LogIHVehicles, Display, TEXT("IH_VEH: played day %d, %d vehicles, %d trips, %d moving, %d lanes, %d kerb spots, %d driveways%s."),
		BuiltDay, int32(S.Fleet.vehicles.size()), S.NumTrips, S.bTraffic ? S.Traffic.movingCount() : 0, int32(S.Roads.lanes.size()),
		int32(S.Roads.kerb.size()), int32(S.Roads.driveways.size()), bFrozen ? TEXT(", frozen") : TEXT(""));

	FString Roles;
	for (int32 r = 0; r < int32(ihveh::Role::Count); ++r)
	{
		Roles += FString::Printf(TEXT(" %s=%d"), UTF8_TO_TCHAR(ihveh::toString(ihveh::Role(r))), S.Fleet.count(ihveh::Role(r)));
	}
	UE_LOG(LogIHVehicles, Display, TEXT("IH_VEH: by role:%s"), *Roles);

	int32 Stages[int32(ihveh::WearStage::Count)] = {};
	for (const ihveh::Vehicle& V : S.Fleet.vehicles)
	{
		const int32 St = int32(V.stage);
		if (St >= 0 && St < int32(ihveh::WearStage::Count)) ++Stages[St];
	}
	FString StageText;
	for (int32 k = 0; k < int32(ihveh::WearStage::Count); ++k)
	{
		StageText += FString::Printf(TEXT(" %s=%d"), UTF8_TO_TCHAR(ihveh::toString(ihveh::WearStage(k))), Stages[k]);
	}
	UE_LOG(LogIHVehicles, Display, TEXT("IH_VEH: by wear stage:%s"), *StageText);

	if (S.bTraffic)
	{
		static const TCHAR* ModeNames[] = { TEXT("Parked"), TEXT("Pulling"), TEXT("Driving"), TEXT("Waiting"), TEXT("Stopped") };
		int32 Modes[UE_ARRAY_COUNT(ModeNames)] = {};
		for (const ihveh::VehicleState& St : S.Traffic.states())
		{
			const int32 M = int32(St.mode);
			if (M >= 0 && M < int32(UE_ARRAY_COUNT(ModeNames))) ++Modes[M];
		}
		FString ModeText;
		for (int32 k = 0; k < int32(UE_ARRAY_COUNT(ModeNames)); ++k) ModeText += FString::Printf(TEXT(" %s=%d"), ModeNames[k], Modes[k]);
		UE_LOG(LogIHVehicles, Display, TEXT("IH_VEH: by mode:%s"), *ModeText);
	}
}
