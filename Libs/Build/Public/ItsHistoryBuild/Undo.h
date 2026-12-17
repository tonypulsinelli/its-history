#pragma once
// Undo inside one build session, the way Sims does it: every edit made since
// the player entered build mode can be taken back for a full refund, until the
// played day ends (then the work is real). The caller records each successful
// edit with what it actually paid; undo() puts the plan back exactly as it was
// (same text, same next uid) and says how much money to give back.
//
// Money: `paid` is whatever the household was charged for that edit (Verdict::
// cost, negative for a refund such as selling furniture back). undo() returns
// it as `refund`: positive gives money back, negative takes a refund back. A
// permit fee is refunded only if the caller put it into `paid` for that edit;
// a filed permit itself is never un-filed (the town hall keeps its paperwork).
// Nothing here moves money or checks wealth: the sim does.
//
// Every edit to the plan in the session must go through record() (or
// applyRecorded()); anything else that changes the plan (the sim ageing it, a
// new day) must clear() the log, or undo would put back a stale plan.
#include "ItsHistoryBuild/Edit.h"

#include <string>
#include <vector>

namespace ihb {

struct UndoEntry {
  std::string planBefore; // save() of the plan before the edit
  double paid = 0;        // what the household paid for it (negative = it was refunded)
  Day day = 0;            // the played day it was made on
  std::string label;      // what it was, for the UI ("sofa", "demolish room")
};

struct UndoLog {
  static constexpr size_t kMaxEntries = 64; // oldest dropped past this
  std::vector<UndoEntry> entries;           // oldest first
  void clear() { entries.clear(); }         // leaving build mode
};

// Records an edit about to be (or just) made: `before` is the plan as it was
// before it. Entries from an earlier day are dropped first, since they can't
// be undone any more.
void record(UndoLog& log, const Plan& before, double paid, Day day, const std::string& label);

// apply() that records the edit on success, with paid = Verdict::cost and
// day = who.today. Permit fees aren't in it: they are paid when filing.
Verdict applyRecorded(UndoLog& log, Plan& plan, const Catalog& cat, const Rules& rules,
                      const Builder& who, const Action& act, uint32_t* newUid = nullptr);

// Whether the last edit can be undone: it was made today.
bool canUndo(const UndoLog& log, Day today);
// The last edit's label, or "" when canUndo() is false.
std::string undoLabel(const UndoLog& log, Day today);

// Puts the plan back as it was before the last edit and drops the entry.
// `refund` (if given) gets the money to give back (= what was paid). Returns
// false, changing nothing, when canUndo() is false.
bool undo(UndoLog& log, Plan& plan, Day today, double* refund = nullptr);

} // namespace ihb
