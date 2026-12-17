// It's History, a game by Apoth/TP. Audio studio (card AUD-03).
#include "IHAudioDirector.h"

#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "EngineUtils.h"
#include "IHCharacter.h"
#include "IHCinematicsSubsystem.h"
#include "IHInteriorActor.h"
#include "IHDataAssets.h"
#include "IHLightingAtmosphere.h"
#include "IHSettings.h"
#include "IHSimSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogIHAudio, Log, All);

namespace
{
	// ih.audio.log 1: log GetDebugString every two seconds (PC proof captures).
	TAutoConsoleVariable<int32> CVarAudioLog(
		TEXT("ih.audio.log"), 0,
		TEXT("1 = log the audio director's bed gains and time-skip state (category LogIHAudio, line IH_AUDIO) every 2 s."));

	// Below this a bed is silent: stop it to free the voice.
	constexpr float kSilent = 0.001f;

	iha::Phase ToLib(EIHPhase P)
	{
		switch (P)
		{
		case EIHPhase::Living: return iha::Phase::Living;
		case EIHPhase::Dying: return iha::Phase::Dying;
		case EIHPhase::TimeSkip: return iha::Phase::TimeSkip;
		case EIHPhase::Reborn: return iha::Phase::Reborn;
		case EIHPhase::Ended: return iha::Phase::Ended;
		case EIHPhase::Boot: default: return iha::Phase::Boot;
		}
	}

	iha::LifeStage ToLib(EIHLifeStage S)
	{
		switch (S)
		{
		case EIHLifeStage::Infant: return iha::LifeStage::Infant;
		case EIHLifeStage::Child: return iha::LifeStage::Child;
		case EIHLifeStage::Adolescent: return iha::LifeStage::Adolescent;
		case EIHLifeStage::Elder: return iha::LifeStage::Elder;
		case EIHLifeStage::Adult: default: return iha::LifeStage::Adult;
		}
	}

	// The sim may be read in these phases (during the time-skip a worker owns it).
	bool SimReadable(EIHPhase P)
	{
		return P == EIHPhase::Living || P == EIHPhase::Dying || P == EIHPhase::Reborn;
	}
}

void UIHAudioDirector::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Sim = Collection.InitializeDependency<UIHSimSubsystem>();
	if (Sim)
	{
		Sim->OnPhaseChanged.AddDynamic(this, &UIHAudioDirector::HandlePhaseChanged);
		Sim->OnStepped.AddDynamic(this, &UIHAudioDirector::HandleStepped);
	}
	Beds.SetNum(BedCount);
}

void UIHAudioDirector::Deinitialize()
{
	if (Sim)
	{
		Sim->OnPhaseChanged.RemoveDynamic(this, &UIHAudioDirector::HandlePhaseChanged);
		Sim->OnStepped.RemoveDynamic(this, &UIHAudioDirector::HandleStepped);
	}
	if (UIHCinematicsSubsystem* C = Cine.Get())
	{
		C->OnSkipCue.RemoveDynamic(this, &UIHAudioDirector::HandleSkipCue);
		C->OnSceneCue.RemoveDynamic(this, &UIHAudioDirector::HandleSceneCue);
	}
	Cine = nullptr;
	StopAll(); // also unbinds the sky's OnLightningStrike
	Loaded.Reset();
	Set = nullptr;
	Super::Deinitialize();
}

TStatId UIHAudioDirector::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UIHAudioDirector, STATGROUP_Tickables);
}

bool UIHAudioDirector::IsTickable() const
{
	return !IsTemplate() && Sim != nullptr;
}

UWorld* UIHAudioDirector::GetTickableGameObjectWorld() const
{
	return GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
}

