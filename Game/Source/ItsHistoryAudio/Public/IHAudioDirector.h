// It's History, a game by Apoth/TP. Audio studio (card AUD-03).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "IHTypes.h"

// Libs/Audio (plain C++17, public include path of this module).
THIRD_PARTY_INCLUDES_START
#include "ItsHistoryAudio/Director.h"
THIRD_PARTY_INCLUDES_END

#include "IHAudioDirector.generated.h"

class UAudioComponent;
class USoundBase;
class UIHAudioSet;
class UIHSimSubsystem;
class UIHCinematicsSubsystem;
class AIHLightingAtmosphere;
class AIHCharacter;
class USoundAttenuation;

/**
 * Plays the looping beds of the game and footsteps:
 *  - stage music (UIHAudioSet::StageMusic), handed over between life stages,
 *  - Wren Street ambience: AmbienceDay/AmbienceNight (thriving) and the Events
 *    keys Amb.Decayed.Day/Amb.Decayed.Night, mixed by hour and by the town's
 *    upkeep and population,
 *  - TimeSkipMusic during the time-skip, when the set has one,
 *  - the time-skip itself, on the cinematic's cues (UIHCinematicsSubsystem::OnSkipCue):
 *    Skip.Years stretched to the years roll, Skip.Bell per decade, Skip.Title,
 *    Skip.Land or Skip.Loop. Without a cinematic: Skip.Fallback and Skip.Land.
 *  - weather from the Lighting studio's AIHLightingAtmosphere light state: rain
 *    (light/heavy), wind, drips after rain, snow hush, the street quieting in bad
 *    weather, and thunder after each lightning flash, delayed by its distance.
 *  - traffic: the nearest vehicles from UIHVehiclesSubsystem::GetAudibleVehicles,
 *    each with idle/drive engine loops, a wear rattle, horns, bus brakes and doors,
 *    spatialised in 3D (IHAudioDirectorVehicles.cpp).
 * One-shot events (Fact.*, Verb.*, Phase.*, ...) stay with UIHSimSubsystem.
 * The mix rules are Libs/Audio Director.h (tested there); this class applies them.
 */
UCLASS()
class ITSHISTORYAUDIO_API UIHAudioDirector : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// FTickableGameObject
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual UWorld* GetTickableGameObjectWorld() const override;

	/**
	 * A footstep at a location. Surface: Grass, Concrete, Wood, Gravel, or a
	 * physical-material name (Dirt, Asphalt, Planks, ...; unknown = Concrete).
	 * Call it from an animation notify. Plays Events "Footstep.<Surface>.<1-4>",
	 * never the same variation twice in a row, seeded from the run.
	 */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Audio")
	void PlayFootstep(FName Surface, FVector Location, float Volume = 1.f);

	/** A 2D one-shot from the audio set's Events map, for UI code (e.g. UI.Click). UI calls this; the sim's own events stay in UIHSimSubsystem. */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Audio")
	void PlayUISound(FName Event);

	/** Master gain for the beds (music and ambience), 0..1, for a settings slider. */
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Audio")
	void SetBedVolume(float Volume) { BedVolume = FMath::Clamp(Volume, 0.f, 1.f); }

	/** One line on what the director is playing, for debug overlays. */
	UFUNCTION(BlueprintPure, Category = "ItsHistory|Audio")
	FString GetDebugString() const;

