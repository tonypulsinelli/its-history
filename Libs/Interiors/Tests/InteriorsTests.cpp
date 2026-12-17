// Tests for Libs/Interiors (a game by Apoth/TP). Owner: Interiors (INT).
#include "ItsHistoryInteriors/Interiors.h"
#include "Proof.h"

#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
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

ihi::House family() {
  ihi::House h;
  h.buildingId = 5;
  h.wear = 10;
  h.married = true;
  ihi::Occupant a, b, kid;
  a.age = 35;
  b.age = 37;
  kid.age = 8;
  h.occupants = {a, b, kid};
  return h;
}

int count(const ihi::Result& r, const std::string& group) {
  int n = 0;
  for (const ihi::Placement& p : r.placements) n += p.group == group ? 1 : 0;
  return n;
}

const ihi::Placement* bySlot(const ihi::Result& r, const std::string& slot) {
  for (const ihi::Placement& p : r.placements) {
    if (p.slot == slot) return &p;
  }
  return nullptr;
}

double param(const ihi::Result& r, const std::string& name) {
  for (const ihi::ParamValue& p : r.params) {
    if (p.name == name) return p.value;
  }
  return -1;
}

// Every group a slot, clutter rule or record names exists, and every prop's
// catalog id is in Build's catalog (we only read it).
void testDataConsistent() {
  g_test = "data consistent";
  const ihi::Data& d = data();
  CHECK(!d.rooms.empty() && !d.slots.empty() && !d.props.empty() && !d.clutter.empty());
  for (const ihi::Slot& s : d.slots) {
    CHECK_MSG(!d.group(s.group).empty(), s.id + " group " + s.group);
    CHECK_MSG(d.room(s.house, s.room) != nullptr, s.id + " room " + s.room);
    CHECK_MSG(s.yaw % 45 == 0, s.id + " yaw must be a multiple of 45");
  }
  for (const ihi::ClutterRule& c : d.clutter) CHECK_MSG(!d.group(c.group).empty(), c.id + " group " + c.group);
  for (const ihi::RecordRule& k : d.records) CHECK_MSG(!d.group(k.group).empty(), k.kind + " group " + k.group);

  std::string catalog;
  std::FILE* f = std::fopen(IHI_DATA_DIR "/../Build/catalog.csv", "rb");
  CHECK(f != nullptr);
  if (f != nullptr) {
    char buf[4096];
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) catalog.append(buf, n);
    std::fclose(f);
  }
  for (const ihi::Prop& p : d.props) {
    if (p.catalog == "-") continue;
    CHECK_MSG(catalog.find("\n" + p.catalog + ",") != std::string::npos, p.id + " catalog id " + p.catalog);
  }
}

// Tuning defaults in Interiors.h match tuning.csv.
void testTuningDefaults() {
  g_test = "tuning defaults";
  const ihi::Tuning& f = data().tuning;
  ihi::Tuning t;
  CHECK(f.elderAge == t.elderAge && f.youngHomeMaxAge == t.youngHomeMaxAge);
  CHECK(f.readerMin == t.readerMin && f.ambitiousMin == t.ambitiousMin && f.socialMin == t.socialMin);
  CHECK(f.romanticMin == t.romanticMin && f.tidyMin == t.tidyMin && f.messyMax == t.messyMax);
  CHECK(f.unhealthyMax == t.unhealthyMax && f.educatedMin == t.educatedMin);
  CHECK(f.wealthyMin == t.wealthyMin && f.poorMax == t.poorMax && f.mourningDays == t.mourningDays);
  CHECK(f.wearJitter == t.wearJitter && f.clutterGapCm == t.clutterGapCm);
}

std::vector<std::string> splitOn(const std::string& s, char sep) {
  std::vector<std::string> out(1);
  for (char c : s) {
    if (c == sep) out.emplace_back();
    else out.back() += c;
  }
  return out;
}

// True when two needs expressions can never both hold: one asks for a term
// whose every alternative the other forbids ("baby|toddler" vs "!baby+!toddler").
bool exclusive(const std::string& a, const std::string& b) {
  for (int pass = 0; pass < 2; ++pass) {
    const std::string& want = pass ? b : a;
    const std::string& deny = pass ? a : b;
    std::vector<std::string> denied = splitOn(deny, '+');
    for (const std::string& term : splitOn(want, '+')) {
      bool all = !term.empty() && term[0] != '!' && term != "-";
      for (const std::string& alt : splitOn(term, '|')) {
        bool found = false;
        for (const std::string& d : denied) found = found || d == "!" + alt;
        all = all && found;
      }
      if (all) return true;
    }
  }
  return false;
}

