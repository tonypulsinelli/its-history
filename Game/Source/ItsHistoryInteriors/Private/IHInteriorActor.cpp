#include "IHInteriorActor.h"

#include "IHInteriorsLog.h"
#include "IHInteriorsSubsystem.h"

#include "IHBuildingActor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "TimerManager.h"

#ifndef IHI_LIGHTING
#define IHI_LIGHTING 0
#endif
#if IHI_LIGHTING
#include "IHLightingAtmosphere.h"
#endif
// INT-08 (ItsHistoryInteriors.Build.cs detects each by header text): AIHBuildingActor::SetWindowGlow,
// AIHLightingAtmosphere::EvaluateHouseWindows (porch), UIHNightLightsSubsystem::SetHouseLitByInteriors.
#ifndef IHI_WINDOW_GLOW
#define IHI_WINDOW_GLOW 0
#endif
#ifndef IHI_HOUSE_WINDOWS
#define IHI_HOUSE_WINDOWS 0
#endif
#ifndef IHI_NIGHT_LIGHTS
#define IHI_NIGHT_LIGHTS 0
#endif
#if IHI_NIGHT_LIGHTS
#include "IHNightLightsSubsystem.h"
#endif

THIRD_PARTY_INCLUDES_START
#include "ItsHistoryInteriors/Exterior.h"
#include "ItsHistoryInteriors/Interiors.h"
#include "ItsHistoryInteriors/RoomLight.h"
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

	// Glass and lights under this are treated as dark (no flicker timer, light hidden).
	constexpr float kLit = 1e-3f;

#if IHI_LIGHTING
	uint32 MixKey(uint32 H, uint32 V) { return (H ^ V) * 16777619u + 0x9E3779B9u; }
	uint32 FloatBits(float F) { uint32 U; FMemory::Memcpy(&U, &F, sizeof(U)); return U; }
#endif

	// Unit vector out through the glass in the actor's frame: azimuth is clockwise from +Y toward +X.
	FVector LocalFacingOf(const FIHInteriorWindow& W)
	{
		const double Rad = FMath::DegreesToRadians(double(W.Azimuth));
		return FVector(FMath::Sin(Rad), FMath::Cos(Rad), 0.0);
	}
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
	LampRoom.Reset();
	LampCeiling.Reset();
	for (URectLightComponent* Light : WindowLights)
	{
		if (Light)
		{
			RemoveInstanceComponent(Light);
			Light->DestroyComponent();
		}
	}
	WindowLights.Reset();
	for (UPointLightComponent* Light : TvLights)
	{
		if (Light)
		{
			RemoveInstanceComponent(Light);
			Light->DestroyComponent();
		}
	}
	TvLights.Reset();
	TvRoom.Reset();
	for (UPointLightComponent* Light : PorchLights)
	{
		if (Light)
		{
			RemoveInstanceComponent(Light);
			Light->DestroyComponent();
		}
	}
	PorchLights.Reset();
	PorchDoor.Reset();
	Doors.Reset();
	DoorOnWorkFloor.Reset();
	FrontAzimuth = 180.f;
	// GlassWrites stay: the same windows of the same building, so a re-dress doesn't rewrite them
	// (ApplyDress releases them first when the recipe changes; EndPlay hands the house back).
	RoomLights.Reset();
	RoomSetups.Reset();
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(FlickerTimer);
	bRoomLightLive = false;
	LastLightHour = -100.f;
	LastLightKey = 0;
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
	if (InRecipe != Recipe) ReleaseGlass(); // other windows now: the old ones go dark first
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
	LampSettings = Lamps;
	FlickerState = uint32(InBuildingId) * 2654435761u + 1u;
	if (FlickerState == 0) FlickerState = 1;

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
	// INT-08: this recipe's outside doors (doors.csv, file order) and the way its front faces.
	for (const ihi::Door* D : ihi::recipeDoors(Data, RecipeId))
	{
		FIHInteriorDoor V;
		V.Id = FName(ToF(D->id));
		V.Kind = FName(ToF(D->kind));
		V.Floor = D->floor;
		V.LocalPosition = FVector(D->x, D->y, D->z);
		V.Width = float(D->width);
		V.Height = float(D->height);
		V.Azimuth = float(D->facing);
		Doors.Add(V);
		DoorOnWorkFloor.Add(bHasHours && ihi::workFloor(*Row, D->floor));
	}
	FrontAzimuth = float(ihi::frontAzimuth(Data, RecipeId));

	// INT-07: every room of the recipe and its windows (indices into Windows, which holds this
	// recipe's windows.csv rows in file order: ihi::roomWindows' indices).
	TMap<FName, int32> RoomIndex;
	for (const ihi::RoomWindows& RW : ihi::roomWindows(Data, RecipeId))
	{
		FIHInteriorRoomLight V;
		V.Room = FName(ToF(RW.room));
		V.Kind = FName(ToF(RW.kind));
		V.LightingKind = FName(UTF8_TO_TCHAR(ihi::lightingRoomKind(RW.kind)));
		V.Floor = RW.floor;
		FRoomSetup Setup;
		for (size_t W : RW.windows)
		{
			if (Windows.IsValidIndex(int32(W))) Setup.Windows.Add(int32(W));
		}
		Setup.bWorkRoom = bHasHours && ihi::workFloor(*Row, RW.floor);
		RoomIndex.Add(V.Room, RoomLights.Num());
		RoomLights.Add(V);
		RoomSetups.Add(Setup);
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
		const int32* Room = RoomIndex.Find(FName(ToF(P.room)));
		LampRoom.Add(Room ? *Room : -1);
		LampCeiling.Add(P.group == "ceiling_light");
		if (Room) ++RoomLights[*Room].LampLights;
	}

