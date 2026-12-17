// Blueprint-facing view models for the UI. They are filled from the
// ItsHistorySim contract views (IHTypes.h) by default, and from the Libs/UI
// builders (ih::ui) when IH_UI_USE_RAW_SIM is 1. Enum orders match the ih::ui /
// ih enums exactly; IhUIConverters.cpp static_asserts the ones that are cast.
// Where the contract already has a type (EIHLifeStage, EIHSpeed, EIHLifePreset,
// EIHDeathKind, FIHVerbOption, FIHVerbResult, FIHFactView) it is used directly.
#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "IHTypes.h"

#include "IhUITypes.generated.h"

UENUM(BlueprintType)
enum class EIhUINeed : uint8 { Hunger, Energy, Hygiene, Social, Fun, Purpose };

UENUM(BlueprintType)
enum class EIhRelation : uint8 { Parent, Child, Partner, Sibling, Friend, Crush, Rival, Enemy, Acquaintance };

UENUM(BlueprintType)
enum class EIhKnowledgeSource : uint8 { Lived, Told, Read, PublicRecord };

// What an omen fact says (ih::ui::OmenNews): new signs in the Almanac, one that
// came to pass, or all of them (next time, you choose).
UENUM(BlueprintType)
enum class EIhOmenNews : uint8 { None, Dealt, CameToPass, AllMet };

UENUM(BlueprintType)
enum class EIhAchievementCategory : uint8 { Life, Legacy, Knowledge, CausalLoop, TownFate };

UENUM(BlueprintType)
enum class EIhBuildingChange : uint8 { StageChanged, Rebuilt, Opened, Closed, Built };

UENUM(BlueprintType)
enum class EIhRunEnd : uint8 { None, Extinction, NoBirths, Retired };

UENUM(BlueprintType)
enum class EIhColorSafePalette : uint8 { Off, Deuteranopia, Protanopia, Tritanopia };

UENUM(BlueprintType)
enum class EIhFontRole : uint8 { Title, UI, Record, Handwriting };

// Colour roles for the code-built layouts (UIhUITheme::ToneColor). "OnDark"
// tones sit on the dark panels, "OnPaper" ones on the Notebook and certificates.
UENUM(BlueprintType)
enum class EIhTone : uint8
{
	PanelText,    // #F3EAD8
	Muted,        // #A9A191
	InkOnDark,    // Ink blue on a panel #5AA0EA: the player, what this life knows
	Echo,         // Echo amber #E8A33D: past lives, player-only
	PencilOnDark, // #B5AFA4: what only the player remembers
	OmenOnDark,   // #B9A2EE
	Good,
	Warning,
	Danger,
	Panel,        // rgba(29,27,24,0.88)
	PanelRaised,  // #2B2823: hovered rows, keycaps, inner cards
	Track,        // #3D3933: bar tracks, rules
	PaperText,    // #1D1B18 on paper
	InkOnPaper,   // #2F7FD1
	PencilOnPaper,// #8B867C
	OmenOnPaper,  // #9B7BD8
	Paper,        // Notebook paper #F4EEDF
	PaperDeep,    // #E3D8BF: Notebook tabs, the facing page
	Scrim,        // Ink, used with an alpha to dim the town
	White,
	Clear
};

// --- HUD / people -------------------------------------------------------------

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhNeedVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") EIhUINeed Need = EIhUINeed::Hunger;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Label;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") float Value = 1.f;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bCritical = false;
	// Good / Warning / Danger from the active palette.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FLinearColor Tint = FLinearColor::White;
};

// A person in the People panel, the HUD's nearby list, or the time-skip.
USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhPersonVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 PersonId = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Name;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 Age = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bKnown = true;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") EIhRelation Relation = EIhRelation::Acquaintance;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText RelationText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") float Affinity = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") float Familiarity = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") float Romance = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") float Closeness = 0.f;
	// Past-life echo: for the player's eyes only, never character knowledge.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bHasEcho = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bEchoPlayerOnly = true;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bRemembersPastSelf = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText EchoNote;
};

// One of this life's omens, as the sim dealt it (ih::Soul::omens). Omens are
// written in one place in the world, the Almanac at the town hall, and shown in
// one place in the UI, the Notebook's Omens tab. Gameplay never authors them.
USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhOmenVM
{
	GENERATED_BODY()

	// Position in this life's list (the Almanac's order).
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 Index = 0;
	// OmenDef::id and ::kind from the sim's omen pool ("vows", "married"). None on the contract path.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FName OmenId;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FName Kind;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Text;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bFulfilled = false;
	// The character has read it in the Almanac (raw path only).
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bReadInAlmanac = false;
	// "Written in the Almanac at the town hall. Anyone can read it there."
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Hint;
};

