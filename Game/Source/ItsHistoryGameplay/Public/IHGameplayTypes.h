// IT'S HISTORY - a game by Apoth/TP. Gameplay studio.
// Blueprint-facing values the gameplay layer publishes. UI owns every widget;
// these are what it draws (COL-08).
#pragma once

#include "CoreMinimal.h"
#include "IHTypes.h"

#include "IHGameplayTypes.generated.h"

// Same order as ihg::Need and ih::ui::NeedKind.
UENUM(BlueprintType)
enum class EIHGplNeed : uint8 { Hunger, Energy, Hygiene, Social, Fun, Purpose };

UENUM(BlueprintType)
enum class EIHMoodBand : uint8 { Miserable, Low, Okay, Good, Glowing };

// How the character goes about school or work this season (ihg::Stance).
UENUM(BlueprintType)
enum class EIHStance : uint8 { HeadDown, Shine, MakeFriends, Coast, Skip };

// What time speed cares about (ihg::Activity, ih::ui::Activity).
UENUM(BlueprintType)
enum class EIHActivityKind : uint8 { Awake, Asleep, Working };

UENUM(BlueprintType)
enum class EIHObligation : uint8 { None, School, Work };

UENUM(BlueprintType)
enum class EIHDareTier : uint8 { Thrill, Reckless, Deadly };

// How strongly the world hints at a Sign (ihg::SignBand, same order). None:
// progress below signs.signsFrom. Faint: intensity below signs.strongFrom (0.5).
// Strong: up to 1. Peak: the sim says the omen is met.
UENUM(BlueprintType)
enum class EIHSignBand : uint8 { None, Faint, Strong, Peak };

USTRUCT(BlueprintType)
struct ITSHISTORYGAMEPLAY_API FIHMoodletView
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FName Id;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FText Label;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float Value = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float HoursLeft = 0.f;
};

USTRUCT(BlueprintType)
struct ITSHISTORYGAMEPLAY_API FIHMoodView
{
	GENERATED_BODY()
	// Six values 0..1 in EIHGplNeed order (feed the UI's NeedsInput as is).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") TArray<float> Needs;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") TArray<bool> Critical;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float Mood = 0.f; // -1..1
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") EIHMoodBand Band = EIHMoodBand::Okay;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float Modifier = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") EIHGplNeed MostUrgent = EIHGplNeed::Hunger;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") TArray<FIHMoodletView> Moodlets;
};

USTRUCT(BlueprintType)
struct ITSHISTORYGAMEPLAY_API FIHActivityView
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FName Id;          // ActivityDef id, or the obligation
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FText Label;
	// home, school, work, diner, park, cemetery, anywhere: where the town director walks the character.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FName Place;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") EIHActivityKind Kind = EIHActivityKind::Awake;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") bool bFromAutopilot = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float HoursLeft = 0.f;
};

USTRUCT(BlueprintType)
struct ITSHISTORYGAMEPLAY_API FIHPacingView
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") EIHSpeed DirectorSpeed = EIHSpeed::Normal;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") bool bPlayerOverride = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") bool bOfferSkip = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FText SkipTo;       // "School", "Bedtime"
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") bool bOfferLiveOut = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") bool bSkipping = false;
	// SkipToNextMilestone (demo hook, GPL-06) is running: Ultra until the next milestone fires.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") bool bSkippingToMilestone = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") bool bLoopDay = false; // a causal-loop day: no faster than Normal
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float ClockHour = 5.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") int32 PlayedDay = 0;
	// Brief cards (GPL-04): the pace preset is under pacing.brief.belowHoursPerLife (the sim's
	// Demo). No stance picker or beat cards; the dawn card is a toast (FIHSeasonSummary::bBrief);
	// a milestone card holds the clock for MilestoneSeconds, then the clock goes on by itself.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") bool bBriefCards = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float MilestoneSeconds = 20.f;
	// Real hours a full life takes at this preset (Brisk 12, Standard 18, Unhurried 24, Demo 0.625).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float PresetHoursPerLife = 18.f;
};

USTRUCT(BlueprintType)
struct ITSHISTORYGAMEPLAY_API FIHObligationView
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") EIHObligation Kind = EIHObligation::None;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float StartHour = 0.f; // clock face
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float EndHour = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") bool bStanceChosen = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") EIHStance Stance = EIHStance::HeadDown;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FString JobTitle;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") int32 Level = 1;
};