#if IHI_LIGHTING
	if (Lamps.bRoomLight)
	{
		// INT-07: a rect light per window, just inside the glass, facing into the room (a rect
		// light shines along its +X), the size of the glass. Lit by UpdateRoomLight.
		if (Lamps.bWindowLights)
		{
			for (const FIHInteriorWindow& W : Windows)
			{
				const FVector Out = LocalFacingOf(W);
				URectLightComponent* Light = NewObject<URectLightComponent>(this, MakeUniqueObjectName(this, URectLightComponent::StaticClass(), TEXT("Window")));
				Light->SetMobility(EComponentMobility::Movable);
				Light->SetupAttachment(Root);
				Light->SetRelativeLocation(W.LocalPosition - Out * 5.0);
				Light->SetRelativeRotation((-Out).Rotation());
				Light->SetSourceWidth(W.Width);
				Light->SetSourceHeight(W.Height);
				Light->SetIntensityUnits(ELightUnits::Candelas);
				Light->SetIntensity(0.f);
				Light->SetAttenuationRadius(Lamps.WindowRadius);
				Light->SetCastShadows(Lamps.bWindowShadows);
				Light->MaxDrawDistance = FMath::Max(0.f, Lamps.WindowDrawDistance);
				Light->SetVisibility(false);
				Light->RegisterComponent();
				AddInstanceComponent(Light);
				WindowLights.Add(Light);
			}
		}
		// A glow in front of each room's first upright TV (props.csv group tv).
		if (Lamps.bTvLights)
		{
			TSet<int32> RoomsWithTv;
			for (const ihi::Placement& P : Result.placements)
			{
				if (P.group != "tv" || P.hidden || P.tilt != 0) continue;
				const int32* Room = RoomIndex.Find(FName(ToF(P.room)));
				const ihi::Prop* Prop = Data.prop(P.prop);
				if (!Room || !Prop || RoomsWithTv.Contains(*Room)) continue;
				RoomsWithTv.Add(*Room);
				const FVector Front = FRotator(0.0, P.yaw, 0.0).RotateVector(FVector(Prop->d * 0.5 + 25.0, 0.0, 0.0));
				UPointLightComponent* Light = NewObject<UPointLightComponent>(this, MakeUniqueObjectName(this, UPointLightComponent::StaticClass(), TEXT("Tv")));
				Light->SetMobility(EComponentMobility::Movable);
				Light->SetupAttachment(Root);
				Light->SetRelativeLocation(FVector(P.x, P.y, P.z + Prop->h * 0.6) + Front);
				Light->SetIntensityUnits(ELightUnits::Candelas);
				Light->SetIntensity(0.f);
				Light->SetAttenuationRadius(Lamps.TvRadius);
				Light->SetCastShadows(false);
				Light->SetVisibility(false);
				Light->RegisterComponent();
				AddInstanceComponent(Light);
				TvLights.Add(Light);
				TvRoom.Add(*Room);
				RoomLights[*Room].bHasTv = true;
			}
		}
	}
