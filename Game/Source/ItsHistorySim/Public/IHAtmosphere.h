// Sky, sun, moon, fog, clouds and the global colour grade. Spawned by the game
// mode when the level has none. It reads the sim clock: one visual day spans
// UIHSettings::VisualDaySimDays sim days. Grades come from the
// UIHEraLook in settings, blended with the time-skip and death grades.
//
// World art / lighting: subclass this (set UIHSettings::AtmosphereClass) or
// fill a UIHEraLook. OnAtmosphereUpdated fires every frame with the hour.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IHDataAssets.h"
#include "IHAtmosphere.generated.h"

class UDirectionalLightComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UExponentialHeightFogComponent;
class UVolumetricCloudComponent;
class UPostProcessComponent;
class UMaterialParameterCollection;

UCLASS(Blueprintable)
class ITSHISTORYSIM_API AIHAtmosphere : public AActor
{
	GENERATED_BODY()

public:
	AIHAtmosphere();

	// 0..24.
	UFUNCTION(BlueprintPure, Category = "ItsHistory")
	float GetHour() const { return Hour; }

	// 0 day .. 1 deep night. Street lamps and windows read this.
	UFUNCTION(BlueprintPure, Category = "ItsHistory")
	float GetNightAlpha() const { return NightAlpha; }

	// Weather the world art materials read through MPC_ITH_World (no weather system yet: set from Blueprint or a future weather actor).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Weather", meta = (ClampMin = "0", ClampMax = "1"))
	float Snow = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|Weather", meta = (ClampMin = "0", ClampMax = "1"))
	float Wet = 0.f;

	// Freeze the clock at an hour (shots); negative releases it.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory")
	void SetHourOverride(float InHour) { HourOverride = InHour; }

	UFUNCTION(BlueprintImplementableEvent, Category = "ItsHistory")
	void OnAtmosphereUpdated(float InHour, float InNightAlpha);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	void ApplyGrade(const FIHGrade& Grade);

	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<UDirectionalLightComponent> Moon;
	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<USkyAtmosphereComponent> Atmosphere;
	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<UExponentialHeightFogComponent> Fog;
	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<UVolumetricCloudComponent> Clouds;
	UPROPERTY(VisibleAnywhere, Category = "ItsHistory") TObjectPtr<UPostProcessComponent> Grade;

	UPROPERTY(Transient) TObjectPtr<UIHEraLook> Look;
	UPROPERTY(Transient) TObjectPtr<UIHEraLook> DefaultLook;
	UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> WorldParams;
	void WriteWorldParameters(float Season, float Upkeep, bool bEcho);
	bool bTriedWorldParams = false;

	float Hour = 10.f;
	float NightAlpha = 0.f;
	float HourOverride = -1.f;
	float SmoothedSkip = 0.f;
	float SmoothedDying = 0.f;
};