private:
	enum EBed : int32 { StageMusic, TimeSkipMusic, ThrivingDay, ThrivingNight, DecayedDay, DecayedNight,
		RainLight, RainHeavy, Wind, Drips, Snow, RainRoof, WindHouse, BedCount };

	const UIHAudioSet* GetSet();
	USoundBase* LoadSound(const TSoftObjectPtr<USoundBase>& Ptr);
	USoundBase* EventSound(FName Event);
	USoundBase* BedSound(int32 Bed);
	void EnsureWorld();
	void StopAll();
	void RefreshFromSim();
	void Preload();
	void UpdateStageMusic(float DeltaTime);

	UFUNCTION()
	void HandlePhaseChanged(EIHPhase NewPhase, EIHPhase OldPhase);
	UFUNCTION()
	void HandleStepped();
	UFUNCTION()
	void HandleSkipCue(FName Cue, int32 Arg);
	UFUNCTION()
	void HandleLightningStrike(float Strength);
	UFUNCTION()
	void HandleSceneCue(FName Cue, int32 Arg);

	void BindCinematics(UWorld* World);
	void PlayOneShot(FName Event, float Pitch = 1.f, float Volume = 1.f);
	void UpdateWeather(float DeltaTime, iha::WeatherInput& Out);
	void UpdateVehicles(float DeltaTime, bool bStreet);
	void StopVehicles();
	USoundAttenuation* GetVehicleAttenuation();
	void FadeOutYears(float Seconds);
	void UpdateScenes(float DeltaTime, EIHPhase Phase);
	void UpdateIndoors(float DeltaTime);
	void PlayBirthMotif(bool bLoop);
	UIHCinematicsSubsystem* GetCinematics() const;

	UPROPERTY()
	TObjectPtr<UIHSimSubsystem> Sim;

	UPROPERTY()
	TObjectPtr<UIHAudioSet> Set;

	// Loaded sounds stay referenced so they aren't collected mid-loop.
	UPROPERTY()
	TMap<FSoftObjectPath, TObjectPtr<USoundBase>> Loaded;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> Beds;

	// The stage piece fading out while the next one fades in.
	UPROPERTY()
	TObjectPtr<UAudioComponent> OutgoingMusic;

	// "The Years" while it plays, and seconds left until it must be silent.
	UPROPERTY()
	TObjectPtr<UAudioComponent> Years;
	float YearsLeft = 0.f;
	bool bYearsFading = false;
	// The rebirth sound played for this skip (cue or fallback), so it never plays twice.
	bool bLandPlayed = false;
	float LogTimer = 0.f;

	// Weather: strikes so far this run, and thunder waiting for its sound to arrive.
	int32 Strikes = 0;
	struct FPendingThunder { float Seconds; FName Event; float Gain; };
	TArray<FPendingThunder> PendingThunder;
	TWeakObjectPtr<AIHLightingAtmosphere> Atmo;
	float AtmoRetry = 0.f;

	// Traffic: one voice per audible vehicle id (engine idle, drive, rattle).
	struct FVehicleVoice
	{
		FName Family;
		TWeakObjectPtr<UAudioComponent> Idle, Drive, Rattle;
		float Gain = 0.f;      // fades in on first hearing, out when it leaves
		float Idle01 = 0.f, Drive01 = 0.f, Rattle01 = 0.f, Pitch = 1.f; // last mix
		FVector Location = FVector::ZeroVector;
		int32 Horns = 0;
		uint8 Mode = 0;
		bool bBraking = false;
		bool bSeen = false;
	};
	TMap<int32, FVehicleVoice> Vehicles;
	TMap<FName, iha::VehicleFamily> FamilyCache;
	iha::VehicleFamily FamilyOf(FName Family);
	void StopVehicleComponent(UAudioComponent* C);
	// Components above, kept alive for the garbage collector.
	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> VehicleComponents;
	UPROPERTY()
	TObjectPtr<USoundAttenuation> VehicleAttenuation;

	// Scenes (death, birth, milestones): what the scene asks of the beds, and
	// the gains easing towards it (multiplied into the music and the street).
	iha::SceneDuck Duck;
	float DuckMusicGain = 1.f, DuckStreetGain = 1.f, DuckMusicSeconds = 0.6f;
	// How the last life ended (the next birth motif's tail); None at a run's start.
	iha::DeathKind LastDeath = iha::DeathKind::None;
	// Death.Settle played for this death (cue or fallback), and the wait for the cue.
	bool bDeathSettled = false;
	float DeathWait = 0.f;
	// Reborn without a birth scene: Skip.Land after this wait.
	float LandWait = 0.f;
	// Indoors (AUD-09): 0 outside .. 1 inside a house, eased; interiors' boxes
	// (refreshed every few seconds) and when they were last gathered.
	float Indoors = 0.f;
	float IndoorCheck = 0.f, InteriorRefresh = 0.f;
	bool bPawnInside = false;
	TWeakObjectPtr<const AIHCharacter> PlayerBody;
	TArray<FBox> InteriorBoxes;
	// birth.face cues heard in this birth scene (each a step higher).
	int32 FacesHeard = 0;

	TWeakObjectPtr<UIHCinematicsSubsystem> Cine;
	TWeakObjectPtr<UWorld> BedWorld;
	bool bSetFailed = false;
	float Gains[BedCount] = {};
	float OutgoingGain = 0.f;
	float BedVolume = 1.f;
	EIHLifeStage MusicStage = EIHLifeStage::Infant;
	bool bHasMusicStage = false;

	// Cached from the sim on each step (never read during the time-skip).
	EIHLifeStage Stage = EIHLifeStage::Infant;
	float Hour = 12.f;
	float Upkeep = 1.f;
	int32 Population = 150;

	// Libs/Audio's picker (no repeats, seeded from the run); reseeded per run.
	iha::FootstepPicker Steps;
	int32 StepsRun = -1;
};