#endif

#if IHI_LIGHTING && IHI_HOUSE_WINDOWS
	// INT-08: a porch light outside each front door, lit by Lighting's EvaluateHouseWindows (UpdateRoomLight).
	if (Lamps.bRoomLight && Lamps.bPorchLights)
	{
		const std::vector<const ihi::Door*> RecipeDoors = ihi::recipeDoors(Data, RecipeId);
		for (int32 D = 0; D < Doors.Num() && D < int32(RecipeDoors.size()); ++D)
		{
			if (RecipeDoors[size_t(D)]->kind != "front") continue;
			const ihi::PorchSpot Spot = ihi::porchLightSpot(*RecipeDoors[size_t(D)], Lamps.PorchOutCm, Lamps.PorchUpCm);
			UPointLightComponent* Light = NewObject<UPointLightComponent>(this, MakeUniqueObjectName(this, UPointLightComponent::StaticClass(), TEXT("Porch")));
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetupAttachment(Root);
			Light->SetRelativeLocation(FVector(Spot.x, Spot.y, Spot.z));
			Light->SetIntensityUnits(ELightUnits::Candelas);
			Light->SetIntensity(0.f);
			Light->SetAttenuationRadius(Lamps.PorchRadius);
			Light->SetCastShadows(Lamps.bPorchShadows);
			Light->SetVisibility(false);
			Light->RegisterComponent();
			AddInstanceComponent(Light);
			PorchLights.Add(Light);
			PorchDoor.Add(D);
			Doors[D].bPorchLight = true;
		}
	}
#endif

	bLampsOn = Lamps.bOn;
	UpdateLampVisibility();
	// INT-08: we light this house's windows (and porch) now; Lighting's night lights leave it alone.
#if IHI_WINDOW_GLOW
	if (Lamps.bRoomLight && Lamps.bWindowGlow) SetLitByInteriors(true);
#endif

	InteriorHash = int64(Hash);
	OnDressed();
}

void AIHInteriorActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UWorld* World = GetWorld();
	if (World) World->GetTimerManager().ClearTimer(FlickerTimer);
	// We stop dressing this house (the subsystem destroys us: a new run, the building lost its
	// recipe or its actor). Not while the world itself goes away: the buildings go with it.
	if (EndPlayReason == EEndPlayReason::Destroyed && World && !World->bIsTearingDown) HandBackHouse();
	Super::EndPlay(EndPlayReason);
}

void AIHInteriorActor::SetLitByInteriors(bool bOn)
{
	if (bOn == bLitByInteriors || BuildingId < 0) return;
#if IHI_NIGHT_LIGHTS
	UIHNightLightsSubsystem* Night = UIHNightLightsSubsystem::Get(this);
	if (!Night) return; // no night lights in this world: try again at the next dress
	Night->SetHouseLitByInteriors(BuildingId, bOn);
#endif
	bLitByInteriors = bOn;
}

void AIHInteriorActor::ReleaseGlass()
{
#if IHI_WINDOW_GLOW
	// Glow 0 with data 3 (driven) still 1: dark. SetWindowGlow can't clear "driven", and the
	// material's undriven look lights every window at night, so dark is the honest hand-back until
	// Lighting's night lights write the house again (ihi::handBackGlow, Interiors.md INT-08).
	AIHBuildingActor* Building = Cast<AIHBuildingActor>(GlassBuilding.Get());
	if (IsValid(Building))
	{
		const ihi::GlassGlow Off = ihi::handBackGlow();
		const FTransform ToBuilding = GetActorTransform().GetRelativeTransform(Building->GetActorTransform());
		for (int32 I = 0; I < GlassWrites.Num() && I < Windows.Num(); ++I)
		{
			if (!GlassWrites[I].bWritten || !GlassWrites[I].bMatched) continue;
			Building->SetWindowGlow(ToBuilding.TransformPosition(Windows[I].LocalPosition), float(Off.glow),
				FLinearColor(float(Off.r), float(Off.g), float(Off.b)), LampSettings.GlassMatchDistCm);
		}
	}
#endif
	GlassWrites.Reset();
	GlassBuilding.Reset();
	bGlassLogged = false;
}