// The birth-choice meter: omens met of omens dealt this life.
USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhOmenMeterVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bEnabled = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 Met = 0;
	// Omens dealt (rebirthChoice.omensPerLife unless the pool ran short).
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 Total = 0;
	// Every sign came to pass: the next birth is the player's to choose.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bBirthChoiceUnlocked = false;
	// Births offered when unlocked (rebirthChoice.choices).
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 BirthChoices = 0;
	// "the Almanac at the town hall"
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Place;
};

// A toast for one of the sim's omen facts.
USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhOmenToastVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 FactId = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") EIhOmenNews News = EIhOmenNews::None;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Title;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Text;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Hint;
};

// One choice on the new-run screen. Hours come from the sim's pacing presets.
USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhLifePresetVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") EIHLifePreset Preset = EIHLifePreset::Standard;
	// The sim's preset name ("Brisk", "Standard", "Unhurried").
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Name;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") float HoursPerLife = 0.f;
	// "About 18 hours a life"
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText HoursText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bDefault = false;
};

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhHudVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bValid = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 PersonId = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Name;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 Age = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 LifeNumber = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 BirthYear = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") EIHLifeStage Stage = EIHLifeStage::Infant;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText StageLabel;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Date;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Weekday;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText TimeOfDay;
	// 0..24 and 0..1 through the visual day (FIHDate), for the sky dial.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") float Hour = 5.f;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") float DayAlpha = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 Year = 0;
	// The town's calendar ("Year 34"): years count from the founding.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText YearLabel;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText TownName;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 Population = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 BirthsThisYear = 0;
	// UIHSimSubsystem::GetSpeed() and GetEffectiveSpeed() (infancy plays faster).
	UPROPERTY(BlueprintReadOnly, Category = "It's History") EIHSpeed RequestedSpeed = EIHSpeed::Normal;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") EIHSpeed Speed = EIHSpeed::Normal;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bPaused = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 ActionsLeft = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bOpenToRomance = true;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bTryingForChild = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") TArray<FIhNeedVM> Needs;
	// False until something feeds UIhUISubsystem::SetNeeds (neither the sim nor
	// the contract has needs yet): the HUD then shows "—" instead of full bars.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bHasNeeds = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bAnyNeedCritical = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") TArray<FIhPersonVM> Nearby;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bEchoNearby = false;
	// Player-only line for the echo panel ("Someone here remembers someone you used to be.").
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText EchoNote;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FIhOmenMeterVM Omens;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bHasOmenToast = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FIhOmenToastVM OmenToast;
	// From the gameplay layer (UIHGameplaySubsystem) when it is running.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bHasGameplay = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText MoodLabel;        // "Good"
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText ActivityLine;     // "Eating - about an hour left"
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bAutopilot = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bOfferSkip = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText SkipLabel;        // "Skip to School"
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bOfferLiveOut = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText LiveOutLabel;     // "Live out the years"
};

// --- Notebook -----------------------------------------------------------------

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhNotebookEntryVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 FactId = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bInk = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") EIhKnowledgeSource Source = EIhKnowledgeSource::Lived;
	// "LIVED IT", "TOLD", "READ IT", "PUBLIC RECORD" or "PAST LIFE".
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Stamp;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Text;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText LearnedDate;
	// Pencil only: how to find a this-life source.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Hint;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bSelectable = false;
	// Ink blue or pencil grey from the active palette (paper background).
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FLinearColor Tint = FLinearColor::Black;
};

// --- Interaction wheel ------------------------------------------------------------

// One wedge of the interaction wheel: a verb from UIHSimSubsystem::GetVerbsFor.
// Choosing it calls AIHPlayerController::ChooseVerb(Option).
USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhWheelVerbVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") FIHVerbOption Option;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Label;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bEnabled = false;
	// Why not available, or a warning for risky verbs.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Reason;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bRisky = false;
	// Acting on a past life (Option.bPastLife): drawn in pencil, dashed.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bGated = false;
	// TellFact: opens the topic list instead of acting at once.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bOpensTopics = false;
};

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhWheelTopicVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 FactId = INDEX_NONE;
	// The TellFact verb that says it (Option.Fact == FactId). Unused when gated.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FIHVerbOption Option;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Text;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") EIhKnowledgeSource Source = EIhKnowledgeSource::Lived;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Stamp;
	// "I heard that..." / "I read that..." / "The records say..."
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Lead;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bAboutTarget = false;
	// Past-life only: drawn in pencil, never selectable.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bGated = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bSelectable = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Reason;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FLinearColor Tint = FLinearColor::White;
};

