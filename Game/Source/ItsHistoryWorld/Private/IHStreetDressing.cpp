// WLD-10: street dressing at runtime. A game by Apoth/TP.
#include "IHStreetDressing.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "IHSimSubsystem.h"
#include "ItsHistorySim.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TimerManager.h"

THIRD_PARTY_INCLUDES_START
#include "ItsHistoryWorld/Dressing.h"
THIRD_PARTY_INCLUDES_END

namespace
{
	const TCHAR* const KitPath = TEXT("/Game/ItsHistory/World/Kit/");
	constexpr uint32 SmallLayers = ihw::kClutter | ihw::kFurniture | ihw::kTraffic | ihw::kTransit | ihw::kUtility;
	constexpr double MinRefreshSeconds = 1.0;
}

AIHStreetDressing::AIHStreetDressing()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);   // instances change at runtime
	RootComponent = Root;
}

AIHStreetDressing::~AIHStreetDressing() = default;

UIHSimSubsystem* AIHStreetDressing::GetSim() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetSubsystem<UIHSimSubsystem>() : nullptr;
}

bool AIHStreetDressing::LoadDressing()
{
	const FString Staged = FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data/World/dressing_town.txt");
	const FString Repo = FPaths::ProjectDir() / TEXT("../Data/World/dressing_town.txt");
#if WITH_EDITOR
	const FString Candidates[] = { Repo, Staged };   // the editor reads the repo, never a stale staged copy
#else
	const FString Candidates[] = { Staged, Repo };
#endif
	for (const FString& Path : Candidates)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path)) continue;
		Data = MakeShared<ihw::Dressing>();
		std::string Error;
		if (!ihw::parse(std::string(TCHAR_TO_UTF8(*Text)), *Data, Error))
		{
			UE_LOG(LogItsHistory, Warning, TEXT("IH_DRESSING %s: %s"), *Path, UTF8_TO_TCHAR(Error.c_str()));
			Data.Reset();
			return false;
		}
		UE_LOG(LogItsHistory, Display, TEXT("IH_DRESSING read %s: %d placements, %d meshes, %d lots"),
			*Path, int32(Data->placements.size()), int32(Data->meshes.size()), int32(Data->lots.size()));
		return true;
	}
	UE_LOG(LogItsHistory, Display, TEXT("IH_DRESSING no Data/World/dressing_town.txt staged; street dressing off"));
	return false;
}

void AIHStreetDressing::BeginPlay()
{
	Super::BeginPlay();
	if (!LoadDressing()) return;

	LayerMask = ihw::kAllLayers;
	for (const FString& L : ExcludeLayers)
	{
		LayerMask &= ~ihw::layerBit(std::string(TCHAR_TO_UTF8(*L.ToLower())));
	}

	const int32 NumMeshes = int32(Data->meshes.size());
	Components.SetNum(NumMeshes);
	Shown.SetNum(NumMeshes);
	int32 Missing = 0;
	for (int32 i = 0; i < NumMeshes; ++i)
	{
		const ihw::Mesh& M = Data->meshes[size_t(i)];
		if ((M.layer & LayerMask) == 0u) continue;
		const FString Name = UTF8_TO_TCHAR(M.name.c_str());
		if (ExcludeMeshPrefixes.ContainsByPredicate([&Name](const FString& Prefix) { return Name.StartsWith(Prefix); })) continue;
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *(FString(KitPath) + Name + TEXT(".") + Name));
		if (!Mesh)
		{
			UE_LOG(LogItsHistory, Warning, TEXT("IH_DRESSING %s%s isn't imported (run Game/Scripts/ith_world_kit.py); skipped"), KitPath, *Name);
			++Missing;
			continue;
		}
		UHierarchicalInstancedStaticMeshComponent* C = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, *(TEXT("Dress_") + Name));
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(Mesh);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetNumCustomDataFloats(3);
		if ((M.layer & SmallLayers) != 0u && SmallPropCullDistance > 0.f)
		{
			C->SetCullDistances(int32(SmallPropCullDistance * 0.8f), int32(SmallPropCullDistance));
		}
		C->RegisterComponent();
		Components[i] = C;
	}
	UE_LOG(LogItsHistory, Display, TEXT("IH_DRESSING %d meshes in use, %d missing, layer mask 0x%03x"),
		Components.FilterByPredicate([](const auto& C) { return C != nullptr; }).Num(), Missing, LayerMask);

	if (UIHSimSubsystem* Sim = GetSim())
	{
		Sim->OnStepped.AddDynamic(this, &AIHStreetDressing::HandleStepped);
	}
	Refresh();
}

void AIHStreetDressing::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(RefreshTimer);
	if (UIHSimSubsystem* Sim = GetSim())
	{
		Sim->OnStepped.RemoveDynamic(this, &AIHStreetDressing::HandleStepped);
	}
	Super::EndPlay(Reason);
}