void AIHInteriorActor::HandBackHouse()
{
	ReleaseGlass();
	for (UPointLightComponent* Light : PorchLights)
	{
		if (Light) Light->SetVisibility(false);
	}
	SetLitByInteriors(false);
}

void AIHInteriorActor::PushWindowGlow()
{
#if IHI_WINDOW_GLOW
	if (!LampSettings.bWindowGlow || Windows.Num() == 0) return;
	AIHBuildingActor* Building = Cast<AIHBuildingActor>(GetAttachParentActor());
	if (!IsValid(Building)) return;
	if (GlassBuilding.Get() != Building)
	{
		// Another building actor (respawned): nothing of ours is written on it yet.
		GlassWrites.Reset();
		GlassBuilding = Building;
		bGlassLogged = false;
	}
	if (GlassWrites.Num() != Windows.Num())
	{
		GlassWrites.Reset();
		GlassWrites.SetNum(Windows.Num());
	}
	// Until Lighting first answers, leave the glass undriven (World's old look); after that, its
	// answer (StopRoomLight: dark) is written.
	bool bAnyWritten = false;
	for (const FGlassWrite& G : GlassWrites) bAnyWritten = bAnyWritten || G.bWritten;
	if (!bRoomLightLive && !bAnyWritten) return;

	// Window centres in the building's actor space (we are snapped to its pivot; this also holds if not).
	const FTransform ToBuilding = GetActorTransform().GetRelativeTransform(Building->GetActorTransform());
	int32 Wrote = 0;
	for (int32 I = 0; I < Windows.Num(); ++I)
	{
		const FIHInteriorWindow& W = Windows[I];
		FGlassWrite& G = GlassWrites[I];
		ihi::GlassGlow Last;
		Last.glow = G.Glow;
		Last.r = G.Color.R;
		Last.g = G.Color.G;
		Last.b = G.Color.B;
		ihi::GlassGlow Next;
		Next.glow = W.GlassEmissive;
		Next.r = W.GlassColor.R;
		Next.g = W.GlassColor.G;
		Next.b = W.GlassColor.B;
		if (!ihi::glowNeedsWrite(G.bWritten, Last, Next, double(LampSettings.GlassGlowEpsilon))) continue;
		G.bMatched = Building->SetWindowGlow(ToBuilding.TransformPosition(W.LocalPosition), W.GlassEmissive, W.GlassColor, LampSettings.GlassMatchDistCm);
		G.Glow = W.GlassEmissive;
		G.Color = W.GlassColor;
		G.bWritten = true;
		++Wrote;
	}
	if (Wrote > 0 && !bGlassLogged)
	{
		bGlassLogged = true;
		const int32 Matched = GetGlassMatchedCount();
		UE_LOG(LogItsHistoryInteriors, Log, TEXT("Building %d (%s): window glow found World's glass for %d of %d windows (%d missed)."),
			BuildingId, *Recipe, Matched, Windows.Num(), Windows.Num() - Matched);
	}
#endif
}

void AIHInteriorActor::UpdatePorchLights(bool bLive)
{
	for (int32 I = 0; I < PorchLights.Num(); ++I)
	{
		UPointLightComponent* Light = PorchLights[I];
		const int32 D = PorchDoor.IsValidIndex(I) ? PorchDoor[I] : -1;
		if (!Light || !Doors.IsValidIndex(D)) continue;
		FIHInteriorDoor& Door = Doors[D];
		if (!bLive)
		{
			Door.Porch = 0.f;
			Door.PorchCandela = 0.f;
			Door.PorchColor = FLinearColor::Black;
		}
		// SetLampsOn(false) puts the porch out with the lamps.
		const bool bOn = bLive && bLampsOn && Door.PorchCandela > kLit;
		if (bOn)
		{
			Light->SetIntensity(Door.PorchCandela);
			Light->SetLightColor(Door.PorchColor);
		}
		Light->SetVisibility(bOn);
	}
}

