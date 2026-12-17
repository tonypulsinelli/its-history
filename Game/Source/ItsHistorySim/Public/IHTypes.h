// UE-side views of the simulation. Studios (UI, world art, characters, audio)
// read these instead of ih:: types, so they never touch sim memory directly.
// Ids are the sim's ids (vector indices); -1 means none.
#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPtr.h"
#include "IHTypes.generated.h"

UENUM(BlueprintType)
enum class EIHPhase : uint8
{
	Boot,      // no run yet
	Living,    // the player's life is playing; the clock runs
	Dying,     // death beat: the clock is stopped, the death card shows
	TimeSkip,  // the years between lives. The sim runs on a worker: don't read it
	Reborn,    // short beat after a rebirth, before control returns
	Ended      // the run is over (extinction, or nobody to be reborn as)
};

UENUM(BlueprintType)
enum class EIHSpeed : uint8
{
	Paused,
	Normal,
	Fast,
	Faster,
	Ultra   // debug and shots
};

// The sim's pace presets (SimConfig::pacing): real hours for a full life.
UENUM(BlueprintType)
enum class EIHLifePreset : uint8
{
	Brisk,     // about 12 real hours
	Standard,  // about 18 hours
	Unhurried, // about 24 hours
	Demo       // the M1 demo: a whole life in about 38 real minutes (SIM-05; keep last so saved values keep their meaning)
};

UENUM(BlueprintType)
enum class EIHSex : uint8 { Female, Male };

UENUM(BlueprintType)
enum class EIHLifeStage : uint8 { Infant, Child, Adolescent, Adult, Elder };

// Body source for a person's age (ihc::BodyBand, Libs/Characters MetaHuman.h).
// Adult 18+ and Teen 13-17 use MetaHuman bodies; Child 4-12, Toddler 1-3 and
// Baby 0-1 use studio-built bodies on the MetaHuman skeleton.
UENUM(BlueprintType)
enum class EIHBodyBand : uint8 { Baby, Toddler, Child, Teen, Adult };

// A person's look at their current age, resolved from their genes
// (ItsHistoryCharacters module). Valid only when bValid is set.
USTRUCT(BlueprintType)
struct ITSHISTORYSIM_API FIHCharacterLook
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bValid = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") EIHBodyBand BodyBand = EIHBodyBand::Adult;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float HeightCm = 170.f;
	// Total height / head height: about 4 at birth, 7.5 for adults.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float HeadsTall = 7.5f;
	// 0 slight .. 1 heavy; shoulder and hip width 0..1.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float BodyMass = 0.5f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float ShoulderWidth = 0.5f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float HipWidth = 0.5f;
	// 0 upright .. 1 stooped elder.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float Posture = 0.f;
	// Linear colours (converted from the library's sRGB swatches).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FLinearColor Skin = FLinearColor::White;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FLinearColor Hair = FLinearColor::Black;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FLinearColor Eyes = FLinearColor::Black;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float GreyFraction = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float Baldness = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float HairCurl = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float Wrinkles = 0.f;
	// Nearest baked MetaHuman face (stable across runs) for the real character pipeline.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int64 FaceKey = 0;
};

UENUM(BlueprintType)
enum class EIHBuildingKind : uint8 { House, School, TownHall, Cemetery, Workplace };

// The design bible's condition stages (condition 0..100).
UENUM(BlueprintType)
enum class EIHBuildingStage : uint8 { Pristine, Worn, Shabby, Derelict, Ruin, EmptyLot };

UENUM(BlueprintType)
enum class EIHRecordKind : uint8
{
	BirthRecord, DeathRecord, MarriageRecord, Deed, Newspaper, Diary, Letter, DeadLetter, Headstone, Almanac, Will, AdoptionRecord
};

// How a death came about (ih::DeathKind). Suicide = a death the player chose.
UENUM(BlueprintType)
enum class EIHDeathKind : uint8 { None, Illness, OldAge, Childbirth, Accident, Killed, Suicide };

UENUM(BlueprintType)
enum class EIHFocusKind : uint8 { None, Person, Building, Record };

