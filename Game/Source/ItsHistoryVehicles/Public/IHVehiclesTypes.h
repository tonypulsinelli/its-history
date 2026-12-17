// What the Vehicles studio publishes to Blueprint: the fleet's roles and a
// snapshot of counts (debug HUDs, Audio's traffic bed). Mirrors ihveh::Role.
#pragma once

#include "CoreMinimal.h"
#include "IHVehiclesTypes.generated.h"

UENUM(BlueprintType)
enum class EIHVehRole : uint8
{
	Household, Abandoned, TownBus, SchoolBus, Police, Delivery, Visitor
};

USTRUCT(BlueprintType)
struct ITSHISTORYVEHICLES_API FIHVehicleStats
{
	GENERATED_BODY()

	/** The played day (FIHDate::DayIndex) the fleet and trips were made for, -1 = none. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Vehicles") int32 PlayedDay = -1;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Vehicles") int32 Vehicles = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Vehicles") int32 Moving = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Vehicles") int32 Trips = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Vehicles") int32 Lanes = 0;
	/** Vehicles per role, indexed by EIHVehRole. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Vehicles") TArray<int32> ByRole;
};

/** Weather and light the day's traffic reacts to. Mirrors ihveh::Conditions. */
USTRUCT(BlueprintType)
struct ITSHISTORYVEHICLES_API FIHVehConditions
{
	GENERATED_BODY()

	/** 0 Spring .. 3 Winter. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Vehicles") int32 Season = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Vehicles") float Rain = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Vehicles") float Snow = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Vehicles") float Fog = 0.f;
	/** Lighting's NightAlpha, 0 day .. 1 deep night. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Vehicles") float Night = 0.f;
};

/** One drive or bike ride NPC life planned (UIHNpcLife::GetJourneys rows with Mode Drive or Bike). */
USTRUCT(BlueprintType)
struct ITSHISTORYVEHICLES_API FIHVehNpcDrive
{
	GENERATED_BODY()

	/** Sim PersonId (not +1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Vehicles") int32 PersonId = -1;
	/** Addresses (sim Building::name == lots.json address). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Vehicles") FString FromName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Vehicles") FString ToName;
	/** Clock hour 0..24. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Vehicles") float DepartHour = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Vehicles") bool bBike = false;
	/** NPC life's Activity they travel to (FIHNpcJourney::Purpose): Work, School, ... (others count as errands). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Vehicles") FName Purpose;
};

/** What Audio needs to voice one vehicle (UIHVehiclesSubsystem::GetAudibleVehicles). */
USTRUCT(BlueprintType)
struct ITSHISTORYVEHICLES_API FIHAudibleVehicle
{
	GENERATED_BODY()

	/** Stable for the played day (fleet index): keep one looping sound per id. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Vehicles") int32 Id = -1;
	/** Audio family from Data/Vehicles engineSound, e.g. VEH_Car80s, VEH_Bus, VEH_Bike. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Vehicles") FName Family;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Vehicles") FVector LocationCm = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Vehicles") float SpeedMps = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Vehicles") bool bBraking = false;
	/** 0 Parked (engine off), 1 Pulling, 2 Driving, 3 Waiting, 4 Stopped (bus stop / delivery: doors). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Vehicles") uint8 Mode = 0;
	/** 0 new .. 1 ruin (VEH_Rattle gain). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Vehicles") float Wear = 0.f;
	/** Honks so far today; play the family's horn each time it goes up. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Vehicles") int32 Horns = 0;
};