const UIHAudioSet* UIHAudioDirector::GetSet()
{
	if (!Set && !bSetFailed)
	{
		const UIHSettings* S = UIHSettings::Get();
		if (!S || S->AudioSet.IsNull())
		{
			// Nothing will play: say so once, so a silent build explains itself.
			bSetFailed = true;
			UE_LOG(LogIHAudio, Warning, TEXT("IH_AUDIO no AudioSet in [/Script/ItsHistorySim.IHSettings] (DefaultGame.ini): no music, ambience or time-skip sound."));
		}
		else
		{
			Set = S->AudioSet.LoadSynchronous();
			if (!Set)
			{
				// Don't retry every frame; say so once.
				bSetFailed = true;
				UE_LOG(LogIHAudio, Warning, TEXT("IH_AUDIO AudioSet %s did not load (not cooked or not imported): no music or ambience."), *S->AudioSet.ToString());
			}
		}
	}
	return Set;
}

USoundBase* UIHAudioDirector::LoadSound(const TSoftObjectPtr<USoundBase>& Ptr)
{
	if (Ptr.IsNull()) return nullptr;
	const FSoftObjectPath Path = Ptr.ToSoftObjectPath();
	if (TObjectPtr<USoundBase>* Hit = Loaded.Find(Path)) return *Hit;
	USoundBase* Sound = Ptr.LoadSynchronous();
	Loaded.Add(Path, Sound); // a miss is cached too, so a bad path isn't retried every frame
	return Sound;
}

USoundBase* UIHAudioDirector::EventSound(FName Event)
{
	const UIHAudioSet* S = GetSet();
	if (!S) return nullptr;
	const TSoftObjectPtr<USoundBase>* Ptr = S->Events.Find(Event);
	return Ptr ? LoadSound(*Ptr) : nullptr;
}

USoundBase* UIHAudioDirector::BedSound(int32 Bed)
{
	const UIHAudioSet* S = GetSet();
	if (!S) return nullptr;
	switch (Bed)
	{
	case StageMusic:
	{
		if (!bHasMusicStage) return nullptr;
		const TSoftObjectPtr<USoundBase>* Ptr = S->StageMusic.Find(MusicStage);
		return Ptr ? LoadSound(*Ptr) : nullptr;
	}
	case TimeSkipMusic: return LoadSound(S->TimeSkipMusic);
	case ThrivingDay: return LoadSound(S->AmbienceDay);
	case ThrivingNight: return LoadSound(S->AmbienceNight);
	case DecayedDay: return EventSound(TEXT("Amb.Decayed.Day"));
	case DecayedNight: return EventSound(TEXT("Amb.Decayed.Night"));
	case RainLight: return EventSound(TEXT("WX_Rain_Light"));
	case RainHeavy: return EventSound(TEXT("WX_Rain_Heavy"));
	case Wind: return EventSound(TEXT("WX_Wind"));
	case Drips: return EventSound(TEXT("WX_Drips"));
	case Snow: return EventSound(TEXT("WX_Snow"));
	case RainRoof: return EventSound(TEXT("WX_Rain_Roof"));
	case WindHouse: return EventSound(TEXT("WX_Wind_House"));
	default: return nullptr;
	}
}

void UIHAudioDirector::StopAll()
{
	for (TObjectPtr<UAudioComponent>& C : Beds)
	{
		if (IsValid(C)) C->Stop();
		C = nullptr;
	}
	if (IsValid(OutgoingMusic)) OutgoingMusic->Stop();
	if (IsValid(Years)) Years->Stop();
	Years = nullptr;
	PendingThunder.Reset();
	StopVehicles();
	InteriorBoxes.Reset(); // the next world's interiors are gathered afresh
	PlayerBody = nullptr;
	InteriorRefresh = 0.f;
	IndoorCheck = 0.f;
	bPawnInside = false;
	Indoors = 0.f;
	if (AIHLightingAtmosphere* A = Atmo.Get()) A->OnLightningStrike.RemoveDynamic(this, &UIHAudioDirector::HandleLightningStrike);
	Atmo = nullptr;
	AtmoRetry = 0.f;
	YearsLeft = 0.f;
	bYearsFading = false;
	OutgoingMusic = nullptr;
	for (float& G : Gains) G = 0.f;
	OutgoingGain = 0.f;
}