// One wedge of the radial menu.
USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhRadialWedge
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "It's History") FName Id;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "It's History") FText Label;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "It's History") bool bEnabled = true;
	// Gated wedges are drawn dashed and dim.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "It's History") bool bGated = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "It's History") bool bRisky = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "It's History") FText Reason;
};

// --- Death, time-skip, rebirth -------------------------------------------------------

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhDeathVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bValid = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 PersonId = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Name;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 LifeNumber = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 BirthYear = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 DeathYear = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 Age = 0;
	// "Year 3", "Year 71" (the town's calendar).
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText BirthYearLabel;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText DeathYearLabel;
	// How the death came about, as the sim decided it.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") EIHDeathKind DeathKind = EIHDeathKind::None;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText DeathKindLabel;
	// Plain words. Never the method for a suicide.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Cause;
	// Who caused it (killed, or an accident someone caused); only ever shown inside Cause.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 KilledById = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText KilledByName;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bSuicide = false;
	// Suicide: a short, calm support line. Show it plainly, no effects.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText CareNote;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Epitaph;
	// Legacy ledger. The contract views give name, years, cause, house and
	// children; bDetailedLedger (IH_UI_USE_RAW_SIM) adds children living,
	// remembered-by, records written and the headstone.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bDetailedLedger = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bHadHome = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText HouseName;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bHouseStanding = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText HouseStage;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 ChildrenAlive = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 ChildrenTotal = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 RememberedBy = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 RecordsAuthored = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bHasHeadstone = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bHeadstoneDefaced = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") TArray<FText> AchievementsThisLife;
	// The run is over (Extinction etc.): no time-skip follows.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bRunEnded = false;
	// Nobody is left to be born as; the town lives out its last years unseen (raw path).
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bEpilogue = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText EpilogueText;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") EIhRunEnd RunEnd = EIhRunEnd::None;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText RunEndTitle;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText RunEndText;
};

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhBuildingChangeVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 BuildingId = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") EIhBuildingChange Kind = EIhBuildingChange::StageChanged;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bPastHome = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Text;
};

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhKnewPersonVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 PersonId = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Name;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") EIhRelation Relation = EIhRelation::Acquaintance;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bAlive = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bLeftTown = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 BirthYear = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 DeathYear = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 Age = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Line;
};

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhCultureDeltaVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Name;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") float Before = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") float After = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") float Delta = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Text;
};

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhHeadlineVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 FactId = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 Year = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Text;
};

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhTimeSkipVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bValid = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 GapYears = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Title;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 StartYear = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 EndYear = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 PopulationBefore = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 PopulationAfter = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 BirthsInGap = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 DeathsInGap = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") TArray<FIhBuildingChangeVM> BuildingChanges;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") TArray<FIhKnewPersonVM> PeopleYouKnew;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") TArray<FIhCultureDeltaVM> Culture;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") TArray<FIhHeadlineVM> Headlines;
	// Every headline the UI allows on screen (not only the top 3), by fact id:
	// the time-skip cinematic picks its own cards and the UI shows only these (UI-10).
	UPROPERTY(BlueprintReadOnly, Category = "It's History") TArray<FIhHeadlineVM> AllowedHeadlines;
};

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhBirthCandidateVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 MotherId = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 FatherId = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText FamilyName;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText MotherName;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText FatherName;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Home;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bTiedToPastLife = false;
	// Player-only.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText TieNote;
};

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhRebirthVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bValid = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 PersonId = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Name;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText BirthDate;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 BirthYear = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText MotherName;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText FatherName;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText HouseName;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 LifeNumber = 0;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 GapYears = 0;
	// "34 years later", or the causal loop's title.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText GapTitle;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bCausalLoop = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FName CausalRuleId;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText CausalTitle;
	// The births the sim offered (PlayerAgent::chooseBirth's list), when the omens unlocked a choice.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") TArray<FIhBirthCandidateVM> Candidates;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bChoiceUnlocked = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bHasChoice = false;
	// This life was the player's pick (ih::Soul::lastBirthChosen).
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bChosenByPlayer = false;
};

// --- Achievements -----------------------------------------------------------------

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhAchievementVM
{
	GENERATED_BODY()

	// Exactly the sim's achievement string; use it as the platform achievement key.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FString Id;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Name;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Description;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") EIhAchievementCategory Category = EIhAchievementCategory::Life;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bEarned = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bHidden = false;
};

