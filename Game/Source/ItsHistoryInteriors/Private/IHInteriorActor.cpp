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
#include "ItsHistoryInteriors/Workplaces.h"
THIRD_PARTY_INCLUDES_END

#include <algorithm>

namespace
{
	// Per-instance custom data slots (documented in IHInteriorActor.h).
	constexpr int32 kDataDust = 0;
	constexpr int32 kDataEcho = 1;
	constexpr int32 kDataSheet = 2;
	constexpr int32 kDataFloats = 3;

	FString ToF(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
	std::string ToStd(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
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
	LampOnWorkFloor.Reset();
	RecordSpots.Reset();
	FloorZs.Reset();
	CeilingHeights.Reset();
	Windows.Reset();
	StoryTags.Reset();
	Params.Reset();
	Placements = 0;
	Taken = 0;
	FallbackCubes = 0;
	bWorkplace = false;
	bVacant = false;
	bHasHours = false;
	bInHours = true;
}

void AIHInteriorActor::ApplyDress(int32 InBuildingId, const FString& InRecipe, const ihi::Result& Result, const ihi::Data& Data,
	uint64 Hash, UIHInteriorsSubsystem& Meshes, const FIHInteriorLampSettings& Lamps, const ihi::RecipeRow* Row)
{
	ClearDress();
	BuildingId = InBuildingId;
	Recipe = InRecipe;
	Stage = ToF(Result.stage);
	Look = ToF(Result.look);
	Taken = Result.taken;
	for (const std::string& T : Result.tags) StoryTags.Add(ToF(T));
	const std::string RecipeId = ToStd(InRecipe);
	bWorkplace = Row && ihi::isWorkplaceKind(Row->kind);
	bVacant = std::find(Result.tags.begin(), Result.tags.end(), std::string("vacant")) != Result.tags.end();
	bHasHours = Row && Row->hasHours;
	OpensHour = bHasHours ? float(Row->opens) : 0.f;
	ClosesHour = bHasHours ? float(Row->closes) : 0.f;

	// This recipe's floors (storeys.csv): every floor up to the highest one it has rooms on.
	int32 TopFloor = 0;
	for (const ihi::Room& R : Data.rooms)
	{
		if (R.house == RecipeId) TopFloor = FMath::Max(TopFloor, R.floor);
	}
	for (int32 F = 0; F <= TopFloor; ++F)
	{
		FloorZs.Add(float(Data.floorZ(RecipeId, F)));
		CeilingHeights.Add(float(Data.ceilingHeight(RecipeId, F)));
	}
	for (const ihi::Window& W : Data.windows)
	{
		if (W.house != RecipeId) continue;
		FIHInteriorWindow V;
		V.Id = FName(ToF(W.id));
		V.Room = FName(ToF(W.room));
		V.Floor = W.floor;
		V.Sill = float(W.sill);
		V.Width = float(W.width);
		V.Height = float(W.height);
		V.Azimuth = float(W.azimuth);
		V.Size = float(W.size);
		V.Curtain = W.curtain == "-" ? FName() : FName(ToF(W.curtain));
		V.LocalPosition = FVector(W.x, W.y, Data.floorZ(RecipeId, W.floor) + W.sill + W.height * 0.5);
		Windows.Add(V);
	}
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
		Light->SetVisibility(false); // UpdateLampVisibility below
		Light->RegisterComponent();
		AddInstanceComponent(Light);
		LampLights.Add(Light);
		LampOnWorkFloor.Add(bHasHours && ihi::workFloor(*Row, P.floor));
	}
	bLampsOn = Lamps.bOn;
	UpdateLampVisibility();

	InteriorHash = int64(Hash);
	OnDressed();
}

void AIHInteriorActor::SetLampsOn(bool bOn)
{
	bLampsOn = bOn;
	UpdateLampVisibility();
}

void AIHInteriorActor::SetClockHour(float Hour)
{
	ihi::RecipeRow Hours;
	Hours.hasHours = bHasHours;
	Hours.opens = OpensHour;
	Hours.closes = ClosesHour;
	const bool bNow = ihi::openAt(Hours, double(Hour));
	if (bNow == bInHours) return;
	bInHours = bNow;
	UpdateLampVisibility();
}

void AIHInteriorActor::UpdateLampVisibility()
{
	for (int32 I = 0; I < LampLights.Num(); ++I)
	{
		const bool bWorkFloor = LampOnWorkFloor.IsValidIndex(I) && LampOnWorkFloor[I];
		if (LampLights[I]) LampLights[I]->SetVisibility(bLampsOn && (!bWorkFloor || bInHours));
	}
}

float AIHInteriorActor::GetFloorZ(int32 Floor) const
{
	return FloorZs.IsValidIndex(Floor) ? FloorZs[Floor] : 0.f;
}

float AIHInteriorActor::GetCeilingHeight(int32 Floor) const
{
	return CeilingHeights.IsValidIndex(Floor) ? CeilingHeights[Floor] : 0.f;
}

TArray<FIHInteriorWindow> AIHInteriorActor::GetWindows() const
{
	TArray<FIHInteriorWindow> Out;
	const FTransform& Xf = GetActorTransform();
	for (const FIHInteriorWindow& Local : Windows)
	{
		FIHInteriorWindow V = Local;
		V.WorldLocation = Xf.TransformPosition(Local.LocalPosition);
		// Azimuth is clockwise from +Y toward +X: the facing is (sin, cos) in the actor's XY.
		const double Rad = FMath::DegreesToRadians(double(Local.Azimuth));
		const FVector LocalFacing(FMath::Sin(Rad), FMath::Cos(Rad), 0.0);
		V.WorldFacing = Xf.TransformVectorNoScale(LocalFacing).GetSafeNormal();
		double WorldDeg = FMath::RadiansToDegrees(FMath::Atan2(V.WorldFacing.X, V.WorldFacing.Y));
		if (WorldDeg < 0.0) WorldDeg += 360.0;
		V.WorldAzimuth = float(WorldDeg);
		Out.Add(V);
	}
	return Out;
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
