// VFX-01: draws the VFX studio's effects from Libs/VFX every frame.
//
//  - Ambient fields (leaves, petals, fluff, fireflies, rain, snow, dust, fog
//    wisps, embers): one instanced-quad component each, around the camera.
//    Every particle is a pure function of time (ihv::evaluateField), so a
//    paused game freezes them and nothing is simulated or saved.
//  - Chimney smoke on occupied houses (ihv::evaluateSmoke / smokePuffs).
//  - Echo glow: Echo amber overlay on people and houses from the player's
//    past lives (ihv::evaluateEcho). Player-only by design.
//  - Time-skip layer: seasons racing, dust and amber embers, driven by
//    Cinematics' frame (SetSkipFrame) or, until that lands, the sim phase.
//
// Weather comes from Lighting (AIHLightingAtmosphere::GetLightState); without
// one in the level it reads AIHAtmosphere::Snow. The console variables
// ih.vfx.Rain / Snow / Fog / Wind / WindDir / Season / SnowCover override it
// (negative = off) for shots. The time-skip and dying layers follow
// Cinematics' OnSkipFrame / OnDyingFrame. Breath fog shows on people near the
// camera in cold air (Lighting's AirTempC once it lands, else season and hour).
//
// Materials (built by Game/Scripts/ith_vfx_build.py, see SourceArt/VFX):
//   M_ITH_VfxLit (leaves, petals), M_ITH_VfxSoft (everything else, smoke),
//   M_ITH_EchoOverlay. Per-instance custom data: 0 r, 1 g, 2 b, 3 alpha, 4 emissive.
//   Echo overlay parameters: EchoIntensity, EchoRim (scalars), EchoColour (vector).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IHCinematicsTypes.h"
#include "IHVfxDirector.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

// Cinematics' FIHSkipFrame, as the VFX layer reads it (names match).
USTRUCT(BlueprintType)
struct ITSHISTORYVFX_API FIHVfxSkipFrame
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|VFX") float SequenceAlpha = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|VFX") float YearsProgress = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|VFX") int32 GapYears = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|VFX") float SeasonPhase = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|VFX") float EchoWeight = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|VFX") float Fade = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|VFX") bool bLoop = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItsHistory|VFX") bool bRunEnd = false;
};

UCLASS(Blueprintable)
class ITSHISTORYVFX_API AIHVfxDirector : public AActor
{
	GENERATED_BODY()

public:
	AIHVfxDirector();

	static AIHVfxDirector* Get(const UObject* WorldContext);

	// Cinematics calls this every frame of the time-skip (or VFX binds to its
	// OnSkipFrame once that module lands). A frame older than 0.25 s is dropped.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|VFX")
	void SetSkipFrame(const FIHVfxSkipFrame& Frame);

	// Accessibility (UI's Reduce Motion): no Echo pulse, no motes, half embers.
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|VFX")
	void SetReduceMotion(bool bOn) { bReduceMotion = bOn; }

	// 0 Low, 1 Medium, 2 High, 3 Epic (scales particle counts).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|VFX")
	void SetQuality(int32 InQuality) { Quality = FMath::Clamp(InQuality, 0, 3); }

	// Particles drawn last frame, all fields and smoke (for the debug HUD and perf runs).
	UFUNCTION(BlueprintPure, Category = "ItsHistory|VFX")
	int32 GetParticleCount() const { return LastParticleCount; }

	UPROPERTY(EditAnywhere, Category = "ItsHistory|VFX") TSoftObjectPtr<UMaterialInterface> LitMaterial;
	UPROPERTY(EditAnywhere, Category = "ItsHistory|VFX") TSoftObjectPtr<UMaterialInterface> SoftMaterial;
	UPROPERTY(EditAnywhere, Category = "ItsHistory|VFX") TSoftObjectPtr<UMaterialInterface> EchoMaterial;
	UPROPERTY(EditAnywhere, Category = "ItsHistory|VFX") TSoftObjectPtr<UStaticMesh> QuadMesh;
	UPROPERTY(EditAnywhere, Category = "ItsHistory|VFX") TSoftObjectPtr<UMaterialInterface> RainbowMaterial;
	UPROPERTY(EditAnywhere, Category = "ItsHistory|VFX") TSoftObjectPtr<UMaterialInterface> RingMaterial;

	// The Falls (VFX-08). Defaults match Data/Town/landmarks.json the_falls
	// (anchors.spray, curtain.width); BeginPlay re-reads that file when staged.
	// Frame: the anchor sits at the foot of the curtain on the pool surface,
	// FallsYawDeg points downstream (away from the cliff face).
	UPROPERTY(EditAnywhere, Category = "ItsHistory|VFX") FVector FallsAnchor = FVector(-27500.0, 33180.0, -540.0);
	UPROPERTY(EditAnywhere, Category = "ItsHistory|VFX") float FallsYawDeg = -90.f;
	UPROPERTY(EditAnywhere, Category = "ItsHistory|VFX") float FallsWidthCm = 5000.f;
	// Spray and foam only draw within this distance of the camera; mist reaches further.
	UPROPERTY(EditAnywhere, Category = "ItsHistory|VFX") float FallsNearCm = 15000.f;
	UPROPERTY(EditAnywhere, Category = "ItsHistory|VFX") float FallsFarCm = 40000.f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION() void HandleSkipFrame(const FIHSkipFrame& Frame);
	UFUNCTION() void HandleDyingFrame(float Alpha);

