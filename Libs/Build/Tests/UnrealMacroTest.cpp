// Edit.h must compile after Unreal's function-like `check` macro is defined
// (Misc/AssertionMacros.h), with no push_macro guard, and checkAction must work.
#define check(expr) ((void)(expr))
#include "ItsHistoryBuild/Edit.h"

bool ihbUnrealMacroTest() {
  ihb::Plan plan;
  ihb::Catalog cat;
  ihb::Rules rules;
  ihb::Builder who;
  const ihb::Verdict v = ihb::checkAction(plan, cat, rules, who, ihb::Action::place("room", 1, 1));
  check(v.refusal == ihb::Refusal::UnknownPiece);
  return v.refusal == ihb::Refusal::UnknownPiece;
}
#undef check