// Every variant of every slot fits inside its room, and floor-standing slots in a
// room don't overlap (rugs, mats and things standing on other things excepted).
void testSlotsFit() {
  g_test = "slots fit";
  const ihi::Data& d = data();
  struct Box {
    std::string house, id;
    int floor;
    ihi::Rect r;
    std::string needs;
  };
  std::vector<Box> boxes;
  for (const ihi::Slot& s : d.slots) {
    const ihi::Room* room = d.room(s.house, s.room);
    if (room == nullptr) continue;
    for (const ihi::Prop* p : d.group(s.group)) {
      bool quarter = s.yaw % 90 == 0;
      // At yaw 0 or 180 the prop faces along X, so its width runs along Y.
      bool facesX = quarter && (s.yaw / 90) % 2 == 0;
      double hx = (facesX ? p->d : p->w) / 2, hy = (facesX ? p->w : p->d) / 2;
      if (!quarter) hx = hy = (p->w + p->d) * 0.3536; // 45 degrees: bounds of the rotated box
      ihi::Rect r{s.x - hx, s.y - hy, s.x + hx, s.y + hy};
      const double tol = 2;
      bool inside = r.x0 >= room->box.x0 - tol && r.x1 <= room->box.x1 + tol && r.y0 >= room->box.y0 - tol &&
                    r.y1 <= room->box.y1 + tol;
      CHECK_MSG(inside, s.house + " " + s.id + " / " + p->id + " leaves room " + room->id);
      // Curtains and other wall-thin things hang behind whatever stands under them.
      if (!p->flat && s.z == 0 && p->d > 12) boxes.push_back(Box{s.house, s.id + "/" + p->id, room->floor, r, s.needs});
    }
  }
  for (size_t i = 0; i < boxes.size(); ++i) {
    for (size_t j = i + 1; j < boxes.size(); ++j) {
      const Box& a = boxes[i];
      const Box& b = boxes[j];
      if (a.floor != b.floor || a.house != b.house) continue;
      if (a.id.substr(0, a.id.find('/')) == b.id.substr(0, b.id.find('/'))) continue; // variants of one slot
      if (exclusive(a.needs, b.needs)) continue; // never in the same home
      // allow 3 cm of contact (chairs tucked to a table)
      ihi::Rect ra{a.r.x0 + 3, a.r.y0 + 3, a.r.x1 - 3, a.r.y1 - 3};
      CHECK_MSG(!ra.overlaps(b.r), a.house + " " + a.id + " overlaps " + b.id);
    }
  }
}

void testNeeds() {
  g_test = "needs";
  std::vector<std::string> tags = {"child", "elder", "reader"};
  CHECK(ihi::needsMet("-", tags));
  CHECK(ihi::needsMet("child", tags));
  CHECK(!ihi::needsMet("teen", tags));
  CHECK(ihi::needsMet("teen|child", tags));
  CHECK(ihi::needsMet("child+!vacant", tags));
  CHECK(!ihi::needsMet("child+!elder", tags));
  CHECK(ihi::needsMet("teen|child+reader", tags));
  CHECK(ihi::needsWeight("-") == 0 && ihi::needsWeight("a+!b") == 1 && ihi::needsWeight("a|b+c") == 2);
}

void testTags() {
  g_test = "tags";
  ihi::House h = family();
  h.occupants[0].job = "Lumber Mill";
  h.occupants[1].intelligence = 0.9;
  std::vector<std::string> t = ihi::tagsFor(h, data().tuning);
  std::set<std::string> s(t.begin(), t.end());
  CHECK(s.count("child") && s.count("family") && s.count("married") && s.count("young_home"));
  CHECK(s.count("job_lumber_mill") && s.count("reader"));
  CHECK(!s.count("vacant") && !s.count("elder") && !s.count("echo"));
  ihi::House empty;
  empty.pastSelf = true;
  empty.married = true;
  t = ihi::tagsFor(empty, data().tuning);
  s = std::set<std::string>(t.begin(), t.end());
  CHECK(s.count("vacant") && s.count("echo") && !s.count("married"));
}

void testDeterministic() {
  g_test = "deterministic";
  ihi::House h = family();
  ihi::Result a = ihi::dress(data(), h);
  ihi::Result b = ihi::dress(data(), h);
  CHECK(ihi::toJson(a, h) == ihi::toJson(b, h));
  CHECK(!a.placements.empty());
  ihi::House other = h;
  other.buildingId = 6;
  ihi::Result c = ihi::dress(data(), other);
  CHECK(ihi::resultHash(a, h) != ihi::resultHash(c, other)); // a different lot, a different mess
}

void testFamilyStory() {
  g_test = "family story";
  ihi::House h = family();
  ihi::Result r = ihi::dress(data(), h);
  CHECK(r.look == "kept");
  CHECK(count(r, "mug") > 0);
  CHECK(count(r, "toys") > 0);
  CHECK(count(r, "debris") == 0 && count(r, "leaves") == 0);
  CHECK(bySlot(r, "liv_playpen") == nullptr); // an 8-year-old has no playpen
  h.occupants.push_back(ihi::Occupant{});
  h.occupants.back().age = 1;
  r = ihi::dress(data(), h);
  const ihi::Placement* crib = bySlot(r, "bb_main");
  CHECK(crib != nullptr && crib->prop == "back_crib");
  CHECK(bySlot(r, "liv_playpen") != nullptr);
  CHECK(count(r, "baby") > 0);
  CHECK(bySlot(r, "bb_boxes") == nullptr);
}