UENUM(BlueprintType)
enum class EIHVerb : uint8
{
	Befriend,
	Insult,
	Flirt,
	Sabotage,        // spread rumors between Target and Target2
	HearStory,       // let the person tell the story they most want to tell
	TellFact,        // talk about Fact (knowledge-gated)
	WriteDiary,      // at home
	ReadRecord,      // Record
	VisitHeadstone,  // Record (a headstone)
	WriteDeadLetter, // at the town hall: a letter to a future self
	TakeMedicine,    // on yourself: cuts illness risk for a while
	TakeRisk         // on yourself: something dangerous (Label says what); the sim rolls whether it kills
};

USTRUCT(BlueprintType)
struct ITSHISTORYSIM_API FIHFocus
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") EIHFocusKind Kind = EIHFocusKind::None;
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") int32 Id = -1;

	bool IsSet() const { return Kind != EIHFocusKind::None && Id >= 0; }
	bool operator==(const FIHFocus& O) const { return Kind == O.Kind && Id == O.Id; }
};

USTRUCT(BlueprintType)
struct ITSHISTORYSIM_API FIHDate
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Year = 0;
	// The calendar as the game shows it ("Year 34"): the era is a blend, not a real date.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString YearLabel;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Week = 0;      // 0..51
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 SimDay = 0;    // days since founding
	// 0..1 through the current sim day (the clock steps one sim day at a time).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float SimDayAlpha = 0.f;
	// The visual day/night cycle spans UIHSettings::VisualDaySimDays sim days
	// (a season by default). DayAlpha is 0..1 through it from 5 AM; DayIndex counts them.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float DayAlpha = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 DayIndex = 0;
	// 0..24, from DayAlpha.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float Hour = 5.f;
};

USTRUCT(BlueprintType)
struct ITSHISTORYSIM_API FIHPersonView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Id = -1;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString FirstName;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString LastName;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") EIHSex Sex = EIHSex::Female;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") EIHLifeStage Stage = EIHLifeStage::Adult;
	// Continuous age (years with fractions) for smooth ageing between stages.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float AgeYears = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bAlive = true;
	// Stable per-person seed from the sim (inherited looks: combine with the parents').
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int64 Seed = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Mother = -1;   // -1 for founders and immigrants
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Father = -1;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") EIHDeathKind DeathKind = EIHDeathKind::None;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 KilledBy = -1;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bIsPlayer = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Home = -1;       // building id
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Workplace = -1;  // building id (school for pupils)
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Partner = -1;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bPregnant = false;
	// The player's character's opinion of this person, and theirs of the player.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float AffinityFromPlayer = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float AffinityToPlayer = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float Familiarity = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float RomanceToPlayer = 0.f;
	// Remembers one of the player's past selves (echo amber).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bRemembersPastSelf = false;
	// A descendant of a past self (echo amber).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bDescendantOfPastSelf = false;
	// Stable 0..1 per person, for appearance variation (skin, hair, clothes).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float AppearanceSeed = 0.f;

	FString FullName() const { return FirstName + TEXT(" ") + LastName; }
};

USTRUCT(BlueprintType)
struct ITSHISTORYSIM_API FIHBuildingView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Id = -1;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") EIHBuildingKind Kind = EIHBuildingKind::House;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString Name;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString OccupantFamily;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float Condition = 100.f; // 0..100, sim truth
	// The single material parameter every building material reads: 0 new .. 1 ruin.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float Wear = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") EIHBuildingStage Stage = EIHBuildingStage::Pristine;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Generation = 0;  // bumps when an empty lot is rebuilt
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bOpen = true;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bPlayerHome = false;
	// A past self lived here, in this same generation of the building (echo amber).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bPastLifeHome = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Residents = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Records = 0;      // legible records kept here
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Headstones = 0;   // cemetery only
	// Stable 0..1 per building, for variation (paint colour, kit variant).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float AppearanceSeed = 0.f;
};

USTRUCT(BlueprintType)
struct ITSHISTORYSIM_API FIHRecordView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Id = -1;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") EIHRecordKind Kind = EIHRecordKind::Diary;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Location = -1;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Subject = -1;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Author = -1;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 YearWritten = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString Title;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString Text;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float Condition = 100.f;
	// About or by one of the player's past selves (echo amber).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bEcho = false;
};