	struct FMoment
	{
		double Season = 0.0, Night = 0.0, Hour = 12.0, Upkeep = 1.0;
		double Rain = 0.0, Snow = 0.0, Fog = 0.0, Wind = 0.0, WindDirDeg = 0.0;
		double SnowCover = 0.0, LightningFlash = 0.0, AirTempC = 10.0;
		double Wet = 0.0, Puddles = 0.0;
		bool bHasAirTemp = false;
		// Lighting's FIHWaterState (defaults: a steady pour when Lighting has none).
		double FallsSpray = 0.6, FallsMist = 0.45, FallsFoam = 0.6, FallsFlow = 1.0, FallsIce = 0.0, FallsRainbow = 0.0;
		double RainbowAzimuthDeg = 0.0; // opposite the sun, clockwise from north
		FLinearColor MistColor = FLinearColor(0.88f, 0.87f, 0.84f);
		FVector Camera = FVector::ZeroVector;
		FVector Player = FVector::ZeroVector;
		bool bHasPlayer = false;
	};
	FMoment ReadMoment() const;
	bool CurrentSkipFrame(FIHVfxSkipFrame& Out) const;

	void LoadAssets();
	// Layer: the time-skip or dying layer (default = none). bLayerSeason: take the layer's season.
	int32 UpdateFields(const FMoment& M, double Time, double& OutBreath, bool bLayerSeason, double LayerSeason, double LayerBlur, double LayerScale, double LayerDust, int32 EmberCount, double EmberAlpha);
	int32 UpdateBreath(const FMoment& M, double Time, double Breath);
	int32 UpdateSmoke(const FMoment& M, double Time, bool bSkipping);
	int32 UpdateFalls(const FMoment& M, double Time);
	int32 UpdateFootDust(const FMoment& M, double Time, bool bHide);
	int32 UpdateWet(const FMoment& M, double Time, bool bHide);
	// Ground height under a world XY (cached per 2 m cell, traced on first use).
	bool GroundZ(double X, double Y, double CamZ, double& OutZ);
	TMap<FIntPoint, float> GroundCache;
	int32 GroundTracesThisFrame = 0;
	double GroundCacheAt = 0.0;
	void ReadFallsLandmark();
	int32 UpdateEchoes(const FMoment& M, double Time); // returns motes drawn
	void WriteInstances(UInstancedStaticMeshComponent* Ism, const TArray<FTransform>& Xf, const TArray<FLinearColor>& Colour, const TArray<float>& Emissive);

	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Fields;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> SmokeField;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> BreathField;
	// Amber motes off strong echoes (VFX-09).
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> MoteField;
	// Wet ground (VFX-11): splash, ripple, snow settle (ihv::Impact order), eave drips.
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> WetFields;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> DripField;
	// Dust kicked up by walkers on dry ground (VFX-03).
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> DustField;
	// Spray, mist, foam (ihv::FallsPart order).
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> FallsFields;
	// The Falls' rainbow: one quad in the mist (VFX-10).
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> RainbowQuad;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RainbowMid;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> LitMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> SoftMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> EchoMat;
	// Keeps every live echo overlay referenced (the map below holds weak pointers).
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> EchoMids;

	// Echo state per actor: its dynamic overlay, the meshes wearing it, and
	// when the player first saw it.
	struct FEchoState
	{
		TWeakObjectPtr<UMaterialInstanceDynamic> Mid;
		TArray<TWeakObjectPtr<UMeshComponent>> Meshes;
		double FirstSeen = -1.0;
		uint64 Id = 0;
		int32 Strength = 0;
		int32 Kind = 0;
		bool bLive = false; // still an echo at the last scan
	};
	TMap<TWeakObjectPtr<AActor>, FEchoState> Echoes;
	void ClearEcho(FEchoState& State);

	// Chimneys, refreshed with the echo scan.
	struct FChimney
	{
		FVector Top = FVector::ZeroVector;
		uint64 Id = 0;
		bool bOccupied = false;
		bool bHasChimney = false;
		float Condition = 100.f;
		float HomeShare = -1.f; // residents home now (<0 unknown)
	};
	// Eaves for drips, refreshed with the scan: start point, direction along the eave, length.
	struct FEave
	{
		FVector Start = FVector::ZeroVector;
		FVector Dir = FVector::ForwardVector;
		float Length = 0.f;
		uint64 Id = 0;
	};
	TArray<FEave> Eaves;
	TArray<FChimney> Chimneys;
	void Scan(const FMoment& M);
	// Who is home, per building id (NPC whereabouts), refreshed every few seconds.
	void ScanWhoIsHome(const FMoment& M);
	TMap<int32, float> HomeShare;
	double HomeScanAt = -100.0;
	TMap<uint64, float> HomeEased; // chimney id -> eased share
	double LastSmokeTime = 0.0;
	TMap<int32, float> DustSpeed;  // sim id -> eased ground speed
	TMap<int32, FVector> LastFwd;  // sim id -> last walking direction
	double LastDustTime = 0.0;
	double ScanAt = -100.0;

	float DyingAlpha = 0.f;
	double DyingAt = -100.0;
	FIHVfxSkipFrame ExternalSkip;
	double ExternalSkipAt = -100.0;
	double SkipStartSeason = 0.0;
	double LastLiveSeason = 0.0; // the season while living, held through the skip
	bool bEffectsHidden = false;
	bool bWasSkipping = false;

	bool bReduceMotion = false;
	int32 Quality = 3;
	int32 LastParticleCount = 0;
	bool bWarnedNoMaterials = false;
	uint64 Seed = 1;
};