void testVacantAging() {
  g_test = "vacant aging";
  ihi::House h;
  h.buildingId = 9;
  h.hadChildren = true;
  h.wear = 25;
  ihi::Result early = ihi::dress(data(), h);
  h.wear = 75;
  ihi::Result late = ihi::dress(data(), h);
  CHECK(early.look == "worn" && late.look == "derelict");
  CHECK(count(early, "mug") == 0); // nobody to leave a cup
  CHECK(late.taken > early.taken);
  int tipped = 0, covered = 0;
  for (const ihi::Placement& p : late.placements) {
    tipped += p.tilt ? 1 : 0;
    covered += p.covered ? 1 : 0;
  }
  CHECK(tipped > 0);
  CHECK(covered > 0);
  CHECK(count(late, "debris") > 0 && count(late, "leaves") > 0);
  CHECK(param(late, "Dust") > param(early, "Dust"));
  CHECK(param(late, "Lights") == 0);
  // An occupied home at the same Wear keeps everything upright and in place.
  ihi::House lived = family();
  lived.wear = 75;
  ihi::Result r = ihi::dress(data(), lived);
  CHECK(r.taken == 0);
  for (const ihi::Placement& p : r.placements) CHECK(p.tilt == 0 && !p.covered);
}

void testRuinAndEmptyLot() {
  g_test = "ruin and empty lot";
  ihi::House h;
  h.wear = 85;
  ihi::Result r = ihi::dress(data(), h);
  CHECK(r.stage == "ruin");
  for (const ihi::Placement& p : r.placements) CHECK(p.floor == 0);
  h.wear = 97;
  r = ihi::dress(data(), h);
  CHECK(r.look == "none" && r.placements.empty());
  // Stage edges follow the sim's "condition below N": Wear 80 is derelict, 80.5 a ruin.
  h.wear = 80;
  CHECK(ihi::dress(data(), h).stage == "derelict");
  h.wear = 80.5;
  CHECK(ihi::dress(data(), h).stage == "ruin");
  h.wear = 0;
  CHECK(ihi::dress(data(), h).stage == "new");
  h.wear = 100;
  CHECK(ihi::dress(data(), h).stage == "empty_lot");
}

void testEchoAndRecords() {
  g_test = "echo and records";
  ihi::House h = family();
  h.pastSelf = true;
  h.records = {ihi::RecordIn{42, "Diary", false, false}, ihi::RecordIn{43, "Letter", false, true},
               ihi::RecordIn{44, "Diary", true, false}, ihi::RecordIn{45, "Headstone", false, false}};
  ihi::Result r = ihi::dress(data(), h);
  int echo = 0;
  const ihi::Placement* diary = nullptr;
  const ihi::Placement* letter = nullptr;
  int records = 0;
  for (const ihi::Placement& p : r.placements) {
    echo += p.echo ? 1 : 0;
    if (p.kind == ihi::Kind::Record) ++records;
    if (p.record == 42) diary = &p;
    if (p.record == 43) letter = &p;
  }
  CHECK(echo > 0);
  CHECK(records == 2); // the destroyed diary and the headstone stay out
  CHECK(diary != nullptr && diary->hidden);   // someone else's diary is tucked away in a kept home
  CHECK(letter != nullptr && !letter->hidden);
  h.wear = 70;
  h.occupants.clear();
  r = ihi::dress(data(), h);
  for (const ihi::Placement& p : r.placements) {
    if (p.record == 42) CHECK(!p.hidden); // turned out by the time the house is derelict
  }
}

void testPlayerFurnitureWins() {
  g_test = "player furniture wins";
  ihi::House h = family();
  const ihi::Slot* sofa = nullptr;
  for (const ihi::Slot& s : data().slots) {
    if (s.id == "liv_sofa") sofa = &s;
  }
  CHECK(sofa != nullptr);
  if (sofa == nullptr) return;
  CHECK(bySlot(ihi::dress(data(), h), "liv_sofa") != nullptr);
  h.blocked.push_back(ihi::Blocked{0, ihi::Rect{sofa->x - 10, sofa->y - 10, sofa->x + 10, sofa->y + 10}});
  ihi::Result r = ihi::dress(data(), h);
  CHECK(bySlot(r, "liv_sofa") == nullptr);
  CHECK(bySlot(r, "liv_coffee") != nullptr);
}

void testFloorClutterRespectsKeepouts() {
  g_test = "floor clutter keep-outs";
  const ihi::Data& d = data();
  for (const ihi::proof::Case& c : ihi::proof::cases()) {
    ihi::Result r = ihi::dress(d, c.house);
    for (const ihi::Placement& p : r.placements) {
      if (p.kind != ihi::Kind::Clutter) continue;
      if (p.z != d.floorZ(c.house.recipe, p.floor)) continue; // on furniture, walls or ceilings
      for (const ihi::KeepOut& k : d.keepouts) {
        if (k.floor == p.floor && k.house == c.house.recipe) {
          CHECK_MSG(!k.box.contains(p.x, p.y), c.house.recipe + " " + c.name + " " + p.prop + " in " + k.id);
        }
      }
    }
  }
}

