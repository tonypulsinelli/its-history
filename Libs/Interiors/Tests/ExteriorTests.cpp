// Tests for Libs/Interiors Exterior.h (a game by Apoth/TP). Owner: Interiors (INT), INT-08.
// doors.csv (loading, validation, against the kit), porch light spots, the front's facing,
// and when a window's glow is written again.
#include "ItsHistoryInteriors/Exterior.h"
#include "ItsHistoryInteriors/Interiors.h"
#include "ItsHistoryInteriors/RoomLight.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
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

#define CHECK_MSG(cond, msg)                                                             \
  do {                                                                                   \
    ++g_checks;                                                                          \
    if (!(cond)) {                                                                       \
      ++g_failed;                                                                        \
      std::printf("FAIL %s: %s: %s (%s:%d)\n", g_test, #cond, std::string(msg).c_str(), __FILE__, __LINE__); \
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

const ihi::Door* door(const std::string& house, const std::string& id) {
  for (const ihi::Door& d : data().doors) {
    if (d.house == house && d.id == id) return &d;
  }
  return nullptr;
}

// Loads a copy of Data/Interiors with one file's text patched (find -> repl).
bool loadPatched(const std::string& file, const std::string& find, const std::string& repl, std::string& error) {
  namespace fs = std::filesystem;
  fs::path dir = fs::temp_directory_path() / "ihi_exterior";
  fs::remove_all(dir);
  fs::create_directories(dir);
  bool replaced = file.empty();
  for (const std::string& name : ihi::fileNames()) {
    std::ifstream in(fs::path(IHI_DATA_DIR) / name, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (name == file) {
      size_t at = text.find(find);
      if (at != std::string::npos) {
        text.replace(at, find.size(), repl);
        replaced = true;
      }
    }
    std::ofstream(dir / name, std::ios::binary) << text;
  }
  ihi::Data d;
  bool ok = ihi::loadDir(dir.string(), d, error);
  fs::remove_all(dir);
  if (!replaced) {
    error = "patch target not found: " + find;
    return true; // reads as "loaded": the CHECK(!...) fails and says why
  }
  return ok;
}

// doors.csv loads; every recipe has its front door where World art's kit.json puts it.
void testDoorsData() {
  g_test = "doors_data";
  const ihi::Data& d = data();
  CHECK(d.doors.size() == 10);
  // Every recipe recipes.csv names (and so every recipe with rooms here) has a front door.
  for (const ihi::RecipeRow& row : d.recipes) {
    if (row.recipe == "-") continue;
    bool front = false;
    for (const ihi::Door* x : ihi::recipeDoors(d, row.recipe)) front = front || x->kind == "front";
    CHECK_MSG(front, row.recipe);
  }
  // The kit's facade cells (Data/World/kit.json): cells along actor X centred at +-150, +-450, ...;
  // the door cell, or the portico's centre. Wall lines as windows.csv.
  struct Want {
    const char* house;
    const char* id;
    double x, y;
  } wants[] = {
      {"house_a", "front", 150, -180},   {"storefront", "front", 150, -220}, {"diner", "front", 0, -220},
      {"school", "front", -150, -310},   {"workshop", "door_1", -150, -430}, {"workshop", "door_2", 150, -430},
      {"town_hall", "front", 0, -310},   {"farmhouse", "front", 150, -180},
  };
  for (const Want& w : wants) {
    const ihi::Door* x = door(w.house, w.id);
    CHECK_MSG(x != nullptr, std::string(w.house) + "/" + w.id);
    if (!x) continue;
    CHECK_MSG(x->x == w.x && x->y == w.y, std::string(w.house) + "/" + w.id + " position");
    CHECK_MSG(x->facing == 180 && x->kind == "front" && x->floor == 0, std::string(w.house) + "/" + w.id);
  }
  // Back doors only where keepout.csv has a back_door swing, and on it.
  for (const ihi::Door& x : d.doors) {
    // The threshold is the floor's top (storeys.csv).
    CHECK_MSG(x.z == d.floorZ(x.house, x.floor), x.house + "/" + x.id + " threshold");
    // A front door's swing is kept clear (keepout.csv): its centre lies in a keep-out on the inside.
    bool kept = false;
    for (const ihi::KeepOut& k : d.keepouts) {
      if (k.house != x.house || k.floor != x.floor) continue;
      if (x.kind == "back" && k.id != "back_door") continue;
      kept = kept || (x.x >= k.box.x0 && x.x <= k.box.x1 && x.y >= k.box.y0 - 1 && x.y <= k.box.y1 + 1);
    }
    CHECK_MSG(kept, x.house + "/" + x.id + " has no keep-out swing");
    CHECK_MSG(!x.note.empty(), x.house + "/" + x.id + " note");
  }
  for (const ihi::KeepOut& k : d.keepouts) {
    if (k.id != "back_door") continue;
    bool found = false;
    for (const ihi::Door& x : d.doors) found = found || (x.house == k.house && x.kind == "back");
    CHECK_MSG(found, k.house + " back_door keep-out has no back door");
  }
  // House A's and the farmhouse's front doors are where the kit's house facade puts them, so
  // their porch (SM_Porch_1x1 over the door cell x 0..300) is in front of it.
  CHECK(door("house_a", "back") != nullptr && door("house_a", "back")->facing == 0);
  CHECK(door("farmhouse", "back") != nullptr && door("farmhouse", "back")->x == -450);
  // No door opening sits under a window of the same wall (a door and a window share no cell).
  for (const ihi::Door& x : d.doors) {
    for (const ihi::Window& w : d.windows) {
      if (w.house != x.house || w.floor != x.floor || w.azimuth != x.facing) continue;
      const bool alongX = x.facing == 0 || x.facing == 180;
      const double a = alongX ? x.x : x.y, b = alongX ? w.x : w.y;
      const double gap = a > b ? a - b : b - a;
      CHECK_MSG(gap >= (x.width + w.width) / 2, x.house + "/" + x.id + " overlaps window " + w.id);
    }
  }
}

void testRecipeDoors() {
  g_test = "recipe_doors";
  const ihi::Data& d = data();
  std::vector<const ihi::Door*> w = ihi::recipeDoors(d, "workshop");
  CHECK(w.size() == 2 && w[0]->id == "door_1" && w[1]->id == "door_2");
  std::vector<const ihi::Door*> h = ihi::recipeDoors(d, "house_a");
  CHECK(h.size() == 2 && h[0]->id == "front" && h[1]->id == "back");
  CHECK(ihi::recipeDoors(d, "nowhere").empty());
  CHECK(ihi::frontAzimuth(d, "house_a") == 180);
  CHECK(ihi::frontAzimuth(d, "nowhere") == 180);
  ihi::Data fake;
  ihi::Door back;
  back.house = "x";
  back.kind = "back";
  back.facing = 0;
  fake.doors.push_back(back);
  CHECK(ihi::frontAzimuth(fake, "x") == 180); // a back door is not the front
  ihi::Door side = back;
  side.kind = "front";
  side.facing = 90;
  fake.doors.push_back(side);
  CHECK(ihi::frontAzimuth(fake, "x") == 90);
}

void testFacingAndPorch() {
  g_test = "porch";
  double fx = 9, fy = 9;
  CHECK(ihi::facingVector(0, fx, fy) && fx == 0 && fy == 1);
  CHECK(ihi::facingVector(90, fx, fy) && fx == 1 && fy == 0);
  CHECK(ihi::facingVector(180, fx, fy) && fx == 0 && fy == -1);
  CHECK(ihi::facingVector(270, fx, fy) && fx == -1 && fy == 0);
  CHECK(!ihi::facingVector(45, fx, fy) && fx == 0 && fy == -1);
  CHECK(!ihi::facingVector(std::numeric_limits<double>::quiet_NaN(), fx, fy) && fy == -1);
  // Agrees with the window facing the Unreal module uses for windows (sin, cos of the azimuth).
  const ihi::Door* front = door("house_a", "front");
  CHECK(front != nullptr);
  if (front) {
    ihi::PorchSpot s = ihi::porchLightSpot(*front, 40, 230);
    CHECK(s.x == 150 && s.y == -220 && s.z == 270);
  }
  const ihi::Door* back = door("farmhouse", "back");
  CHECK(back != nullptr);
  if (back) {
    ihi::PorchSpot s = ihi::porchLightSpot(*back, 40, 230);
    CHECK(s.x == -450 && s.y == 420 && s.z == 270);
  }
  ihi::Door east;
  east.x = 100;
  east.y = 5;
  east.z = 40;
  east.facing = 90;
  ihi::PorchSpot s = ihi::porchLightSpot(east, 40, 230);
  CHECK(s.x == 140 && s.y == 5 && s.z == 270);
  // Every front porch light is outside the building: beyond its floor's outline.
  for (const ihi::Door& x : data().doors) {
    ihi::PorchSpot p = ihi::porchLightSpot(x, 40, 230);
    bool inside = false;
    for (const ihi::Room& r : data().rooms) {
      if (r.house == x.house && r.floor == x.floor && r.box.contains(p.x, p.y)) inside = true;
    }
    CHECK_MSG(!inside, x.house + "/" + x.id + " porch light is indoors");
  }
}

void testGlowWrites() {
  g_test = "glow_writes";
  ihi::GlassGlow a;
  a.glow = 0.5;
  a.r = 1;
  a.g = 0.8;
  a.b = 0.6;
  CHECK(ihi::glowNeedsWrite(false, a, a, 0.01)); // never written
  CHECK(!ihi::glowNeedsWrite(true, a, a, 0.01));
  ihi::GlassGlow b = a;
  b.glow = 0.505;
  CHECK(!ihi::glowNeedsWrite(true, a, b, 0.01)); // under the epsilon
  b.glow = 0.52;
  CHECK(ihi::glowNeedsWrite(true, a, b, 0.01));
  b = a;
  b.b = 0.7;
  CHECK(ihi::glowNeedsWrite(true, a, b, 0.01)); // colour alone counts
  b = a;
  b.r = std::numeric_limits<double>::quiet_NaN();
  CHECK(ihi::glowNeedsWrite(true, a, b, 0.01));
  CHECK(ihi::glowNeedsWrite(true, a, a, -1.0)); // a negative epsilon writes every time
  ihi::GlassGlow off = ihi::handBackGlow();
  CHECK(off.glow == 0 && off.r == 0 && off.g == 0 && off.b == 0);
  CHECK(ihi::glowNeedsWrite(true, a, off, 0.01));
}

void testBadDoors() {
  g_test = "bad_doors";
  std::string err;
  CHECK_MSG(loadPatched("", "", "", err), err);
  const std::string row = "house_a,front,0,150,-180,40,100,210,180,front,";
  CHECK(!loadPatched("doors.csv", row, "house_a,front,0,150,-180,40,100,210,135,front,", err) &&
        err.find("facing") != std::string::npos);
  CHECK(!loadPatched("doors.csv", row, "house_a,front,0,150,-180,40,100,210,180,side,", err) &&
        err.find("kind") != std::string::npos);
  CHECK(!loadPatched("doors.csv", row, "house_a,front,0,150,-180,40,0,210,180,front,", err) &&
        err.find("opening") != std::string::npos);
  CHECK(!loadPatched("doors.csv", row, "nowhere,front,0,150,-180,40,100,210,180,front,", err) &&
        err.find("no recipe") != std::string::npos);
  CHECK(!loadPatched("doors.csv", row, "house_a,back,0,150,-180,40,100,210,180,front,", err) &&
        err.find("duplicate") != std::string::npos);
  CHECK(!loadPatched("doors.csv", row, "house_a,front,0,150,-150,40,100,210,180,front,", err) &&
        err.find("outer wall") != std::string::npos);
  CHECK(!loadPatched("doors.csv", row, "house_a,front,0,250,-180,40,100,210,180,front,", err) &&
        err.find("overhangs") != std::string::npos);
  CHECK(!loadPatched("doors.csv", row, "house_a,front,0,150,-180,nan,100,210,180,front,", err));
  CHECK(!loadPatched("doors.csv", row, "house_a,front,3,150,-180,40,100,210,180,front,", err) &&
        err.find("no rooms") != std::string::npos);
  // A recipe with no front door left.
  CHECK(!loadPatched("doors.csv", "diner,front,0,0,-220,40,120,220,180,front,", "diner,front,0,0,-220,40,120,220,180,back,", err) &&
        err.find("no front door") != std::string::npos);
  CHECK(!loadPatched("doors.csv", "house,id,floor,x,y,z,width,height,facing,kind,note",
                     "house,id,floor,x,y,z,width,height,facing,kind", err) &&
        err.find("note") != std::string::npos);
}

} // namespace

int main(int argc, char** argv) {
  const char* filter = argc > 1 ? argv[1] : nullptr;
  struct T {
    const char* name;
    void (*fn)();
  } tests[] = {
      {"doors_data", testDoorsData}, {"recipe_doors", testRecipeDoors}, {"porch", testFacingAndPorch},
      {"glow_writes", testGlowWrites}, {"bad_doors", testBadDoors},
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