void UIHAudioDirector::EnsureWorld()
{
	UWorld* World = GetTickableGameObjectWorld();
	if (BedWorld.Get() != World)
	{
		// Components belong to a world: a map change starts the beds afresh.
		StopAll();
		BedWorld = World;
		BindCinematics(World);
	}
	else if (World && !Cine.IsValid())
	{
		// The world's subsystems weren't there yet (or the cinematic was torn down): try again.
		BindCinematics(World);
	}
	if (Beds.Num() != BedCount) Beds.SetNum(BedCount);
}

void UIHAudioDirector::BindCinematics(UWorld* World)
{
	if (UIHCinematicsSubsystem* Old = Cine.Get())
	{
		Old->OnSkipCue.RemoveDynamic(this, &UIHAudioDirector::HandleSkipCue);
		Old->OnSceneCue.RemoveDynamic(this, &UIHAudioDirector::HandleSceneCue);
	}
	Cine = World ? World->GetSubsystem<UIHCinematicsSubsystem>() : nullptr;
	if (UIHCinematicsSubsystem* New = Cine.Get())
	{
		New->OnSkipCue.AddUniqueDynamic(this, &UIHAudioDirector::HandleSkipCue);
		New->OnSceneCue.AddUniqueDynamic(this, &UIHAudioDirector::HandleSceneCue);
	}
}

UIHCinematicsSubsystem* UIHAudioDirector::GetCinematics() const
{
	return Cine.Get();
}

void UIHAudioDirector::PlayOneShot(FName Event, float Pitch, float Volume)
{
	UWorld* World = BedWorld.Get();
	if (!World) return;
	if (USoundBase* Sound = EventSound(Event))
	{
		UGameplayStatics::PlaySound2D(World, Sound, Volume, Pitch);
	}
}

void UIHAudioDirector::UpdateWeather(float DeltaTime, iha::WeatherInput& Out)
{
	// Thunder on its way plays only while the street is heard (not over the
	// death beat or the time-skip).
	const EIHPhase Phase = Sim ? Sim->GetPhase() : EIHPhase::Boot;
	const bool bStreet = Phase == EIHPhase::Living || Phase == EIHPhase::Reborn;
	if (!bStreet) PendingThunder.Reset();
	for (int32 I = PendingThunder.Num() - 1; I >= 0; --I)
	{
		PendingThunder[I].Seconds -= DeltaTime;
		if (PendingThunder[I].Seconds <= 0.f)
		{
			PlayOneShot(PendingThunder[I].Event, 1.f, PendingThunder[I].Gain * BedVolume * DuckStreetGain * float(iha::indoorStreetGain(Indoors)));
			PendingThunder.RemoveAtSwap(I);
		}
	}
	// Find the sky once a second until found (an actor iterator), then keep it
	// and hear its strikes (OnLightningStrike: exactly one per strike).
	if (!Atmo.IsValid())
	{
		AtmoRetry -= DeltaTime;
		if (AtmoRetry <= 0.f)
		{
			AtmoRetry = 1.f;
			if (AIHLightingAtmosphere* A = AIHLightingAtmosphere::Get(BedWorld.Get()))
			{
				Atmo = A;
				A->OnLightningStrike.AddUniqueDynamic(this, &UIHAudioDirector::HandleLightningStrike);
			}
		}
	}
	const AIHLightingAtmosphere* A = Atmo.Get();
	if (!A) return; // no lighting in this world: fair weather
	const FIHLightState& L = A->GetLightState();
	Out.rain = L.Rain;
	Out.snow = L.Snow;
	Out.wind = L.Wind;
	Out.wet = L.Wet;
	Out.lightning = L.Lightning;
}

void UIHAudioDirector::HandleLightningStrike(float Strength)
{
	if (!Sim) return;
	const EIHPhase Phase = Sim->GetPhase();
	if (Phase != EIHPhase::Living && Phase != EIHPhase::Reborn) return;
	if (PendingThunder.Num() >= 4) return;
	const AIHLightingAtmosphere* A = Atmo.Get();
	const double Storm = A ? double(A->GetLightState().Lightning) : double(Strength);
	const iha::Thunder T = iha::thunderForStrike(uint32(Sim->GetSeed()), Strikes++, Storm);
	const FName Event(*FString::Printf(TEXT("WX_Thunder_%s_%02d"), T.isNear ? TEXT("Near") : TEXT("Far"), T.variation));
	// A stronger flash is a bigger strike: up to 1.0, never below 0.6 of the distance gain.
	const float Gain = float(T.gain) * FMath::Lerp(0.6f, 1.f, FMath::Clamp(Strength, 0.f, 1.f));
	PendingThunder.Add({ float(T.delaySeconds), Event, Gain });
}