// The three INT-01 looks read as one house over three lives.
void testProofStory() {
  g_test = "proof story";
  std::vector<ihi::proof::Case> cases = ihi::proof::cases();
  CHECK(cases.size() >= 3);
  // House A's three come first, as INT-01 wrote them (their JSON must not move).
  CHECK(cases[0].name == "kept" && cases[1].name == "worn" && cases[2].name == "derelict");
  for (int i = 0; i < 3; ++i) CHECK(cases[size_t(i)].house.recipe == "house_a");
  ihi::Result kept = ihi::dress(data(), cases[0].house);
  ihi::Result worn = ihi::dress(data(), cases[1].house);
  ihi::Result derelict = ihi::dress(data(), cases[2].house);
  CHECK(kept.look == "kept" && worn.look == "worn" && derelict.look == "derelict");
  CHECK(count(kept, "toys") > 0 && count(worn, "toys") == 0);
  CHECK(count(worn, "cards") > 0);       // widowed this spring
  CHECK(count(worn, "echo_photo") > 0);  // she kept a photo of the child you were
  CHECK(count(derelict, "leaves") > 0 && derelict.taken > 0);
  CHECK(bySlot(kept, "kit_fridge") != nullptr && bySlot(worn, "kit_fridge") != nullptr);
  // The empty house keeps her furniture, not a stranger's.
  const ihi::Placement* wornSofa = bySlot(worn, "liv_sofa");
  const ihi::Placement* oldSofa = bySlot(derelict, "liv_sofa");
  CHECK(wornSofa != nullptr && oldSofa != nullptr && wornSofa->prop == oldSofa->prop);
  // Echo things are one of a kind in a home.
  CHECK(count(worn, "echo_photo") == 1 && count(derelict, "echo_keepsake") == 1);
}


// --- INT-04: the other recipes -----------------------------------------------------

int tipped(const ihi::Result& r, const std::string& group) {
  int n = 0;
  for (const ihi::Placement& p : r.placements) n += (p.group == group && p.tilt != 0) ? 1 : 0;
  return n;
}

std::vector<std::string> recipes() {
  std::vector<std::string> out;
  for (const ihi::Room& r : data().rooms) {
    bool seen = false;
    for (const std::string& o : out) seen = seen || o == r.house;
    if (!seen) out.push_back(r.house);
  }
  return out;
}

ihi::House staffed(const std::string& recipe, const std::string& job, const std::string& jobName, int staff) {
  ihi::House h = ihi::proof::workplace(recipe, job, 70, 12);
  for (int i = 0; i < staff; ++i) h.occupants.push_back(ihi::proof::worker(25 + 9 * i, jobName));
  return h;
}

// Every recipe's rooms sit apart on each floor, every keep-out touches a room of its recipe,
// every floor with rooms has a storey row, and House A's floors are where INT-01 put them.
void testRecipeLayouts() {
  g_test = "recipe layouts";
  const ihi::Data& d = data();
  std::vector<std::string> rs = recipes();
  CHECK(rs.size() >= 7);
  for (const char* want : {"house_a", "storefront", "diner", "school", "workshop", "town_hall", "farmhouse"}) {
    bool found = false;
    for (const std::string& r : rs) found = found || r == want;
    CHECK_MSG(found, std::string(want));
  }
  for (size_t i = 0; i < d.rooms.size(); ++i) {
    const ihi::Room& a = d.rooms[i];
    bool storey = false;
    for (const ihi::Storey& s : d.storeys) storey = storey || (s.house == a.house && s.floor == a.floor);
    CHECK_MSG(storey, a.house + " floor " + std::to_string(a.floor) + " has no storeys.csv row");
    for (size_t j = i + 1; j < d.rooms.size(); ++j) {
      const ihi::Room& b = d.rooms[j];
      if (a.house == b.house && a.floor == b.floor) CHECK_MSG(!a.box.overlaps(b.box), a.house + " " + a.id + " / " + b.id);
    }
  }
  for (const ihi::KeepOut& k : d.keepouts) {
    // inside the recipe's interior (the bounds of its rooms; a stairwell needn't be a room)
    ihi::Rect all{1e9, 1e9, -1e9, -1e9};
    for (const ihi::Room& r : d.rooms) {
      if (r.house != k.house) continue;
      all = ihi::Rect{std::min(all.x0, r.box.x0), std::min(all.y0, r.box.y0), std::max(all.x1, r.box.x1),
                      std::max(all.y1, r.box.y1)};
    }
    CHECK_MSG(k.box.x0 >= all.x0 && k.box.y0 >= all.y0 && k.box.x1 <= all.x1 && k.box.y1 <= all.y1, k.house + " " + k.id);
  }
  CHECK(d.floorZ("house_a", 0) == 40 && d.floorZ("house_a", 1) == 360);
  CHECK(d.ceilingHeight("house_a", 0) == 300 && d.ceilingHeight("house_a", 1) == 280);
  CHECK(d.floorZ("storefront", 1) == 460); // over a 400 cm shop storey
  CHECK(d.floorZ("no_such_recipe", 1) == 360); // unlisted recipes fall back to House A's
  CHECK(d.floorZ("town_hall", 1) == 360 && d.floorZ("farmhouse", 1) == 360);
  CHECK(d.ceilingHeight("workshop", 0) == 300);
}

