#include "IHNightLightsSubsystem.h"

#include "IHLightingAtmosphere.h"
#include "ItsHistorySim.h"
#include "IHBuildingActor.h"
#include "IHSimSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"

#if IHL_NPC_HOUSE_STATES
#include "IHNpcLife.h"
#endif

UIHNightLightsSubsystem* UIHNightLightsSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UIHNightLightsSubsystem>() : nullptr;
}

void UIHNightLightsSubsystem::SetHouseLitByInteriors(int32 HouseId, bool bByInteriors)
{
	if (bByInteriors)
	{
		ByInteriors.Add(HouseId);
		// Hand the house over dark: drop our porch and forget our window state.
		for (auto It = Porches.CreateIterator(); It; ++It)
		{
			if (It.Key() && It.Key()->GetSimId() == HouseId && It.Value()) It.Value()->SetVisibility(false);
		}
		for (auto It = Cache.CreateIterator(); It; ++It)
		{
			if (It.Key().IsValid() && It.Key()->GetSimId() == HouseId) It.RemoveCurrent();
		}
	}
	else
	{
		ByInteriors.Remove(HouseId);
	}
}

TStatId UIHNightLightsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UIHNightLightsSubsystem, STATGROUP_Tickables);
}

void UIHNightLightsSubsystem::Tick(float DeltaTime)
{
	Timer += DeltaTime;
	if (Timer < RefreshSeconds) return;
	Timer = 0.f;
	Refresh();
}

void UIHNightLightsSubsystem::Refresh()
{
	UWorld* World = GetWorld();
	const AIHLightingAtmosphere* Sky = AIHLightingAtmosphere::Get(this);
	if (!World || !Sky) return;

	// Who's home: NPC life's plan when available (sorted by HouseId), else residents and the clock.
	TMap<int32, TPair<bool, bool>> States;
	bool bHaveNpc = false;
#if IHL_NPC_HOUSE_STATES
	if (UGameInstance* GI = World->GetGameInstance())
	{
		if (UIHNpcLife* Npc = GI->GetSubsystem<UIHNpcLife>())
		{
			TArray<FIHNpcHouseState> List;
			Npc->GetHouseStates(List);
			bHaveNpc = List.Num() > 0;
			for (const FIHNpcHouseState& S : List) States.Add(S.HouseId, TPair<bool, bool>(S.bOccupied, S.bAsleep));
		}
	}
#endif
	const float Hour = Sky->GetHour();
	const bool bNightHours = Hour >= 23.5f || Hour < 6.f;
	const UIHSimSubsystem* Sim = UIHSimSubsystem::Get(this);
	const bool bPlayerLiving = Sim && Sim->GetPhase() == EIHPhase::Living;

	for (TActorIterator<AIHBuildingActor> It(World); It; ++It)
	{
		AIHBuildingActor* B = *It;
		if (!B || B->Kind != EIHBuildingKind::House) continue;
		const FIHBuildingView& View = B->GetView();
		if (ByInteriors.Contains(View.Id)) continue;
		bool bOccupied = false, bAsleep = false;
		if (bHaveNpc)
		{
			if (const TPair<bool, bool>* S = States.Find(View.Id))
			{
				bOccupied = S->Key;
				bAsleep = S->Value;
			}
		}
		else
		{
			bOccupied = View.Residents > 0;
			bAsleep = bOccupied && bNightHours;
		}
		// NPC life leaves the player out: their own home is lived in (asleep follows the household, or the clock).
		if (View.bPlayerHome && bPlayerLiving && !bOccupied)
		{
			bOccupied = true;
			bAsleep = bNightHours;
		}
		LightHouse(B, bOccupied, bAsleep);
	}

	// Forget houses the director destroyed (time skip, rebuilt lots).
	for (auto It = Cache.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid()) It.RemoveCurrent();
	}
	for (auto It = Porches.CreateIterator(); It; ++It)
	{
		if (!IsValid(It.Key())) It.RemoveCurrent();
	}
}

