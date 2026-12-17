// Tests for Libs/Interiors RoomLight.h (a game by Apoth/TP). Owner: Interiors (INT), INT-07.
// What the Unreal module asks Lighting's room model: rooms and windows, room kinds, who is
// in and asleep, upkeep, and the brighter window.
#include "ItsHistoryInteriors/Interiors.h"
#include "ItsHistoryInteriors/RoomLight.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>

#ifndef IHI_DATA_DIR
#define IHI_DATA_DIR "Data/Interiors"
#endif

namespace {

int g_failed = 0, g_checks = 0;
const char* g_test = "";

#define CHECK(cond)                                                                      \
  do {                                                                                   \
    ++g_checks;                                                                          \
    if (!(cond)) {                                                                       \
      ++g_failed;                                                                        \
      std::printf("FAIL %s: %s (%s:%d)\n", g_test, #cond, __FILE__, __LINE__);           \
    }                                                                                    \
  } while (0)

const ihi::Data& data() {
  static ihi::Data d;
  static bool loaded = false;
  if (!loaded) {
    std::string error;
    if (!ihi::loadDir(IHI_DATA_DIR, d, error)) {
      std::printf("FAIL loading data: %s\n", error.c_str());
      std::exit(1);
    }
    loaded = true;
  }
  return d;
}

bool readFile(const std::string& path, std::string& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
  return true;
}

const ihi::RoomWindows* find(const std::vector<ihi::RoomWindows>& v, const char* room) {
  for (const ihi::RoomWindows& r : v)
    if (r.room == room) return &r;
  return nullptr;
}

void testRoomWindows() {
  g_test = "room_windows";
  const std::vector<ihi::RoomWindows> house = ihi::roomWindows(data(), "house_a");
  // Every house_a room, rooms.csv order.
  size_t rooms = 0;
  for (const ihi::Room& r : data().rooms) rooms += r.house == "house_a" ? 1 : 0;
  CHECK(house.size() == rooms);
  CHECK(!house.empty() && house[0].room == "living");
  // Indices are into the recipe's own window list (GetWindows order).
  std::vector<const ihi::Window*> own;
  for (const ihi::Window& w : data().windows)
    if (w.house == "house_a") own.push_back(&w);
  size_t listed = 0;
  for (const ihi::RoomWindows& r : house) {
    for (size_t i : r.windows) {
      CHECK(i < own.size());
      if (i < own.size()) CHECK(own[i]->room == r.room);
    }
    listed += r.windows.size();
  }
  CHECK(listed == own.size()); // every window belongs to exactly one room
  const ihi::RoomWindows* bedMain = find(house, "bed_main");
  CHECK(bedMain && bedMain->windows.size() == 2 && bedMain->kind == "bedroom" && bedMain->floor == 1);
  const ihi::RoomWindows* living = find(house, "living");
  CHECK(living && living->windows.size() == 1 && living->windows[0] == 0);
  const ihi::RoomWindows* bath = find(house, "bath");
  CHECK(bath && bath->windows.empty()); // no window: WindowSize 0
  // Another recipe's indices restart at 0.
  const std::vector<ihi::RoomWindows> shop = ihi::roomWindows(data(), "storefront");
  const ihi::RoomWindows* floor = find(shop, "shop");
  CHECK(floor && floor->windows.size() == 3 && floor->windows[0] == 0);
  CHECK(ihi::roomWindows(data(), "no_such_recipe").empty());
}

void testBrighterWindow() {
  g_test = "brighter_window";
  CHECK(ihi::brighterWindow({}) == -1);
  CHECK(ihi::brighterWindow({0.0}) == 0);
  CHECK(ihi::brighterWindow({0.1, 0.3}) == 1);
  CHECK(ihi::brighterWindow({0.3, 0.1}) == 0);
  CHECK(ihi::brighterWindow({0.2, 0.2}) == 0); // tie: the first (windows.csv order)
  const double nan = std::numeric_limits<double>::quiet_NaN();
  CHECK(ihi::brighterWindow({nan, 0.05}) == 1);
  CHECK(ihi::brighterWindow({nan}) == -1);
}

void testLightingRoomKinds() {
  g_test = "lighting_room_kinds";
  bool known = false;
  CHECK(std::strcmp(ihi::lightingRoomKind("kitchen", &known), "kitchen") == 0 && known);
  CHECK(std::strcmp(ihi::lightingRoomKind("landing", &known), "landing") == 0 && known);
  CHECK(std::strcmp(ihi::lightingRoomKind("shop", &known), "workplace") == 0 && known);
  CHECK(std::strcmp(ihi::lightingRoomKind("washroom", &known), "bath") == 0 && known);
  CHECK(std::strcmp(ihi::lightingRoomKind("diner_kitchen", &known), "kitchen") == 0 && known);
  CHECK(std::strcmp(ihi::lightingRoomKind("ballroom", &known), "living") == 0 && !known);
  // Every rooms.csv kind reaches a kind Lighting knows, never its fallback.
  for (const ihi::Room& r : data().rooms) {
    ihi::lightingRoomKind(r.kind, &known);
    if (!known) std::printf("  rooms.csv kind '%s' (%s/%s) has no Lighting kind\n", r.kind.c_str(), r.house.c_str(), r.id.c_str());
    CHECK(known);
  }
  // Lighting's names are still Lighting's (Libs/Lighting kRoomNames; "landing" reads as hall there).
  std::string src;
  if (readFile(std::string(IHI_DATA_DIR) + "/../../Libs/Lighting/Private/Interior.cpp", src)) {
    for (const std::string& k : ihi::lightingRoomKinds()) {
      const bool there = src.find("\"" + k + "\"") != std::string::npos;
      if (!there) std::printf("  Lighting no longer reads room kind '%s'\n", k.c_str());
      CHECK(there);
    }
  } else {
    std::printf("  (Libs/Lighting not here: room kinds not cross-checked)\n");
  }
}

void testSleepStages() {
  g_test = "sleep_stages";
  CHECK(ihi::sleepStageForAge(0.5, 18, 61) == ihi::SleepStage::Infant);
  CHECK(ihi::sleepStageForAge(4.0, 18, 61) == ihi::SleepStage::Child);
  CHECK(ihi::sleepStageForAge(12.9, 18, 61) == ihi::SleepStage::Child);
  CHECK(ihi::sleepStageForAge(13.0, 18, 61) == ihi::SleepStage::Teen);
  CHECK(ihi::sleepStageForAge(18.0, 18, 61) == ihi::SleepStage::Adult);
  CHECK(ihi::sleepStageForAge(61.0, 18, 61) == ihi::SleepStage::Elder);
}

// The bedtimes are the NPC studio's, not ours: Data/NPC/townsfolk.json "stages".
void testSleepHoursMatchNpc() {
  g_test = "sleep_hours_npc";
  std::string text;
  if (!readFile(std::string(IHI_DATA_DIR) + "/../NPC/townsfolk.json", text)) {
    std::printf("  (Data/NPC/townsfolk.json not here: bedtimes not cross-checked)\n");
    return;
  }
  const struct {
    const char* name;
    ihi::SleepStage stage;
  } stages[] = {{"infant", ihi::SleepStage::Infant},
                {"child", ihi::SleepStage::Child},
                {"teen", ihi::SleepStage::Teen},
                {"adult", ihi::SleepStage::Adult},
                {"elder", ihi::SleepStage::Elder}};
  for (const auto& s : stages) {
    const std::string key = std::string("{ \"stage\": \"") + s.name + "\"";
    const size_t at = text.find(key);
    CHECK(at != std::string::npos);
    if (at == std::string::npos) continue;
    const size_t end = text.find('}', at);
    const std::string row = text.substr(at, end - at);
    auto number = [&](const char* field) {
      const std::string f = std::string("\"") + field + "\": ";
      const size_t p = row.find(f);
      return p == std::string::npos ? -1.0 : std::strtod(row.c_str() + p + f.size(), nullptr);
    };
    const ihi::SleepHours h = ihi::sleepHours(s.stage);
    if (number("wake") != h.wake || number("bed") != h.bed)
      std::printf("  %s: townsfolk.json wake %g bed %g, ours %g %g\n", s.name, number("wake"), number("bed"), h.wake, h.bed);
    CHECK(number("wake") == h.wake);
    CHECK(number("bed") == h.bed);
  }
}

void testAsleep() {
  g_test = "asleep";
  const ihi::SleepHours adult = ihi::sleepHours(ihi::SleepStage::Adult); // 6.5 .. 22.75
  CHECK(!ihi::asleepAt(adult, 12.0));
  CHECK(!ihi::asleepAt(adult, 22.5));
  CHECK(ihi::asleepAt(adult, 22.75));
  CHECK(ihi::asleepAt(adult, 3.0));
  CHECK(!ihi::asleepAt(adult, 6.5));
  CHECK(ihi::asleepAt(adult, 27.0));  // 3 am the next day
  CHECK(ihi::asleepAt(adult, -1.0));  // 11 pm the day before
  CHECK(!ihi::asleepAt(adult, std::numeric_limits<double>::quiet_NaN()));
  CHECK(ihi::asleepAt({8.0, 2.0}, 4.0)); // a night owl: bed after midnight
  CHECK(!ihi::asleepAt({8.0, 2.0}, 23.0));
  CHECK(!ihi::asleepAt({7.0, 7.0}, 3.0));

  using S = ihi::SleepStage;
  CHECK(!ihi::householdAsleep({}, 3.0));
  // A family: the child is down at 20:15, the house goes dark when the parents go at 22:45.
  const std::vector<S> family = {S::Adult, S::Adult, S::Child};
  CHECK(!ihi::householdAsleep(family, 21.0));
  CHECK(ihi::householdAsleep(family, 23.0));
  CHECK(ihi::householdAsleep(family, 6.4));  // all still in bed
  CHECK(!ihi::householdAsleep(family, 6.6)); // the parents are up at 6:30 (the child at 6:54)
  // An elder alone is in bed at 21:30 and up at 6.
  CHECK(ihi::householdAsleep({S::Elder}, 21.6));
  CHECK(!ihi::householdAsleep({S::Elder}, 6.0));
}

void testPresence() {
  g_test = "presence";
  // A home: occupied when someone lives there, asleep when they all are.
  ihi::RoomPresence p = ihi::roomPresence(true, false, false, false);
  CHECK(p.occupied && !p.asleep);
  p = ihi::roomPresence(true, true, false, false);
  CHECK(p.occupied && p.asleep);
  p = ihi::roomPresence(false, true, false, true);
  CHECK(!p.occupied && !p.asleep);
  // A work floor: open now, and nobody sleeps at work.
  p = ihi::roomPresence(true, true, true, true);
  CHECK(p.occupied && !p.asleep);
  p = ihi::roomPresence(true, false, true, false);
  CHECK(!p.occupied);
  p = ihi::roomPresence(false, false, true, true); // shut by the sim
  CHECK(!p.occupied);
}

void testUpkeep() {
  g_test = "upkeep";
  CHECK(ihi::upkeepFromCondition(100.0) == 1.0);
  CHECK(ihi::upkeepFromCondition(25.0) == 0.25);
  CHECK(ihi::upkeepFromCondition(0.0) == 0.0);
  CHECK(ihi::upkeepFromCondition(-5.0) == 0.0);
  CHECK(ihi::upkeepFromCondition(150.0) == 1.0);
  CHECK(ihi::upkeepFromCondition(std::numeric_limits<double>::quiet_NaN()) == 1.0);
}

} // namespace

void testForcePresence() {
  g_test = "force_presence";
  ihi::RoomPresence asleep;
  asleep.occupied = true;
  asleep.asleep = true;
  ihi::RoomPresence empty;
  // -1 (and anything else): as computed.
  const ihi::RoomPresence same = ihi::forcePresence(asleep, -1);
  CHECK(same.occupied && same.asleep);
  const ihi::RoomPresence odd = ihi::forcePresence(empty, 7);
  CHECK(!odd.occupied && !odd.asleep);
  // 0: vacant, so nobody asleep.
  const ihi::RoomPresence vac = ihi::forcePresence(asleep, 0);
  CHECK(!vac.occupied && !vac.asleep);
  // 1: occupied; asleep stays computed.
  const ihi::RoomPresence occAsleep = ihi::forcePresence(asleep, 1);
  CHECK(occAsleep.occupied && occAsleep.asleep);
  const ihi::RoomPresence occEmpty = ihi::forcePresence(empty, 1);
  CHECK(occEmpty.occupied && !occEmpty.asleep);
  // Through roomPresence: a shut work room forced occupied is in, not asleep.
  const ihi::RoomPresence work = ihi::forcePresence(ihi::roomPresence(true, true, true, false), 1);
  CHECK(work.occupied && !work.asleep);
}

void testProofCameras() {
  g_test = "proof_cameras";
  const ihi::ProofCamera street = ihi::streetProofCamera(1350.0, 350.0, 300.0);
  CHECK(street.x == 0.0 && street.y == -1350.0 && street.z == 350.0);
  CHECK(street.lookX == 0.0 && street.lookY == 0.0 && street.lookZ == 300.0);

  // House A's front room: box x 5..280, y -180..290 on floor 0 (z 40), window liv_east at
  // (280, -50): the farthest corner is (5, 290), the back-left.
  ihi::ProofCamera c;
  CHECK(ihi::roomProofCamera(data(), "house_a", "living", 40.0, 160.0, 120.0, c));
  CHECK(c.x == 45.0 && c.y == 250.0 && c.z == 200.0);
  CHECK(c.lookX == 142.5 && c.lookY == 55.0 && c.lookZ == 160.0);
  // The storefront's flat front room: box x 130..580, y -220..130 on floor 1 (z 460), first
  // window ul_front_1 at (300, -220): the farthest corner is (580, 130).
  CHECK(ihi::roomProofCamera(data(), "storefront", "up_living", 40.0, 160.0, 120.0, c));
  CHECK(c.x == 540.0 && c.y == 90.0 && c.z == 620.0);
  CHECK(c.lookX == 355.0 && c.lookY == -45.0 && c.lookZ == 580.0);
  // Inside the box, whatever the room.
  for (const ihi::Room& r : data().rooms) {
    CHECK(ihi::roomProofCamera(data(), r.house, r.id, 40.0, 160.0, 120.0, c));
    CHECK(r.box.contains(c.x, c.y));
  }
  // A huge inset stops at the middle.
  CHECK(ihi::roomProofCamera(data(), "house_a", "living", 10000.0, 160.0, 120.0, c));
  CHECK(c.x == 142.5 && c.y == 55.0);
  CHECK(!ihi::roomProofCamera(data(), "house_a", "no_such_room", 40.0, 160.0, 120.0, c));
  CHECK(!ihi::roomProofCamera(data(), "no_such_recipe", "living", 40.0, 160.0, 120.0, c));
}

void testProofShots() {
  g_test = "proof_shots";
  const std::vector<double>& h = ihi::proofHours();
  CHECK(h.size() == 4 && h[0] == 12.0 && h[1] == 19.5 && h[2] == 21.5 && h[3] == 23.5);
  CHECK(ihi::proofShotName("house_a", "street", 12.0, 1) == "house_a_street_1200_occ");
  CHECK(ihi::proofShotName("house_a", "living", 19.5, 0) == "house_a_living_1930_vac");
  CHECK(ihi::proofShotName("storefront", "living", 23.5, 1) == "storefront_living_2330_occ");
  CHECK(ihi::proofShotName("storefront", "street", 21.5, -1) == "storefront_street_2130_cur");
  CHECK(ihi::proofShotName("x", "y", 7.26, 1) == "x_y_0716_occ");
  CHECK(ihi::proofShotName("x", "y", 23.999, 0) == "x_y_0000_vac");
}

int main(int argc, char** argv) {
  const char* filter = argc > 1 ? argv[1] : nullptr;
  struct T {
    const char* name;
    void (*fn)();
  } tests[] = {
      {"room_windows", testRoomWindows},   {"brighter_window", testBrighterWindow},
      {"lighting_room_kinds", testLightingRoomKinds}, {"sleep_stages", testSleepStages},
      {"sleep_hours_npc", testSleepHoursMatchNpc},    {"asleep", testAsleep},
      {"presence", testPresence},          {"upkeep", testUpkeep},
      {"force_presence", testForcePresence}, {"proof_cameras", testProofCameras},
      {"proof_shots", testProofShots},
  };
  int ran = 0;
  for (const T& t : tests) {
    if (filter && !std::strstr(t.name, filter)) continue;
    t.fn();
    ++ran;
  }
  std::printf("%d tests, %d checks, %d failed\n", ran, g_checks, g_failed);
  return g_failed ? 1 : 0;
}
