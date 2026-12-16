#pragma once
// The bible's content rule: intimacy is off-screen and never described in the
// game or any public text. Only outcomes appear ("expecting a baby").
// Every string a UI builder produces passes through safeText().
#include "ItsHistory/World.h"

#include <string>
#include <vector>

namespace ih {
namespace ui {

// True if the text contains wording about intimacy or conception.
bool containsIntimateWording(const std::string& text);

// Returns text unchanged if it is clean, else a neutral fallback.
std::string safeText(const std::string& text);

// A fact's text as the UI may show it. Conception facts become
// "<mother> is expecting a baby"; anything flagged is neutralised.
std::string displayFactText(const World& w, const Fact& f);

// Facts the UI never surfaces as headlines or topics (meta and private kinds).
bool isMetaFact(const Fact& f);

// --- deaths -------------------------------------------------------------------
// The sim decides how every death came about (Person::deathKind). The UI says it
// in plain, neutral words. A suicide is never described beyond the word: the
// engine's cause text (which may name a method) is not shown, anywhere.

// "Illness", "Old age", "Childbirth", "Accident", "Killed", "Suicide"; "" for None.
const char* deathKindLabel(DeathKind k);
// The cause line for a death screen or obituary. otherName is the person who
// caused it (Person::killedBy), or empty: "Killed by Kyle Bell", "Car accident,
// caused by Kyle Bell", "Died in childbirth", "Died by suicide", "Influenza".
std::string deathCauseText(DeathKind kind, const std::string& rawCause, const std::string& otherName);
// A death fact or record about a suicide with the method taken out:
// "Ann Bell died (<cause>) at 34" -> "Ann Bell died by suicide at 34". Text that
// doesn't have that shape becomes "<fullName> died by suicide".
std::string withoutSuicideMethod(const std::string& text, const std::string& fullName);
// For text that may mention a known suicide among other things (a story, a
// diary, a newspaper), when the UI has no actor ids to go by. Rewrites every
// "<fullName> died (<cause>)" whose name AND cause are exactly that death's,
// and, when age >= 0, only where it goes on " at <age>" (the sim's death fact
// shape). Other people's deaths, other causes and all other text are left
// exactly as they are.
std::string withoutSuicideMethodOf(const std::string& text, const std::string& fullName, const std::string& cause,
                                   int age);
// For text already known by id to be about this person (a death record or a
// headstone whose subject died by suicide): rewrites every
// "<fullName> died (<anything>)"; unchanged if there is none.
std::string withoutSuicideMethodIfPresent(const std::string& text, const std::string& fullName);
// The calm support line a death screen shows after a suicide (and nothing else).
extern const char* const kSuicideCareNote;

// --- omens --------------------------------------------------------------------
// Where every life's omens are written: the Almanac, a record kept at the town
// hall that never decays (Soul::almanac). The UI points players there.
extern const char* const kAlmanacPlace;   // "the Almanac at the town hall"
extern const char* const kAlmanacHint;    // how to find them in the world
extern const char* const kAlmanacReadHint; // once the character has read them

// The kinds of FactKind::Omen fact the sim writes, recognised from their text,
// for the UE contract path (which has fact and record text but not Soul::omens).
// The Libs/UI tests check this against real runs, so a sim wording change fails
// a test instead of silently emptying the Omens tab.
enum class OmenNews : uint8_t { None, Dealt, CameToPass, AllMet };
OmenNews classifyOmenFact(const std::string& factText, std::string* sign = nullptr);
// The signs listed in an Almanac record's text, in order.
std::vector<std::string> almanacSigns(const std::string& almanacText);

// A toast for an omen fact: a new set of signs in the Almanac, one that came to
// pass, or all of them (the birth choice is unlocked). Built only from the sim's
// fact text, never from engine text.
struct OmenToastVM {
  FactId fact = kNone;
  OmenNews news = OmenNews::None;
  std::string title; // "New signs in the Almanac", "A sign came to pass", "Next time, you choose"
  std::string text;  // the omen's text, or a line about the choice
  std::string hint;  // where to read it: the Almanac at the town hall
};
// The toast for an omen fact's text (news None for any other text).
OmenToastVM omenToastFromText(FactId fact, const std::string& factText);

} // namespace ui
} // namespace ih