// Every recipe dresses in every look, nothing leaves its room's floor, and floor-standing
// furniture sits on its floor.
void testRecipesDress() {
  g_test = "recipes dress";
  const ihi::Data& d = data();
  for (const std::string& recipe : recipes()) {
    for (double wear : {5.0, 30.0, 50.0, 70.0, 85.0}) {
      for (int vacant = 0; vacant < 2; ++vacant) {
        ihi::House h = staffed(recipe, "", "", vacant ? 0 : 3);
        h.wear = wear;
        ihi::Result r = ihi::dress(d, h);
        CHECK_MSG(!r.placements.empty(), recipe + " dresses nothing");
        for (const ihi::Placement& p : r.placements) {
          const ihi::Room* room = d.room(recipe, p.room);
          CHECK_MSG(room != nullptr && room->floor == p.floor, recipe + " " + p.prop);
          if (room == nullptr) continue;
          CHECK_MSG(p.z >= d.floorZ(recipe, p.floor) - 0.01 &&
                        p.z <= d.floorZ(recipe, p.floor) + d.ceilingHeight(recipe, p.floor) + 0.01,
                    recipe + " " + p.prop + " z");
          if (p.kind == ihi::Kind::Clutter && p.z == d.floorZ(recipe, p.floor)) {
            CHECK_MSG(room->box.contains(p.x, p.y), recipe + " " + p.prop + " outside " + room->id);
          }
        }
      }
    }
  }
}

// One storefront recipe, three workplaces: the shop floor follows the job_ tag, even shut.
void testStorefrontVariants() {
  g_test = "storefront variants";
  ihi::Result store = ihi::dress(data(), staffed("storefront", "corner_store", "Corner Store", 2));
  ihi::Result clinic = ihi::dress(data(), staffed("storefront", "clinic", "Clinic", 2));
  ihi::Result news = ihi::dress(data(), staffed("storefront", "newspaper", "Newspaper", 3));
  CHECK(count(store, "shop_gondola") == 3 && count(store, "cooler") == 2 && count(store, "exam_couch") == 0);
  CHECK(bySlot(store, "sh_register") != nullptr && bySlot(store, "sh_register")->prop == "register_shop");
  CHECK(count(store, "stock") > 0);
  CHECK(count(clinic, "exam_couch") == 1 && count(clinic, "shop_gondola") == 0 && count(clinic, "stock") == 0);
  CHECK(bySlot(clinic, "sh_counter")->prop == "counter_clinic_desk");
  CHECK(count(news, "typewriter") >= 4 && count(news, "shop_gondola") == 0 && count(news, "exam_couch") == 0);
  CHECK(count(news, "paper_bundle") > 0);
  // An unknown workplace falls back to the storefront: it reads as the corner store.
  ihi::Result other = ihi::dress(data(), staffed("storefront", "", "Hat Shop", 1));
  CHECK(count(other, "shop_gondola") == 3);
  // The owner's flat is upstairs, over the 400 cm shop storey.
  const ihi::Placement* sofa = bySlot(store, "ul_sofa");
  CHECK(sofa != nullptr && sofa->floor == 1 && sofa->z == 460);
  // Shut, the clinic is still a clinic: its job_ tag stays in extraTags.
  ihi::House shut = staffed("storefront", "clinic", "Clinic", 0);
  shut.wear = 70;
  ihi::Result r = ihi::dress(data(), shut);
  CHECK(count(r, "exam_couch") + r.taken > 0 && count(r, "shop_gondola") == 0);
  CHECK(count(r, "files") > 0);
}

// A diner closed for years: stools over, no fresh coffee, menus left on the tables.
void testDinerClosed() {
  g_test = "diner closed";
  ihi::House open = staffed("diner", "diner", "Diner", 3);
  ihi::Result o = ihi::dress(data(), open);
  CHECK(count(o, "coffee_cup") > 0 && count(o, "coffee_pot") == 1 && count(o, "menu") > 0);
  CHECK(tipped(o, "counter_stool") == 0 && count(o, "counter_stool") == 7);
  CHECK(bySlot(o, "ct_register") != nullptr && bySlot(o, "ct_register")->z == 40 + 105);
  ihi::House shut = ihi::proof::workplace("diner", "diner", 70, 66);
  shut.lastTags = ihi::tagsFor(open, data().tuning);
  ihi::Result c = ihi::dress(data(), shut);
  CHECK(c.look == "derelict");
  CHECK(tipped(c, "counter_stool") >= 4);
  CHECK(count(c, "coffee_cup") == 0 && count(c, "coffee_pot") == 0 && count(c, "pie") == 0);
  CHECK(count(c, "menu") > 0 && count(c, "menu") <= 3);
  CHECK(bySlot(c, "ct_register") == nullptr); // the till is the first thing to go
  CHECK(param(c, "Lights") == 0);
  for (const ihi::Placement& p : c.placements) CHECK(p.floor == 0); // one storey
}

// A school: chairs at the desks while it's open, up on the desks once it closes.
void testSchool() {
  g_test = "school";
  ihi::House open = ihi::proof::workplace("school", "", 71, 15);
  for (int age = 6; age < 16; ++age) open.occupants.push_back(ihi::proof::worker(age, ""));
  ihi::Result o = ihi::dress(data(), open);
  CHECK(count(o, "pupil_desk") == 36 && count(o, "pupil_chair") == 36 && count(o, "chair_upturned") == 0);
  CHECK(count(o, "teacher_desk") == 3 && count(o, "chalkboard") == 3 && count(o, "stage") == 1);
  CHECK(count(o, "school_books") > 10 && count(o, "chalk") > 0);
  CHECK(count(o, "photo") == 0); // pupils are not a family: no family photos in a school
  ihi::House shut = ihi::proof::workplace("school", "", 71, 40);
  shut.lastTags = ihi::tagsFor(open, data().tuning);
  ihi::Result c = ihi::dress(data(), shut);
  CHECK(count(c, "pupil_chair") == 0 && count(c, "chair_upturned") == 36);
  for (const ihi::Placement& p : c.placements) {
    if (p.group == "chair_upturned" && p.tilt == 0) CHECK(p.z == data().floorZ("school", p.floor) + 70);
  }
  CHECK(count(c, "apple") == 0);
  shut.pastSelf = true;
  CHECK(count(ihi::dress(data(), shut), "echo_carving") == 1);
}

