#include "IHInteriorProof.h"

#include "IHInteriorActor.h"
#include "IHInteriorsLog.h"
#include "IHInteriorsSubsystem.h"
#include "IHInteriorsTypes.h"

#include "IHSimSubsystem.h"
#include "IHTypes.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"

#ifndef IHI_LIGHTING
#define IHI_LIGHTING 0
#endif
#if IHI_LIGHTING
#include "IHLightingAtmosphere.h"
#endif
#ifndef IHI_WINDOW_GLOW
#define IHI_WINDOW_GLOW 0
#endif
#ifndef IHI_HOUSE_WINDOWS
#define IHI_HOUSE_WINDOWS 0
#endif
#ifndef IHI_NIGHT_LIGHTS
#define IHI_NIGHT_LIGHTS 0
#endif

THIRD_PARTY_INCLUDES_START
#include "ItsHistoryInteriors/RoomLight.h"
THIRD_PARTY_INCLUDES_END

#include <string>

namespace
{
	// The views (Interiors.md "Proof run"): actor cm, degrees.
	constexpr double kStreetDistance = 1400.0; // out in front of the lot's pivot, on -Y
	constexpr double kStreetHeight = 350.0;
	constexpr double kStreetLookZ = 300.0;
	constexpr float kStreetFov = 65.f;
	constexpr double kRoomInset = 40.0;        // in from the room's corner
	constexpr double kRoomEye = 160.0;         // above the floor's top
	constexpr double kRoomLookHeight = 120.0;  // the room's centre, a little below the eye
	constexpr float kRoomFov = 90.f;
#if IHI_LIGHTING
	// Lighting's override for every shot: season 1 (Summer, ihl::Season), weather 0 (clear).
	constexpr int32 kSeason = 1;
	constexpr int32 kWeather = 0;
#endif

	const TCHAR* OccupancyName(int32 Occupancy)
	{
		return Occupancy == 1 ? TEXT("occ") : (Occupancy == 0 ? TEXT("vac") : TEXT("cur"));
	}

