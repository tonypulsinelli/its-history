#include "IHInteriorActor.h"

#include "IHInteriorsLog.h"
#include "IHInteriorsSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"

THIRD_PARTY_INCLUDES_START
#include "ItsHistoryInteriors/Interiors.h"
#include "ItsHistoryInteriors/Runtime.h"
THIRD_PARTY_INCLUDES_END

namespace
{
	// Per-instance custom data slots (documented in IHInteriorActor.h).
	constexpr int32 kDataDust = 0;
	constexpr int32 kDataEcho = 1;
	constexpr int32 kDataSheet = 2;
	constexpr int32 kDataFloats = 3;

	FString ToF(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
}

AIHInteriorActor::AIHInteriorActor()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;
}

UInstancedStaticMeshComponent* AIHInteriorActor::GroupFor(FName Key, UStaticMesh* Mesh)
{
	if (TObjectPtr<UInstancedStaticMeshComponent>* Found = Groups.Find(Key))
	{
		return *Found;
	}
	UInstancedStaticMeshComponent* Group = NewObject<UInstancedStaticMeshComponent>(this, MakeUniqueObjectName(this, UInstancedStaticMeshComponent::StaticClass(), Key));
	Group->SetMobility(EComponentMobility::Movable);
	Group->SetupAttachment(Root);
	Group->SetStaticMesh(Mesh);
	Group->SetNumCustomDataFloats(kDataFloats);
	// Set dressing, not obstacles: the player walks the house through its kit walls and floors.
	Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Group->SetCanEverAffectNavigation(false);
	Group->RegisterComponent();
	AddInstanceComponent(Group);
	Groups.Add(Key, Group);
	return Group;
}

void AIHInteriorActor::ClearDress()
{
	for (auto& It : Groups)
	{
		if (It.Value)
		{
			RemoveInstanceComponent(It.Value);
			It.Value->DestroyComponent();
		}
	}
	Groups.Reset();
	for (UPointLightComponent* Light : LampLights)
	{
		if (Light)
		{
			RemoveInstanceComponent(Light);
			Light->DestroyComponent();
		}
	}
	LampLights.Reset();
	RecordSpots.Reset();
	StoryTags.Reset();
	Params.Reset();
	Placements = 0;
	Taken = 0;
	FallbackCubes = 0;
}

