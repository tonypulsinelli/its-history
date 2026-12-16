// Town layout: where every building in Marrow Falls stands, read from the Town
// studio's generated data (Data/Town/*.json, see SourceArt/Town/Docs/TownPlan.md).
// It's History, a game by Apoth/TP.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UObject/SoftObjectPath.h"
#include "IHTownLayout.generated.h"

// One parcel. Units cm, +X east, +Y north. Transform = the building's ground centre,
// front door on local -Y facing the street. Footprint X along the frontage, Y in depth.
USTRUCT(BlueprintType)
struct ITSHISTORYTOWN_API FIHTownLot
{
	GENERATED_BODY()

	// Equals the sim's Building::name for sim lots ("12 Elm Street", "Town Hall").
	UPROPERTY(BlueprintReadOnly, Category = "Town") FString Address;
	// House, School, TownHall, Cemetery, Workplace or Shop.
	UPROPERTY(BlueprintReadOnly, Category = "Town") FName Kind;
	// house, shop, civic or work.
	UPROPERTY(BlueprintReadOnly, Category = "Town") FName Zoning;
	UPROPERTY(BlueprintReadOnly, Category = "Town") FName Street;
	UPROPERTY(BlueprintReadOnly, Category = "Town") FName District;
	// Narrative landmark id for landmark lots (town_hall, sawmill...), else None.
	UPROPERTY(BlueprintReadOnly, Category = "Town") FName Landmark;
	// The sim may put a building here (founding house, growth house, civic, workplace).
	UPROPERTY(BlueprintReadOnly, Category = "Town") bool bSim = false;
	// A house parcel the sim does not use yet: dress as yard, garden, garage or vacant lot.
	UPROPERTY(BlueprintReadOnly, Category = "Town") bool bReserve = false;
	// On Slice's hand-built Wren Street (SLC-04); Town never dresses these.
	UPROPERTY(BlueprintReadOnly, Category = "Town") bool bWrenStreet = false;
	UPROPERTY(BlueprintReadOnly, Category = "Town") FTransform Transform;
	UPROPERTY(BlueprintReadOnly, Category = "Town") FVector2D Footprint = FVector2D::ZeroVector;
	// The whole plot: centre (Z = building's ground), size (frontage, depth), same yaw.
	UPROPERTY(BlueprintReadOnly, Category = "Town") FVector ParcelCentre = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "Town") FVector2D ParcelSize = FVector2D::ZeroVector;
	// Height difference across the parcel (cm): how much plinth a hillside needs.
	UPROPERTY(BlueprintReadOnly, Category = "Town") float ParcelSlope = 0.f;
};

USTRUCT(BlueprintType)
struct ITSHISTORYTOWN_API FIHTownDistrict
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Town") FName Id;
	UPROPERTY(BlueprintReadOnly, Category = "Town") FString Name;
	// Level Instance the Town studio owns for this district.
	UPROPERTY(BlueprintReadOnly, Category = "Town") FSoftObjectPath Level;
	UPROPERTY(BlueprintReadOnly, Category = "Town") FVector CameraAnchor = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "Town") float CameraHeight = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Town") float CameraPitch = 0.f;
};

USTRUCT(BlueprintType)
struct ITSHISTORYTOWN_API FIHRoadNode
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Town") int32 Id = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, Category = "Town") FVector Location = FVector::ZeroVector;
	// None, signal, signal_blinking_yellow, stop_all_way, stop_minor.
	UPROPERTY(BlueprintReadOnly, Category = "Town") FName Control;
	UPROPERTY(BlueprintReadOnly, Category = "Town") bool bCrosswalks = false;
	// Streets that stop here (stop_minor).
	UPROPERTY(BlueprintReadOnly, Category = "Town") TArray<FName> StopFor;
};

USTRUCT(BlueprintType)
struct ITSHISTORYTOWN_API FIHRoadEdge
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Town") int32 Id = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, Category = "Town") FName Street;
	UPROPERTY(BlueprintReadOnly, Category = "Town") FString Name;
	UPROPERTY(BlueprintReadOnly, Category = "Town") int32 From = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, Category = "Town") int32 To = INDEX_NONE;
	// arterial, downtown, residential, flats, hill, bridge, county, track, path.
	UPROPERTY(BlueprintReadOnly, Category = "Town") FName RoadClass;
	UPROPERTY(BlueprintReadOnly, Category = "Town") float Width = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Town") float Sidewalk = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Town") int32 Lanes = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Town") float SpeedKph = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Town") bool bPedestrianOnly = false;
	// None, or single_lane_yield (Pike Bridge: one car at a time, honk first).
	UPROPERTY(BlueprintReadOnly, Category = "Town") FName Control;
	// Centre line, first point at From, last at To, Z on the terrain.
	UPROPERTY(BlueprintReadOnly, Category = "Town") TArray<FVector> Shape;
};

UCLASS()
class ITSHISTORYTOWN_API UIHTownLayout : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	// Where the building with this sim name stands. False if the plan has no such
	// address (the caller falls back to its own layout).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Town")
	bool FindLot(const FString& Address, FTransform& OutT, FVector2D& OutFootprint) const;

	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Town")
	bool GetLot(const FString& Address, FIHTownLot& OutLot) const;

	const TArray<FIHTownLot>& GetLots() const { return Lots; }
	const TArray<FIHTownDistrict>& GetDistricts() const { return Districts; }
	const TArray<FIHRoadNode>& GetRoadNodes() const { return RoadNodes; }
	const TArray<FIHRoadEdge>& GetRoadEdges() const { return RoadEdges; }

	// Level Instance path for a district id; empty if unknown.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Town")
	FSoftObjectPath GetDistrictLevel(FName District) const;

	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Town")
	bool IsLoaded() const { return Lots.Num() > 0; }

	// Re-read Data/Town (console: ih.town.reload).
	void Reload();

private:
	bool LoadLots(const FString& Dir);
	bool LoadLevels(const FString& Dir);
	bool LoadRoads(const FString& Dir);
	FString FindDataDir() const;

	TArray<FIHTownLot> Lots;
	TMap<FString, int32> LotByAddress;
	TArray<FIHTownDistrict> Districts;
	TArray<FIHRoadNode> RoadNodes;
	TArray<FIHRoadEdge> RoadEdges;
	FString DataDir;
};