void AIHInteriorActor::SetLampsOn(bool bOn)
{
	bLampsOn = bOn;
	UpdateLampVisibility();
	if (bRoomLightLive) UpdateRoomLight(true); // the glass and the flicker timer follow the switch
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
	if (bRoomLightLive) UpdateRoomLight(true); // the work floors open or shut
}

void AIHInteriorActor::UpdateLampVisibility()
{
	for (int32 I = 0; I < LampLights.Num(); ++I)
	{
		const bool bWorkFloor = LampOnWorkFloor.IsValidIndex(I) && LampOnWorkFloor[I];
		bool bVisible = bLampsOn && (!bWorkFloor || bInHours);
		// INT-07: and Lighting has this room's lamps on.
		const int32 Room = LampRoom.IsValidIndex(I) ? LampRoom[I] : -1;
		if (bRoomLightLive && RoomLights.IsValidIndex(Room)) bVisible = bVisible && RoomLights[Room].Lamps > kLit;
		if (LampLights[I]) LampLights[I]->SetVisibility(bVisible);
	}
	for (int32 I = 0; I < TvLights.Num(); ++I)
	{
		const int32 Room = TvRoom.IsValidIndex(I) ? TvRoom[I] : -1;
		const bool bVisible = bRoomLightLive && RoomLights.IsValidIndex(Room) && RoomLights[Room].Tv > kLit;
		if (TvLights[I]) TvLights[I]->SetVisibility(bVisible);
	}
}

void AIHInteriorActor::SetPresence(bool bInPeople, const TArray<uint8>& InSleepStages, float InUpkeep)
{
	bPeople = bInPeople;
	SleepStages = InSleepStages;
	Upkeep = FMath::Clamp(InUpkeep, 0.f, 1.f);
}

float AIHInteriorActor::FlickerRand()
{
	// xorshift32: visual only, never the sim's rng.
	FlickerState ^= FlickerState << 13;
	FlickerState ^= FlickerState >> 17;
	FlickerState ^= FlickerState << 5;
	return float(FlickerState & 0xFFFFFFu) / float(0x1000000u);
}

void AIHInteriorActor::ApplyLightIntensities(bool bAnimate)
{
	for (int32 I = 0; I < LampLights.Num(); ++I)
	{
		UPointLightComponent* Light = LampLights[I];
		if (!Light) continue;
		const bool bCeiling = LampCeiling.IsValidIndex(I) && LampCeiling[I];
		const int32 Room = LampRoom.IsValidIndex(I) ? LampRoom[I] : -1;
		if (!bRoomLightLive || !RoomLights.IsValidIndex(Room))
		{
			// INT-03's fixed lamps.
			if (!bAnimate)
			{
				Light->SetIntensity(bCeiling ? LampSettings.CeilingCandela : LampSettings.LampCandela);
				Light->SetLightColor(LampSettings.Color);
			}
			continue;
		}
		const FIHInteriorRoomLight& R = RoomLights[Room];
		float Factor = 1.f;
		if (bAnimate && R.LampFlicker > kLit)
		{
			// Mostly a faint shimmer; now and then (more often the worse it is) a deep dip.
			const float Pick = FlickerRand();
			const float Depth = FlickerRand();
			Factor = Pick < 0.12f * R.LampFlicker ? 1.f - R.LampFlicker * (0.5f + 0.5f * Depth) : 1.f - 0.08f * R.LampFlicker * Depth;
		}
		else if (bAnimate)
		{
			continue; // steady lamps keep their intensity
		}
		Light->SetIntensity(R.LampCandela * (bCeiling ? 1.f : LampSettings.SmallLampShare) * Factor);
		if (!bAnimate) Light->SetLightColor(R.LampColor);
	}
	for (int32 I = 0; I < TvLights.Num(); ++I)
	{
		UPointLightComponent* Light = TvLights[I];
		const int32 Room = TvRoom.IsValidIndex(I) ? TvRoom[I] : -1;
		if (!Light || !RoomLights.IsValidIndex(Room)) continue;
		const FIHInteriorRoomLight& R = RoomLights[Room];
		const float Factor = bAnimate ? 0.7f + 0.3f * FlickerRand() : 1.f;
		Light->SetIntensity(R.Tv * LampSettings.TvCandela * Factor);
		if (!bAnimate) Light->SetLightColor(R.TvColor);
	}
}

