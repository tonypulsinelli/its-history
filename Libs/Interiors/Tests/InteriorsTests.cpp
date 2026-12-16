// Tests for Libs/Interiors (a game by Apoth/TP). Owner: Interiors (INT).
#include "ItsHistoryInteriors/Interiors.h"
#include "Proof.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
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
    std::string id;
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
      CHECK_MSG(inside, s.id + " / " + p->id + " leaves room " + room->id);
      // Curtains and other wall-thin things hang behind whatever stands under them.
      if (!p->flat && s.z == 0 && p->d > 12) boxes.push_back(Box{s.id + "/" + p->id, room->floor, r, s.needs});
    }
  }
  for (size_t i = 0; i < boxes.size(); ++i) {
    for (size_t j = i + 1; j < boxes.size(); ++j) {
      const Box& a = boxes[i];
      const Box& b = boxes[j];
      if (a.floor != b.floor) continue;
      if (a.id.substr(0, a.id.find('/')) == b.id.substr(0, b.id.find('/'))) continue; // variants of one slot
      if (exclusive(a.needs, b.needs)) continue; // never in the same home
      // allow 3 cm of contact (chairs tucked to a table)
      ihi::Rect ra{a.r.x0 + 3, a.r.y0 + 3, a.r.x1 - 3, a.r.y1 - 3};
      CHECK_MSG(!ra.overlaps(b.r), a.id + " overlaps " + b.id);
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
      double floorZ = p.floor == 0 ? 40 : 360;
      if (p.z != floorZ) continue; // on furniture, walls or ceilings
      for (const ihi::KeepOut& k : d.keepouts) {
        if (k.floor == p.floor && k.house == c.house.recipe) {
          CHECK_MSG(!k.box.contains(p.x, p.y), c.name + " " + p.prop + " in " + k.id);
        }
      }
    }
  }
}

// The three INT-01 looks read as one house over three lives.
void testProofStory() {
  g_test = "proof story";
  std::vector<ihi::proof::Case> cases = ihi::proof::cases();
  CHECK(cases.size() == 3);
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
