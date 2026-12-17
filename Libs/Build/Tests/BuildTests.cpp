// Tests for the build and buy mode library.
// Run: cmake -S Libs/Build -B build/bld && cmake --build build/bld && ctest --test-dir build/bld
#include "ItsHistoryBuild/Catalog.h"
#include "ItsHistoryBuild/Edit.h"
#include "ItsHistoryBuild/History.h"
#include "ItsHistoryBuild/Plan.h"
#include "ItsHistoryBuild/Town.h"
#include "ItsHistoryBuild/Undo.h"

#include <cstdio>
#include <limits>
#include <fstream>
#include <sstream>
#include <string>

using namespace ihb;

bool ihbUnrealMacroTest(); // Tests/UnrealMacroTest.cpp

static int g_fail = 0, g_pass = 0;
#define CHECK(cond)                                                                   \
  do {                                                                                \
    if (cond) ++g_pass;                                                               \
    else { ++g_fail; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); }    \
  } while (0)
#define CHECK_EQ_REF(a, b)                                                            \
  do {                                                                                \
    const auto va = (a); const auto vb = (b);                                         \
    if (va == vb) ++g_pass;                                                           \
    else { ++g_fail; std::printf("FAIL %s:%d  %s == %s (%s vs %s)\n", __FILE__, __LINE__, #a, #b, \
                                 refusalName(va), refusalName(vb)); }                 \
  } while (0)