void UIHNightLightsSubsystem::LightHouse(AIHBuildingActor* B, bool bOccupied, bool bAsleep)
{
	const AIHLightingAtmosphere* Sky = AIHLightingAtmosphere::Get(this);
	const FIHBuildingView& View = B->GetView();
	// The front faces local -Y (IHBuildingActor.h); azimuth is clockwise from +Y (north) toward +X.
	const FVector Front = B->GetActorTransform().TransformVectorNoScale(FVector(0.f, -1.f, 0.f));
	float Azimuth = FMath::RadiansToDegrees(FMath::Atan2(Front.X, Front.Y));
	if (Azimuth < 0.f) Azimuth += 360.f;
	const float Upkeep = FMath::Clamp(View.Condition / 100.f, 0.f, 1.f);
	const FIHHouseWindows W = Sky->EvaluateHouseWindows(View.Id, bOccupied, bAsleep, Azimuth, Upkeep);

	// Window glass: World's custom data on every "Window" instance, index counted across components.
	TInlineComponentArray<UInstancedStaticMeshComponent*> Comps(B);
	TArray<TPair<UInstancedStaticMeshComponent*, int32>> Windows;
	for (UInstancedStaticMeshComponent* C : Comps)
	{
		const UStaticMesh* Mesh = C ? C->GetStaticMesh() : nullptr;
		if (!Mesh || !Mesh->GetName().Contains(TEXT("Window"))) continue;
		for (int32 i = 0; i < C->GetInstanceCount(); ++i) Windows.Emplace(C, i);
	}
	TArray<float> Glow;
	Glow.SetNum(Windows.Num());
	uint32 Key = HashCombine(GetTypeHash(Windows.Num()), GetTypeHash(W.Color.ToFColor(true)));
	for (int32 k = 0; k < Windows.Num(); ++k)
	{
		Glow[k] = Sky->IsHouseWindowLit(W, View.Id, k) ? W.Emissive * WindowGlowScale : 0.f;
		Key = HashCombine(Key, GetTypeHash(FMath::RoundToInt(Glow[k] * 1000.f)));
	}
	FHouseCache& C = Cache.FindOrAdd(B);
	if (C.WindowKey != Key || C.Windows != Windows.Num())
	{
		C.WindowKey = Key;
		C.Windows = Windows.Num();
		for (int32 k = 0; k < Windows.Num(); ++k)
		{
			UInstancedStaticMeshComponent* Ism = Windows[k].Key;
			const int32 Index = Windows[k].Value;
			if (Ism->NumCustomDataFloats < 8) Ism->SetNumCustomDataFloats(8);
			const float Data[5] = { 1.f, Glow[k], W.Color.R, W.Color.G, W.Color.B };
			for (int32 d = 0; d < 5; ++d) Ism->SetCustomDataValue(Index, 3 + d, Data[d], /*bMarkRenderStateDirty=*/d == 4);
		}
	}

	// Porch light by the front door (the door is centred on the -Y wall).
	TObjectPtr<UPointLightComponent>* Found = Porches.Find(B);
	UPointLightComponent* Porch = Found ? Found->Get() : nullptr;
	if (!Porch && W.Porch <= 0.f) return;
	if (!Porch)
	{
		Porch = NewObject<UPointLightComponent>(B, TEXT("IH_LGT_Porch"));
		Porch->SetupAttachment(B->GetRootComponent());
		const FVector2D Size = B->GetFootprint();
		Porch->SetRelativeLocation(FVector(0.f, -Size.Y * 0.5f - 30.f, 250.f));
		Porch->SetIntensityUnits(ELightUnits::Candelas);
		Porch->SetAttenuationRadius(PorchRadiusCm);
		Porch->SetCastShadows(false);
		Porch->RegisterComponent();
		Porches.Add(B, Porch);
	}
	Porch->SetVisibility(W.Porch > 0.f);
	Porch->SetIntensity(W.PorchCandela);
	Porch->SetLightColor(W.PorchColor);
}
