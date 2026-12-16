#pragma once
// The Notebook's Signs page and the omen toasts, gated by the Almanac (card
// UI-21, Gameplay GPL-05). Gameplay's Signs say, per omen of this life, whether
// the player's current self has read it in the Almanac at the town hall. The
// Almanac must stay the one way to learn what a Sign is, so an unread Sign
// shows only where to read it: never its text, kind, number or progress.
// Plain C++17, sim-free.
#include <string>
#include <vector>

#include "ItsHistoryUI/ContentSafety.h"

namespace ih {
namespace ui {

// "Your page is in the Almanac at Town Hall." (Narrative's notebook_signs_empty).
extern const char* const kSignsUnread;
// A toast for a sign that came to pass before it was read.
extern const char* const kSignMetUnread;

struct SignInput {
  std::string id;          // OmenDef::id
  std::string kind;        // OmenDef::kind
  bool read = false;       // read in the Almanac by the current self
  bool met = false;
  std::string almanacText; // empty until read
};

struct SignRowVM {
  int index = 0;      // the Almanac's order
  std::string id;     // empty unless read
  std::string kind;   // empty unless read
  std::string text;   // the Almanac's line (safe) once read, else kSignsUnread
  std::string hint;   // kAlmanacReadHint once read, else kAlmanacHint
  bool read = false;
  bool met = false;   // came to pass (the omen toast says so anyway)
};

std::vector<SignRowVM> buildSignRows(const std::vector<SignInput>& signs);

// The omen toast with the Signs' read state applied: a dealt or met sign the
// player hasn't read shows only where it is written. AllMet and None pass through.
OmenToastVM gateOmenToast(const OmenToastVM& toast, const std::vector<SignInput>& signs);

} // namespace ui
} // namespace ih
