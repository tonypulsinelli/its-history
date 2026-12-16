// What the Vehicles studio publishes to Blueprint: the fleet's roles and a
// snapshot of counts (debug HUDs, Audio's traffic bed). Mirrors ihv::Role.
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

/** Weather and light the day's traffic reacts to. Mirrors ihv::Conditions. */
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