void UIHAudioDirector::HandleSceneCue(FName Cue, int32 Arg)
{
	EnsureWorld();
	if (!BedWorld.IsValid()) return;
	const iha::SceneAction A = iha::sceneCueAction(TCHAR_TO_ANSI(*Cue.ToString()));
	switch (A)
	{
	case iha::SceneAction::DeathSettle:
		LastDeath = iha::deathKindFromSceneArg(Arg);
		if (!bDeathSettled) PlayOneShot(TEXT("Death.Settle"));
		bDeathSettled = true;
		DeathWait = 0.f;
		break;
	case iha::SceneAction::Release:
		PlayOneShot(TEXT("Death.Release"));
		break;
	case iha::SceneAction::BirthMotif:
		PlayBirthMotif(Arg == 1);
		break;
	case iha::SceneAction::Breath:
		PlayOneShot(TEXT("Birth.Breath"));
		break;
	case iha::SceneAction::Face:
		// Arg is the person's sim id: count the faces instead, a step up for each.
		PlayOneShot(TEXT("Birth.Face"), float(iha::facePitch(FacesHeard++)));
		break;
	case iha::SceneAction::Echo:
		PlayOneShot(TEXT("Birth.Echo"));
		break;
	case iha::SceneAction::MilestoneCue:
		PlayOneShot(FName(iha::milestoneEvent(TCHAR_TO_ANSI(*Cue.ToString()))));
		break;
	default:
		break;
	}
	const iha::SceneDuck Next = iha::sceneDuckAfter(A, Duck);
	if (Next.music != Duck.music || Next.street != Duck.street)
	{
		DuckMusicSeconds = float(A == iha::SceneAction::MusicStop ? iha::kSceneMusicStopSeconds : iha::kSceneDuckSeconds);
		Duck = Next;
	}
}

void UIHAudioDirector::PlayBirthMotif(bool bLoop)
{
	// Skip.Loop already carries the loop's motif (reversed head, then the
	// palindrome): never both. Otherwise this is the landing.
	LandWait = 0.f;
	FacesHeard = 0;
	if (bLandPlayed) return;
	bLandPlayed = true;
	const int32 LifeIndex = Sim ? FMath::Max(Sim->GetPlayerLife().LifeNumber - 1, 0) : 0;
	PlayOneShot(FName(iha::birthMotifEvent(LastDeath, bLoop)), float(iha::motifPitchForLife(LifeIndex)));
}