// --- INT-09: more recipes -----------------------------------------------------------

int coveredOrGone(const ihi::Result& r, const std::string& group) {
  int n = 0;
  for (const ihi::Placement& p : r.placements) n += (p.group == group && (p.covered || p.tilt != 0)) ? 1 : 0;
  return n;
}

// One workshop recipe, two workplaces: the Lumber Mill by default, the Auto Shop by its job_ tag.
void testWorkshop() {
  g_test = "workshop";
  ihi::Result mill = ihi::dress(data(), staffed("workshop", "lumber_mill", "Lumber Mill", 3));
  ihi::Result garage = ihi::dress(data(), staffed("workshop", "auto_shop", "Auto Shop", 2));
  CHECK(count(mill, "saw_table") == 1 && count(mill, "log_pile") == 1 && count(mill, "lathe") == 1);
  CHECK(count(mill, "sawhorse") == 2 && count(mill, "car_lift") == 0 && count(mill, "tyre_stack") == 0);
  CHECK(count(mill, "workbench") == 2 && bySlot(mill, "wb_bench_1")->prop == "workbench_wood");
  CHECK(bySlot(mill, "wb_tools_1")->prop == "tool_wall_saws" && bySlot(mill, "wb_rack")->prop == "rack_lumber");
  CHECK(count(mill, "sawdust") > 0 && count(mill, "offcuts") > 0 && count(mill, "oil_stain") == 0);
  CHECK(count(garage, "car_lift") == 1 && count(garage, "engine_hoist") == 1 && count(garage, "tyre_stack") == 3);
  CHECK(count(garage, "oil_drums") == 1 && count(garage, "saw_table") == 0 && count(garage, "log_pile") == 0);
  CHECK(bySlot(garage, "wb_bench_1")->prop == "workbench_steel" && bySlot(garage, "wb_rack")->prop == "rack_auto");
  CHECK(bySlot(garage, "wb_tools_2")->prop == "tool_wall_spanners");
  CHECK(count(garage, "oil_stain") > 0 && count(garage, "sawdust") == 0);
  for (const ihi::Placement& p : mill.placements) CHECK(p.floor == 0); // one storey
  // Oil and rags pile up with the years.
  ihi::House tired = staffed("workshop", "auto_shop", "Auto Shop", 2);
  tired.wear = 50;
  ihi::Result t = ihi::dress(data(), tired);
  CHECK(count(t, "oil_stain") > count(garage, "oil_stain") && count(t, "rags") >= count(garage, "rags"));
  // Shut for years: the tools are off the boards, the good timber is gone, no mugs, dark.
  ihi::House shut = ihi::proof::workplace("workshop", "lumber_mill", 70, 72);
  shut.lastTags = ihi::tagsFor(ihi::House(), data().tuning);
  ihi::Result c = ihi::dress(data(), shut);
  CHECK(c.look == "derelict" && c.taken > 0 && param(c, "Lights") == 0);
  CHECK(bySlot(c, "wb_tools_1") != nullptr && bySlot(c, "wb_tools_1")->prop == "tool_wall_bare");
  CHECK(count(c, "mug") == 0 && count(c, "hand_tools") == 0 && count(c, "sawdust") > 0);
  CHECK(count(c, "car_lift") == 0); // still the mill: its job_ tag stays when it shuts
  CHECK(count(ihi::dress(data(), staffed("workshop", "auto_shop", "Auto Shop", 1)), "echo_photo") == 0);
  ihi::House echo = staffed("workshop", "auto_shop", "Auto Shop", 1);
  echo.pastSelf = true;
  CHECK(count(ihi::dress(data(), echo), "echo_photo") == 1);
}

