// It's History, a game by Apoth/TP. Audio studio (card AUD-07): traffic sound.
// The rules (which loop, gains, pitch, rattle, horn per family) are Libs/Audio
// Director.h vehicleVoice & co.; this file keeps one set of looping components
// per audible vehicle and moves them with it.
#include "IHAudioDirector.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "IHSimSubsystem.h"
#include "IHVehiclesSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

namespace
{
	// How far traffic is heard, and how many vehicles at once (nearest first).
	constexpr float kHearRadiusCm = 6000.f;
	constexpr int32 kMaxVehicles = 8;
	// A vehicle fades in over this long when first heard and out when it goes.
	constexpr float kVehicleFadeSeconds = 0.75f;
	constexpr float kSilentGain = 0.001f;
}

USoundAttenuation* UIHAudioDirector::GetVehicleAttenuation()
{
	if (!VehicleAttenuation)
	{
		// Built in code so no asset is needed: natural falloff to silence at
		// the hearing radius, full volume within 3 m, binaural panning off.
		VehicleAttenuation = NewObject<USoundAttenuation>(this, TEXT("IH_VehicleAttenuation"));
		FSoundAttenuationSettings& A = VehicleAttenuation->Attenuation;
		A.bAttenuate = true;
		A.bSpatialize = true;
		A.AttenuationShape = EAttenuationShape::Sphere;
		A.AttenuationShapeExtents = FVector(300.f, 0.f, 0.f);
		A.FalloffDistance = kHearRadiusCm - 300.f;
		A.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		A.dBAttenuationAtMax = -60.f;
		A.bAttenuateWithLPF = true;
		A.LPFRadiusMin = 1500.f;
		A.LPFRadiusMax = kHearRadiusCm;
	}
	return VehicleAttenuation;
}

iha::VehicleFamily UIHAudioDirector::FamilyOf(FName Family)
{
	// Few distinct names (one per engineSound): cache so we don't convert strings every frame.
	if (const iha::VehicleFamily* Known = FamilyCache.Find(Family)) return *Known;
	const iha::VehicleFamily F = iha::vehicleFamilyFromName(TCHAR_TO_ANSI(*Family.ToString()));
	FamilyCache.Add(Family, F);
	return F;
}

void UIHAudioDirector::StopVehicleComponent(UAudioComponent* C)
{
	C->Stop();
	VehicleComponents.Remove(C);
	C->DestroyComponent();
}

void UIHAudioDirector::StopVehicles()
{
	for (TObjectPtr<UAudioComponent>& C : VehicleComponents)
	{
		if (IsValid(C))
		{
			C->Stop();
			C->DestroyComponent();
		}
	}
	VehicleComponents.Reset();
	Vehicles.Reset();
}

