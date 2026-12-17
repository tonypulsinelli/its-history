// Room light from Lighting, our side of it (a game by Apoth/TP). Owner: Interiors (INT), INT-07.
#include "ItsHistoryInteriors/RoomLight.h"

#include <cmath>

namespace ihi {

std::vector<RoomWindows> roomWindows(const Data& data, const std::string& recipe) {
  std::vector<RoomWindows> out;
  for (const Room& r : data.rooms) {
    if (r.house != recipe) continue;
    RoomWindows rw;
    rw.room = r.id;
    rw.kind = r.kind;
    rw.floor = r.floor;
    std::size_t index = 0;
    for (const Window& w : data.windows) {
      if (w.house != recipe) continue;
      if (w.room == r.id) rw.windows.push_back(index);
      ++index;
    }
    out.push_back(rw);
  }
  return out;
}

int brighterWindow(const std::vector<double>& daylight) {
  int best = -1;
  for (std::size_t i = 0; i < daylight.size(); ++i) {
    const double d = daylight[i];
    if (!(d == d)) continue; // NaN never wins
    if (best < 0 || d > daylight[std::size_t(best)]) best = int(i);
  }
  return best;
}

const std::vector<std::string>& lightingRoomKinds() {
  static const std::vector<std::string> kinds = {"kitchen",  "living",    "dining",    "bedroom",   "bath",   "hall",
                                                 "basement", "back_room", "workplace", "classroom", "landing"};
  return kinds;
}

const char* lightingRoomKind(const std::string& kind, bool* known) {
  if (known) *known = true;
  for (const std::string& k : lightingRoomKinds())
    if (k == kind) return k.c_str();
  static const struct {
    const char* ours;
    const char* lighting;
  } kMap[] = {
      {"back_hall", "hall"},         {"corridor", "hall"},    {"washroom", "bath"},     {"storeroom", "back_room"},
      {"diner_kitchen", "kitchen"},  {"shop", "workplace"},   {"diner", "workplace"},   {"staff_room", "workplace"},
  };
  for (const auto& m : kMap)
    if (kind == m.ours) return m.lighting;
  if (known) *known = false;
  return "living";
}

SleepStage sleepStageForAge(double ageYears, int adultAge, int elderAge) {
  if (ageYears < 4.0) return SleepStage::Infant;
  if (ageYears < 13.0) return SleepStage::Child;
  if (ageYears < double(adultAge)) return SleepStage::Teen;
  if (ageYears < double(elderAge)) return SleepStage::Adult;
  return SleepStage::Elder;
}

SleepHours sleepHours(SleepStage s) {
  // Data/NPC/townsfolk.json "stages" (Libs/NPC Tuning defaults). RoomLightTests checks the file.
  switch (s) {
    case SleepStage::Infant: return {6.5, 19.0};
    case SleepStage::Child: return {6.9, 20.25};
    case SleepStage::Teen: return {7.0, 22.75};
    case SleepStage::Adult: return {6.5, 22.75};
    case SleepStage::Elder: return {6.0, 21.5};
  }
  return {};
}

bool asleepAt(const SleepHours& h, double hour) {
  if (!(hour == hour)) return false;
  const double t = hour - 24.0 * std::floor(hour / 24.0);
  if (h.bed > h.wake) return t >= h.bed || t < h.wake;
  if (h.bed < h.wake) return t >= h.bed && t < h.wake;
  return false;
}

bool householdAsleep(const std::vector<SleepStage>& people, double hour) {
  if (people.empty()) return false;
  for (SleepStage s : people)
    if (!asleepAt(sleepHours(s), hour)) return false;
  return true;
}

RoomPresence roomPresence(bool people, bool asleep, bool workRoom, bool openNow) {
  RoomPresence p;
  if (workRoom) {
    p.occupied = people && openNow;
    return p;
  }
  p.occupied = people;
  p.asleep = people && asleep;
  return p;
}

double upkeepFromCondition(double condition) {
  if (!(condition == condition)) return 1.0;
  const double u = condition / 100.0;
  return u < 0.0 ? 0.0 : (u > 1.0 ? 1.0 : u);
}

} // namespace ihi