void AIHStreetDressing::HandleStepped()
{
	const double Now = FPlatformTime::Seconds();
	const double Since = Now - LastRefreshSeconds;
	if (LastRefreshSeconds >= 0.0 && Since < MinRefreshSeconds)
	{
		// Throttled: make sure the last step of a burst still lands.
		if (!GetWorldTimerManager().IsTimerActive(RefreshTimer))
		{
			GetWorldTimerManager().SetTimer(RefreshTimer, this, &AIHStreetDressing::RefreshFromTimer, float(MinRefreshSeconds - Since), false);
		}
		return;
	}
	Refresh();
}

void AIHStreetDressing::RefreshFromTimer()
{
	Refresh();
}

void AIHStreetDressing::Refresh()
{
	if (!Data) return;
	LastRefreshSeconds = FPlatformTime::Seconds();

	// Sim state: town upkeep 0..1 and every lot's building wear 0..100 (by address). Without a sim, the preview state.
	float Upkeep = Data->previewUpkeep;
	std::vector<float> LotWear(Data->lots.size(), -1.f);
	if (const UIHSimSubsystem* Sim = GetSim())
	{
		const TArray<FIHBuildingView> Buildings = Sim->GetBuildings();
		// No buildings = no run yet, or the time-skip worker owns the sim: keep what stands
		// (the preview state only for the very first build).
		if (Buildings.Num() == 0 && BuiltUpkeep >= 0.f)
		{
			// Until a run exists, look again every few seconds (no step event fires before it).
			if (!bHaveSimState && !GetWorldTimerManager().IsTimerActive(RefreshTimer))
			{
				GetWorldTimerManager().SetTimer(RefreshTimer, this, &AIHStreetDressing::RefreshFromTimer, 2.f, false);
			}
			return;
		}
		if (Buildings.Num() > 0)
		{
			const bool bFirstSimState = !bHaveSimState;
			bHaveSimState = true;
			if (bFirstSimState) BuiltUpkeep = -1.f;   // rewrite wear from the preview state
			Upkeep = Sim->GetTownUpkeep();
			TMap<FString, float> ByAddress;
			for (const FIHBuildingView& B : Buildings)
			{
				ByAddress.Add(B.Name, FMath::Clamp(100.f - B.Condition, 0.f, 100.f));
			}
			for (size_t i = 0; i < Data->lots.size(); ++i)
			{
				if (const float* W = ByAddress.Find(FString(UTF8_TO_TCHAR(Data->lots[i].c_str())))) LotWear[i] = *W;
			}
		}
	}

	const std::vector<std::vector<uint32_t>> Pick = ihw::select(*Data, Upkeep, LotWear, LayerMask);
	const bool bWearMoved = BuiltUpkeep < 0.f || FMath::Abs(Upkeep - BuiltUpkeep) >= WearRefreshStep;
	int32 Rebuilt = 0;
	VisibleCount = 0;
	for (int32 i = 0; i < Components.Num(); ++i)
	{
		if (!Components[i]) continue;
		TArray<uint32> Now;
		Now.Reserve(int32(Pick[size_t(i)].size()));
		for (uint32_t P : Pick[size_t(i)]) Now.Add(P);
		VisibleCount += Now.Num();
		if (!bWearMoved && Now == Shown[i]) continue;
		RebuildMesh(i, Now, Upkeep);
		Shown[i] = MoveTemp(Now);
		++Rebuilt;
	}
	if (bWearMoved) BuiltUpkeep = Upkeep;
	if (!bHaveSimState && !GetWorldTimerManager().IsTimerActive(RefreshTimer))
	{
		// Built at the preview state: look for a run every few seconds (no step event fires before one).
		GetWorldTimerManager().SetTimer(RefreshTimer, this, &AIHStreetDressing::RefreshFromTimer, 2.f, false);
	}
	if (Rebuilt > 0)
	{
		UE_LOG(LogItsHistory, Display, TEXT("IH_DRESSING upkeep %.2f: %d props shown, %d meshes rebuilt"), Upkeep, VisibleCount, Rebuilt);
	}
}

void AIHStreetDressing::RebuildMesh(int32 MeshIndex, const TArray<uint32>& Placements, float Upkeep)
{
	UHierarchicalInstancedStaticMeshComponent* C = Components[MeshIndex];
	C->ClearInstances();
	if (Placements.Num() == 0) return;
	TArray<FTransform> Transforms;
	Transforms.Reserve(Placements.Num());
	for (uint32 P : Placements)
	{
		const ihw::Placement& Pl = Data->placements[P];
		Transforms.Add(FTransform(FRotator(Pl.rotation[0], Pl.rotation[1], Pl.rotation[2]),
			FVector(Pl.location[0], Pl.location[1], Pl.location[2]),
			FVector(Pl.scale[0], Pl.scale[1], Pl.scale[2])));
	}
	C->AddInstances(Transforms, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ false);
	for (int32 k = 0; k < Placements.Num(); ++k)
	{
		const ihw::Placement& Pl = Data->placements[Placements[k]];
		C->SetCustomDataValue(k, 0, ihw::instanceWear(*Data, Pl, Upkeep), false);
		C->SetCustomDataValue(k, 1, Pl.tint, false);
		C->SetCustomDataValue(k, 2, Pl.failsBelow, false);
	}
	C->MarkRenderStateDirty();
}