static std::string readFile(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

static Catalog g_cat;
static Rules g_rules;

static Builder adult(double wealth = 30000) {
  Builder b;
  b.person = 101;
  b.soul = 7;
  b.ageYears = 34;
  b.wealth = wealth;
  b.owns = true;
  b.permitGranted = true;
  b.today = 1000;
  return b;
}

static Plan lot(int w = 6, int d = 7, LotKind k = LotKind::House) {
  Plan p;
  p.lot.width = w;
  p.lot.depth = d;
  p.lot.kind = k;
  return p;
}

static uint32_t put(Plan& p, const Builder& b, const Action& a) {
  uint32_t uid = 0;
  const Verdict v = apply(p, g_cat, g_rules, b, a, &uid);
  if (!v.ok()) std::printf("  (apply %s at %d,%d,%d refused: %s)\n", a.def.c_str(), a.x, a.y, a.floor, refusalName(v.refusal));
  return uid;
}

static Refusal why(const Plan& p, const Builder& b, const Action& a) { return checkAction(p, g_cat, g_rules, b, a).refusal; }

// ---------------------------------------------------------------- data

static void dataFilesLoad() {
  std::string err;
  CHECK(g_cat.parseCsv(readFile(std::string(IHB_DATA_DIR) + "/catalog.csv"), err));
  if (!err.empty()) std::printf("  catalog: %s\n", err.c_str());
  CHECK(g_cat.pieces.size() >= 40);
  Rules fromFile;
  CHECK(fromFile.parseCsv(readFile(std::string(IHB_DATA_DIR) + "/rules.csv"), err));
  CHECK(fromFile.toCsv() == Rules().toCsv()); // file and defaults agree
  // Every category has at least one piece.
  for (int c = 0; c < int(Category::Count); ++c) {
    bool any = false;
    for (const PieceDef& d : g_cat.pieces) any = any || d.category == Category(c);
    if (!any) std::printf("  no piece for %s\n", categoryName(Category(c)));
    CHECK(any);
  }
}

static void kitModulesExist() {
  // kit.json plus every file in its "module_files" list (World art splits the kit).
  const std::string worldDir = std::string(IHB_DATA_DIR) + "/../World/";
  std::string kit = readFile(worldDir + "kit.json");
  CHECK(!kit.empty());
  const size_t list = kit.find("\"module_files\"");
  if (list != std::string::npos) {
    const size_t open = kit.find('[', list), close = kit.find(']', list);
    size_t q = kit.find('"', open);
    while (open != std::string::npos && q != std::string::npos && q < close) {
      const size_t e = kit.find('"', q + 1);
      if (e == std::string::npos || e > close) break;
      const std::string more = readFile(worldDir + kit.substr(q + 1, e - q - 1));
      if (more.empty()) std::printf("  kit module file %s missing\n", kit.substr(q + 1, e - q - 1).c_str());
      CHECK(!more.empty());
      kit += more;
      q = kit.find('"', e + 1);
    }
  }
  // "INT:<propId>" pieces use Interiors' prop meshes (BLD-12): the prop must be in props.csv.
  const std::string props = "\n" + readFile(std::string(IHB_DATA_DIR) + "/../Interiors/props.csv");
  CHECK(props.size() > 1);
  for (const PieceDef& d : g_cat.pieces) {
    if (d.kitModule.compare(0, 4, "INT:") == 0) {
      const bool found = props.find("\n" + d.kitModule.substr(4) + ",") != std::string::npos;
      if (!found) std::printf("  %s: Interiors prop %s not in Data/Interiors/props.csv\n", d.id.c_str(), d.kitModule.c_str() + 4);
      CHECK(found);
      continue;
    }
    if (d.kitModule.empty() || d.kitModule.compare(0, 4, "TBD:") == 0) continue;
    size_t a = 0;
    while (a <= d.kitModule.size()) {
      size_t b = d.kitModule.find('+', a);
      if (b == std::string::npos) b = d.kitModule.size();
      const std::string id = d.kitModule.substr(a, b - a);
      const bool found = kit.find("\"" + id + "\"") != std::string::npos;
      if (!found) std::printf("  %s: kit module %s not in Data/World/kit*.json\n", d.id.c_str(), id.c_str());
      CHECK(found);
      a = b + 1;
    }
  }
}

static void badCsvIsRefused() {
  Catalog c;
  std::string err;
  CHECK(!c.parseCsv("id,category\nx,Room\n", err));
  CHECK(!err.empty());
  const std::string head = "id,category,w,d,cost,build_days,permit,wear_pct,keep_pct,survivor,signature,outdoor,teen,kit_module,label\n";
  CHECK(!c.parseCsv(head + "a,Castle,1,1,1,0,0,100,50,0,0,0,0,,A\n", err));
  CHECK(err.find("Castle") != std::string::npos);
  CHECK(!c.parseCsv(head + "a,Room,1,1,1,0,0,100,50,0,0,0,0,,A\na,Room,1,1,1,0,0,100,50,0,0,0,0,,A\n", err));
  CHECK(!c.parseCsv(head + "a,Room,1,1,x,0,0,100,50,0,0,0,0,,A\n", err));
  CHECK(c.parseCsv(head + "a,Room,1,1,1,0,0,100,50,0,0,0,0,,\"A, with comma\"\n", err));
  CHECK(c.pieces.size() == 1 && c.pieces[0].label == "A, with comma");
  Rules r;
  CHECK(!r.parseCsv("key,value\nteen_aeg,13\n", err));
  CHECK(r.parseCsv("max_storeys_house,3\n", err) && r.maxStoreysHouse == 3);
}

// ---------------------------------------------------------------- who may build

static void ageAndOwnership() {
  Plan p = lot();
  Builder b = adult();
  const uint32_t room = put(p, b, Action::place("room", 2, 2));
  CHECK(room != 0);

  Builder child = adult();
  child.ageYears = 9;
  CHECK_EQ_REF(why(p, child, Action::place("poster", 12, 12)), Refusal::TooYoung);

  // Teens (Apoth/TP, 16 Dec 2026): any interior work anywhere in the home, no additions.
  Builder teen = adult();
  teen.ageYears = 15;
  CHECK_EQ_REF(why(p, teen, Action::place("poster", 12, 12)), Refusal::Ok);
  CHECK_EQ_REF(why(p, teen, Action::place("sofa", 12, 12)), Refusal::Ok);
  CHECK_EQ_REF(why(p, teen, Action::place("paint", 2, 2)), Refusal::Ok);
  CHECK_EQ_REF(why(p, teen, Action::place("window", 2, 2, 0, Side::E)), Refusal::Ok);
  CHECK_EQ_REF(why(p, teen, Action::place("room", 3, 2)), Refusal::TeenInteriorOnly);
  CHECK_EQ_REF(why(p, teen, Action::place("pool_small", 2, 4)), Refusal::TeenInteriorOnly);
  CHECK_EQ_REF(why(p, teen, Action::place("grill", 0, 30)), Refusal::TeenInteriorOnly);   // outdoor furniture
  CHECK_EQ_REF(why(p, teen, Action::demolish(room)), Refusal::TeenInteriorOnly);
  CHECK(Refusal::TeenOwnRoomOnly == Refusal::TeenInteriorOnly); // old name still compiles
  for (const PieceDef& d : g_cat.pieces) {
    const bool interior = d.category == Category::Wall || d.category == Category::Door || d.category == Category::Window ||
                          d.category == Category::Surface || (d.category == Category::Furniture && !d.outdoor);
    CHECK(d.teen == interior);
  }
  Builder teenTenant = teen;
  teenTenant.owns = false;
  teenTenant.tenant = true;
  CHECK_EQ_REF(why(p, teenTenant, Action::place("sofa", 12, 12)), Refusal::TenantOwnRoomOnly);

  Builder stranger = adult();
  stranger.owns = false;
  CHECK_EQ_REF(why(p, stranger, Action::place("room", 3, 2)), Refusal::NotOwner);
  Builder tenant = stranger;
  tenant.tenant = true;
  tenant.ownRoom = {cellKey(2, 2, 0)};
  CHECK_EQ_REF(why(p, tenant, Action::place("sofa", 12, 12)), Refusal::Ok);
  CHECK_EQ_REF(why(p, tenant, Action::place("room", 3, 2)), Refusal::TenantOwnRoomOnly);
  CHECK_EQ_REF(why(p, tenant, Action::demolish(room)), Refusal::TenantOwnRoomOnly);

  std::vector<Refusal> av = availability(p, g_cat, g_rules, child);
  for (Refusal r : av) CHECK(r == Refusal::TooYoung);
  Builder poor = adult(300);
  av = availability(p, g_cat, g_rules, poor);
  CHECK(av[size_t(g_cat.find("pool_small"))] == Refusal::CantAfford);
  CHECK(av[size_t(g_cat.find("poster"))] == Refusal::Ok);
  CHECK(av[size_t(g_cat.find("initials_step"))] == Refusal::Ok); // signature pieces are free
}

static void moneyPermitsRepair() {
  Plan p = lot();
  Builder b = adult(1500);
  b.permitGranted = false;
  Verdict v = checkAction(p, g_cat, g_rules, b, Action::place("room", 2, 2));
  CHECK(v.refusal == Refusal::NeedsPermit);
  CHECK(v.permit && v.permitFee == g_rules.permitFee && v.permitDays == g_rules.permitDays);
  CHECK(v.cost == 900);
  b.permitGranted = true;
  v = checkAction(p, g_cat, g_rules, b, Action::place("room", 2, 2));
  CHECK(v.ok() && v.buildDays == 3);
  b.wealth = 899;
  CHECK_EQ_REF(why(p, b, Action::place("room", 2, 2)), Refusal::CantAfford);
  b.wealth = 1050;
  b.permitGranted = false; // 900 + 225 fee > 1050
  CHECK_EQ_REF(why(p, b, Action::place("room", 2, 2)), Refusal::CantAfford);
  b = adult();
  b.buildingCondition = 30;
  CHECK_EQ_REF(why(p, b, Action::place("room", 2, 2)), Refusal::NeedsRepair);
  CHECK_EQ_REF(why(p, b, Action::place("fence_picket", 0, 0, 0, Side::S)), Refusal::Ok); // fences are fine
}

// ---------------------------------------------------------------- where

static void roomsAndFloors() {
  Plan p = lot(4, 4);
  Builder b = adult();
  CHECK_EQ_REF(why(p, b, Action::place("room", 1, 0)), Refusal::InSetback);
  CHECK_EQ_REF(why(p, b, Action::place("room", 4, 1)), Refusal::OutsideLot);
  CHECK(put(p, b, Action::place("room", 1, 1)));
  CHECK_EQ_REF(why(p, b, Action::place("room", 1, 1)), Refusal::Occupied);
  CHECK_EQ_REF(why(p, b, Action::place("room", 3, 3)), Refusal::NotTouching);
  CHECK(put(p, b, Action::place("room", 2, 1)));
  // Coverage: 60% of 16 cells = 9.6, so the 10th ground cell is refused.
  int placed = 2;
  for (int y = 1; y < 4; ++y)
    for (int x = 0; x < 4; ++x)
      if (checkAction(p, g_cat, g_rules, b, Action::place("room", x, y)).ok()) { put(p, b, Action::place("room", x, y)); ++placed; }
  CHECK(placed == 9);
  int cover = 0;
  for (int y = 1; y < 4; ++y)
    for (int x = 0; x < 4; ++x) cover += why(p, b, Action::place("room", x, y)) == Refusal::TooMuchCover;
  CHECK(cover > 0);

  CHECK_EQ_REF(why(p, b, Action::place("room_upper", 1, 1, 0)), Refusal::NoSupport);
  CHECK(put(p, b, Action::place("room_upper", 1, 1, 1)));
  CHECK_EQ_REF(why(p, b, Action::place("room_upper", 1, 1, 2)), Refusal::TooTall); // house: 2 storeys
  Plan shop = lot(4, 4, LotKind::Shop);
  put(shop, b, Action::place("room", 1, 1));
  put(shop, b, Action::place("room_upper", 1, 1, 1));
  CHECK_EQ_REF(why(shop, b, Action::place("room_upper", 1, 1, 2)), Refusal::Ok);    // shop: 3

  // A floating upper room with nothing below.
  CHECK_EQ_REF(why(p, b, Action::place("room_upper", 3, 0, 1)), Refusal::NoSupport);
  CHECK_EQ_REF(why(p, b, Action::place("basement", 1, 1, -1)), Refusal::Ok);
  CHECK_EQ_REF(why(p, b, Action::place("basement", 0, 0, -1)), Refusal::NoSupport);
  // Stairs need a room above.
  CHECK_EQ_REF(why(p, b, Action::place("stairs", 2, 1, 0)), Refusal::NoSupport);
  CHECK_EQ_REF(why(p, b, Action::place("stairs", 1, 1, 0)), Refusal::Ok);
  // Roof needs a house.
  Plan empty = lot();
  CHECK_EQ_REF(why(empty, b, Action::place("roof_gable", 0, 0)), Refusal::NoSupport);
}

static void edgesAndFences() {
  Plan p = lot();
  Builder b = adult();
  put(p, b, Action::place("room", 2, 2));
  put(p, b, Action::place("room", 2, 3));
  CHECK_EQ_REF(why(p, b, Action::place("window", 4, 4, 0, Side::S)), Refusal::NotInRoom);
  CHECK_EQ_REF(why(p, b, Action::place("window", 2, 2, 0, Side::None)), Refusal::NoSupport);
  CHECK(put(p, b, Action::place("wall", 2, 2, 0, Side::N)));
  // The same edge seen from the room behind it.
  CHECK_EQ_REF(why(p, b, Action::place("door", 2, 3, 0, Side::S)), Refusal::Occupied);
  CHECK_EQ_REF(why(p, b, Action::place("door", 2, 2, 0, Side::S)), Refusal::Ok);
  // Fences stay off the house.
  CHECK_EQ_REF(why(p, b, Action::place("fence_picket", 2, 1, 0, Side::N)), Refusal::NotInYard);
  CHECK(put(p, b, Action::place("fence_picket", 0, 0, 0, Side::S)));
  CHECK_EQ_REF(why(p, b, Action::place("hedge", 0, 0, 0, Side::S)), Refusal::Occupied);
  CHECK_EQ_REF(why(p, b, Action::place("hedge", 0, 0, 0, Side::W)), Refusal::Ok);
}

static void yardAndPools() {
  Plan p = lot(6, 8);
  Builder b = adult();
  put(p, b, Action::place("room", 2, 2));
  CHECK_EQ_REF(why(p, b, Action::place("pool_small", 0, 0)), Refusal::InSetback);
  CHECK_EQ_REF(why(p, b, Action::place("pool_small", 1, 1)), Refusal::NotInYard); // covers the room
  CHECK_EQ_REF(why(p, b, Action::place("pool_small", 5, 4)), Refusal::OutsideLot); // 2 wide from x=5
  CHECK_EQ_REF(why(p, b, Action::place("pool_small", 4, 4)), Refusal::Ok);
  CHECK_EQ_REF(why(p, b, Action::place("pool_small", 3, 5, 0, Side::None, 1)), Refusal::Ok); // turned: 3 x 2
  CHECK_EQ_REF(why(p, b, Action::place("pool_small", 4, 6, 0, Side::None, 1)), Refusal::OutsideLot);
  const uint32_t pool = put(p, b, Action::place("pool_small", 4, 4));
  CHECK(pool);
  CHECK_EQ_REF(why(p, b, Action::place("tree", 5, 6)), Refusal::Occupied);
  CHECK_EQ_REF(why(p, b, Action::place("porch", 0, 5)), Refusal::NotTouching);
  CHECK_EQ_REF(why(p, b, Action::place("porch", 2, 1)), Refusal::Ok); // in the setback is fine for a porch
  // Outdoor furniture: not in rooms, not in the pool.
  CHECK_EQ_REF(why(p, b, Action::place("grill", 13, 13)), Refusal::NotInYard);
  CHECK_EQ_REF(why(p, b, Action::place("grill", 4 * kSubPerCell, 4 * kSubPerCell)), Refusal::Occupied);
  CHECK_EQ_REF(why(p, b, Action::place("grill", 0, 30)), Refusal::Ok);
}

static void furniture() {
  Plan p = lot();
  Builder b = adult();
  put(p, b, Action::place("room", 2, 2));
  put(p, b, Action::place("room", 3, 2));
  const int x0 = 2 * kSubPerCell, y0 = 2 * kSubPerCell;
  CHECK_EQ_REF(why(p, b, Action::place("sofa", 0, 0)), Refusal::NotInRoom);
  // A sofa (4 x 2) straddling two rooms is fine.
  CHECK(put(p, b, Action::place("sofa", x0 + 4, y0)));
  CHECK_EQ_REF(why(p, b, Action::place("armchair", x0 + 5, y0 + 1)), Refusal::Occupied);
  CHECK_EQ_REF(why(p, b, Action::place("armchair", x0 + 4, y0 + 2)), Refusal::Ok);
  // Turned a quarter, the sofa (now 2 x 4) runs off the back of the room.
  CHECK_EQ_REF(why(p, b, Action::place("sofa", x0, y0 + 3, 0, Side::None, 1)), Refusal::NotInRoom);
  CHECK_EQ_REF(why(p, b, Action::place("sofa", x0, y0 + 2, 0, Side::None, 1)), Refusal::Ok);
}

// ---------------------------------------------------------------- changing things

static void demolishAndReplace() {
  Plan p = lot();
  Builder b = adult(75000);
  const uint32_t r1 = put(p, b, Action::place("room", 2, 2));
  const uint32_t r2 = put(p, b, Action::place("room", 3, 2));
  const uint32_t up = put(p, b, Action::place("room_upper", 2, 2, 1));
  const uint32_t win = put(p, b, Action::place("window", 3, 2, 0, Side::E));
  const uint32_t mid = put(p, b, Action::place("wall", 2, 2, 0, Side::E)); // between r1 and r2
  const uint32_t chair = put(p, b, Action::place("armchair", 3 * kSubPerCell + 1, 2 * kSubPerCell + 1));
  const uint32_t paint = put(p, b, Action::place("paint", 3, 2));
  CHECK(r1 && r2 && up && win && mid && chair && paint);
  CHECK_EQ_REF(why(p, b, Action::demolish(r1)), Refusal::HoldsUp);
  CHECK_EQ_REF(why(p, b, Action::demolish(999)), Refusal::NoSuchPiece);
  b.permitGranted = false;
  CHECK_EQ_REF(why(p, b, Action::demolish(r2)), Refusal::NeedsPermit);
  CHECK_EQ_REF(why(p, b, Action::demolish(chair)), Refusal::Ok); // furniture needs no permit
  b.permitGranted = true;
  const Verdict v = apply(p, g_cat, g_rules, b, Action::demolish(r2));
  CHECK(v.ok());
  CHECK(v.cost < 900 * 0.1); // demolish fee minus the chair's refund
  // The window and chair and paint went with it; the shared wall stays (r1 still uses it).
  CHECK(p.indexOf(r2) < 0 && p.indexOf(win) < 0 && p.indexOf(chair) < 0 && p.indexOf(paint) < 0);
  CHECK(p.indexOf(mid) >= 0);
  CHECK(p.removed.size() == 4);
  CHECK(p.removed.back().uid == r2 && p.removed.back().how == Gone::Demolished && p.removed.back().by == b.person);

  // A new roof style replaces the old one.
  const uint32_t roof1 = put(p, b, Action::place("roof_gable", 0, 0));
  const uint32_t roof2 = put(p, b, Action::place("roof_hip", 0, 0));
  CHECK(roof1 && roof2 && p.indexOf(roof1) < 0 && p.indexOf(roof2) >= 0);
  CHECK(p.removed.back().uid == roof1 && p.removed.back().how == Gone::Replaced);
  // Furniture sells back for a refund.
  const uint32_t sofa = put(p, b, Action::place("sofa", 2 * kSubPerCell, 2 * kSubPerCell));
  const Verdict sell = checkAction(p, g_cat, g_rules, b, Action::demolish(sofa));
  CHECK(sell.ok() && sell.cost < 0);
}

static void signaturePieces() {
  Plan p = lot();
  Builder b = adult(0); // signature pieces are free
  b.wealth = 0;
  Action a = Action::place("initials_step", 1, 0);
  a.mark = "T.P. '87 100%";
  Verdict v = checkAction(p, g_cat, g_rules, b, a);
  CHECK(v.ok() && v.cost == 0);
  uint32_t uid = 0;
  apply(p, g_cat, g_rules, b, a, &uid);
  CHECK(uid && p.pieces[size_t(p.indexOf(uid))].mark == "T.P. '87 100%");
  b.signatureUsed = true;
  CHECK_EQ_REF(why(p, b, Action::place("treehouse", 4, 4)), Refusal::SignatureUsed);
  // Marks on ordinary pieces are ignored.
  Builder rich = adult();
  Action w = Action::place("tree", 3, 3);
  w.mark = "nope";
  apply(p, g_cat, g_rules, rich, w, &uid);
  CHECK(p.pieces[size_t(p.indexOf(uid))].mark.empty());
}

// ---------------------------------------------------------------- saving

static Plan sampleHouse() {
  Plan p = lot(6, 8);
  Builder b = adult(75000);
  put(p, b, Action::place("room", 2, 2));
  put(p, b, Action::place("room", 3, 2));
  put(p, b, Action::place("room", 2, 3));
  put(p, b, Action::place("room_upper", 2, 2, 1));
  put(p, b, Action::place("room_upper", 2, 3, 1));
  put(p, b, Action::place("stairs", 2, 3, 0));
  put(p, b, Action::place("basement", 3, 2, -1));
  put(p, b, Action::place("roof_gable", 0, 0));
  put(p, b, Action::place("door", 2, 2, 0, Side::S));
  put(p, b, Action::place("window", 3, 2, 0, Side::S));
  put(p, b, Action::place("window", 2, 2, 1, Side::S));
  put(p, b, Action::place("porch", 2, 1));
  put(p, b, Action::place("pool_small", 4, 4));
  put(p, b, Action::place("tree", 0, 6));
  put(p, b, Action::place("fence_picket", 0, 0, 0, Side::S));
  put(p, b, Action::place("fence_picket", 1, 0, 0, Side::S));
  put(p, b, Action::place("sofa", 3 * kSubPerCell, 2 * kSubPerCell));
  put(p, b, Action::place("piano", 2 * kSubPerCell, 2 * kSubPerCell));
  put(p, b, Action::place("bed_double", 2 * kSubPerCell, 2 * kSubPerCell, 1));
  put(p, b, Action::place("paint", 2, 2));
  Action sig = Action::place("initials_step", 3, 1);
  sig.mark = "A + T";
  put(p, b, sig);
  return p;
}

static void saveLoad() {
  const Plan p = sampleHouse();
  const std::string s = save(p);
  Plan q;
  std::string err;
  CHECK(load(s, q, err));
  if (!err.empty()) std::printf("  load: %s\n", err.c_str());
  CHECK(save(q) == s);
  CHECK(planHash(q) == planHash(p));
  CHECK(q.pieces.size() == p.pieces.size() && q.nextUid == p.nextUid);
  CHECK(!load("ihb-plan 2\nend\n", q, err));
  CHECK(!load("ihb-plan 1\nlot 3 3 house\npiece 1 room\nend\n", q, err));
  CHECK(!load("ihb-plan 1\nlot 3 3 house\n", q, err)); // truncated
  // An empty mark and a mark that is just "-" both survive.
  Plan m = lot();
  Builder b = adult();
  Action a = Action::place("initials_step", 1, 0);
  a.mark = "-";
  put(m, b, a);
  CHECK(load(save(m), q, err) && q.pieces[0].mark == "-");
}

static void wearStages() {
  CHECK(std::string(wearStage(1000)) == "new");
  CHECK(std::string(wearStage(951)) == "new");
  CHECK(std::string(wearStage(950)) == "kept");
  CHECK(std::string(wearStage(700)) == "worn");
  CHECK(std::string(wearStage(500)) == "shabby");
  CHECK(std::string(wearStage(300)) == "derelict");
  CHECK(std::string(wearStage(100)) == "ruin");
  CHECK(std::string(wearStage(40)) == "empty_lot");
}

// ---------------------------------------------------------------- between lives

static int countFate(const std::vector<FateEvent>& ev, Fate f) {
  int n = 0;
  for (const FateEvent& e : ev) n += e.fate == f;
  return n;
}

static void gapIsDeterministic() {
  GapInput g;
  g.seed = 0xC0FFEEULL;
  g.conditionAfter = 63.4;
  g.dayAfter = 20000;
  g.owners = {OwnerSpan{501, 1800, 9000, {}}, OwnerSpan{502, 24000, 15000, {}}};
  Plan a = sampleHouse(), b = sampleHouse();
  const auto ea = ageThroughGap(a, g_cat, g_rules, g);
  const auto eb = ageThroughGap(b, g_cat, g_rules, g);
  CHECK(planHash(a) == planHash(b));
  CHECK(ea.size() == eb.size());
  g.seed ^= 1;
  Plan c = sampleHouse();
  ageThroughGap(c, g_cat, g_rules, g);
  CHECK(planHash(c) != planHash(a)); // a different seed, a different history (for this seed pair)
  // Wear follows the building at the piece's own rate.
  for (const Piece& p : a.pieces) {
    if (p.renovator != kNobody || p.remnant) continue;
    const PieceDef& d = g_cat.pieces[size_t(g_cat.find(p.def))];
    const int expect = 1000 - (1000 - 634) * d.wearPct / 100;
    CHECK(p.condition10 == (expect < 0 ? 0 : expect > 1000 ? 1000 : expect));
  }
}

static void ownersFeelingsMatter() {
  // Over many seeds, a builder's kin who loved them keep more than a stranger,
  // and someone who hated them tears out more.
  int keptLoved = 0, keptStranger = 0, keptHated = 0, keptSelf = 0;
  for (uint64_t s = 1; s <= 300; ++s) {
    GapInput g;
    g.seed = s * 7919;
    g.conditionAfter = 80;
    Plan loved = sampleHouse(), stranger = sampleHouse(), hated = sampleHouse(), self = sampleHouse();
    g.owners = {OwnerSpan{600, 1500, 0, {Regard{101, 0.9, true}}}};
    ageThroughGap(loved, g_cat, g_rules, g);
    g.owners = {OwnerSpan{600, 1500, 0, {}}};
    ageThroughGap(stranger, g_cat, g_rules, g);
    g.owners = {OwnerSpan{600, 1500, 0, {Regard{101, -1.0, false}}}};
    ageThroughGap(hated, g_cat, g_rules, g);
    g.owners = {OwnerSpan{101, 1500, 0, {}}};
    ageThroughGap(self, g_cat, g_rules, g);
    keptLoved += int(loved.pieces.size());
    keptStranger += int(stranger.pieces.size());
    keptHated += int(hated.pieces.size());
    keptSelf += int(self.pieces.size());
  }
  CHECK(keptLoved > keptStranger);
  CHECK(keptStranger > keptHated);
  CHECK(keptSelf == 300 * int(sampleHouse().pieces.size()));
}

static void renovationRestores() {
  int renovated = 0;
  for (uint64_t s = 1; s <= 50; ++s) {
    Plan p = sampleHouse();
    GapInput g;
    g.seed = s;
    g.conditionAfter = 45;
    g.owners = {OwnerSpan{700, 15000, 0, {}}};
    const auto ev = ageThroughGap(p, g_cat, g_rules, g);
    renovated += countFate(ev, Fate::Renovated);
    for (const Piece& q : p.pieces)
      if (q.renovator == 700) CHECK(q.condition10 >= g_rules.renovatedCondition * 10);
  }
  CHECK(renovated > 0);
  // A poor owner never renovates.
  Plan p = sampleHouse();
  GapInput g;
  g.seed = 3;
  g.conditionAfter = 45;
  g.owners = {OwnerSpan{700, 150, 0, {}}};
  CHECK(countFate(ageThroughGap(p, g_cat, g_rules, g), Fate::Renovated) == 0);
}

static void ruinsLeaveRemnants() {
  Plan p = sampleHouse();
  GapInput g;
  g.seed = 11;
  g.conditionAfter = 12; // Ruin, not yet an empty lot
  auto ev = ageThroughGap(p, g_cat, g_rules, g);
  bool upper = false, ground = false, pool = false;
  for (const Piece& q : p.pieces) {
    const Category c = g_cat.pieces[size_t(g_cat.find(q.def))].category;
    upper = upper || c == Category::UpperRoom;
    ground = ground || (c == Category::Room && !q.remnant);
    if (c == Category::Pool) pool = !q.remnant; // a pool still stands (drained) at Ruin
  }
  if (upper || !ground || !pool) std::printf("  ruin: upper %d ground %d pool %d\n", upper, ground, pool);
  CHECK(!upper && ground && pool);
  CHECK(countFate(ev, Fate::Ruined) > 0);

  g.conditionAfter = 2; // Empty lot
  ev = ageThroughGap(p, g_cat, g_rules, g);
  for (const Piece& q : p.pieces) CHECK(q.remnant);
  bool basement = false, tree = false, step = false;
  for (const Piece& q : p.pieces) {
    basement = basement || q.def == "basement";
    tree = tree || q.def == "tree";
    step = step || (q.def == "initials_step" && q.mark == "A + T");
  }
  CHECK(basement && tree && step);
  // Remnants never block new building (a later owner can rebuild over them).
  Builder b = adult();
  b.person = 900;
  b.soul = kNobody;
  CHECK_EQ_REF(why(p, b, Action::place("room", 3, 2)), Refusal::Ok);
}

static void recognition() {
  Plan p = sampleHouse();
  std::vector<Echo> e = recognise(p, g_cat, 7);
  CHECK(!e.empty());
  CHECK(e[0].def == "initials_step" && e[0].mark == "A + T"); // signature first
  for (size_t i = 1; i < e.size(); ++i) CHECK(e[i - 1].strength >= e[i].strength);
  CHECK(recognise(p, g_cat, 8).empty());
  CHECK(recognise(p, g_cat, kNobody).empty());
  // After a stranger's tenure some things are missing; swapped decor leaves no echo.
  GapInput g;
  g.seed = 5;
  g.conditionAfter = 70;
  g.owners = {OwnerSpan{800, 750, 0, {Regard{101, -1.0, false}}}};
  const auto ev = ageThroughGap(p, g_cat, g_rules, g);
  e = recognise(p, g_cat, 7);
  int missing = 0;
  for (const Echo& x : e) missing += x.missing;
  int demolished = countFate(ev, Fate::Demolished);
  CHECK(missing == demolished);
}

static void townParcels() {
  // 2 Church Lane in Town's lots.json: parcel 2400 x 3800 cm, slope 150.1 cm.
  const Lot l = lotFromParcel(2400.0, 3800.0, 150.1, "house");
  CHECK(l.width == 8 && l.depth == 12 && l.dropCm == 150 && l.kind == LotKind::House);
  CHECK(lotFromParcel(1000.0, 899.0, 0.0, "shop").width == 3);
  CHECK(lotFromParcel(1000.0, 899.0, 0.0, "shop").depth == 2);
  CHECK(lotFromParcel(1000.0, 899.0, 0.0, "shop").kind == LotKind::Shop);
  Plan p = startingPlan(l, g_cat, g_rules, 2, 2, 2, 50);
  int rooms = 0, uppers = 0, stairs = 0, roofs = 0;
  for (const Piece& q : p.pieces) {
    CHECK(q.builder == kNobody && q.soul == kNobody && q.readyOn == 50);
    rooms += q.def == "room"; uppers += q.def == "room_upper"; stairs += q.def == "stairs"; roofs += q.def == "roof_gable";
  }
  CHECK(rooms == 4 && uppers == 4 && stairs == 1 && roofs == 1);
  CHECK(recognise(p, g_cat, 7).empty());
  Builder b = adult();
  CHECK_EQ_REF(why(p, b, Action::place("pool_small", 0, 6)), Refusal::TooSteep);
  Plan flat = startingPlan(lotFromParcel(2400.0, 3800.0, 7.4, "house"), g_cat, g_rules, 2, 2, 1, 50);
  CHECK_EQ_REF(why(flat, b, Action::place("pool_small", 0, 6)), Refusal::Ok);
  Plan q;
  std::string err;
  CHECK(load(save(p), q, err) && q.lot.dropCm == 150);
}

// Checker findings on the first draft, kept as regressions.
static void checkerRegressions() {
  // A house never loses its roof to a later owner.
  for (uint64_t seed = 1; seed <= 100; ++seed) {
    Plan p = sampleHouse();
    GapInput g;
    g.seed = seed;
    g.conditionAfter = 70;
    g.owners = {OwnerSpan{900, 750, 0, {Regard{101, -1.0, false}}}, OwnerSpan{901, 750, 0, {}}};
    ageThroughGap(p, g_cat, g_rules, g);
    int roofs = 0;
    for (const Piece& q : p.pieces) roofs += g_cat.pieces[size_t(g_cat.find(q.def))].category == Category::Roof;
    CHECK(roofs == 1);
  }
  // After a ruin no wall, door or window hangs without a room.
  {
    Plan p = sampleHouse();
    GapInput g;
    g.seed = 11;
    g.conditionAfter = 12;
    ageThroughGap(p, g_cat, g_rules, g);
    for (const Piece& q : p.pieces) {
      const Category c = g_cat.pieces[size_t(g_cat.find(q.def))].category;
      if (c != Category::Wall && c != Category::Door && c != Category::Window) continue;
      Builder b = adult();
      Plan probe = p;
      // The edge's own cell must still hold a room: placing a room there must be refused as Occupied.
      const bool hasRoom = why(probe, b, Action::place(q.floor == 0 ? "room" : "room_upper", q.x, q.y, q.floor)) == Refusal::Occupied;
      if (!hasRoom) std::printf("  floating %s at %d,%d,%d\n", q.def.c_str(), q.x, q.y, q.floor);
      CHECK(hasRoom);
    }
  }
  Plan p = lot();
  Builder b = adult();
  put(p, b, Action::place("room", 2, 2));
  // No room over outdoor furniture, or against a fence.
  CHECK(put(p, b, Action::place("bench_garden", 3 * kSubPerCell, 2 * kSubPerCell)));
  CHECK_EQ_REF(why(p, b, Action::place("room", 3, 2)), Refusal::Occupied);
  CHECK(put(p, b, Action::place("fence_picket", 2, 3, 0, Side::E)));
  CHECK_EQ_REF(why(p, b, Action::place("room", 2, 3)), Refusal::Occupied);
  // Stairs give the same answer whichever flight is built first.
  Plan s = lot(4, 4, LotKind::Shop);
  put(s, b, Action::place("room", 1, 1));
  put(s, b, Action::place("room_upper", 1, 1, 1));
  put(s, b, Action::place("room_upper", 1, 1, 2));
  Plan s2 = s;
  CHECK(put(s, b, Action::place("stairs", 1, 1, 1)));
  CHECK_EQ_REF(why(s, b, Action::place("stairs", 1, 1, 0)), Refusal::Occupied);
  CHECK(put(s2, b, Action::place("stairs", 1, 1, 0)));
  CHECK_EQ_REF(why(s2, b, Action::place("stairs", 1, 1, 1)), Refusal::Occupied);
  // Demolishing the last room takes the roof with it.
  Plan one = lot();
  const uint32_t r = put(one, b, Action::place("room", 2, 2));
  const uint32_t roof = put(one, b, Action::place("roof_flat", 0, 0));
  apply(one, g_cat, g_rules, b, Action::demolish(r));
  CHECK(one.indexOf(roof) < 0);
  // Saves with Windows line ends load; duplicate uids and duplicate rules don't.
  Plan h = sampleHouse();
  std::string crlf;
  for (char c : save(h)) { if (c == '\n') crlf += '\r'; crlf += c; }
  Plan q;
  std::string err;
  CHECK(load(crlf, q, err) && planHash(q) == planHash(h));
  CHECK(!load("ihb-plan 1\nlot 3 3 house 0\nnext 5\npiece 1 room 1 1 0 - 0 1000 -1 -1 0 0 -1 0 -\npiece 1 room 1 2 0 - 0 1000 -1 -1 0 0 -1 0 -\nend\n", q, err));
  Rules rr;
  CHECK(!rr.parseCsv("teen_age,13\nteen_age,14\n", err));
  CHECK(lotFromParcel(900.0, 900.0, -40.0, "").dropCm == 40 && lotFromParcel(900.0, 900.0, 0.0, "").kind == LotKind::House);
}

// UI (COL-15): the panel and the cursor must agree on money, and a refused
// spot still carries its real price.
static void panelAgreesWithCursor() {
  Plan p = lot();
  Builder b = adult(1050);
  b.permitGranted = false;
  put(p, adult(), Action::place("room", 2, 2));
  // $1,050 covers a $900 room but not the $225 permit as well.
  CHECK(availability(p, g_cat, g_rules, b)[size_t(g_cat.find("room"))] == Refusal::CantAfford);
  CHECK_EQ_REF(why(p, b, Action::place("room", 3, 2)), Refusal::CantAfford);
  b.permitGranted = true;
  CHECK(availability(p, g_cat, g_rules, b)[size_t(g_cat.find("room"))] == Refusal::Ok);
  // Refused spots keep their price and time.
  const Verdict v = checkAction(p, g_cat, g_rules, b, Action::place("room", 0, 0)); // in the setback
  CHECK(v.refusal == Refusal::InSetback && v.cost == 900 && v.buildDays == 3 && v.permit && v.permitFee == g_rules.permitFee);
  Builder kid = b;
  kid.ageYears = 8;
  const Verdict k = checkAction(p, g_cat, g_rules, kid, Action::place("pool_small", 2, 4));
  CHECK(k.refusal == Refusal::TooYoung && k.cost == 4050 && k.buildDays == 7);
  CHECK(checkAction(p, g_cat, g_rules, b, Action::place("castle", 1, 1)).cost == 0);
  // A refused demolish still carries its price and permit.
  Builder owner = adult();
  const uint32_t r1 = p.pieces[0].uid;
  put(p, owner, Action::place("room_upper", 2, 2, 1));
  const Verdict dv = checkAction(p, g_cat, g_rules, owner, Action::demolish(r1));
  CHECK(dv.refusal == Refusal::HoldsUp && dv.cost == 90 && dv.permit && dv.permitFee == g_rules.permitFee);
  // Every piece: the panel says Ok exactly when the cheapest spot is affordable.
  for (const PieceDef& d : g_cat.pieces)
    for (int granted = 0; granted < 2; ++granted) {
      Builder w = adult(double(d.cost) + 224);
      w.permitGranted = granted != 0;
      const bool affordable = d.signature || !d.permit || w.permitGranted || double(d.cost) + g_rules.permitFee <= w.wealth;
      const Refusal r = availability(p, g_cat, g_rules, w)[size_t(g_cat.find(d.id))];
      CHECK(r == (affordable ? Refusal::Ok : Refusal::CantAfford));
    }
}

// Heritage listing (Apoth/TP, 16 Dec 2026): later owners keep far more.
static void heritageListing() {
  int keptListed = 0, keptPlain = 0;
  for (uint64_t s = 1; s <= 300; ++s) {
    GapInput g;
    g.seed = s * 104729;
    g.conditionAfter = 80;
    g.owners = {OwnerSpan{600, 1500, 0, {Regard{101, -1.0, false}}}};
    Plan plain = sampleHouse(), listed = sampleHouse();
    ageThroughGap(plain, g_cat, g_rules, g);
    g.listed = true;
    ageThroughGap(listed, g_cat, g_rules, g);
    keptPlain += int(plain.pieces.size());
    keptListed += int(listed.pieces.size());
  }
  CHECK(keptListed > keptPlain);
}

// ---------------------------------------------------------------- empty lots (BLD-06)

static int countDef(const std::vector<Action>& kit, const char* def) {
  int n = 0;
  for (const Action& a : kit) n += a.def == def;
  return n;
}

static void habitableHomes() {
  std::string reason;
  Plan p = lot();
  CHECK(!habitable(p, g_cat, 1000, &reason) && !reason.empty());
  CHECK(!habitable(p, g_cat, 1000)); // no reason wanted
  Builder b = adult(); // today 1000; rooms take 3 days, roofs 2, doors 0
  put(p, b, Action::place("room", 2, 2));
  put(p, b, Action::place("room", 2, 3));
  put(p, b, Action::place("roof_gable", 0, 0));
  // Unfinished rooms.
  CHECK(!habitable(p, g_cat, 1001, &reason) && reason == "The rooms aren't finished yet.");
  // No door at all, then a door only between the two rooms.
  CHECK(!habitable(p, g_cat, 1010, &reason) && reason == "There's no door to the outside.");
  const uint32_t inner = put(p, b, Action::place("door", 2, 2, 0, Side::N));
  CHECK(inner);
  CHECK(!habitable(p, g_cat, 1010, &reason) && reason == "There's no door to the outside.");
  // A front door: then it's a home.
  put(p, b, Action::place("door", 2, 2, 0, Side::S));
  CHECK(habitable(p, g_cat, 1010, &reason) && reason.empty());
  // No roof.
  Plan noRoof = p;
  for (size_t i = 0; i < noRoof.pieces.size(); ++i)
    if (noRoof.pieces[i].def == "roof_gable") noRoof.pieces.erase(noRoof.pieces.begin() + long(i));
  CHECK(!habitable(noRoof, g_cat, 1010, &reason) && reason == "There's no roof.");
  // An unfinished roof on finished rooms.
  Plan lateRoof = p;
  for (Piece& q : lateRoof.pieces) if (q.def == "roof_gable") q.readyOn = 2000;
  CHECK(!habitable(lateRoof, g_cat, 1010, &reason) && reason == "The roof isn't finished yet.");
  // Remnants don't count.
  Plan ruin = p;
  for (Piece& q : ruin.pieces) q.remnant = true;
  CHECK(!habitable(ruin, g_cat, 1010, &reason) && reason == "There's no house here yet.");
  // The town's starting house is a home from its first day.
  CHECK(habitable(startingPlan(lot(6, 8).lot, g_cat, g_rules, 2, 2, 2, 50), g_cat, 50));
}

static void lotPrices() {
  Lot l = lot(8, 12).lot;
  CHECK(lotPrice(l, g_rules) == 96 * g_rules.lotPricePerCell);
  l.kind = LotKind::Shop;
  CHECK(lotPrice(l, g_rules) == 2 * 96 * g_rules.lotPricePerCell);
  l.kind = LotKind::Civic;
  CHECK(lotPrice(l, g_rules) == 2 * 96 * g_rules.lotPricePerCell);
  CHECK(lotPrice(lot(0, 5).lot, g_rules) == 0);
  // About a tenth of a room per cell (GPL-07: land is cheap next to building).
  const int room = g_cat.pieces[size_t(g_cat.find("room"))].cost;
  CHECK(g_rules.lotPricePerCell * 10 >= room - 30 && g_rules.lotPricePerCell * 10 <= room + 30);
}

static void houseKits() {
  // A two-room kit on an empty lot: rooms, a street door, windows, a roof.
  Plan p = lot(6, 8);
  const std::vector<Action> kit = houseKit(p, g_cat, g_rules, 2, 1);
  CHECK(countDef(kit, "room") == 2 && countDef(kit, "door") == 1 && countDef(kit, "roof_gable") == 1);
  CHECK(countDef(kit, "window") >= 1 && countDef(kit, "window") <= 2);
  CHECK(countDef(kit, "stairs") == 0 && countDef(kit, "room_upper") == 0);
  for (const Action& a : kit)
    if (a.def == "door") CHECK(a.side == Side::S && a.y == g_rules.setbackCells);
  Builder b = adult(75000);
  const Verdict price = priceKit(p, g_cat, g_rules, b, kit);
  CHECK(price.ok());
  // Price: the pieces' sum less the kit discount; one permit fee per permit piece.
  long long sum = 0;
  int permits = 0, days = 0;
  for (const Action& a : kit) {
    const PieceDef& d = g_cat.pieces[size_t(g_cat.find(a.def))];
    sum += d.cost;
    permits += d.permit;
    days = d.buildDays > days ? d.buildDays : days;
  }
  CHECK(price.cost == double(sum - sum * g_rules.kitDiscountPct / 100));
  CHECK(price.cost < double(sum));
  CHECK(price.permit && permits > 0 && price.permitFee == g_rules.permitFee && price.permitDays == g_rules.permitDays);
  CHECK(price.buildDays == days);
  CHECK(p.pieces.empty()); // pricing never changes the plan
  // Apply it, then it's a home once the last piece is finished.
  Plan built = p;
  CHECK(applyKit(built, g_cat, g_rules, b, kit).ok());
  CHECK(int(built.pieces.size()) == int(kit.size()));
  CHECK(!habitable(built, g_cat, b.today));
  CHECK(habitable(built, g_cat, b.today + price.buildDays));
  for (const Piece& q : built.pieces) CHECK(q.builder == b.person && q.soul == b.soul && q.builtOn == b.today);

  // Two storeys: stairs and the upper floor come too.
  const std::vector<Action> tall = houseKit(p, g_cat, g_rules, 4, 2);
  CHECK(countDef(tall, "room") == 4 && countDef(tall, "room_upper") == 4 && countDef(tall, "stairs") == 1);
  Plan tallBuilt = p;
  CHECK(applyKit(tallBuilt, g_cat, g_rules, b, tall).ok());
  CHECK(habitable(tallBuilt, g_cat, b.today + 10));
  // A house lot allows two storeys, so a three-storey ask becomes two.
  CHECK(countDef(houseKit(p, g_cat, g_rules, 2, 3), "room_upper") == 2);

  // Small lots: shrunk to coverage. A 3 x 3 lot allows 5 ground cells (60%), 6 outside the setback.
  const std::vector<Action> small = houseKit(lot(3, 3), g_cat, g_rules, 9, 1);
  CHECK(countDef(small, "room") == 5);
  Plan smallBuilt = lot(3, 3);
  CHECK(applyKit(smallBuilt, g_cat, g_rules, b, small).ok());
  CHECK(houseKit(lot(1, 1), g_cat, g_rules, 2, 1).empty()); // all setback
  CHECK(countDef(houseKit(lot(1, 2), g_cat, g_rules, 2, 1), "room") == 1);
  // Large lots: a compact block centred on the frontage.
  Plan large = lot(20, 30);
  const std::vector<Action> big = houseKit(large, g_cat, g_rules, 6, 2);
  CHECK(countDef(big, "room") == 6);
  int minX = 99, maxX = -1, maxY = -1;
  for (const Action& a : big)
    if (a.def == "room") { minX = a.x < minX ? a.x : minX; maxX = a.x > maxX ? a.x : maxX; maxY = a.y > maxY ? a.y : maxY; }
  CHECK(maxX - minX + 1 == 3 && maxY == g_rules.setbackCells + 1); // 3 wide, 2 deep
  CHECK(minX + maxX == 19 || minX + maxX == 18);                     // centred
  CHECK(applyKit(large, g_cat, g_rules, b, big).ok());
  // Sloped lots: a house doesn't mind (only pools do).
  Plan slope = lot(8, 12);
  slope.lot.dropCm = 300;
  const std::vector<Action> sk = houseKit(slope, g_cat, g_rules, 3, 1);
  CHECK(countDef(sk, "room") == 3);
  CHECK(applyKit(slope, g_cat, g_rules, b, sk).ok());
  // Something in the way: the house moves aside (remnants don't count as in the way).
  Plan treed = lot(6, 8);
  put(treed, b, Action::place("tree", 2, 1));
  put(treed, b, Action::place("tree", 3, 1));
  const std::vector<Action> moved = houseKit(treed, g_cat, g_rules, 2, 1);
  CHECK(countDef(moved, "room") == 2);
  CHECK(applyKit(treed, g_cat, g_rules, b, moved).ok());
  // An empty lot's building is "derelict" in the sim; nothing to repair there.
  Builder lowCondition = b;
  lowCondition.buildingCondition = 2;
  CHECK(priceKit(p, g_cat, g_rules, lowCondition, kit).ok());
  CHECK_EQ_REF(priceKit(built, g_cat, g_rules, lowCondition, {Action::place("roof_flat", 0, 0)}).refusal,
               Refusal::NeedsRepair); // a standing house still needs repair first
}

static void kitRefusals() {
  Plan p = lot(6, 8);
  const std::vector<Action> kit = houseKit(p, g_cat, g_rules, 2, 1);
  const Verdict full = priceKit(p, g_cat, g_rules, adult(75000), kit);
  Builder stranger = adult(75000);
  stranger.owns = false;
  Verdict v = priceKit(p, g_cat, g_rules, stranger, kit);
  CHECK_EQ_REF(v.refusal, Refusal::NotOwner);
  CHECK(v.cost == full.cost && v.buildDays == full.buildDays); // the whole price, refused or not
  Builder teen = adult(75000);
  teen.ageYears = 16;
  CHECK_EQ_REF(priceKit(p, g_cat, g_rules, teen, kit).refusal, Refusal::TeenInteriorOnly);
  Builder kid = adult(75000);
  kid.ageYears = 8;
  CHECK_EQ_REF(priceKit(p, g_cat, g_rules, kid, kit).refusal, Refusal::TooYoung);
  // Money is checked on the total, with permit fees unless granted.
  Builder exact = adult(full.cost);
  CHECK(priceKit(p, g_cat, g_rules, exact, kit).ok());
  exact.permitGranted = false;
  CHECK_EQ_REF(priceKit(p, g_cat, g_rules, exact, kit).refusal, Refusal::CantAfford);
  exact.wealth = full.cost + full.permitFee;
  CHECK(priceKit(p, g_cat, g_rules, exact, kit).ok()); // permits reported, not refused
  // applyKit needs the permit, like apply().
  Plan waiting = p;
  CHECK_EQ_REF(applyKit(waiting, g_cat, g_rules, exact, kit).refusal, Refusal::NeedsPermit);
  CHECK(waiting.pieces.empty());
  // All or nothing: a dollar short builds nothing.
  Builder poor = adult(full.cost - 1);
  Plan q = p;
  const uint64_t before = planHash(q);
  CHECK_EQ_REF(applyKit(q, g_cat, g_rules, poor, kit).refusal, Refusal::CantAfford);
  CHECK(planHash(q) == before);
  // All or nothing: a refusal halfway (a tree on the last room's cell) builds nothing.
  Plan blocked = p;
  const Action& last = kit[1]; // the second room
  put(blocked, adult(), Action::place("tree", last.x, last.y));
  const uint64_t blockedHash = planHash(blocked);
  const Verdict bv = applyKit(blocked, g_cat, g_rules, adult(75000), kit);
  CHECK_EQ_REF(bv.refusal, Refusal::Occupied);
  CHECK(bv.blocker != 0 && planHash(blocked) == blockedHash);
  // Hard refusals of other kinds come through: a pool kit on a slope.
  Plan steep = lot(8, 12);
  steep.lot.dropCm = 300;
  std::vector<Action> withPool = houseKit(steep, g_cat, g_rules, 2, 1);
  withPool.push_back(Action::place("pool_small", 0, 6));
  CHECK_EQ_REF(priceKit(steep, g_cat, g_rules, adult(75000), withPool).refusal, Refusal::TooSteep);
}

static void kitsAreDeterministic() {
  Plan a = lot(7, 9), c = lot(7, 9);
  const std::vector<Action> ka = houseKit(a, g_cat, g_rules, 3, 2), kc = houseKit(c, g_cat, g_rules, 3, 2);
  CHECK(ka.size() == kc.size());
  CHECK(applyKit(a, g_cat, g_rules, adult(75000), ka).ok() && applyKit(c, g_cat, g_rules, adult(75000), kc).ok());
  CHECK(planHash(a) == planHash(c));
  std::printf("Build kit hash: %016llx\n", (unsigned long long)planHash(a));
  CHECK(planHash(a) == 0xb9cd9d99129e245cULL); // GCC and Clang agree; MSVC is checked in CI
}


// ---------------------------------------------------------------- town builders

static Builder townsfolk(double wealth = 15000) {
  Builder b;
  b.person = 900;
  b.soul = kNobody;
  b.ageYears = 52;
  b.wealth = wealth;
  b.owns = true;
  b.today = 5000;
  return b;
}

// A plan aged to `condition` by one stranger, so pieces are worn (or remnants).
static Plan agedHouse(double condition, uint64_t seed = 77) {
  Plan p = sampleHouse();
  GapInput g;
  g.seed = seed;
  g.conditionAfter = condition;
  ageThroughGap(p, g_cat, g_rules, g);
  return p;
}

static bool isRoomCat(Category c) { return c == Category::Room || c == Category::UpperRoom; }

static bool samePlace(const Action& a, const Action& b) {
  return a.kind == b.kind && a.def == b.def && a.x == b.x && a.y == b.y && a.floor == b.floor && a.side == b.side &&
         a.rot == b.rot && a.uid == b.uid;
}

static void restoreActions() {
  Plan p = agedHouse(30);
  uint32_t porch = 0;
  for (const Piece& x : p.pieces) if (x.def == "porch") porch = x.uid;
  const int pi = p.indexOf(porch);
  CHECK(pi >= 0);
  const int worn = 1000 - p.pieces[size_t(pi)].condition10;
  CHECK(worn > 0);
  Builder b = townsfolk();
  Verdict v = checkAction(p, g_cat, g_rules, b, Action::restore(porch));
  CHECK(v.ok() && !v.permit && v.cost == double((450 * worn + 999) / 1000));
  CHECK(apply(p, g_cat, g_rules, b, Action::restore(porch)).ok());
  const Piece& q = p.pieces[size_t(p.indexOf(porch))];
  CHECK(q.condition10 == 1000 && q.renovator == 900 && q.builder == 101 && q.soul == 7);
  bool restored = false;
  for (const Echo& e : recognise(p, g_cat, 7)) restored = restored || (e.uid == porch && e.restoredByOther);
  CHECK(restored);
  // Children and strangers can't; a missing piece is NoSuchPiece.
  Builder kid = b;
  kid.ageYears = 9;
  CHECK_EQ_REF(why(p, kid, Action::restore(porch)), Refusal::TooYoung);
  Builder stranger = b;
  stranger.owns = false;
  CHECK_EQ_REF(why(p, stranger, Action::restore(porch)), Refusal::NotOwner);
  CHECK_EQ_REF(why(p, b, Action::restore(9999)), Refusal::NoSuchPiece);
  // A remnant pool is rebuilt at full price with its permit, if its spot is free.
  Plan ruin = agedHouse(2);
  int pool = -1;
  for (const Piece& x : ruin.pieces) if (x.def == "pool_small") pool = int(x.uid);
  CHECK(pool > 0 && ruin.pieces[size_t(ruin.indexOf(uint32_t(pool)))].remnant);
  Builder rich = townsfolk(75000);
  v = checkAction(ruin, g_cat, g_rules, rich, Action::restore(uint32_t(pool)));
  CHECK_EQ_REF(v.refusal, Refusal::NeedsPermit);
  CHECK(v.cost == 4050 && v.permit && v.buildDays == 7);
  rich.permitGranted = true;
  Plan covered = ruin;
  CHECK(put(covered, rich, Action::place("patio", 4, 5)) != 0); // over the outline
  CHECK_EQ_REF(why(covered, rich, Action::restore(uint32_t(pool))), Refusal::Occupied);
  CHECK(apply(ruin, g_cat, g_rules, rich, Action::restore(uint32_t(pool))).ok());
  const Piece& np = ruin.pieces[size_t(ruin.indexOf(uint32_t(pool)))];
  CHECK(!np.remnant && np.readyOn == rich.today + 7 && np.renovator == 900 && np.soul == 7);
}

static void townProjectsAreDeterministic() {
  const Plan p = agedHouse(60);
  int some = 0;
  for (uint64_t s = 1; s <= 400; ++s) {
    const std::vector<Action> a = townProject(p, g_cat, g_rules, townsfolk(), s);
    const std::vector<Action> b = townProject(p, g_cat, g_rules, townsfolk(), s);
    CHECK(a.size() == b.size() && a.size() <= 1);
    if (!a.empty() && !b.empty()) CHECK(samePlace(a[0], b[0]));
    some += int(a.size());
    if (!townProjectRolls(g_rules, s)) CHECK(a.empty());
  }
  CHECK(some > 0);
}

static void townProjectsNeedAnAdultOwnerWithMoney() {
  const Plan p = agedHouse(60);
  Builder kid = townsfolk(), teen = townsfolk(), broke = townsfolk(0), tenant = townsfolk(), debt = townsfolk(-50);
  kid.ageYears = 8;
  teen.ageYears = 16;
  tenant.owns = false;
  tenant.tenant = true;
  int n = 0;
  for (uint64_t s = 1; s <= 2000; ++s)
    n += int(townProject(p, g_cat, g_rules, kid, s).size() + townProject(p, g_cat, g_rules, teen, s).size() +
             townProject(p, g_cat, g_rules, broke, s).size() + townProject(p, g_cat, g_rules, tenant, s).size() +
             townProject(p, g_cat, g_rules, debt, s).size());
  CHECK(n == 0);
}

// Many seeds, applied: within budget, on the lot, and a player's work is never torn out.
static void townProjectsKeepTheRules() {
  const double wealths[] = {600, 4500, 18000, 90000};
  int applied = 0, restoredMine = 0;
  for (double w : wealths)
    for (uint64_t s = 1; s <= 1500; ++s) {
      Plan p = agedHouse(s % 3 == 0 ? 2 : (s % 3 == 1 ? 35 : 80), s);
      const Builder who = townsfolk(w);
      const std::vector<Action> proj = townProject(p, g_cat, g_rules, who, s * 7919);
      if (proj.empty()) continue;
      std::vector<uint32_t> mine;
      for (const Piece& q : p.pieces) if (q.soul == 7) mine.push_back(q.uid);
      const size_t removedBefore = p.removed.size();
      const Verdict v = applyTownProject(p, g_cat, g_rules, who, proj);
      CHECK(v.ok());
      if (!v.ok()) { std::printf("  town project refused: %s\n", refusalName(v.refusal)); continue; }
      ++applied;
      CHECK(v.cost <= double((long long)w * g_rules.townProjectMaxCostPct / 100));
      for (const Action& a : proj) {
        CHECK(a.kind != Action::Kind::Demolish);
        if (a.kind == Action::Kind::Place) {
          const PieceDef& d = g_cat.pieces[size_t(g_cat.find(a.def))];
          CHECK(!d.signature);
          const int cx = d.category == Category::Furniture ? a.x / kSubPerCell : a.x;
          const int cy = d.category == Category::Furniture ? a.y / kSubPerCell : a.y;
          CHECK(p.inLot(cx, cy));
        } else {
          const Piece& q = p.pieces[size_t(p.indexOf(a.uid))];
          CHECK(q.renovator == who.person);
          if (q.soul == 7) ++restoredMine;
        }
      }
      for (uint32_t u : mine) CHECK(p.indexOf(u) >= 0); // nothing of the player's went
      for (size_t i = removedBefore; i < p.removed.size(); ++i) CHECK(p.removed[i].soul == kNobody);
    }
  CHECK(applied > 100);
  CHECK(restoredMine > 0);
}

static void townProjectsLookRight() {
  // A plain town house, fair condition, a middling household: how often and what.
  Plan base = lot(7, 9);
  base = startingPlan(base.lot, g_cat, g_rules, 2, 2, 1, 0);
  int projects = 0, rooms = 0, pools = 0, permits = 0;
  int byCategory[size_t(Category::Count)] = {};
  const int N = 20000;
  for (int s = 1; s <= N; ++s) {
    const std::vector<Action> proj = townProject(base, g_cat, g_rules, townsfolk(22500), mix(uint64_t(s)));
    if (proj.empty()) continue;
    ++projects;
    const PieceDef& d = g_cat.pieces[size_t(g_cat.find(proj[0].def))];
    ++byCategory[size_t(d.category)];
    rooms += isRoomCat(d.category);
    pools += d.category == Category::Pool;
    permits += d.permit;
  }
  int kinds = 0;
  for (int c : byCategory) kinds += c > 0;
  std::printf("Town projects: %d of %d building-years, %d rooms, %d pools, %d with permits, %d kinds\n", projects, N, rooms,
              pools, permits, kinds);
  CHECK(projects > N * 650 / 10000 && projects < N * 950 / 10000); // ~8%
  CHECK(rooms > 0 && rooms * 100 < projects * 30);                 // rare
  CHECK(pools > 0 && pools * 100 < projects * 25);
  CHECK(kinds >= 6);
  // No permits for townsfolk: no rooms, no pools.
  Rules noPermits = g_rules;
  noPermits.townNpcPermits = 0;
  for (int s = 1; s <= 3000; ++s)
    for (const Action& a : townProject(base, g_cat, noPermits, townsfolk(22500), mix(uint64_t(s))))
      CHECK(!g_cat.pieces[size_t(g_cat.find(a.def))].permit);
  // Chance 0: nothing ever happens.
  Rules never = g_rules;
  never.townProjectChanceBp = 0;
  int n = 0;
  for (int s = 1; s <= 3000; ++s) n += int(townProject(base, g_cat, never, townsfolk(22500), uint64_t(s)).size());
  CHECK(n == 0);
}

static void townRepairsComeFirst() {
  // A worn house: whenever a project happens, it is a repair.
  const Plan p = agedHouse(30, 5);
  int projects = 0, repairs = 0;
  for (uint64_t s = 1; s <= 3000; ++s) {
    const std::vector<Action> proj = townProject(p, g_cat, g_rules, townsfolk(45000), s);
    if (proj.empty()) continue;
    ++projects;
    if (proj[0].kind == Action::Kind::Restore) ++repairs;
    else {
      const PieceDef& d = g_cat.pieces[size_t(g_cat.find(proj[0].def))];
      CHECK(d.category == Category::Roof); // the only other repair: a town roof (here the player's, so never)
    }
  }
  CHECK(projects > 0 && repairs == projects);
  // A town house with a worn roof gets a new roof style.
  Plan town = startingPlan(lot(7, 9).lot, g_cat, g_rules, 2, 2, 1, 0);
  for (Piece& q : town.pieces) q.condition10 = q.def.rfind("roof", 0) == 0 ? 200 : 900;
  int roofs = 0;
  for (uint64_t s = 1; s <= 3000; ++s) {
    const std::vector<Action> proj = townProject(town, g_cat, g_rules, townsfolk(15000), s);
    if (proj.empty()) continue;
    CHECK(proj[0].kind == Action::Kind::Place && proj[0].def.rfind("roof", 0) == 0);
    Plan t = town;
    CHECK(applyTownProject(t, g_cat, g_rules, townsfolk(15000), proj).ok());
    ++roofs;
  }
  CHECK(roofs > 0);
}

// A fixed scenario whose hash GCC, Clang and MSVC must all print the same.
static void goldenHash() {
  Plan p = sampleHouse();
  GapInput g;
  g.seed = 0x1234ABCDULL;
  g.conditionAfter = 57.25;
  g.owners = {OwnerSpan{501, 16000, 100, {Regard{101, 0.3, false}}}, OwnerSpan{502, 750, 200, {}}};
  ageThroughGap(p, g_cat, g_rules, g);
  const uint64_t h = planHash(p);
  std::printf("Build plan hash: %016llx\n", (unsigned long long)h);
  CHECK(h == 0x3f097e783c92b1feULL); // GCC and Clang agree; MSVC is checked in CI
}

// QA edge-input fuzzing (2026-12-16, /mnt/project-files/qa/2026-12-16-libfuzz.md).
static void qaEdgeInputs() {
  // QA-LF-BLD-4: owners in the gap never leave a standing house without a way in.
  int checked = 0;
  for (uint64_t seed = 0; seed < 3000; ++seed) {
    Plan p = startingPlan(lot(6, 8).lot, g_cat, g_rules, 2 + int(seed % 2), 2, 1 + int(seed % 2), 0);
    GapInput g;
    g.seed = seed * 0x9E3779B97F4A7C15ULL + 1;
    g.conditionAfter = 30 + double(seed % 60);
    g.dayAfter = 40000;
    g.owners = {OwnerSpan{501, 300, 9000, {}}, OwnerSpan{502, 75000, 15000, {}}, OwnerSpan{503, 750, 20000, {}}};
    ageThroughGap(p, g_cat, g_rules, g);
    std::string why;
    habitable(p, g_cat, 1000000, &why);
    if (why == "There's no door to the outside.") std::printf("  seed %llu lost its last outside door\n", (unsigned long long)seed);
    CHECK(why != "There's no door to the outside.");
    ++checked;
  }
  CHECK(checked == 3000);
  // QA-LF-BLD-3: a roof can't be placed where load() would refuse it.
  Plan house = startingPlan(lot(6, 8).lot, g_cat, g_rules, 2, 2, 1, 0);
  CHECK_EQ_REF(checkAction(house, g_cat, g_rules, adult(), Action::place("roof_gable", 99999999, 3)).refusal, Refusal::OutsideLot);
  CHECK_EQ_REF(checkAction(house, g_cat, g_rules, adult(), Action::place("roof_gable", 0, 0, 50)).refusal, Refusal::OutsideLot);
  CHECK(checkAction(house, g_cat, g_rules, adult(), Action::place("roof_gable", 0, 0)).refusal != Refusal::OutsideLot);
  // QA-LF-BLD-1: load() refuses "next 0" (new uids would clash).
  std::string text = save(lot(3, 3));
  const size_t at = text.find("next ");
  CHECK(at != std::string::npos);
  if (at != std::string::npos) {
    const size_t end = text.find('\n', at);
    text.replace(at, end - at, "next 0");
    Plan back;
    std::string err;
    CHECK(!load(text, back, err) && !err.empty());
  }
  // QA S4: NaN wealth can't afford anything; NaN age is too young.
  const double nan = std::numeric_limits<double>::quiet_NaN();
  Plan empty = lot(6, 8);
  CHECK_EQ_REF(checkAction(empty, g_cat, g_rules, adult(nan), Action::place("room", 2, 3)).refusal, Refusal::CantAfford);
  Builder ageless = adult();
  ageless.ageYears = nan;
  CHECK_EQ_REF(checkAction(empty, g_cat, g_rules, ageless, Action::place("room", 2, 3)).refusal, Refusal::TooYoung);
  // NaN building condition counts as too worn to extend.
  Builder murky = adult();
  murky.permitGranted = true;
  murky.buildingCondition = nan;
  CHECK_EQ_REF(checkAction(empty, g_cat, g_rules, murky, Action::place("room", 2, 3)).refusal, Refusal::NeedsRepair);
}

// ---------------------------------------------------------------- move and undo

static void moveActions() {
  Plan p = lot();
  Builder b = adult();
  const uint32_t r1 = put(p, b, Action::place("room", 2, 2));
  put(p, b, Action::place("room", 3, 2));
  const uint32_t wall = put(p, b, Action::place("wall", 2, 2, 0, Side::N));
  const int x0 = 2 * kSubPerCell, y0 = 2 * kSubPerCell;
  Builder maker = adult();
  maker.person = 55;
  maker.soul = 9;
  maker.today = 400;
  const uint32_t sofa = put(p, maker, Action::place("sofa", x0, y0));
  const uint32_t chair = put(p, b, Action::place("armchair", x0 + 8, y0 + 2));
  CHECK(r1 && wall && sofa && chair);
  p.pieces[size_t(p.indexOf(sofa))].condition10 = 640;
  p.pieces[size_t(p.indexOf(sofa))].renovator = 77;
  // Free, instant, no permit, and the piece keeps who made it.
  const Verdict v = checkAction(p, g_cat, g_rules, b, Action::move(sofa, x0 + 1, y0 + 1));
  CHECK(v.ok() && v.cost == 0 && v.buildDays == 0 && !v.permit);
  uint32_t newUid = 123;
  CHECK(apply(p, g_cat, g_rules, b, Action::move(sofa, x0 + 1, y0 + 1), &newUid).ok());
  CHECK(newUid == 0);
  {
    const Piece& s = p.pieces[size_t(p.indexOf(sofa))];
    CHECK(s.x == x0 + 1 && s.y == y0 + 1 && s.floor == 0 && s.uid == sofa);
    CHECK(s.builder == 55 && s.soul == 9 && s.builtOn == 400 && s.condition10 == 640 && s.renovator == 77);
  }
  // Onto its own old footprint (overlapping where it stands now) is fine.
  CHECK_EQ_REF(why(p, b, Action::move(sofa, x0, y0 + 1)), Refusal::Ok);
  // Turned a quarter in place.
  CHECK_EQ_REF(why(p, b, Action::move(sofa, x0 + 1, y0 + 1, 0, Side::None, 1)), Refusal::Ok);
  // Onto the armchair, out of the house, upstairs with no room.
  CHECK_EQ_REF(why(p, b, Action::move(sofa, x0 + 6, y0 + 2)), Refusal::Occupied);
  CHECK(checkAction(p, g_cat, g_rules, b, Action::move(sofa, x0 + 6, y0 + 2)).blocker == chair);
  CHECK_EQ_REF(why(p, b, Action::move(sofa, 0, 0)), Refusal::NotInRoom);
  CHECK_EQ_REF(why(p, b, Action::move(sofa, x0, y0, 1)), Refusal::NotInRoom);
  CHECK_EQ_REF(why(p, b, Action::move(sofa, -100, 0)), Refusal::OutsideLot);
  // Structure can't be moved.
  CHECK_EQ_REF(why(p, b, Action::move(r1, 4, 2)), Refusal::CantMove);
  CHECK_EQ_REF(why(p, b, Action::move(wall, 2, 2, 0, Side::S)), Refusal::CantMove);
  CHECK_EQ_REF(why(p, b, Action::move(999, 1, 1)), Refusal::NoSuchPiece);
  // People: a child can't, a stranger can't, a teen can move indoor furniture.
  Builder kid = adult();
  kid.ageYears = 8;
  CHECK_EQ_REF(why(p, kid, Action::move(chair, x0 + 8, y0 + 3)), Refusal::TooYoung);
  Builder stranger = adult();
  stranger.owns = false;
  CHECK_EQ_REF(why(p, stranger, Action::move(chair, x0 + 8, y0 + 3)), Refusal::NotOwner);
  Builder teen = adult();
  teen.ageYears = 15;
  CHECK_EQ_REF(why(p, teen, Action::move(chair, x0 + 8, y0 + 3)), Refusal::Ok);
  // A tenant moves only within their own room (2, 2), at both ends.
  Builder tenant = adult();
  tenant.owns = false;
  tenant.tenant = true;
  tenant.ownRoom = {cellKey(2, 2, 0)};
  const uint32_t chair2 = put(p, b, Action::place("armchair", x0, y0 + 4));
  CHECK_EQ_REF(why(p, tenant, Action::move(chair2, x0 + 4, y0 + 4)), Refusal::Ok);
  CHECK_EQ_REF(why(p, tenant, Action::move(chair2, x0 + 6, y0 + 4)), Refusal::TenantOwnRoomOnly);
  CHECK_EQ_REF(why(p, tenant, Action::move(chair, x0 + 2, y0 + 4)), Refusal::TenantOwnRoomOnly);
  // Money doesn't matter: it's free.
  CHECK_EQ_REF(why(p, adult(-500), Action::move(chair, x0 + 8, y0 + 3)), Refusal::Ok);
  // The yard: garden beds and outdoor furniture move; paving, fences, trees and pools don't.
  const uint32_t bed = put(p, b, Action::place("garden_bed", 0, 3));
  const uint32_t bench = put(p, b, Action::place("bench_garden", 0, 5 * kSubPerCell));
  const uint32_t path = put(p, b, Action::place("path", 0, 1));
  const uint32_t tree = put(p, b, Action::place("tree", 5, 5));
  const uint32_t fence = put(p, b, Action::place("fence_picket", 0, 6, 0, Side::N));
  CHECK(bed && bench && path && tree && fence);
  CHECK_EQ_REF(why(p, b, Action::move(bed, 1, 4)), Refusal::Ok);
  CHECK_EQ_REF(why(p, b, Action::move(bed, 5, 5)), Refusal::Occupied); // the tree
  CHECK_EQ_REF(why(p, b, Action::move(bed, 2, 2)), Refusal::NotInYard);  // a room
  CHECK_EQ_REF(why(p, b, Action::move(bench, 0, 6 * kSubPerCell)), Refusal::Ok);
  CHECK_EQ_REF(why(p, b, Action::move(bench, x0, y0 + 4)), Refusal::NotInYard);
  CHECK_EQ_REF(why(p, b, Action::move(path, 0, 2)), Refusal::CantMove);
  CHECK_EQ_REF(why(p, b, Action::move(tree, 4, 5)), Refusal::CantMove);
  CHECK_EQ_REF(why(p, b, Action::move(fence, 1, 6, 0, Side::N)), Refusal::CantMove);
  // Not while it's still being built, and not a remnant.
  Builder later = adult();
  const uint32_t swing = put(p, later, Action::place("swing_set", 0, 0));
  CHECK(swing);
  CHECK_EQ_REF(why(p, later, Action::move(swing, 6, 0)), Refusal::CantMove);
  later.today += 5;
  CHECK_EQ_REF(why(p, later, Action::move(swing, 6, 0)), Refusal::Ok);
  p.pieces[size_t(p.indexOf(bed))].remnant = true;
  CHECK_EQ_REF(why(p, b, Action::move(bed, 1, 4)), Refusal::CantMove);
  CHECK(movable(g_cat.pieces[size_t(g_cat.find("sofa"))]) && !movable(g_cat.pieces[size_t(g_cat.find("room"))]));
  // A moved piece survives save and load where it was put.
  Plan back;
  std::string err;
  CHECK(load(save(p), back, err) && save(back) == save(p));
  CHECK(std::string(refusalName(Refusal::CantMove)) == "CantMove" && refusalText(Refusal::CantMove)[0]);
}

static void undoInBuildMode() {
  Plan p = lot();
  Builder b = adult(75000);
  put(p, b, Action::place("room", 2, 2));
  put(p, b, Action::place("room", 3, 2));
  UndoLog log;
  CHECK(!canUndo(log, b.today));
  // Place, then undo: the plan text comes back exactly, and the price is refunded.
  const std::string before = save(p);
  const double sofaPrice = double(g_cat.pieces[size_t(g_cat.find("sofa"))].cost);
  uint32_t sofa = 0;
  const Verdict v = applyRecorded(log, p, g_cat, g_rules, b, Action::place("sofa", 12, 12), &sofa);
  CHECK(v.ok() && sofa && v.cost == sofaPrice);
  CHECK(canUndo(log, b.today) && undoLabel(log, b.today) == "sofa");
  double refund = 0;
  CHECK(undo(log, p, b.today, &refund));
  CHECK(save(p) == before && refund == sofaPrice && p.indexOf(sofa) < 0);
  CHECK(!canUndo(log, b.today) && !undo(log, p, b.today, &refund) && refund == 0);
  // The next piece gets the same uid it would have had: undo puts nextUid back too.
  uint32_t again = 0;
  CHECK(applyRecorded(log, p, g_cat, g_rules, b, Action::place("sofa", 12, 12), &again).ok() && again == sofa);
  // Demolish (a refund), then undo: the piece is back and the refund is taken back.
  const std::string withSofa = save(p);
  const Verdict d = applyRecorded(log, p, g_cat, g_rules, b, Action::demolish(again));
  CHECK(d.ok() && d.cost < 0 && p.indexOf(again) < 0);
  CHECK(undoLabel(log, b.today) == "demolish sofa");
  CHECK(undo(log, p, b.today, &refund));
  CHECK(save(p) == withSofa && refund == d.cost && refund < 0);
  // A move, undone, puts it back where it was for nothing.
  CHECK(applyRecorded(log, p, g_cat, g_rules, b, Action::move(again, 13, 12)).ok());
  CHECK(undo(log, p, b.today, &refund) && refund == 0 && save(p) == withSofa);
  // A refused action records nothing.
  const size_t n = log.entries.size();
  CHECK(!applyRecorded(log, p, g_cat, g_rules, b, Action::place("sofa", 0, 0)).ok());
  CHECK(log.entries.size() == n);
  // Not on a later day: by then the work is real. A new day's edit drops yesterday's.
  CHECK(applyRecorded(log, p, g_cat, g_rules, b, Action::place("armchair", 12, 15)).ok());
  CHECK(canUndo(log, b.today) && !canUndo(log, b.today + 1));
  CHECK(!undo(log, p, b.today + 1, &refund) && refund == 0);
  CHECK(undoLabel(log, b.today + 1).empty());
  Builder tomorrow = b;
  tomorrow.today += 1;
  CHECK(applyRecorded(log, p, g_cat, g_rules, tomorrow, Action::place("poster", 14, 16)).ok());
  CHECK(log.entries.size() == 1);
  CHECK(undo(log, p, tomorrow.today) && !canUndo(log, tomorrow.today));
  // record() with what the caller paid, permit fee included.
  record(log, p, 900 + g_rules.permitFee, tomorrow.today, "room");
  CHECK(undo(log, p, tomorrow.today, &refund) && refund == 900 + g_rules.permitFee);
  // The log keeps the last 64 edits; undoing them all walks back to the 64th-last state.
  std::vector<std::string> states;
  for (int i = 0; i < 70; ++i) {
    states.push_back(save(p));
    record(log, p, double(i), tomorrow.today, "step");
    p.nextUid += 1; // any change
  }
  CHECK(log.entries.size() == UndoLog::kMaxEntries);
  int undone = 0;
  double lastRefund = -1;
  while (undo(log, p, tomorrow.today, &refund)) { ++undone; lastRefund = refund; }
  CHECK(undone == 64 && save(p) == states[6] && lastRefund == 6);
  log.clear();
  CHECK(log.entries.empty() && !canUndo(log, tomorrow.today));
}

int main() {
  dataFilesLoad();
  kitModulesExist();
  badCsvIsRefused();
  ageAndOwnership();
  moneyPermitsRepair();
  roomsAndFloors();
  edgesAndFences();
  yardAndPools();
  furniture();
  demolishAndReplace();
  signaturePieces();
  saveLoad();
  wearStages();
  gapIsDeterministic();
  qaEdgeInputs();
  ownersFeelingsMatter();
  renovationRestores();
  ruinsLeaveRemnants();
  recognition();
  townParcels();
  checkerRegressions();
  panelAgreesWithCursor();
  heritageListing();
  habitableHomes();
  lotPrices();
  houseKits();
  kitRefusals();
  kitsAreDeterministic();
  restoreActions();
  townProjectsAreDeterministic();
  townProjectsNeedAnAdultOwnerWithMoney();
  townProjectsKeepTheRules();
  townProjectsLookRight();
  townRepairsComeFirst();
  moveActions();
  undoInBuildMode();
  CHECK(ihbUnrealMacroTest());
  // The old name still works for plain C++ callers.
  CHECK(check(lot(), g_cat, g_rules, adult(), Action::place("room", 2, 2)).ok());
  goldenHash();
  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail == 0 ? 0 : 1;
}