void UIHAudioDirector::UpdateIndoors(float DeltaTime)
{
	// The player is inside when their character says so (hidden in a building)
	// or stands within a dressed interior's box. Checked 4 times a second; the
	// interiors are gathered every 5 s (they're re-dressed, not moved). The
	// player's pawn is the camera, so their body is the AIHCharacter whose sim
	// id is the player's person (found again when the life changes).
	UWorld* World = BedWorld.Get();
	IndoorCheck -= DeltaTime;
	InteriorRefresh -= DeltaTime;
	if (World && InteriorRefresh <= 0.f)
	{
		InteriorRefresh = 5.f;
		InteriorBoxes.Reset();
		for (TActorIterator<AIHInteriorActor> It(World); It; ++It)
		{
			const FBox Box = It->GetComponentsBoundingBox(/*bNonColliding*/ true);
			if (Box.IsValid) InteriorBoxes.Add(Box);
		}
	}
	if (World && IndoorCheck <= 0.f)
	{
		IndoorCheck = 0.25f;
		bPawnInside = false;
		const int32 PersonId = Sim ? Sim->GetPlayerLife().Person : -1;
		const AIHCharacter* Me = PlayerBody.Get();
		if (PersonId >= 0 && (!Me || Me->GetSimId() != PersonId))
		{
			Me = nullptr;
			for (TActorIterator<AIHCharacter> It(World); It; ++It)
			{
				if (It->GetSimId() == PersonId) { Me = *It; break; }
			}
			PlayerBody = Me;
		}
		if (PersonId >= 0 && Me)
		{
			bPawnInside = Me->IsIndoors();
			const FVector P = Me->GetActorLocation();
			for (const FBox& B : InteriorBoxes)
			{
				if (bPawnInside) break;
				// Inside the walls (a little in from the box), between the floor and well above it.
				bPawnInside = P.X > B.Min.X + 20.0 && P.X < B.Max.X - 20.0 && P.Y > B.Min.Y + 20.0 && P.Y < B.Max.Y - 20.0
					&& P.Z > B.Min.Z - 100.0 && P.Z < B.Max.Z + 300.0;
			}
		}
	}
	// Through a doorway in about a second.
	Indoors = float(iha::approach(Indoors, bPawnInside ? 1.0 : 0.0, DeltaTime, 0.8));
}

void UIHAudioDirector::UpdateScenes(float DeltaTime, EIHPhase Phase)
{
	// The death scene never sent death.settle: the stinger plays anyway.
	if (DeathWait > 0.f)
	{
		DeathWait -= DeltaTime;
		if (DeathWait <= 0.f && Phase == EIHPhase::Dying && !bDeathSettled)
		{
			PlayOneShot(TEXT("Death.Settle"));
			bDeathSettled = true;
		}
	}
	// Reborn with no birth motif after the wait: land, unless the skip's
	// descent is still running (then skip.land, or Living, lands it).
	const UIHCinematicsSubsystem* Cin = GetCinematics();
	if (LandWait > 0.f)
	{
		LandWait -= DeltaTime;
		if (LandWait <= 0.f && Phase == EIHPhase::Reborn && !bLandPlayed)
		{
			if (Cin && Cin->IsPlaying())
			{
				LandWait = 0.25f; // look again shortly
			}
			else
			{
				PlayOneShot(TEXT("Skip.Land"));
				bLandPlayed = true;
			}
		}
	}
	// A milestone cut short (no milestone.out): lift the dip once no scene plays.
	if (Phase == EIHPhase::Living && (Duck.music < 1.0 || Duck.street < 1.0) && (!Cin || Cin->GetSceneKind() == EIHSceneKind::None))
	{
		Duck = iha::SceneDuck();
		DuckMusicSeconds = float(iha::kSceneDuckSeconds);
	}
	DuckMusicGain = float(iha::approach(DuckMusicGain, Duck.music, DeltaTime, DuckMusicSeconds));
	DuckStreetGain = float(iha::approach(DuckStreetGain, Duck.street, DeltaTime, iha::kSceneDuckSeconds));
}

void UIHAudioDirector::FadeOutYears(float Seconds)
{
	if (!IsValid(Years) || bYearsFading) return;
	Years->FadeOut(FMath::Max(Seconds, 0.05f), 0.f);
	bYearsFading = true;
}

