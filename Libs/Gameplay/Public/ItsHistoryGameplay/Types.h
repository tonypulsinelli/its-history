// IT'S HISTORY - gameplay rules (a game by Apoth/TP)
// Plain C++17, no engine headers, no exceptions, no RTTI, no third-party deps.
// The enums here mirror the sim and UI contracts so the UE glue can cast
// between them; tests pin the orders.
#pragma once

#include <cstdint>

namespace ihg {

// Same order as ih::ui::NeedKind (Libs/UI ViewModels.h), so the UE glue can
// fill the UI's NeedsInput directly.
enum class Need : uint8_t { Hunger, Energy, Hygiene, Social, Fun, Purpose };
constexpr int kNeedCount = 6;

// Same order as ih::LifeStage (Sim/Public/ItsHistory/Types.h).
enum class Stage : uint8_t { Infant, Child, Adolescent, Adult, Elder };
constexpr int kStageCount = 5;

// Same order as ih::ui::TimeSpeed (Libs/UI LifeLength.h). Ultra only applies
// while the character is asleep or at school/work; otherwise it acts as Fast.
enum class Speed : uint8_t { Paused, Normal, Fast, Ultra };

// Same order as ih::ui::Activity: what time speed cares about.
enum class Activity : uint8_t { Awake, Asleep, Working };

enum class MoodBand : uint8_t { Miserable, Low, Okay, Good, Glowing };
constexpr int kMoodBandCount = 5;

// How the character goes about school or work this season.
enum class Stance : uint8_t { HeadDown, Shine, MakeFriends, Coast, Skip };
constexpr int kStanceCount = 5;

enum class DareTier : uint8_t { Thrill, Reckless, Deadly };

const char* toString(Need n);
const char* toString(Stage s);
const char* toString(Speed s);
const char* toString(MoodBand b);
const char* toString(Stance s);
const char* toString(DareTier t);
bool stanceFromString(const char* s, Stance& out);
bool dareTierFromString(const char* s, DareTier& out);

} // namespace ihg
