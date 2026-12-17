#include "ItsHistoryBuild/Undo.h"

#include <utility>

namespace ihb {

namespace {
void push(UndoLog& log, std::string planBefore, double paid, Day day, std::string label) {
  if (!log.entries.empty() && log.entries.back().day != day) log.entries.clear(); // yesterday's work is real
  if (log.entries.size() >= UndoLog::kMaxEntries)
    log.entries.erase(log.entries.begin(), log.entries.begin() + ptrdiff_t(log.entries.size() - UndoLog::kMaxEntries + 1));
  UndoEntry e;
  e.planBefore = std::move(planBefore);
  e.paid = paid;
  e.day = day;
  e.label = std::move(label);
  log.entries.push_back(std::move(e));
}
} // namespace

void record(UndoLog& log, const Plan& before, double paid, Day day, const std::string& label) {
  push(log, save(before), paid, day, label);
}

Verdict applyRecorded(UndoLog& log, Plan& plan, const Catalog& cat, const Rules& rules,
                      const Builder& who, const Action& act, uint32_t* newUid) {
  std::string label = act.def;
  if (act.kind != Action::Kind::Place) {
    const int i = plan.indexOf(act.uid);
    label = std::string(act.kind == Action::Kind::Demolish ? "demolish " : act.kind == Action::Kind::Restore ? "restore " : "move ") +
            (i >= 0 ? plan.pieces[size_t(i)].def : std::string());
  }
  std::string before = save(plan);
  const Verdict v = apply(plan, cat, rules, who, act, newUid);
  if (v.ok()) push(log, std::move(before), v.cost, who.today, std::move(label));
  return v;
}

bool canUndo(const UndoLog& log, Day today) { return !log.entries.empty() && log.entries.back().day == today; }

std::string undoLabel(const UndoLog& log, Day today) { return canUndo(log, today) ? log.entries.back().label : std::string(); }

bool undo(UndoLog& log, Plan& plan, Day today, double* refund) {
  if (refund) *refund = 0;
  if (!canUndo(log, today)) return false;
  Plan back;
  std::string err;
  if (!load(log.entries.back().planBefore, back, err)) return false; // never: it came from save()
  plan = back;
  if (refund) *refund = log.entries.back().paid;
  log.entries.pop_back();
  return true;
}

} // namespace ihb
