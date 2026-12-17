// IT'S HISTORY - simulation core
// Plain C++17, no engine dependencies, no exceptions, no RTTI, so it builds
// headlessly and drops into an Unreal Engine 5 module unchanged.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Export macro for the public API. Empty for static/CMake builds; the Unreal
// module (ItsHistorySim) defines IH_API=ITSHISTORYSIM_API so other modules
// can link to the core in modular editor builds.
#ifndef IH_API
#define IH_API
#endif

namespace ih {

// SIM-28: a cause of death as an id: the English lower-cased, every run of other
// characters one '_', trimmed ("Car accident" -> "car_accident", "Killed by " -> "killed_by").
// Data that names causes in English ('Old age') is compared through this, never as text.
inline std::string causeIdOf(const std::string& english) {
  std::string out;
  bool gap = false;
  for (char ch : english) {
    const bool alnum = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'Z');
    if (!alnum) {
      gap = !out.empty();
      continue;
    }
    if (gap) out += '_';
    gap = false;
    out += (ch >= 'A' && ch <= 'Z') ? char(ch - 'A' + 'a') : ch;
  }
  return out;
}

// A cause id "starts with" another on a whole word: "killed_by" matches "killed_by"
// and "killed_by_bob", never "killed_bystander".
inline bool causeIdStartsWith(const std::string& id, const std::string& want) {
  if (id.compare(0, want.size(), want) != 0) return false;
  return want.empty() || id.size() == want.size() || id[want.size()] == '_';
}

// The fact text when every omen of a life has come to pass (FactKind::Omen).
// A stable contract: match on this, it won't be reworded.
constexpr const char* kAllOmensMetFactText = "Every sign of this life has come to pass. Next time, you choose.";

using PersonId = int32_t;
using HouseholdId = int32_t;
using BuildingId = int32_t;
using RecordId = int32_t;
using FactId = int32_t;
using SoulId = int32_t;
using Day = int32_t; // days since the town's founding (day 0)

constexpr int32_t kNone = -1;

// Calendar: 52 weeks of 7 days, so weekly ticks divide years exactly.
constexpr int kDaysPerWeek = 7;
constexpr int kWeeksPerYear = 52;
constexpr int kDaysPerYear = kDaysPerWeek * kWeeksPerYear; // 364

inline double daysToYears(Day d) { return double(d) / double(kDaysPerYear); }
inline Day yearsToDays(double y) { return Day(y * kDaysPerYear); }

enum class Sex : uint8_t { Female, Male };

enum class LifeStage : uint8_t { Infant, Child, Adolescent, Adult, Elder };

enum class BuildingKind : uint8_t { House, School, TownHall, Cemetery, Workplace };

// Condition stages from the design bible (condition is 0..100).
enum class BuildingStage : uint8_t { Pristine, Worn, Shabby, Derelict, Ruin, EmptyLot };

enum class RecordKind : uint8_t {
  BirthRecord,
  DeathRecord,
  MarriageRecord,
  Deed,
  Newspaper,
  Diary,
  Letter,
  DeadLetter,
  Headstone,
  Almanac,
  Will,           // a will at Town Hall (SIM-07)
  AdoptionRecord, // an adoption at Town Hall (SIM-06); keep last: Save.cpp and recordKindFrom range over it
};

// How a character came to hold a fact. Drives dialogue gating.
enum class KnowledgeSource : uint8_t { Lived, Told, Read, PublicRecord };

// Appending a kind? Also raise the last value Save.cpp accepts (save::io(Fact)).
enum class FactKind : uint8_t {
  Birth,
  Death,
  Bond,
  Breakup,
  Wedding,
  Conception,
  Sabotage,
  Insult,
  Friendship,
  Feud,
  MovedIn,
  MovedOut,
  Building,
  Diary,
  Slip,
  Town,
  Achievement,
  Reincarnation,
  Killing,
  Omen,
  Resemblance, // someone is said to have a relative's (or a past self's) face
  Adoption,    // a couple adopted a child (SIM-06)
};

// How a death came about, decided by the sim (stable for audio, UI and loops).
// Suicide = a death the player chose. Accident and Killed carry Person::killedBy
// when another character caused it.
enum class DeathKind : uint8_t { None, Illness, OldAge, Childbirth, Accident, Killed, Suicide };

enum class RunState : uint8_t { NotStarted, Alive, Afterlife, Ended };

enum class RunEnd : uint8_t { None, Extinction, NoBirths, Retired };

IH_API const char* toString(BuildingStage s);
IH_API const char* toString(BuildingKind k);
IH_API const char* toString(RecordKind k);
IH_API const char* toString(KnowledgeSource s);
IH_API const char* toString(LifeStage s);
IH_API const char* toString(DeathKind k);
// The enum name ("Birth", "MovedIn"): the ids Data/Narrative uses for fact kinds.
IH_API const char* toString(FactKind k);

} // namespace ih