	std::string ToStd(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
}

AIHInteriorProof::AIHInteriorProof()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void AIHInteriorProof::BeginPlay()
{
	Super::BeginPlay();
	if (!FParse::Value(FCommandLine::Get(), TEXT("-ihshotsdir="), Dir))
	{
		Dir = FPaths::ProjectSavedDir() / TEXT("IntProof");
	}
	UE_LOG(LogItsHistoryInteriors, Display, TEXT("IH_INTPROOF_START dir=%s IHI_LIGHTING=%d IHI_WINDOW_GLOW=%d IHI_HOUSE_WINDOWS=%d IHI_NIGHT_LIGHTS=%d"),
		*Dir, int32(IHI_LIGHTING), int32(IHI_WINDOW_GLOW), int32(IHI_HOUSE_WINDOWS), int32(IHI_NIGHT_LIGHTS));
}

void AIHInteriorProof::AddViews(AIHInteriorActor& Interior, const FString& Building, const FString& LivingRoom, const TArray<float>& Hours, bool bOverride)
{
	struct FView
	{
		FString Name;
		ihi::ProofCamera Cam;
		float Fov = 60.f;
	};
	TArray<FView> Views;
	Views.Add({TEXT("street"), ihi::streetProofCamera(kStreetDistance, kStreetHeight, kStreetLookZ), kStreetFov});

	// Inside the living room: rooms.csv box and storeys.csv floor top, from the data the interior was dressed from.
	const UIHInteriorsSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<UIHInteriorsSubsystem>() : nullptr;
	ihi::ProofCamera Room;
	if (Subsystem && ihi::roomProofCamera(Subsystem->GetData(), ToStd(Interior.Recipe), ToStd(LivingRoom), kRoomInset, kRoomEye, kRoomLookHeight, Room))
	{
		Views.Add({TEXT("living"), Room, kRoomFov});
	}
	else
	{
		UE_LOG(LogItsHistoryInteriors, Warning, TEXT("IH_INTPROOF_SKIP %s living: no room '%s' in rooms.csv for recipe %s"), *Building, *LivingRoom, *Interior.Recipe);
	}

	const FTransform& Xf = Interior.GetActorTransform();
	TArray<int32> Occupancies;
	if (bOverride)
	{
		Occupancies.Add(1);
		Occupancies.Add(0);
	}
	else
	{
		Occupancies.Add(-1);
	}
	for (const FView& V : Views)
	{
		const FVector Location = Xf.TransformPosition(FVector(V.Cam.x, V.Cam.y, V.Cam.z));
		const FVector Look = Xf.TransformPosition(FVector(V.Cam.lookX, V.Cam.lookY, V.Cam.lookZ));
		for (float Hour : Hours)
		{
			for (int32 Occupancy : Occupancies)
			{
				FShot S;
				S.Name = UTF8_TO_TCHAR(ihi::proofShotName(ToStd(Building), ToStd(V.Name), double(Hour), int(Occupancy)).c_str());
				S.Building = Building;
				S.View = V.Name;
				S.Room = FName(*LivingRoom);
				S.Interior = TWeakObjectPtr<AIHInteriorActor>(&Interior);
				S.Location = Location;
				S.Rotation = (Look - Location).Rotation();
				S.FieldOfView = V.Fov;
				S.Hour = Hour;
				S.Occupancy = Occupancy;
				Shots.Add(S);
			}
		}
	}
	Touched.Add(TWeakObjectPtr<AIHInteriorActor>(&Interior));
}

bool AIHInteriorProof::Setup()
{
	UWorld* World = GetWorld();
	UIHSimSubsystem* Sim = UIHSimSubsystem::Get(this);
	if (!World || !Sim || !Sim->HasRun() || Sim->GetPhase() != EIHPhase::Living) return false;

	// House A (the player's home if it is one) and the storefront, lowest building id first.
	TArray<AIHInteriorActor*> All;
	for (TActorIterator<AIHInteriorActor> It(World); It; ++It)
	{
		if (IsValid(*It)) All.Add(*It);
	}
	All.Sort([](const AIHInteriorActor& A, const AIHInteriorActor& B) { return A.GetBuildingId() < B.GetBuildingId(); });
	AIHInteriorActor* House = nullptr;
	AIHInteriorActor* Store = nullptr;
	bool bHouseIsHome = false;
	for (AIHInteriorActor* Interior : All)
	{
		if (Interior->Recipe == TEXT("house_a"))
		{
			FIHBuildingView View;
			const bool bHome = Sim->GetBuilding(Interior->GetBuildingId(), View) && View.bPlayerHome;
			if (!House || (bHome && !bHouseIsHome))
			{
				House = Interior;
				bHouseIsHome = bHome;
			}
		}
		else if (!Store && Interior->Recipe == TEXT("storefront"))
		{
			Store = Interior;
		}
	}
	// The town may still be spawning its buildings: wait a while for both.
	if ((!House || !Store) && Elapsed < InteriorWaitSeconds) return false;

	bLighting = false;
#if IHI_LIGHTING
	bLighting = AIHLightingAtmosphere::Get(this) != nullptr;
	if (!bLighting)
	{
		UE_LOG(LogItsHistoryInteriors, Warning, TEXT("IH_INTPROOF_NOLIGHTING no AIHLightingAtmosphere in the world (AtmosphereClass in DefaultGame.ini): shots at the current hour, no occupancy override"));
	}
#else
	UE_LOG(LogItsHistoryInteriors, Warning, TEXT("IH_INTPROOF_NOLIGHTING built without ItsHistoryLighting (IHI_LIGHTING=0): shots at the current hour, no occupancy override"));
#endif

	TArray<float> Hours;
	if (bLighting)
	{
		for (double H : ihi::proofHours()) Hours.Add(float(H));
	}
	else
	{
		Hours.Add(Sim->GetDate().Hour);
	}

	if (House)
	{
		AddViews(*House, TEXT("house_a"), TEXT("living"), Hours, bLighting);
		UE_LOG(LogItsHistoryInteriors, Display, TEXT("IH_INTPROOF_BUILDING house_a id=%d playerHome=%d hash=%lld"), House->GetBuildingId(), bHouseIsHome ? 1 : 0, House->InteriorHash);
	}
	else
	{
		UE_LOG(LogItsHistoryInteriors, Warning, TEXT("IH_INTPROOF_SKIP house_a: no dressed interior with recipe house_a"));
	}
	if (Store)
	{
		AddViews(*Store, TEXT("storefront"), TEXT("up_living"), Hours, bLighting);
		UE_LOG(LogItsHistoryInteriors, Display, TEXT("IH_INTPROOF_BUILDING storefront id=%d name=%s hash=%lld"), Store->GetBuildingId(), *Store->SimName, Store->InteriorHash);
	}
	else
	{
		UE_LOG(LogItsHistoryInteriors, Warning, TEXT("IH_INTPROOF_SKIP storefront: no dressed interior with recipe storefront"));
	}

	// As Lighting's proof: the sim stands still (no re-dress, no step re-asking Lighting), no HUD.
	Sim->SetSpeed(EIHSpeed::Paused);
	APlayerController* PC = World->GetFirstPlayerController();
	if (PC && PC->GetHUD()) PC->GetHUD()->bShowHUD = false;
	Camera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity);
	if (Camera)
	{
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		if (PC) PC->SetViewTarget(Camera);
	}
	UE_LOG(LogItsHistoryInteriors, Display, TEXT("IH_INTPROOF_PLAN %d shots, seed %d, lighting=%d"), Shots.Num(), Sim->GetSeed(), bLighting ? 1 : 0);
	return true;
}