void AIHInteriorActor::UpdateFlickerTimer()
{
	UWorld* World = GetWorld();
	if (!World) return;
	// Only while something visibly flickers: a lit lamp in a flickering room, or a TV on.
	bool bNeeded = false;
	if (bRoomLightLive)
	{
		for (int32 I = 0; I < LampLights.Num() && !bNeeded; ++I)
		{
			const int32 Room = LampRoom.IsValidIndex(I) ? LampRoom[I] : -1;
			bNeeded = LampLights[I] && LampLights[I]->IsVisible() && RoomLights.IsValidIndex(Room) && RoomLights[Room].LampFlicker > kLit;
		}
		for (int32 I = 0; I < TvLights.Num() && !bNeeded; ++I) bNeeded = TvLights[I] && TvLights[I]->IsVisible();
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (bNeeded && !Timers.IsTimerActive(FlickerTimer))
	{
		Timers.SetTimer(FlickerTimer, this, &AIHInteriorActor::TickFlicker, FMath::Max(0.02f, LampSettings.FlickerInterval), true);
	}
	else if (!bNeeded && Timers.IsTimerActive(FlickerTimer))
	{
		Timers.ClearTimer(FlickerTimer);
	}
}

void AIHInteriorActor::TickFlicker()
{
	ApplyLightIntensities(true);
}

void AIHInteriorActor::StopRoomLight()
{
	if (!bRoomLightLive) return;
	bRoomLightLive = false;
	for (FIHInteriorWindow& W : Windows)
	{
		W.GlassEmissive = 0.f;
		W.GlassColor = FLinearColor::Black;
		W.Daylight = 0.f;
		W.SunPatch = 0.f;
	}
	for (URectLightComponent* Light : WindowLights)
	{
		if (Light) Light->SetVisibility(false);
	}
	ApplyLightIntensities(false);
	UpdateLampVisibility();
	UpdateFlickerTimer();
	UpdatePorchLights(false);
	PushWindowGlow();
	OnRoomLightChanged();
}

void AIHInteriorActor::UpdateRoomLight(bool bForce)
{
#if IHI_LIGHTING
	if (!LampSettings.bRoomLight || RoomLights.Num() == 0)
	{
		StopRoomLight();
		return;
	}
	AIHLightingAtmosphere* Atmosphere = Cast<AIHLightingAtmosphere>(LightingAtmosphere.Get());
	if (!Atmosphere)
	{
		Atmosphere = AIHLightingAtmosphere::Get(this);
		LightingAtmosphere = Atmosphere;
	}
	if (!Atmosphere)
	{
		StopRoomLight(); // the plain sky: INT-03's lamps
		return;
	}

	// Lighting's own clock (it follows the sim, and SetLightOverride for shots): bedtimes agree with its dusk.
	const float Hour = Atmosphere->GetHour();
	uint32 Key = MixKey(0x494E5437u, bPeople ? 1u : 2u);
	Key = MixKey(Key, FloatBits(Upkeep));
	Key = MixKey(Key, (bInHours ? 1u : 0u) | (bLampsOn ? 2u : 0u));
	for (uint8 S : SleepStages) Key = MixKey(Key, S);
	Key = MixKey(Key, uint32(ForceOccupied + 2));
	if (!bForce && bRoomLightLive && Key == LastLightKey && FMath::Abs(Hour - LastLightHour) < LampSettings.HourStep) return;
	LastLightKey = Key;
	LastLightHour = Hour;

	std::vector<ihi::SleepStage> Stages;
	for (uint8 S : SleepStages) Stages.push_back(ihi::SleepStage(FMath::Min<uint8>(S, uint8(ihi::SleepStage::Elder))));
	const bool bHouseholdAsleep = ihi::householdAsleep(Stages, double(Hour));

	for (int32 R = 0; R < RoomLights.Num(); ++R)
	{
		FIHInteriorRoomLight& Room = RoomLights[R];
		const FRoomSetup& Setup = RoomSetups[R];
		const ihi::RoomPresence In = ihi::forcePresence(ihi::roomPresence(bPeople, bHouseholdAsleep, Setup.bWorkRoom, bInHours), ForceOccupied);
		Room.bOccupied = In.occupied;
		Room.bAsleep = In.asleep;

		// One call per window; the room is lit from the brighter. No window: size 0.
		FIHRoomLight Best;
		if (Setup.Windows.Num() == 0)
		{
			Best = Atmosphere->EvaluateRoomLight(Room.LightingKind, In.occupied, In.asleep, 180.f, 0.f, Upkeep, BuildingId);
			Room.Window = NAME_None;
		}
		else
		{
			std::vector<double> Daylight;
			TArray<FIHRoomLight> PerWindow;
			for (int32 W : Setup.Windows)
			{
				const FIHRoomLight L = Atmosphere->EvaluateRoomLight(Room.LightingKind, In.occupied, In.asleep,
					WorldAzimuthOf(Windows[W]), Windows[W].Size, Upkeep, BuildingId);
				PerWindow.Add(L);
				Daylight.push_back(double(L.Daylight));
				// Each window's own daylight for its rect light.
				Windows[W].Daylight = L.Daylight;
				Windows[W].SunPatch = L.SunPatch;
				if (URectLightComponent* Light = WindowLights.IsValidIndex(W) ? WindowLights[W].Get() : nullptr)
				{
					const float Candela = L.Daylight * LampSettings.WindowCandela * (1.f + LampSettings.SunPatchBoost * L.SunPatch);
					Light->SetIntensity(Candela);
					Light->SetLightColor(L.DaylightColor);
					Light->SetVisibility(Candela > kLit);
				}
			}
			const int32 Pick = FMath::Max(0, ihi::brighterWindow(Daylight));
			Best = PerWindow[Pick];
			Room.Window = Windows[Setup.Windows[Pick]].Id;
		}

		Room.Daylight = Best.Daylight;
		Room.Lamps = Best.Lamps;
		Room.LampCandela = Best.LampCandela; // already x Lamps (Libs/Lighting: lampCandela = lamps x candela x room)
		Room.LampColor = Best.LampColor;
		Room.LampFlicker = Best.LampFlicker;
		Room.Tv = Best.Tv;
		Room.TvColor = Best.TvColor;
		Room.WindowEmissive = Best.WindowEmissive;
		Room.WindowColor = Best.WindowColor;
		Room.ExposureBias = Best.ExposureBias;

		// The glass from the street: the room's lamps and TV. SetLampsOn(false) leaves only a TV's glow.
		const bool bGlassLit = bLampsOn || Best.Tv > kLit;
		for (int32 W : Setup.Windows)
		{
			Windows[W].GlassEmissive = bGlassLit ? Best.WindowEmissive : 0.f;
			Windows[W].GlassColor = bGlassLit ? (bLampsOn ? Best.WindowColor : Best.TvColor) : FLinearColor::Black;
		}
	}

	// INT-08: the porch, from Lighting's house-from-the-street model: one call per house (its porch is
	// one stable pick per house and night), with who is in at the first porch's door and the front's
	// world azimuth.
	bool bPorchLive = false;
#if IHI_HOUSE_WINDOWS
	if (PorchLights.Num() > 0 && PorchDoor.IsValidIndex(0) && Doors.IsValidIndex(PorchDoor[0]))
	{
		const int32 First = PorchDoor[0];
		const bool bWorkDoor = DoorOnWorkFloor.IsValidIndex(First) && DoorOnWorkFloor[First];
		const ihi::RoomPresence AtDoor = ihi::forcePresence(ihi::roomPresence(bPeople, bHouseholdAsleep, bWorkDoor, bInHours), ForceOccupied);
		const FIHHouseWindows House = Atmosphere->EvaluateHouseWindows(BuildingId, AtDoor.occupied, AtDoor.asleep, WorldAzimuthOfLocal(FrontAzimuth), Upkeep);
		for (int32 D : PorchDoor)
		{
			if (!Doors.IsValidIndex(D)) continue;
			Doors[D].Porch = House.Porch;
			Doors[D].PorchCandela = House.PorchCandela; // Lighting's candela, already x Porch (darkness)
			Doors[D].PorchColor = House.PorchColor;
		}
		bPorchLive = true;
	}
#endif

	bRoomLightLive = true;
	ApplyLightIntensities(false);
	UpdateLampVisibility();
	UpdateFlickerTimer();
	UpdatePorchLights(bPorchLive);
#if IHI_WINDOW_GLOW
	if (LampSettings.bWindowGlow) SetLitByInteriors(true); // retried here if the night lights weren't up at the dress
#endif
	PushWindowGlow();
	OnRoomLightChanged();
#else
	(void)bForce;
#endif
}

int32 AIHInteriorActor::GetVisibleLampLightCount() const
{
	int32 Count = 0;
	for (const UPointLightComponent* Light : LampLights)
	{
		if (Light && Light->IsVisible()) ++Count;
	}
	return Count;
}

int32 AIHInteriorActor::GetLitWindowLightCount() const
{
	int32 Count = 0;
	for (const URectLightComponent* Light : WindowLights)
	{
		if (Light && Light->IsVisible()) ++Count;
	}
	return Count;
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
		V.WorldAzimuth = WorldAzimuthOf(Local, &V.WorldFacing);
		Out.Add(V);
	}
	return Out;
}

