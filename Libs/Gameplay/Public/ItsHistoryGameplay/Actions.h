// Directing the character: the action queue (the player's plan), Autopilot
// (fills empty time from needs) and the day's obligation (school or work).
//
// Autopilot only ever chooses ActivityDef::autopilot activities, none of
// which spends a sim action. Social verbs, records, risks and anything else
// that changes the town are queued by the player only.
#pragma once

#include "ItsHistoryGameplay/Needs.h"
#include "ItsHistoryGameplay/SeasonClock.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ihg {

enum class ActionKind : uint8_t {
  Activity, // an ActivityDef id
  Verb,     // a sim verb (EIHVerb name in UE), run through PlayerApi
  Dare,     // a DareDef id
  GoTo,     // walk somewhere (target = building id)
};

struct QueuedAction {
  ActionKind kind = ActionKind::Activity;
  std::string id;          // activity, verb or dare id
  int32_t target = -1;     // person, building or record id
  int32_t target2 = -1;    // sabotage's second person
  bool fromAutopilot = false;
};

class ActionQueue {
public:
  static constexpr int kMax = 5;
  bool push(const QueuedAction& a);           // false when full
  bool cancel(int index);
  bool move(int from, int to);
  const QueuedAction* front() const { return items_.empty() ? nullptr : &items_.front(); }
  void popFront();
  void clear() { items_.clear(); }
  // Drop everything Autopilot queued (the player took over).
  void clearAutopilot();
  int size() const { return int(items_.size()); }
  bool empty() const { return items_.empty(); }
  const std::vector<QueuedAction>& items() const { return items_; }

private:
  std::vector<QueuedAction> items_;
};

// What's possible right now, as the engine sees the world.
struct AutopilotContext {
  Stage stage = Stage::Adult;
  double clockHour = 12.0;
  bool companyNearby = false; // someone the character can chat with
  bool familyHome = false;    // for family dinner
  bool hasYoungChildren = false;
  bool dinerOpen = true;
  bool avoidCompany = false;  // Keep to yourself: no social activity (Social >= 0.1) away from home
};

// Best activity for the character's needs now, or nullptr to idle. Ties go to
// the first in config order, so the pick is deterministic.
const ActivityDef* autopilotPick(const GameplayConfig& cfg, const SeasonClock& clock, const Needs& needs,
                                 const AutopilotContext& ctx);

// Is this activity allowed for the stage at all (minStage)?
bool stageAllows(const ActivityDef& a, Stage s);

enum class ObligationKind : uint8_t { None, School, Work };

struct Obligation {
  ObligationKind kind = ObligationKind::None;
  double startClock = 0.0, endClock = 0.0; // clock-face hours
  double hours() const { return endClock >= startClock ? endClock - startClock : endClock + 24.0 - startClock; }
  // Handles shifts that cross midnight (start > end), e.g. a 22:00-06:00 shift.
  bool covers(double clockHour) const {
    if (kind == ObligationKind::None) return false;
    return startClock <= endClock ? (clockHour >= startClock && clockHour < endClock)
                                  : (clockHour >= startClock || clockHour < endClock);
  }
};

// The sim decides who is enrolled and who has a job; this only shapes the day.
Obligation obligationFor(const GameplayConfig& cfg, Stage stage, bool enrolled, bool employed);

} // namespace ihg