void AIHInteriorProof::ClearOverrides()
{
	for (const TWeakObjectPtr<AIHInteriorActor>& Weak : Touched)
	{
		if (AIHInteriorActor* Interior = Weak.Get()) Interior->ForceOccupied = -1;
	}
#if IHI_LIGHTING
	if (bLighting)
	{
		if (AIHLightingAtmosphere* Sky = AIHLightingAtmosphere::Get(this)) Sky->ClearLightOverride();
	}
#endif
	if (UIHInteriorsSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<UIHInteriorsSubsystem>() : nullptr)
	{
		Subsystem->RefreshRoomLights();
	}
}

void AIHInteriorProof::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Elapsed += DeltaSeconds;
	Timer += DeltaSeconds;

	if (Index < 0)
	{
		// Let the town spawn, the interiors dress and shaders finish before the first shot.
		const bool bShadersDone = !GShaderCompilingManager || GShaderCompilingManager->GetNumRemainingJobs() == 0;
		if (Elapsed < 6.f || !bShadersDone || !Setup()) return;
		Index = 0;
		Timer = 0.f;
		bShotRequested = false;
		bApplied = false;
		bRefreshed = false;
	}

	if (Index >= Shots.Num())
	{
		if (Timer > 2.f)
		{
			bDone = true;
			ClearOverrides();
			UE_LOG(LogItsHistoryInteriors, Display, TEXT("IH_INTPROOF_DONE %d"), Taken);
			FPlatformMisc::RequestExit(false);
		}
		return;
	}

	const FShot& S = Shots[Index];
	AIHInteriorActor* Interior = S.Interior.Get();
	UIHInteriorsSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<UIHInteriorsSubsystem>() : nullptr;
	if (!Interior)
	{
		UE_LOG(LogItsHistoryInteriors, Warning, TEXT("IH_INTPROOF_SKIP %s: the interior is gone"), *S.Name);
		++Index;
		Timer = 0.f;
		bShotRequested = false;
		bApplied = false;
		bRefreshed = false;
		return;
	}
	if (!bApplied)
	{
		bApplied = true;
		// Only the room light changes between shots: who is in (no re-dress) and Lighting's clock.
		Interior->ForceOccupied = S.Occupancy;
#if IHI_LIGHTING
		if (bLighting)
		{
			if (AIHLightingAtmosphere* Sky = AIHLightingAtmosphere::Get(this)) Sky->SetLightOverride(kSeason, S.Hour, kWeather);
		}
#endif
		if (Camera)
		{
			Camera->SetActorLocationAndRotation(S.Location, S.Rotation);
			Camera->GetCameraComponent()->SetFieldOfView(S.FieldOfView);
			// Again per shot, in case anything took the view meanwhile (as at Setup).
			if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) PC->SetViewTarget(Camera);
		}
	}
	if (!bRefreshed && Timer >= RefreshDelaySeconds)
	{
		// Lighting's clock (GetHour) took the override on its own tick since: re-ask it now. A
		// workplace's opening hours follow the shot's hour too.
		bRefreshed = true;
		if (bLighting) Interior->SetClockHour(S.Hour);
		if (Subsystem) Subsystem->RefreshRoomLights();
		else Interior->RefreshRoomLight();
	}
	if (!bShotRequested && Timer >= SettleSeconds)
	{
		const FString Path = FPaths::Combine(Dir, S.Name + TEXT(".png"));
		FScreenshotRequest::RequestScreenshot(Path, false, false);
		bShotRequested = true;
		++Taken;

		float Glass = 0.f;
		for (const FIHInteriorWindow& W : Interior->GetWindows()) Glass += W.GlassEmissive;
		int32 RoomOccupied = -1;
		int32 RoomAsleep = -1;
		float RoomLamps = 0.f;
		for (const FIHInteriorRoomLight& R : Interior->GetRoomLights())
		{
			if (R.Room != S.Room) continue;
			RoomOccupied = R.bOccupied ? 1 : 0;
			RoomAsleep = R.bAsleep ? 1 : 0;
			RoomLamps = R.Lamps;
		}
		float SkyHour = S.Hour;
#if IHI_LIGHTING
		if (const AIHLightingAtmosphere* Sky = bLighting ? AIHLightingAtmosphere::Get(this) : nullptr) SkyHour = Sky->GetHour();
#endif
		// INT-08, street views only: windows whose glow found World's glass, and the porch lights' candela.
		FString Street;
		if (S.View == TEXT("street"))
		{
			Street = FString::Printf(TEXT(" glassMatched=%d/%d porch=%.2f"), Interior->GetGlassMatchedCount(),
				Interior->GetWindows().Num(), Interior->GetPorchCandela());
		}
		UE_LOG(LogItsHistoryInteriors, Display, TEXT("IH_SHOT %s %s"), *S.Name, *Path);
		UE_LOG(LogItsHistoryInteriors, Display,
			TEXT("IH_INTPROOF building=%s view=%s hour=%.2f occ=%s fromLighting=%d lampLights=%d windowLights=%d glass=%.3f room=%s roomOcc=%d roomAsleep=%d roomLamps=%.2f skyHour=%.2f id=%d file=%s%s"),
			*S.Building, *S.View, S.Hour, OccupancyName(S.Occupancy), Interior->IsRoomLightFromLighting() ? 1 : 0,
			Interior->GetVisibleLampLightCount(), Interior->GetLitWindowLightCount(), Glass, *S.Room.ToString(),
			RoomOccupied, RoomAsleep, RoomLamps, SkyHour, Interior->GetBuildingId(), *Path, *Street);
	}
	if (bShotRequested && Timer >= SettleSeconds + 0.75f)
	{
		++Index;
		Timer = 0.f;
		bShotRequested = false;
		bApplied = false;
		bRefreshed = false;
	}
}
