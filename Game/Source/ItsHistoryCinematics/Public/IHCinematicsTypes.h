// IT'S HISTORY - a game by Apoth/TP. Cinematics studio (CIN-01): what the
// time-skip sequence publishes every frame, for UI, Audio, VFX and World.
#pragma once

#include "CoreMinimal.h"
#include "IHCinematicsTypes.generated.h"

// ihcine::Beat, same order.
UENUM(BlueprintType)
enum class EIHSkipBeat : uint8
{
	Lift,      // the camera rises from where the life ended
	Years,     // the counter rolls, seasons race, buildings wear, headlines
	Title,     // "N years later" over the town as it is now
	Descend,   // down to the house the new life is born into
	Loop,      // a causal loop: no years pass, an Echo pulse where the life ended
	Epilogue,  // nobody left to be born as: pull back and fade out
	Done
};

UENUM(BlueprintType)
enum class EIHSkipKind : uint8
{
	Gap,     // an ordinary rebirth, 2-80 years later
	Loop,    // a causal loop (Your Own Father ...): the gap is skipped
	RunEnd   // the run is over
};

USTRUCT(BlueprintType)
struct ITSHISTORYCINEMATICS_API FIHSkipFrame
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") EIHSkipKind Kind = EIHSkipKind::Gap;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") EIHSkipBeat Beat = EIHSkipBeat::Lift;
	// Seconds into the plan (0 while the sim is still resolving the gap).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float Time = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float Duration = 0.f;
	// 0..1 through the current beat, and through the whole sequence.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float BeatAlpha = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float SequenceAlpha = 0.f;
	// 0..1 through the gap's years only: 0 in the lift, 1 from the title on.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float YearsProgress = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") int32 GapYears = 0;
	// What the year counter reads now (show it with the sim's year prefix).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") int32 YearShown = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") int32 PopulationShown = 0;
	// 0..4 wrapping: 0 spring, 1 summer, 2 autumn, 3 winter. Already capped
	// (at most 12 years of seasons), and it lands on the birth's season.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float SeasonPhase = 0.f;
	// Grade weights, summing to 1: the old life's grade, Echo, the new life's grade.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float OldGradeWeight = 1.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float EchoWeight = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float NewGradeWeight = 0.f;
	// 0 picture .. 1 black (already applied to the camera manager).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float Fade = 0.f;
	// Letterbox bars (0..1) carried from the death scene, easing out over the first 1.5 s of the lift.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float Letterbox = 0.f;
	// The headline card on screen: index into FIHTimeSkipView::Headlines, or -1.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") int32 HeadlineIndex = -1;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") int32 HeadlineFact = -1;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float HeadlineAlpha = 0.f;
	// "N years later" (or the run-end line) should be on screen.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") bool bTitleVisible = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") FVector CameraLocation = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") FVector CameraTarget = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float CameraFov = 40.f;
};

// Which scene (other than the time-skip) is playing.
UENUM(BlueprintType)
enum class EIHSceneKind : uint8
{
	None,
	Death,      // the Dying beat (CIN-02)
	Birth,      // the first look at the new family, in Reborn (CIN-03)
	Milestone   // a short composed moment when a life milestone fires (CIN-04)
};

// One frame of a death, birth or milestone scene, for UI (letterbox bars, the
// milestone line), World (Echo accent), VFX and Audio. The camera, its depth of
// field, saturation, vignette, exposure, fade and world time dilation are
// already applied by the cinematics subsystem.
USTRUCT(BlueprintType)
struct ITSHISTORYCINEMATICS_API FIHSceneFrame
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") EIHSceneKind Kind = EIHSceneKind::None;
	// The beat's name: death settle/linger/release, birth approach/first_look/faces/handoff,
	// milestone ease_in/hold/ease_out; "done" on the last frame.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") FName Beat;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float Time = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float Duration = 0.f;
	// 0..1 bar weight: UI draws the letterbox bars.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float Letterbox = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float Saturation = 1.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float Vignette = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float Fade = 0.f;
	// 0..1 Echo amber accent (past-life home, your blood, a loop, an omen milestone).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float Echo = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") float WorldTimeScale = 1.f;
	// Birth: the person framed now (sim id, -1 none) and per-person Echo highlight (sim id -> 0..1).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") int32 FacePerson = -1;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") TMap<int32, float> EchoHighlight;
	// Milestone: its id (beats.json) and whether UI should show Narrative's line now.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") FName MilestoneId;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Cinematics") bool bShowText = false;
};
