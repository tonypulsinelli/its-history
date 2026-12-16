// Blueprint-facing view models for the UI. They are filled from the
// ItsHistorySim contract views (IHTypes.h) by default, and from the Libs/UI
// builders (ih::ui) when IH_UI_USE_RAW_SIM is 1. Enum orders match the ih::ui /
// ih enums exactly; IhUIConverters.cpp static_asserts the ones that are cast.
// Where the contract already has a type (EIHLifeStage, EIHSpeed, EIHLifePreset,
// FIHVerbOption, FIHVerbResult, FIHFactView) it is used directly.
#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "IHTypes.h"

#include "IhUITypes.generated.h"

UENUM(BlueprintType)
enum class EIhNeed : uint8 { Hunger, Energy, Hygiene, Social, Fun, Purpose };

UENUM(BlueprintType)
enum class EIhRelation : uint8 { Parent, Child, Partner, Sibling, Friend, Crush, Rival, Enemy, Acquaintance };

UENUM(BlueprintType)
enum class EIhKnowledgeSource : uint8 { Lived, Told, Read, PublicRecord };

UENUM(BlueprintType)
enum class EIhOmenKind : uint8 { Dream, Prophecy, Headline, Sign };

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

// --- HUD / people -------------------------------------------------------------

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhNeedVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "It's History") EIhNeed Need = EIhNeed::Hunger;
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

USTRUCT(BlueprintType)
struct ITSHISTORYUI_API FIhOmenVM
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "It's History") int32 Id = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "It's History") EIhOmenKind Kind = EIhOmenKind::Dream;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText KindLabel;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "It's History") FText Text;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "It's History") bool bFulfilled = false;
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
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bAnyNeedCritical = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") TArray<FIhPersonVM> Nearby;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bEchoNearby = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bHasOmenToast = false;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FIhOmenVM OmenToast;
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
	UPROPERTY(BlueprintReadOnly, Category = "It's History") FText Cause;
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
	UPROPERTY(BlueprintReadOnly, Category = "It's History") TArray<FIhBirthCandidateVM> Candidates;
	UPROPERTY(BlueprintReadOnly, Category = "It's History") bool bHasChoice = false;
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