void UIHAudioDirector::HandleSkipCue(FName Cue, int32 Arg)
{
	EnsureWorld();
	UWorld* World = BedWorld.Get();
	if (!World) return;
	switch (iha::skipCueAction(TCHAR_TO_ANSI(*Cue.ToString())))
	{
	case iha::SkipAction::Lift:
		bLandPlayed = false;
		break;
	case iha::SkipAction::StartYears:
	{
		if (IsValid(Years)) Years->Stop();
		Years = nullptr;
		bYearsFading = false;
		YearsLeft = FMath::Max(Arg, 0) / 1000.f;
		if (USoundBase* Sound = EventSound(TEXT("Skip.Years")))
		{
			Years = UGameplayStatics::CreateSound2D(World, Sound, 1.f, 1.f, 0.f, nullptr, false, false);
			if (Years) Years->Play();
		}
		if (YearsLeft <= iha::kYearsFadeSeconds) FadeOutYears(YearsLeft);
		break;
	}
	case iha::SkipAction::Bell:
		PlayOneShot(TEXT("Skip.Bell"), float(iha::bellPitch(Arg)));
		break;
	case iha::SkipAction::Title:
		PlayOneShot(TEXT("Skip.Title"));
		break;
	case iha::SkipAction::Descend:
		FadeOutYears(1.f);
		break;
	case iha::SkipAction::Land:
		// The birth scene's birth.motif plays the thread in this life's key with
		// the right tail; Skip.Land only if no birth scene comes (see Reborn).
		// A descent that ran past Reborn lands in Living: no birth scene then.
		if (!bLandPlayed && Sim && Sim->GetPhase() == EIHPhase::Living)
		{
			PlayOneShot(TEXT("Skip.Land"));
			bLandPlayed = true;
		}
		break;
	case iha::SkipAction::Loop:
		FadeOutYears(0.5f);
		if (!bLandPlayed) PlayOneShot(TEXT("Skip.Loop"));
		bLandPlayed = true;
		break;
	case iha::SkipAction::None:
	default:
		break;
	}
}

void UIHAudioDirector::RefreshFromSim()
{
	if (!Sim || !Sim->HasRun()) return;
	if (StepsRun != Sim->GetRunNumber())
	{
		StepsRun = Sim->GetRunNumber();
		Steps.reseed(uint32(Sim->GetSeed()) ^ 0xA0D10u);
		Strikes = 0;
		LastDeath = iha::DeathKind::None; // a new run's first life has no tail
	}
	if (!SimReadable(Sim->GetPhase())) return;
	const FIHLifeView Life = Sim->GetPlayerLife();
	Stage = Life.Stage;
	Upkeep = Sim->GetTownUpkeep();
	Population = Life.Population > 0 ? Life.Population : Sim->GetLivingPeople().Num();
}

void UIHAudioDirector::Preload()
{
	// Load the next beds off the hot path: on phase changes, not mid-crossfade.
	if (!GetSet()) return;
	for (int32 B = 0; B < BedCount; ++B) BedSound(B);
	if (const TSoftObjectPtr<USoundBase>* Next = Set->StageMusic.Find(Stage)) LoadSound(*Next);
}

void UIHAudioDirector::HandlePhaseChanged(EIHPhase NewPhase, EIHPhase OldPhase)
{
	RefreshFromSim();
	Preload();
	EnsureWorld();
	UIHCinematicsSubsystem* C = GetCinematics();
	if (NewPhase == EIHPhase::TimeSkip)
	{
		bLandPlayed = false;
		// No cinematic in this world: the old all-in-one time-skip stinger.
		if (!C) PlayOneShot(TEXT("Skip.Fallback"));
	}
	else if (NewPhase == EIHPhase::Reborn)
	{
		// The birth scene's birth.motif lands the rebirth. Without a cinematic
		// land now; with one, give the scene a moment to start (UpdateScenes).
		if (!bLandPlayed)
		{
			if (!C)
			{
				PlayOneShot(TEXT("Skip.Land"));
				bLandPlayed = true;
			}
			else
			{
				LandWait = float(iha::kLandWaitSeconds);
			}
		}
	}
	else if (NewPhase == EIHPhase::Dying)
	{
		// The next birth's tail (the life that just ended: the sim has already
		// moved the player on, so GetPlayerLife() would say None). death.settle carries the same kind.
		LastDeath = iha::deathKindFromSceneArg(int32(Sim ? Sim->GetLastLife().DeathKind : EIHDeathKind::None));
		if (!bDeathSettled)
		{
			if (!C)
			{
				PlayOneShot(TEXT("Death.Settle"));
				bDeathSettled = true;
			}
			else
			{
				DeathWait = 0.5f; // the death scene's cue normally arrives at once
			}
		}
	}
	if (NewPhase != EIHPhase::Dying)
	{
		bDeathSettled = false;
		DeathWait = 0.f;
		// A new phase starts from full beds (the time-skip's own mix silences the street).
		Duck = iha::SceneDuck();
		DuckMusicSeconds = float(iha::kSceneDuckSeconds);
	}
	if (NewPhase != EIHPhase::Reborn) LandWait = 0.f;
	if (NewPhase == EIHPhase::Living && OldPhase == EIHPhase::Reborn && !bLandPlayed && !(C && C->IsPlaying()))
	{
		// Reborn ended with no birth motif and no descent still running: land now.
		PlayOneShot(TEXT("Skip.Land"));
		bLandPlayed = true;
	}
	if (NewPhase == EIHPhase::Living || NewPhase == EIHPhase::Boot || NewPhase == EIHPhase::Ended)
	{
		FadeOutYears(1.f);
	}
}

