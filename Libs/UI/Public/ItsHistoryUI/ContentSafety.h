#pragma once
// The bible's content rule: intimacy is off-screen and never described in the
// game or any public text. Only outcomes appear ("expecting a baby").
// Every string a UI builder produces passes through safeText().
#include "ItsHistory/World.h"

#include <string>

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

} // namespace ui
} // namespace ih
