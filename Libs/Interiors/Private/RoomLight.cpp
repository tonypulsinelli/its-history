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
      // INT-09: town hall and farmhouse
      {"lobby", "hall"},             {"upper_hall", "hall"},  {"council_office", "workplace"},
      {"council_chamber", "workplace"}, {"mayor_office", "workplace"}, {"committee_room", "workplace"},
      {"farm_office", "workplace"},  {"records_room", "back_room"}, {"archive_store", "back_room"},
      {"feed_store", "back_room"},   {"mud_room", "back_room"},     {"box_room", "back_room"},
      {"workshop", "workplace"},     {"works_office", "workplace"}, {"parts_store", "back_room"},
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

RoomPresence forcePresence(const RoomPresence& computed, int forceOccupied) {
  RoomPresence p = computed;
  if (forceOccupied == 0) {
    p.occupied = false;
    p.asleep = false;
  } else if (forceOccupied == 1) {
    p.occupied = true;
  }
  return p;
}

double upkeepFromCondition(double condition) {
  if (!(condition == condition)) return 1.0;
  const double u = condition / 100.0;
  return u < 0.0 ? 0.0 : (u > 1.0 ? 1.0 : u);
}

ProofCamera streetProofCamera(double distance, double height, double lookZ) {
  ProofCamera c;
  c.x = 0.0;
  c.y = -distance;
  c.z = height;
  c.lookX = 0.0;
  c.lookY = 0.0;
  c.lookZ = lookZ;
  return c;
}

bool roomProofCamera(const Data& data, const std::string& recipe, const std::string& room,
                     double inset, double eye, double lookHeight, ProofCamera& out) {
  const Room* r = data.room(recipe, room);
  if (!r) return false;
  const Rect& b = r->box;
  // The corner farthest from the first window (squared distances: no sqrt needed).
  double cornerX = b.x0, cornerY = b.y1;
  for (const Window& w : data.windows) {
    if (w.house != recipe || w.room != room) continue;
    const double xs[2] = {b.x0, b.x1};
    const double ys[2] = {b.y0, b.y1};
    double best = -1.0;
    for (int i = 0; i < 2; ++i) {
      for (int j = 0; j < 2; ++j) {
        const double dx = xs[i] - w.x, dy = ys[j] - w.y;
        const double d = dx * dx + dy * dy;
        if (d > best) {
          best = d;
          cornerX = xs[i];
          cornerY = ys[j];
        }
      }
    }
    break;
  }
  const double cx = (b.x0 + b.x1) * 0.5, cy = (b.y0 + b.y1) * 0.5;
  const double halfW = (b.x1 - b.x0) * 0.5, halfD = (b.y1 - b.y0) * 0.5;
  const double ix = inset < halfW ? inset : halfW;
  const double iy = inset < halfD ? inset : halfD;
  const double floorZ = data.floorZ(recipe, r->floor);
  out.x = cornerX < cx ? cornerX + ix : cornerX - ix;
  out.y = cornerY < cy ? cornerY + iy : cornerY - iy;
  out.z = floorZ + eye;
  out.lookX = cx;
  out.lookY = cy;
  out.lookZ = floorZ + lookHeight;
  return true;
}

const std::vector<double>& proofHours() {
  static const std::vector<double> hours = {12.0, 19.5, 21.5, 23.5};
  return hours;
}

std::string proofShotName(const std::string& building, const std::string& view, double hour,
                          int occupancy) {
  int minutes = static_cast<int>(hour * 60.0 + 0.5);
  if (minutes < 0) minutes = 0;
  minutes %= 24 * 60;
  const int h = minutes / 60, m = minutes % 60;
  std::string hhmm;
  hhmm += static_cast<char>('0' + h / 10);
  hhmm += static_cast<char>('0' + h % 10);
  hhmm += static_cast<char>('0' + m / 10);
  hhmm += static_cast<char>('0' + m % 10);
  const char* occ = occupancy == 1 ? "occ" : (occupancy == 0 ? "vac" : "cur");
  return building + "_" + view + "_" + hhmm + "_" + occ;
}

} // namespace ihi
