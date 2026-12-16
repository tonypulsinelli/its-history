#include "ItsHistoryGameplay/Actions.h"

namespace ihg {

bool ActionQueue::push(const QueuedAction& a) {
  if (int(items_.size()) >= kMax) return false;
  items_.push_back(a);
  return true;
}

bool ActionQueue::cancel(int index) {
  if (index < 0 || index >= int(items_.size())) return false;
  items_.erase(items_.begin() + index);
  return true;
}

bool ActionQueue::move(int from, int to) {
  const int n = int(items_.size());
  if (from < 0 || from >= n || to < 0 || to >= n) return false;
  QueuedAction a = items_[size_t(from)];
  items_.erase(items_.begin() + from);
  items_.insert(items_.begin() + to, a);
  return true;
}

void ActionQueue::popFront() {
  if (!items_.empty()) items_.erase(items_.begin());
}

void ActionQueue::clearAutopilot() {
  for (size_t k = items_.size(); k-- > 0;)
    if (items_[k].fromAutopilot) items_.erase(items_.begin() + long(k));
}

bool stageAllows(const ActivityDef& a, Stage s) {
  Stage min = Stage::Infant;
  if (!stageFromString(a.minStage, min)) return false;
  return int(s) >= int(min);
}

static bool placeOk(const ActivityDef& a, const AutopilotContext& c) {
  // Keep to yourself: no seeking out company (chat, a night out, the diner);
  // playing on your own (a little Social) still counts as alone.
  if (c.avoidCompany && a.social >= 0.1 && a.place != "home") return false;
  if (a.place == "diner") return c.dinerOpen;
  if (a.id == "chat") return c.companyNearby;
  if (a.id == "family_dinner") return c.familyHome;
  if (a.id == "tend_child") return c.hasYoungChildren;
  return a.place == "home" || a.place == "anywhere" || a.place == "park";
}

const ActivityDef* autopilotPick(const GameplayConfig& cfg, const SeasonClock& clock, const Needs& needs,
                                 const AutopilotContext& ctx) {
  const bool night = clock.isNight(ctx.stage, ctx.clockHour);
  const ActivityDef* best = nullptr;
  double bestScore = 0.02; // below this, idling (wandering, looking around) wins
  for (const ActivityDef& a : cfg.activities) {
    if (!a.autopilot || a.simAction || !stageAllows(a, ctx.stage) || !placeOk(a, ctx)) continue;
    // Night is for sleeping; by day only a nap, and only when worn out.
    if (night != a.sleep) {
      const bool exhaustedNap = !night && a.sleep && a.id != "sleep" && needs.critical(cfg, Need::Energy);
      if (!exhaustedNap) continue;
    }
    double score = 0.0;
    for (int i = 0; i < kNeedCount; ++i) {
      const Need n = Need(i);
      const double v = needs.get(n);
      const NeedDef* d = cfg.need(n);
      const double w = d ? d->weight : 1.0;
      double gain = a.delta(n) * a.hours;
      if (gain > 1.0 - v) gain = 1.0 - v; // can't fill past full
      const double gap = 1.0 - v;
      score += w * gap * gap * gain;
    }
    score /= a.hours; // per hour, so short fixes compete with long ones
    // At night, sleep always wins, and the full night's sleep beats a nap.
    if (night && a.sleep) score = 1.0 + a.hours;
    if (score > bestScore) { bestScore = score; best = &a; }
  }
  return best;
}

Obligation obligationFor(const GameplayConfig& cfg, Stage stage, bool enrolled, bool employed) {
  Obligation o;
  if (enrolled && (stage == Stage::Child || stage == Stage::Adolescent)) {
    o.kind = ObligationKind::School;
    o.startClock = cfg.career.schoolStartHour;
    o.endClock = cfg.career.schoolEndHour;
  } else if (employed && (stage == Stage::Adolescent || stage == Stage::Adult || stage == Stage::Elder)) {
    o.kind = ObligationKind::Work;
    o.startClock = cfg.career.workStartHour;
    o.endClock = cfg.career.workEndHour;
  }
  return o;
}

} // namespace ihg