void UIHAudioDirector::HandleStepped()
{
	RefreshFromSim();
}

void UIHAudioDirector::UpdateStageMusic(float DeltaTime)
{
	// A new stage hands over: the playing piece fades out on its own while the
	// next one fades in from silence.
	const EIHPhase Phase = Sim->GetPhase();
	const bool bLiving = Phase == EIHPhase::Living;
	if (bLiving && (!bHasMusicStage || Stage != MusicStage))
	{
		if (OutgoingMusic) OutgoingMusic->Stop();
		OutgoingMusic = Beds[StageMusic];
		OutgoingGain = Gains[StageMusic];
		Beds[StageMusic] = nullptr;
		Gains[StageMusic] = 0.f;
		MusicStage = Stage;
		bHasMusicStage = true;
	}
	if (OutgoingMusic)
	{
		OutgoingGain = float(iha::approach(OutgoingGain, 0.0, DeltaTime, iha::kStageCrossfadeSeconds));
		if (OutgoingGain <= kSilent)
		{
			OutgoingMusic->Stop();
			OutgoingMusic = nullptr;
		}
		else
		{
			OutgoingMusic->SetVolumeMultiplier(OutgoingGain * BedVolume);
		}
	}
}

void UIHAudioDirector::Tick(float DeltaTime)
{
	EnsureWorld();
	UWorld* World = BedWorld.Get();
	if (!World || !Sim || !GetSet()) return;

	const EIHPhase Phase = Sim->GetPhase();
	if (SimReadable(Phase))
	{
		Hour = Sim->GetDate().Hour;
	}
	if (IsValid(Years))
	{
		YearsLeft -= DeltaTime;
		if (YearsLeft <= iha::kYearsFadeSeconds) FadeOutYears(FMath::Max(YearsLeft, 0.05f));
		if (bYearsFading && !Years->IsPlaying()) Years = nullptr;
	}
	if (CVarAudioLog.GetValueOnGameThread() != 0)
	{
		LogTimer -= DeltaTime;
		if (LogTimer <= 0.f)
		{
			LogTimer = 2.f;
			UE_LOG(LogIHAudio, Log, TEXT("IH_AUDIO %s"), *GetDebugString());
		}
	}
	UpdateStageMusic(DeltaTime);

	iha::DirectorInput In;
	In.phase = ToLib(Phase);
	In.stage = ToLib(Stage);
	In.hour = Hour;
	In.townUpkeep = Upkeep;
	In.population = Population;
	In.paused = Sim->GetSpeed() == EIHSpeed::Paused;
	UpdateWeather(DeltaTime, In.weather);
	UpdateScenes(DeltaTime, Phase);
	UpdateIndoors(DeltaTime);
	In.indoors = Indoors;
	UpdateVehicles(DeltaTime, Phase == EIHPhase::Living || Phase == EIHPhase::Reborn);
	const iha::BedMix Mix = iha::bedMix(In);
	const double M = DuckMusicGain, St = DuckStreetGain;
	const double Targets[BedCount] = {
		Mix.stageMusic * M, Mix.timeSkipMusic, Mix.thrivingDay * St, Mix.thrivingNight * St, Mix.decayedDay * St, Mix.decayedNight * St,
		Mix.rainLight * St, Mix.rainHeavy * St, Mix.wind * St, Mix.drips * St, Mix.snow * St,
		Mix.rainRoof * St, Mix.windHouse * St
	};

	for (int32 B = 0; B < BedCount; ++B)
	{
		// Stage music fades in over the hand-over time, everything else over the bed fade.
		// A scene's dip or stop moves at the scene's pace instead.
		double Seconds = B == StageMusic ? iha::kStageCrossfadeSeconds : iha::kBedFadeSeconds;
		if (B == StageMusic && Duck.music < 1.0) Seconds = DuckMusicSeconds;
		Gains[B] = float(iha::approach(Gains[B], Targets[B], DeltaTime, Seconds));
		const float Volume = Gains[B] * BedVolume;
		TObjectPtr<UAudioComponent>& Comp = Beds[B];
		if (Volume <= kSilent)
		{
			if (Comp)
			{
				Comp->Stop();
				Comp = nullptr;
			}
			continue;
		}
		if (!Comp)
		{
			USoundBase* Sound = BedSound(B);
			if (!Sound) continue;
			Comp = UGameplayStatics::CreateSound2D(World, Sound, Volume, 1.f, 0.f, nullptr,
				/*bPersistAcrossLevelTransition*/ false, /*bAutoDestroy*/ false);
			if (!Comp) continue;
			Comp->Play();
		}
		else
		{
			Comp->SetVolumeMultiplier(Volume);
		}
	}
}