float AIHInteriorActor::WorldAzimuthOf(const FIHInteriorWindow& Local, FVector* OutWorldFacing) const
{
	return WorldAzimuthOfLocal(Local.Azimuth, OutWorldFacing);
}

float AIHInteriorActor::WorldAzimuthOfLocal(float LocalAzimuth, FVector* OutWorldFacing) const
{
	// Azimuth is clockwise from +Y toward +X: the facing is (sin, cos) in the actor's XY.
	FIHInteriorWindow Facing;
	Facing.Azimuth = LocalAzimuth;
	const FVector WorldFacing = GetActorTransform().TransformVectorNoScale(LocalFacingOf(Facing)).GetSafeNormal();
	if (OutWorldFacing) *OutWorldFacing = WorldFacing;
	double WorldDeg = FMath::RadiansToDegrees(FMath::Atan2(WorldFacing.X, WorldFacing.Y));
	if (WorldDeg < 0.0) WorldDeg += 360.0;
	return float(WorldDeg);
}

TArray<FIHInteriorDoor> AIHInteriorActor::GetDoors() const
{
	TArray<FIHInteriorDoor> Out;
	const FTransform& Xf = GetActorTransform();
	for (int32 D = 0; D < Doors.Num(); ++D)
	{
		FIHInteriorDoor V = Doors[D];
		V.WorldLocation = Xf.TransformPosition(V.LocalPosition);
		V.WorldAzimuth = WorldAzimuthOfLocal(V.Azimuth, &V.WorldFacing);
		const int32 Light = PorchDoor.Find(D);
		if (Light != INDEX_NONE && PorchLights[Light])
		{
			V.PorchWorldLocation = PorchLights[Light]->GetComponentLocation();
		}
		else
		{
			// No light (a back door, or no Lighting): where one would hang.
			FIHInteriorWindow Facing;
			Facing.Azimuth = V.Azimuth;
			const FVector Offset = LocalFacingOf(Facing) * double(LampSettings.PorchOutCm) + FVector(0.0, 0.0, double(LampSettings.PorchUpCm));
			V.PorchWorldLocation = Xf.TransformPosition(V.LocalPosition + Offset);
		}
		Out.Add(V);
	}
	return Out;
}

int32 AIHInteriorActor::GetGlassMatchedCount() const
{
	int32 Count = 0;
	for (const FGlassWrite& G : GlassWrites)
	{
		if (G.bWritten && G.bMatched) ++Count;
	}
	return Count;
}

float AIHInteriorActor::GetPorchCandela() const
{
	float Sum = 0.f;
	for (int32 I = 0; I < PorchLights.Num(); ++I)
	{
		const int32 D = PorchDoor.IsValidIndex(I) ? PorchDoor[I] : -1;
		if (PorchLights[I] && PorchLights[I]->IsVisible() && Doors.IsValidIndex(D)) Sum += Doors[D].PorchCandela;
	}
	return Sum;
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