// The town hall: registers on the shelves, the council table laid, the mayor upstairs.
void testTownHall() {
  g_test = "town hall";
  ihi::House open = ihi::proof::workplace("town_hall", "", 72, 10);
  for (int i = 0; i < 3; ++i) open.occupants.push_back(ihi::proof::worker(30 + 12 * i, "Town Hall", 0.7));
  open.records = {ihi::RecordIn{1, "BirthRecord", false, false}, ihi::RecordIn{2, "MarriageRecord", false, false},
                  ihi::RecordIn{3, "Will", false, false}, ihi::RecordIn{4, "Almanac", false, false}};
  ihi::Result o = ihi::dress(data(), open);
  CHECK(count(o, "council_table") == 1 && count(o, "council_chair") == 14 && count(o, "mayor_chair") == 2);
  CHECK(count(o, "mayor_desk") == 1 && count(o, "ballot_box") == 2 && count(o, "archive_shelf") == 5);
  CHECK(count(o, "clerk_counter") == 1 && count(o, "town_model") == 1 && count(o, "notice_rack") == 2);
  CHECK(count(o, "water_jug") > 0 && count(o, "gavel") == 1 && count(o, "notices") > 0 && count(o, "photo") == 0);
  // The registers go on the archive shelves (records.csv 'archive' first), z = shelf height.
  int registers = 0;
  for (const ihi::Placement& p : o.placements) {
    if (p.kind != ihi::Kind::Record) continue;
    ++registers;
    const ihi::Room* room = data().room("town_hall", p.room);
    CHECK_MSG(room != nullptr && (room->kind == "records_room" || room->kind == "archive_store"), p.prop + " in " + p.room);
    CHECK(p.z == data().floorZ("town_hall", p.floor) + 150);
  }
  CHECK(registers == 4);
  const ihi::Placement* mayor = bySlot(o, "my_desk");
  CHECK(mayor != nullptr && mayor->floor == 1 && mayor->z == 360);
  // Forty years of notices; shut, they fall to the floor and the dust settles.
  ihi::House worn = open;
  worn.wear = 50;
  CHECK(count(ihi::dress(data(), worn), "notices") > count(o, "notices"));
  ihi::House shut = ihi::proof::workplace("town_hall", "", 72, 72);
  shut.lastTags = ihi::tagsFor(open, data().tuning);
  ihi::Result c = ihi::dress(data(), shut);
  CHECK(c.look == "derelict" && c.taken > 0 && param(c, "Lights") == 0);
  CHECK(count(c, "notices_floor") > 0 && count(c, "dust") > count(o, "dust") && count(c, "files") > 0);
  CHECK(count(c, "water_jug") == 0 && count(c, "mug") == 0);
  CHECK(coveredOrGone(c, "council_chair") + (14 - count(c, "council_chair")) > 0);
  shut.pastSelf = true;
  CHECK(count(ihi::dress(data(), shut), "echo_register") == 1);
}

// Hollow Creek Farms: a farm kitchen and the co-op's office, the hands asleep upstairs.
void testFarmhouse() {
  g_test = "farmhouse";
  ihi::Result o = ihi::dress(data(), staffed("farmhouse", "hollow_creek_farms", "Hollow Creek Farms", 3));
  CHECK(count(o, "farm_range") == 1 && count(o, "farm_table") == 1 && count(o, "farm_bench") == 2);
  CHECK(count(o, "farm_dresser") == 1 && count(o, "boot_rack") == 1 && count(o, "feed_sacks") == 2);
  CHECK(count(o, "milk_churns") == 1 && count(o, "sack_scale") == 1 && count(o, "bed_single") == 4);
  CHECK(count(o, "eggs") == 1 && count(o, "mud") > 0 && count(o, "boots") > 0 && count(o, "pans") > 0);
  CHECK(count(o, "photo") == 0); // the hands are not a family: no family photos
  const ihi::Placement* bed = bySlot(o, "fr_bed");
  CHECK(bed != nullptr && bed->floor == 1 && bed->z == 360);
  ihi::House shut = ihi::proof::workplace("farmhouse", "hollow_creek_farms", 70, 70);
  shut.lastTags = ihi::tagsFor(ihi::House(), data().tuning);
  ihi::Result c = ihi::dress(data(), shut);
  CHECK(c.look == "derelict" && c.taken > 0 && count(c, "eggs") == 0 && count(c, "mud") == 0);
  CHECK(count(c, "straw") > count(o, "straw"));
  shut.pastSelf = true;
  CHECK(count(ihi::dress(data(), shut), "echo_carving") == 1);
}

// The INT-04 and INT-09 proof cases tell their stories.
void testWorkplaceProofs() {
  g_test = "workplace proofs";
  std::vector<ihi::proof::Case> cases = ihi::proof::cases();
  int seen = 0;
  for (const ihi::proof::Case& c : cases) {
    if (c.house.recipe == "house_a") continue;
    ++seen;
    ihi::Result r = ihi::dress(data(), c.house);
    CHECK_MSG(r.look == c.name, c.house.recipe + " " + c.name + " is " + r.look);
    if (c.name == "derelict") CHECK_MSG(c.house.occupants.empty() && r.taken > 0, c.house.recipe);
    if (c.house.pastSelf) {
      int echo = 0;
      for (const ihi::Placement& p : r.placements) echo += p.echo ? 1 : 0;
      CHECK_MSG(echo >= 1, c.house.recipe + " " + c.name + " has no Echo");
    }
  }
  CHECK(seen == 18);
}