void UIHAudioDirector::UpdateVehicles(float DeltaTime, bool bStreet)
{
	UWorld* World = BedWorld.Get();
	UIHVehiclesSubsystem* Traffic = World ? UIHVehiclesSubsystem::Get(World) : nullptr;
	APlayerCameraManager* Cam = World ? UGameplayStatics::GetPlayerCameraManager(World, 0) : nullptr;
	TArray<FIHAudibleVehicle> Heard;
	if (bStreet && Traffic && Cam)
	{
		Traffic->GetAudibleVehicles(Cam->GetCameraLocation(), kHearRadiusCm, Heard);
		// Families we can't voice don't take one of the 8 slots (list is nearest first).
		Heard.RemoveAll([this](const FIHAudibleVehicle& V) { return FamilyOf(V.Family) == iha::VehicleFamily::Unknown; });
		if (Heard.Num() > kMaxVehicles) Heard.SetNum(kMaxVehicles);
	}
	if (Heard.Num() == 0 && Vehicles.Num() == 0) return;

	for (TPair<int32, FVehicleVoice>& P : Vehicles) P.Value.bSeen = false;

	auto Spawn = [&](const char* Event, const FVector& At) -> UAudioComponent*
	{
		if (!Event || !Event[0]) return nullptr;
		USoundBase* Sound = EventSound(FName(Event));
		if (!Sound) return nullptr;
		UAudioComponent* C = UGameplayStatics::SpawnSoundAtLocation(World, Sound, At, FRotator::ZeroRotator,
			kSilentGain, 1.f, 0.f, GetVehicleAttenuation(), nullptr, /*bAutoDestroy*/ false);
		if (C) VehicleComponents.Add(C);
		return C;
	};
	auto Apply = [](const TWeakObjectPtr<UAudioComponent>& C, const FVector& At, float Volume, float Pitch)
	{
		if (UAudioComponent* A = C.Get())
		{
			A->SetWorldLocation(At);
			A->SetVolumeMultiplier(FMath::Max(Volume, kSilentGain));
			A->SetPitchMultiplier(Pitch);
		}
	};

	for (const FIHAudibleVehicle& V : Heard)
	{
		const iha::VehicleFamily Fam = FamilyOf(V.Family);
		FVehicleVoice* Voice = Vehicles.Find(V.Id);
		if (Voice && Voice->Family != V.Family)
		{
			// The fleet was rebuilt (new day or rebirth) and the id now names another vehicle.
			for (TWeakObjectPtr<UAudioComponent>* C : { &Voice->Idle, &Voice->Drive, &Voice->Rattle })
			{
				if (UAudioComponent* A = C->Get()) StopVehicleComponent(A);
			}
			Vehicles.Remove(V.Id);
			Voice = nullptr;
		}
		if (!Voice)
		{
			Voice = &Vehicles.Add(V.Id);
			Voice->Family = V.Family;
			Voice->Horns = V.Horns; // don't honk for horns that happened before we heard it
			Voice->Mode = V.Mode;
			Voice->Idle = Spawn(iha::vehicleIdleEvent(Fam), V.LocationCm);
			Voice->Drive = Spawn(iha::vehicleDriveEvent(Fam), V.LocationCm);
			if (Fam != iha::VehicleFamily::Bike) Voice->Rattle = Spawn("VEH_Rattle", V.LocationCm);
		}
		Voice->bSeen = true;
		Voice->Gain = FMath::Min(1.f, Voice->Gain + DeltaTime / kVehicleFadeSeconds);

		const iha::VehicleMode Mode = iha::VehicleMode(FMath::Min<uint8>(V.Mode, 4));
		const iha::VehicleVoice Mix = iha::vehicleVoice(Fam, V.SpeedMps, V.bBraking, Mode, V.Wear);
		const float G = Voice->Gain * BedVolume * DuckStreetGain * float(iha::indoorStreetGain(Indoors));
		Voice->Idle01 = float(Mix.idle);
		Voice->Drive01 = float(Mix.drive);
		Voice->Rattle01 = float(Mix.rattle);
		Voice->Pitch = float(Mix.pitch);
		Voice->Location = V.LocationCm;
		Apply(Voice->Idle, V.LocationCm, Voice->Idle01 * G, Voice->Pitch);
		Apply(Voice->Drive, V.LocationCm, Voice->Drive01 * G, Voice->Pitch);
		Apply(Voice->Rattle, V.LocationCm, Voice->Rattle01 * G, 1.f);

		// One-shots at the vehicle: horn on each new honk, bus air brake on
		// the braking edge, bus doors when it stops at a stop.
		auto OneShot = [&](const char* Event)
		{
			if (USoundBase* Sound = EventSound(FName(Event)))
			{
				UGameplayStatics::PlaySoundAtLocation(World, Sound, V.LocationCm, FRotator::ZeroRotator,
					BedVolume * DuckStreetGain * float(iha::indoorStreetGain(Indoors)), 1.f, 0.f, GetVehicleAttenuation());
			}
		};
		if (V.Horns > Voice->Horns) OneShot(iha::vehicleHornEvent(Fam));
		if (Fam == iha::VehicleFamily::Bus)
		{
			if (V.bBraking && !Voice->bBraking) OneShot("VEH_Bus_Brake");
			if (V.Mode == 4 && Voice->Mode != 4) OneShot("VEH_Bus_Door");
		}
		Voice->Horns = V.Horns;
		Voice->bBraking = V.bBraking;
		Voice->Mode = V.Mode;
	}

	// Vehicles no longer heard fade out and are dropped.
	for (auto It = Vehicles.CreateIterator(); It; ++It)
	{
		FVehicleVoice& Voice = It.Value();
		if (Voice.bSeen) continue;
		// Out of earshot (or the street went quiet): fade where it was last heard.
		Voice.Gain -= DeltaTime / kVehicleFadeSeconds;
		if (Voice.Gain <= 0.f)
		{
			for (TWeakObjectPtr<UAudioComponent>* C : { &Voice.Idle, &Voice.Drive, &Voice.Rattle })
			{
				if (UAudioComponent* A = C->Get()) StopVehicleComponent(A);
			}
		}
		else
		{
			const float G = Voice.Gain * BedVolume * DuckStreetGain * float(iha::indoorStreetGain(Indoors));
			Apply(Voice.Idle, Voice.Location, Voice.Idle01 * G, Voice.Pitch);
			Apply(Voice.Drive, Voice.Location, Voice.Drive01 * G, Voice.Pitch);
			Apply(Voice.Rattle, Voice.Location, Voice.Rattle01 * G, 1.f);
		}
		if (Voice.Gain <= 0.f) It.RemoveCurrent();
	}
	// Forget components that were stopped.
	VehicleComponents.RemoveAll([](const TObjectPtr<UAudioComponent>& C) { return !IsValid(C) || !C->IsPlaying(); });
}