void UIHAudioDirector::PlayFootstep(FName Surface, FVector Location, float Volume)
{
	UWorld* World = GetTickableGameObjectWorld();
	if (!World) return;
	const iha::Surface S = iha::surfaceFromName(TCHAR_TO_ANSI(*Surface.ToString()));
	const int32 Variation = Steps.next(S);
	const FName Event(*FString::Printf(TEXT("Footstep.%s.%d"), ANSI_TO_TCHAR(iha::surfaceName(S)), Variation));
	if (USoundBase* Sound = EventSound(Event))
	{
		UGameplayStatics::PlaySoundAtLocation(World, Sound, Location, FMath::Clamp(Volume, 0.f, 2.f));
	}
}

void UIHAudioDirector::PlayUISound(FName Event)
{
	UWorld* World = GetTickableGameObjectWorld();
	if (!World) return;
	if (USoundBase* Sound = EventSound(Event))
	{
		UGameplayStatics::PlaySound2D(World, Sound);
	}
}

FString UIHAudioDirector::GetDebugString() const
{
	static const TCHAR* Names[BedCount] = {
		TEXT("music"), TEXT("skip"), TEXT("day"), TEXT("night"), TEXT("worn day"), TEXT("worn night"),
		TEXT("rain"), TEXT("downpour"), TEXT("wind"), TEXT("drips"), TEXT("snow"), TEXT("roof"), TEXT("house wind")
	};
	FString Out = FString::Printf(TEXT("stage %d hour %.1f upkeep %.2f pop %d |"),
		int32(MusicStage), Hour, Upkeep, Population);
	for (int32 B = 0; B < BedCount; ++B)
	{
		Out += FString::Printf(TEXT(" %s %.2f%s"), Names[B], Gains[B], Beds.IsValidIndex(B) && Beds[B] ? TEXT("*") : TEXT(""));
	}
	if (OutgoingMusic) Out += FString::Printf(TEXT(" | out %.2f"), OutgoingGain);
	Out += FString::Printf(TEXT(" | strikes %d thunder %d | vehicles %d"), Strikes, PendingThunder.Num(), Vehicles.Num());
	Out += FString::Printf(TEXT(" | indoors %.2f"), Indoors);
	Out += FString::Printf(TEXT(" | duck music %.2f street %.2f last death %d settled %s"),
		DuckMusicGain, DuckStreetGain, int32(LastDeath), bDeathSettled ? TEXT("yes") : TEXT("no"));
	Out += FString::Printf(TEXT(" | cine %s years %s %.1fs land %s"),
		Cine.IsValid() ? TEXT("yes") : TEXT("no"), Years ? TEXT("on") : TEXT("off"), YearsLeft, bLandPlayed ? TEXT("yes") : TEXT("no"));
	return Out;
}