USTRUCT(BlueprintType)
struct ITSHISTORYSIM_API FIHFactView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Id = -1;
	// ih::FactKind as a number (Birth=0 ... Omen=19, Resemblance=20, Adoption=21). See Types.h.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") uint8 Kind = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FName KindName;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Year = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float Significance = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString Text;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bCausedByPlayer = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bInvolvesPlayer = false;
};

USTRUCT(BlueprintType)
struct ITSHISTORYSIM_API FIHNotebookEntryView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Fact = -1;
	// Ink: this life knows it and can talk about it. Pencil: only the player remembers.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bInk = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FName Source;   // Lived, Told, Read, PublicRecord
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString Text;
};

USTRUCT(BlueprintType)
struct ITSHISTORYSIM_API FIHLifeView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Person = -1;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 LifeNumber = 0;   // 1 = first life
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString Name;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") float AgeYears = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") EIHLifeStage Stage = EIHLifeStage::Infant;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 BirthYear = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 ActionsLeft = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Home = -1;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Partner = -1;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Children = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bOpenToRomance = true;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bTryingForChild = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString CauseOfDeath;     // set once dead
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") EIHDeathKind DeathKind = EIHDeathKind::None;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString BirthYearLabel;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString DeathYearLabel;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bOnMedicine = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") TArray<FString> Achievements; // across all lives
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Population = 0;
};

/** One birth the player may choose when all of a life's omens were met (rebirth choice). */
USTRUCT(BlueprintType)
struct ITSHISTORYSIM_API FIHBirthChoiceView
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Mother = -1;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString MotherName;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString FatherName;   // empty if none
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString Family;       // the surname the child is likely to carry
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Home = -1;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString HomeName;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bPastLifeHome = false;  // a roof you lived under before
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bYourBlood = false;     // the mother descends from a past self
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 DueInDays = 0;
};

USTRUCT(BlueprintType)
struct ITSHISTORYSIM_API FIHTimeSkipView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 FromYear = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 ToYear = 0;
	// The calendar's prefix ("Year "), for showing FromYear/ToYear as the game does.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString YearPrefix;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 GapYears = 0;
	// Empty for an ordinary rebirth; the rule id (own_father, ...) for a causal loop.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString CausalRule;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 PopulationBefore = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 PopulationAfter = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Births = 0;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") int32 Deaths = 0;
	// The biggest things that happened in the gap, oldest first.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") TArray<FIHFactView> Headlines;
	// Building condition before the gap, by building id (for wear animation).
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") TMap<int32, float> ConditionBefore;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bReborn = false; // false: the run ended
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString NewName;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString NewFamily;
};

USTRUCT(BlueprintType)
struct ITSHISTORYSIM_API FIHVerbOption
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") EIHVerb Verb = EIHVerb::Befriend;
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") FText Label;
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") int32 Target = -1;   // person
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") int32 Target2 = -1;  // second person (sabotage)
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") int32 Record = -1;
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") int32 Fact = -1;
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") int32 Building = -1; // where it happens
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") bool bAvailable = true;
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") FText Reason;          // why not available
	// Shown in pencil grey: acting on it is a "slip" others may find uncanny.
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") bool bPastLife = false;
	// TakeRisk only: 0..1 danger for takeRisk(what, danger) (Gameplay's Reckless dares).
	// 0 = the plain dare (the sim's default danger and cooldown).
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") float Danger = 0.f;
	// TakeRisk only: where the dare happens, e.g. "the_falls" (Came Up Laughing keys on it).
	// Passed to takeRisk(what, danger, place) when Danger > 0.
	UPROPERTY(BlueprintReadWrite, Category = "ItsHistory") FName Place;
};

USTRUCT(BlueprintType)
struct ITSHISTORYSIM_API FIHVerbResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FText Message;
	// Story verbs: what was told, and whether it is wrong about the subject.
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") FString StoryText;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory") bool bStoryIsWrong = false;
};