// Windows (for Lighting): on their room's outer edge, facing out, curtains match.
void testWindows() {
  g_test = "windows";
  const ihi::Data& d = data();
  CHECK(d.windows.size() >= 8);
  int curtains = 0;
  for (const ihi::Slot& s : d.slots) curtains += s.group.rfind("curtains", 0) == 0 ? 1 : 0;
  int hung = 0;
  for (const ihi::Window& w : d.windows) {
    const ihi::Room* room = d.room(w.house, w.room);
    CHECK_MSG(room != nullptr, w.id);
    if (!room) continue;
    const ihi::Rect& b = room->box;
    // The azimuth names the wall the window is in.
    double want = w.azimuth == 0 ? b.y1 : w.azimuth == 90 ? b.x1 : w.azimuth == 180 ? b.y0 : b.x0;
    double got = (w.azimuth == 0 || w.azimuth == 180) ? w.y : w.x;
    CHECK_MSG(std::fabs(want - got) <= 1.0, w.house + "/" + w.id + " is not in its room's outer wall");
    double along = (w.azimuth == 0 || w.azimuth == 180) ? w.x : w.y;
    double lo = (w.azimuth == 0 || w.azimuth == 180) ? b.x0 : b.y0, hi = (w.azimuth == 0 || w.azimuth == 180) ? b.x1 : b.y1;
    CHECK_MSG(along - w.width / 2 >= lo - 1 && along + w.width / 2 <= hi + 1, w.house + "/" + w.id + " overhangs its wall");
    CHECK_MSG(std::fabs(w.size - std::min(1.0, w.width * w.height / 60000.0)) < 0.01, w.id + " size");
    if (w.curtain == "-") continue;
    ++hung;
    bool found = false;
    for (const ihi::Slot& s : d.slots) {
      if (s.house != w.house || s.id != w.curtain) continue;
      found = s.room == w.room && s.group.rfind("curtains", 0) == 0;
      // A curtain faces into the room, the window out of it: yaw = 270 - azimuth.
      CHECK_MSG(((s.yaw + int(w.azimuth)) % 360 + 360) % 360 == 270, w.id + " curtain faces the wrong way");
    }
    CHECK_MSG(found, w.house + "/" + w.id + " curtain " + w.curtain);
  }
  CHECK_MSG(hung == curtains, "every curtain slot hangs on a window");
}

// QA-LF-INT-1/2 and the S4 nits: bad input is refused or made safe, never UB.
bool loadPatched(const std::string& file, const std::string& find, const std::string& repl, std::string& error) {
  namespace fs = std::filesystem;
  fs::path dir = fs::temp_directory_path() / "ihi_robust";
  fs::remove_all(dir);
  fs::create_directories(dir);
  for (const std::string& name : ihi::fileNames()) {
    std::ifstream in(fs::path(IHI_DATA_DIR) / name, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (name == file) {
      size_t at = text.find(find);
      if (at != std::string::npos) text.replace(at, find.size(), repl);
    }
    std::ofstream(dir / name, std::ios::binary) << text;
  }
  ihi::Data d;
  bool ok = ihi::loadDir(dir.string(), d, error);
  fs::remove_all(dir);
  return ok;
}

void testRobustInput() {
  g_test = "robust input";
  std::string err;
  CHECK_MSG(loadPatched("", "", "", err), err); // unpatched copy loads
  CHECK(!loadPatched("rooms.csv", "house_a,living,0,", "house_a,living,5,", err) && err.find("floor") != std::string::npos);
  CHECK(!loadPatched("rooms.csv", "house_a,living,0,", "house_a,living,-1,", err));
  CHECK(!loadPatched("rooms.csv", "house_a,living,0,5,", "house_a,living,0,nan,", err));
  CHECK(!loadPatched("rooms.csv", "house_a,living,0,5,", "house_a,living,0,-1e300,", err));
  CHECK(!loadPatched("rooms.csv", "house_a,living,0,", "house_a,living,1e300,", err));

  ihi::House h = ihi::proof::cases()[0].house;
  h.occupants[0].job = "!!!";
  ihi::Result r = ihi::dress(data(), h);
  for (const std::string& t : r.tags) CHECK_MSG(t != "job_", "empty job tag");
  h.wear = std::nan("");
  h.recipe = h.recipe; // NaN wear dresses like wear 0 and prints a number
  ihi::Result rn = ihi::dress(data(), h);
  std::string j = ihi::toJson(rn, h);
  CHECK(j.find("nan") == std::string::npos && j.find("inf") == std::string::npos);
  h.wear = 0;
  CHECK(ihi::toJson(ihi::dress(data(), h), h) == ihi::toJson(rn, h));
  h.recipe = std::string("house_a");
  ihi::Placement p;
  p.prop = std::string("a\nb\x01");
  ihi::Result fake;
  fake.placements.push_back(p);
  std::string jf = ihi::toJson(fake, h);
  CHECK(jf.find("a\\u000ab\\u0001") != std::string::npos);
}

} // namespace

int main(int argc, char** argv) {
  const char* filter = argc > 1 ? argv[1] : nullptr;
  struct T {
    const char* name;
    void (*fn)();
  } tests[] = {
      {"data", testDataConsistent},       {"tuning", testTuningDefaults},   {"slots", testSlotsFit},
      {"needs", testNeeds},               {"tags", testTags},               {"deterministic", testDeterministic},
      {"family", testFamilyStory},        {"vacant", testVacantAging},      {"ruin", testRuinAndEmptyLot},
      {"echo", testEchoAndRecords},       {"player", testPlayerFurnitureWins}, {"keepout", testFloorClutterRespectsKeepouts},
      {"proof", testProofStory},
      {"layouts", testRecipeLayouts},     {"recipes", testRecipesDress},    {"storefront", testStorefrontVariants},
      {"diner", testDinerClosed},         {"school", testSchool},           {"workplace_proofs", testWorkplaceProofs},
      {"robust", testRobustInput},       {"windows", testWindows},
      {"workshop", testWorkshop},         {"town_hall", testTownHall},     {"farmhouse", testFarmhouse},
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