USTRUCT(BlueprintType)
struct ITSHISTORYGAMEPLAY_API FIHDareView
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FName Id;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FText Label;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FName Place;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") EIHDareTier Tier = EIHDareTier::Thrill;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") bool bAvailable = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FText Reason;
	// Shown before the player commits. Deadly = the sim's own chance.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float DeathChance = 0.f;
	// Risky (sim) dares: days and played days (seasons) until the sim allows another risk.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") int32 CooldownDaysLeft = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") int32 CooldownSeasonsLeft = 0;
};

USTRUCT(BlueprintType)
struct ITSHISTORYGAMEPLAY_API FIHHabitView
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FName Id;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FText Label;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") bool bOn = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") bool bAllowed = true; // old enough
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float HealthPerSeason = 0.f;
};

// Closes each played day (season): the dawn card's numbers.
USTRUCT(BlueprintType)
struct ITSHISTORYGAMEPLAY_API FIHSeasonSummary
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") int32 PlayedDay = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") EIHObligation Obligation = EIHObligation::None;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float Performance = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FString Grade;           // school: "A".."F"
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float EducationMultiplier = 1.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FName CareerOutcome;     // none, promoted, demoted, let_go
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FString JobTitle;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float HealthDelta = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float HealthScore = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float IllnessMultiplier = 1.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float MiserableShare = 0.f;
	// True when the sim applied it (its hook exists); false = shown only.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") bool bSimAppliedEducation = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") bool bSimAppliedHealth = false;
	// Brief cards (Demo preset, GPL-04): show this as a toast, not a dawn card.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") bool bBrief = false;
	// The season the life was born in (or a save was loaded in): only partly lived, no dawn card (QA-28).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") bool bPartial = false;
};

// One choice on a beat card (Narrative, Data/Narrative/beats.json).
USTRUCT(BlueprintType)
struct ITSHISTORYGAMEPLAY_API FIHBeatChoiceView
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FText Label;
	// Shown after the player picks it.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FText Result;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float Performance = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FName Moodlet;
};

// Today's beat card at school or work: one a played day, dealt by the gameplay rng.
USTRUCT(BlueprintType)
struct ITSHISTORYGAMEPLAY_API FIHBeatView
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") bool bValid = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FName Id;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FString Deck;
	// The card header from Narrative's deck ("In retirement", "At home"); empty = "At <Deck>".
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FText Kicker;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FText Text;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") TArray<FIHBeatChoiceView> Choices;
};


// One of this life's omens, as the world hints at it (GPL-05). The omens and
// "met" are the sim's (ih::Soul::omens); progress and intensity come from
// Libs/Gameplay Omens.h. The world hints whether or not the player has read
// the Almanac: bRead only says whether the Notebook may show what the Sign is.
USTRUCT(BlueprintType)
struct ITSHISTORYGAMEPLAY_API FIHSignView
{
	GENERATED_BODY()
	// OmenDef::id ("beloved") and OmenDef::kind ("friends") from the sim's omen pool.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FName Id;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FName Kind;
	// OmenDef::param: how many friends, children, diaries, years (0 for yes/no kinds).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") int32 Param = 0;
	// 0..1 towards the omen; 1 once met.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float Progress = 0.f;
	// 0..1, how strongly the world hints (0 below signs.signsFrom, 1 when met). Audio and set dressing cue on this.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") float Intensity = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") EIHSignBand Band = EIHSignBand::None;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") bool bMet = false;
	// The player's current self has read this Sign in the Almanac at the town hall.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") bool bRead = false;
	// The Almanac's line for this Sign (OmenDef::text); empty until bRead, so
	// the Almanac stays the one way to learn it.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FText AlmanacText;
	// Narrative's in-world hint for this Sign at its band (Faint or Strong), from
	// rare_events.json almanacOmens.<Id>.hints. Picked per life, omen and band
	// (the same line while the band holds); from age signs.hintsFromAge (7),
	// read in the Almanac or not. Empty at None and Peak, and when the bank has no line.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FText HintText;
	// How HintText reaches the player (Narrative's channel: radio, stranger, tv,
	// graffiti...). None when HintText is empty or the line names no channel.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Gameplay") FName HintChannel;
};