void AIHInteriorActor::ApplyDress(int32 InBuildingId, const FString& InRecipe, const ihi::Result& Result, const ihi::Data& Data,
	uint64 Hash, UIHInteriorsSubsystem& Meshes, const FIHInteriorLampSettings& Lamps)
{
	ClearDress();
	BuildingId = InBuildingId;
	Recipe = InRecipe;
	Stage = ToF(Result.stage);
	Look = ToF(Result.look);
	Taken = Result.taken;
	for (const std::string& T : Result.tags) StoryTags.Add(ToF(T));
	for (const ihi::ParamValue& P : Result.params)
	{
		FIHInteriorParam V;
		V.Name = FName(ToF(P.name));
		V.Value = float(P.value);
		Params.Add(V);
	}

	UStaticMesh* Cube = Meshes.GetCubeMesh();
	for (const ihi::Placement& P : Result.placements)
	{
		const ihi::Prop* Prop = Data.prop(P.prop);
		if (!Prop)
		{
			UE_LOG(LogItsHistoryInteriors, Warning, TEXT("Building %d: placement of unknown prop '%s' skipped."), BuildingId, *ToF(P.prop));
			continue;
		}
		const FVector Base(P.x, P.y, P.z);
		if (P.kind == ihi::Kind::Record && P.record >= 0)
		{
			FRecordSpot Spot;
			Spot.View.RecordId = int32(P.record);
			Spot.View.bHidden = P.hidden;
			Spot.View.bEcho = P.echo;
			Spot.View.Prop = FName(ToF(P.prop));
			Spot.View.Room = FName(ToF(P.room));
			Spot.View.Floor = P.floor;
			Spot.Local = Base;
			RecordSpots.Add(Spot);
		}
		if (P.hidden) continue; // tucked away: listed, not drawn

		const FName PropId(ToF(P.prop));
		UStaticMesh* Mesh = Meshes.FindPropMesh(PropId);
		const bool bCube = Mesh == nullptr;
		if (bCube)
		{
			if (!Cube) continue;
			Mesh = Cube;
			++FallbackCubes;
		}
		const ihi::MeshPose Pose = ihi::meshPose(P, *Prop, bCube);
		const FRotator Facing(0.0, P.yaw, 0.0);
		const FVector Location = Base + Facing.RotateVector(FVector(Pose.forward, 0.0, 0.0)) + FVector(0.0, 0.0, Pose.up);
		const FTransform Xf(FRotator(Pose.pitch, P.yaw, 0.0), Location, FVector(Pose.sx, Pose.sy, Pose.sz));

		UInstancedStaticMeshComponent* Group = GroupFor(bCube ? FName(TEXT("Cube")) : PropId, Mesh);
		const int32 Index = Group->AddInstance(Xf, /*bWorldSpace*/ false);
		Group->SetCustomDataValue(Index, kDataDust, float(P.dust), false);
		Group->SetCustomDataValue(Index, kDataEcho, P.echo ? 1.f : 0.f, false);
		Group->SetCustomDataValue(Index, kDataSheet, P.covered ? 1.f : 0.f, false);
		++Placements;
	}

	for (auto& It : Groups)
	{
		UInstancedStaticMeshComponent* Group = It.Value;
		for (const FIHInteriorParam& V : Params) Group->SetScalarParameterValueOnMaterials(V.Name, V.Value);
		Group->MarkRenderStateDirty();
	}

	// Working lamps: the blockout script's stable pick (ihi::lampOn), in placement order, capped.
	for (size_t I : ihi::litLamps(Result, Lamps.MaxLamps))
	{
		const ihi::Placement& P = Result.placements[I];
		const ihi::Prop* Prop = Data.prop(P.prop);
		const double H = Prop ? Prop->h : 0.0;
		UPointLightComponent* Light = NewObject<UPointLightComponent>(this, MakeUniqueObjectName(this, UPointLightComponent::StaticClass(), TEXT("Lamp")));
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetupAttachment(Root);
		Light->SetRelativeLocation(FVector(P.x, P.y, ihi::lampLightZ(P, H)));
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(P.group == "ceiling_light" ? Lamps.CeilingCandela : Lamps.LampCandela);
		Light->SetAttenuationRadius(Lamps.Radius);
		Light->SetLightColor(Lamps.Color);
		Light->SetCastShadows(Lamps.bCastShadows);
		Light->SetVisibility(Lamps.bOn);
		Light->RegisterComponent();
		AddInstanceComponent(Light);
		LampLights.Add(Light);
	}
	bLampsOn = Lamps.bOn;

	InteriorHash = int64(Hash);
	OnDressed();
}

void AIHInteriorActor::SetLampsOn(bool bOn)
{
	bLampsOn = bOn;
	for (UPointLightComponent* Light : LampLights)
	{
		if (Light) Light->SetVisibility(bOn);
	}
}

TArray<FIHInteriorRecord> AIHInteriorActor::GetRecords() const
{
	TArray<FIHInteriorRecord> Out;
	const FTransform& Xf = GetActorTransform();
	for (const FRecordSpot& Spot : RecordSpots)
	{
		FIHInteriorRecord V = Spot.View;
		V.WorldLocation = Xf.TransformPosition(Spot.Local);
		Out.Add(V);
	}
	return Out;
}

float AIHInteriorActor::GetParam(FName Name, float Default) const
{
	for (const FIHInteriorParam& V : Params)
	{
		if (V.Name == Name) return V.Value;
	}
	return Default;
}
