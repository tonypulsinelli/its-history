// LGT-17: lights the town's houses at night from Lighting's night-light model
// (LGT-06, AIHLightingAtmosphere::EvaluateHouseWindows): window glass glow on
// every house the Interiors studio doesn't dress, and a porch light by the
// front door. Who's home and asleep comes from NPC life (UIHNpcLife::
// GetHouseStates, NPC-15) when that module has it, else from the sim's
// residents and the clock; the player's own home counts as occupied.
//
// Window glass uses World art's per-instance custom data contract (#245):
// on instanced meshes whose mesh name contains "Window", float 3 = driven,
// 4 = glow, 5..7 = linear RGB (the same floats AIHBuildingActor::SetWindowGlow
// writes). Values are only written when they change.
//
// Street lamps stay with the town director (AIHTownDirector::UpdateLamps calls
// AIHLightingAtmosphere::EvaluateStreetLamps).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "IHNightLightsSubsystem.generated.h"

class AIHBuildingActor;
class UPointLightComponent;

UCLASS()
class ITSHISTORYLIGHTING_API UIHNightLightsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UIHNightLightsSubsystem* Get(const UObject* WorldContext);

	/**
	 * Interiors: this house's windows and porch are lit by its AIHInteriorActor (per-room
	 * EvaluateRoomLight); this subsystem leaves them alone. Call with false to hand back.
	 */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Lighting")
	void SetHouseLitByInteriors(int32 HouseId, bool bByInteriors);

	/** Real seconds between refreshes. */
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Lighting")
	float RefreshSeconds = 0.5f;

	/** Window glow at Emissive 1 (World's window material multiplies its emissive by this). */
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Lighting")
	float WindowGlowScale = 1.f;

	/** Porch light reach, cm. */
	UPROPERTY(EditAnywhere, Category = "ItsHistory|Lighting")
	float PorchRadiusCm = 700.f;

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	struct FHouseCache
	{
		uint32 WindowKey = 0;
		int32 Windows = -1;
	};
	void Refresh();
	void LightHouse(AIHBuildingActor* Building, bool bOccupied, bool bAsleep);

	UPROPERTY(Transient) TMap<TObjectPtr<AIHBuildingActor>, TObjectPtr<UPointLightComponent>> Porches;
	TMap<TWeakObjectPtr<AIHBuildingActor>, FHouseCache> Cache;
	TSet<int32> ByInteriors;
	float Timer = 0.f;
};