// --- Theme and accessibility ----------------------------------------------------------

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhPalette
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "It's History") FLinearColor Paper = FLinearColor::White;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "It's History") FLinearColor Ink = FLinearColor::Black;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "It's History") FLinearColor Panel = FLinearColor::Black;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "It's History") FLinearColor PanelText = FLinearColor::White;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "It's History") FLinearColor Muted = FLinearColor::Gray;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "It's History") FLinearColor InkBlue = FLinearColor::Blue;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "It's History") FLinearColor InkBlueOnDark = FLinearColor::Blue;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "It's History") FLinearColor EchoAmber = FLinearColor::Yellow;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "It's History") FLinearColor Pencil = FLinearColor::Gray;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "It's History") FLinearColor PencilOnDark = FLinearColor::Gray;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "It's History") FLinearColor Good = FLinearColor::Green;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "It's History") FLinearColor Warning = FLinearColor::Yellow;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "It's History") FLinearColor Danger = FLinearColor::Red;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "It's History") FLinearColor OmenViolet = FLinearColor::White;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "It's History") FLinearColor OmenVioletOnDark = FLinearColor::White;
};

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhAccessibility
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Accessibility", meta = (ClampMin = "0.8", ClampMax = "2.0")) float TextScale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Accessibility", meta = (ClampMin = "0.75", ClampMax = "1.5")) float UIScale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Accessibility") EIhColorSafePalette Palette = EIhColorSafePalette::Off;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Accessibility") bool bHighContrast = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Accessibility") bool bReduceMotion = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Accessibility") bool bPlainNotebookFont = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Accessibility") bool bSubtitles = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Accessibility") bool bHoldToToggle = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Accessibility") bool bNarration = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Accessibility") bool bAutoPauseOnImportant = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Accessibility") bool bFlashingOff = false;
};

// --- Gameplay cards (UI-07) ----------------------------------------------------------------

// Mirrors ih::ui::GameplayCardKind.
UENUM(BlueprintType)
enum class EIhUIGameplayCard : uint8 { Stance, Beat, Dawn, Chapter, Moment, Dare };

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhGameplayChoiceVM
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Label;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Hint;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bEnabled = true;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Reason;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bRecommended = false;
};

// A stance picker, beat, dawn, chapter, milestone or dare card (Libs/UI GameplayCards).
USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhGameplayCardVM
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "It's History") EIhUIGameplayCard Kind = EIhUIGameplayCard::Moment;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Kicker;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Title;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Body;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") TArray<FText> Lines;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") TArray<FIhGameplayChoiceVM> Choices;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText ContinueLabel;
	// False: back can't close it (a beat card must be answered).
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bDismissable = true;
	// A Deadly dare: the card says so plainly.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bWarning = false;
};

// --- Your day (UI-09) --------------------------------------------------------------------------

// One row of the plan: a queued or addable activity, or a habit (Libs/UI DayPlan).
USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhDayRowVM
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FName Id;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Label;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Hint;   // "1 hour, at the diner"
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Tag;    // "Autopilot", "On", "Off"
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bEnabled = true;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Reason; // "Not old enough yet."
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bOn = false;   // habits
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bGood = false; // habit helps health
};

// Notebook "Finds" (UI-26): records this life has read that a past self left or
// that tell of one, and past homes this life has felt. Words from Libs/UI Finds.
USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhFindVM
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 RecordId = -1;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Heading;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Title;
	// The record's words as the sim wrote them, line breaks kept.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Body;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Meta;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Wear;
	// About or by a past self: Echo amber.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bEcho = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText EchoLine;
};

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhFoundHomeVM
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "It's History") int32 BuildingId = -1;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Name;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Line;
};

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhFindsVM
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Header;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Empty;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bEmpty = true;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") TArray<FIhFindVM> Finds;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText HomesHeader;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") TArray<FIhFoundHomeVM> Homes;
};

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhDayPlanVM
{
	GENERATED_BODY()
	// False when the gameplay layer isn't running (no life being played).
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bAvailable = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Title;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText QueueHeading;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText QueueEmpty;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") TArray<FIhDayRowVM> Queue;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText AddHeading;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") TArray<FIhDayRowVM> Activities;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText AutopilotLabel;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText AutopilotHint;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bAutopilot = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText HabitsHeading;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText HabitsHint;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") TArray<FIhDayRowVM> Habits;
	// Gameplay's dares (UI-23): a row opens the dare card (OpenDareConfirm), never the dare itself.
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText DaresHeading;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText DaresHint;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") TArray<FIhDayRowVM> Dares;
};
