// Tests for Libs/Interiors Runtime.h (a game by Apoth/TP). Owner: Interiors (INT).
// The helpers the Unreal module (INT-03) uses to turn a dress() result into meshes and lamps.
#include "ItsHistoryInteriors/Interiors.h"
#include "ItsHistoryInteriors/Runtime.h"
#include "ItsHistoryInteriors/Workplaces.h"
#include "Proof.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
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

ihi::Placement lamp(const char* slot, const char* prop, const char* group) {
  ihi::Placement p;
  p.slot = slot;
  p.prop = prop;
  p.group = group;
  return p;
}

void testRecipe() {
  g_test = "recipe";
  CHECK(ihi::hasRecipe(data(), "house_a"));
  CHECK(!ihi::hasRecipe(data(), "no_such_house"));
}

void testLampKeyMatchesBlockoutScript() {
  g_test = "lamp_key";
  // Values from lamp_on() in SourceArt/Interiors/Editor/ith_int_blockout.py over the proof JSON.
  CHECK(ihi::lampKey(lamp("liv_lamp", "table_lamp_brass", "table_lamp")) == 33);
  CHECK(ihi::lampKey(lamp("din_light", "ceiling_light_shade", "ceiling_light")) == 87);
  CHECK(ihi::lampKey(lamp("ba_light", "ceiling_light_glass", "ceiling_light")) == 8);
  CHECK(ihi::lampKey(lamp("bm_lamp", "table_lamp_brass", "table_lamp")) == 56);
  // No slot (clutter): the prop id is the key.
  ihi::Placement noSlot = lamp("", "table_lamp_brass", "table_lamp");
  ihi::Placement asSlot = lamp("table_lamp_brass", "x", "table_lamp");
  CHECK(ihi::lampKey(noSlot) == ihi::lampKey(asSlot));

  // Worn (Lights 0.782): the dining room's light (87) is the one that is out.
  CHECK(ihi::lampOn(lamp("din_light", "ceiling_light_shade", "ceiling_light"), 0.782) == false);
  CHECK(ihi::lampOn(lamp("liv_light", "ceiling_light_shade", "ceiling_light"), 0.782));
  CHECK(!ihi::lampOn(lamp("liv_light", "ceiling_light_shade", "ceiling_light"), 0.0));
  CHECK(!ihi::lampOn(lamp("liv_lamp", "sofa_floral", "sofa"), 1.0)); // not a lamp
  ihi::Placement fallen = lamp("liv_lamp", "table_lamp_brass", "table_lamp");
  fallen.tilt = 90;
  CHECK(!ihi::lampOn(fallen, 1.0));
}

void testProofLamps() {
  g_test = "proof_lamps";
  int lit[3] = {0, 0, 0};
  int i = 0;
  for (const ihi::proof::Case& c : ihi::proof::cases()) {
    if (c.house.recipe != "house_a" || i >= 3) continue; // the three House A looks come first
    const ihi::Result r = ihi::dress(data(), c.house);
    lit[i] = int(ihi::litLamps(r, 100).size());
    const std::vector<std::size_t> capped = ihi::litLamps(r, 3);
    CHECK(int(capped.size()) == (lit[i] < 3 ? lit[i] : 3));
    for (std::size_t k = 0; k < capped.size(); ++k) {
      CHECK(ihi::isLamp(r.placements[capped[k]].group));
      if (k) CHECK(capped[k] > capped[k - 1]); // placement order
    }
    CHECK(ihi::litLamps(r, 0).empty());
    ++i;
  }
  CHECK(lit[0] > 0);
  CHECK(lit[1] > 0 && lit[1] < lit[0]); // a bulb or two gone
  CHECK(lit[2] == 0);                   // nobody pays the electric
}

void testParam() {
  g_test = "param";
  ihi::Result r;
  r.params.push_back(ihi::ParamValue{"Dust", 0.25});
  CHECK(ihi::paramValue(r, "Dust", -1) == 0.25);
  CHECK(ihi::paramValue(r, "Lights", 1.0) == 1.0);
}

void testMeshPose() {
  g_test = "mesh_pose";
  ihi::Prop prop;
  prop.w = 80;
  prop.d = 40;
  prop.h = 180;
  ihi::Placement p;
  p.z = 40;
  // Upright cube: centred, scaled d x w x h.
  ihi::MeshPose c = ihi::meshPose(p, prop, true);
  CHECK(c.up == 90 && c.forward == 0 && c.pitch == 0);
  CHECK(c.sx == 0.4 && c.sy == 0.8 && c.sz == 1.8);
  // Upright prop mesh: base pivot, scale 1.
  ihi::MeshPose m = ihi::meshPose(p, prop, false);
  CHECK(m.up == 0 && m.forward == 0 && m.pitch == 0 && m.sx == 1 && m.sy == 1 && m.sz == 1);
  // Fallen: pitch -90, raised d/2; a base-pivot mesh moves back h/2 so its box centre stays put.
  p.tilt = 90;
  c = ihi::meshPose(p, prop, true);
  CHECK(c.pitch == -90 && c.up == 20 && c.forward == 0 && c.sz == 1.8);
  m = ihi::meshPose(p, prop, false);
  CHECK(m.pitch == -90 && m.up == 20 && m.forward == -90);
  // The lamp's bulb.
  ihi::Placement l = lamp("liv_lamp", "table_lamp_brass", "table_lamp");
  l.z = 95;
  CHECK(ihi::lampLightZ(l, 55) == 95 + 44);
  l.group = "ceiling_light";
  l.z = 340;
  CHECK(ihi::lampLightZ(l, 30) == 330);
}

std::string readText(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

int countOf(const ihi::Result& r, const std::string& group) {
  int n = 0;
  for (const ihi::Placement& p : r.placements) n += p.group == group ? 1 : 0;
  return n;
}

// recipes.csv (INT-06): every sim building kind and workplace name finds its recipe.
void testBuildingRecipes() {
  g_test = "building_recipes";
  const ihi::Data& d = data();
  CHECK(ihi::recipeFor(d, "House", "") == "house_a");
  CHECK(ihi::recipeFor(d, "House", "12 Wren Street") == "house_a");
  CHECK(ihi::recipeFor(d, "School", "Schoolhouse") == "school");
  CHECK(ihi::recipeFor(d, "Workplace", "Corner Store") == "storefront");
  CHECK(ihi::recipeFor(d, "Workplace", "Clinic") == "storefront");
  CHECK(ihi::recipeFor(d, "Workplace", "Newspaper") == "storefront");
  CHECK(ihi::recipeFor(d, "Workplace", "Diner") == "diner");
  CHECK(ihi::recipeFor(d, "Workplace", "Lumber Mill") == "workshop"); // INT-09: kit workshop
  CHECK(ihi::recipeFor(d, "Workplace", "Auto Shop") == "workshop");
  CHECK(ihi::recipeFor(d, "Workplace", "Hollow Creek Farms") == "farmhouse"); // our proposal to World art
  CHECK(ihi::recipeFor(d, "Workplace", "Hat Shop") == "storefront"); // the kit's fallback
  CHECK(ihi::recipeFor(d, "TownHall", "Town Hall") == "town_hall");
  CHECK(ihi::recipeFor(d, "Cemetery", "Cemetery").empty());
  CHECK(ihi::recipeFor(d, "Shop", "101 Main Street").empty()); // a Town lot kind, not a sim kind
  CHECK(ihi::recipeRow(d, "Workplace", "Diner") != nullptr && ihi::recipeRow(d, "Workplace", "Diner")->workplace == "Diner");
  CHECK(ihi::recipeRow(d, "Shop", "x") == nullptr);
  CHECK(ihi::isWorkplaceKind("Workplace") && ihi::isWorkplaceKind("School") && !ihi::isWorkplaceKind("House"));

  // Every workplace the sim can found has its own row (Config/defaults.json town.workplaces).
  const std::string config = readText(std::string(IHI_DATA_DIR) + "/../../Config/defaults.json");
  int named = 0;
  for (const ihi::RecipeRow& r : d.recipes) {
    if (r.kind != "Workplace" || r.workplace == "*") continue;
    ++named;
    CHECK(config.empty() || config.find("\"name\": \"" + r.workplace + "\"") != std::string::npos);
  }
  // Count inside town.workplaces only: town.landmarks (NAR-11) have a minPopulationToOpen too.
  int simWorkplaces = 0;
  const size_t wpBegin = config.find("\"workplaces\"");
  const size_t wpEnd = wpBegin == std::string::npos ? std::string::npos : config.find(']', wpBegin);
  for (size_t at = config.find("\"minPopulationToOpen\"", wpBegin == std::string::npos ? 0 : wpBegin);
       at != std::string::npos && at < wpEnd; at = config.find("\"minPopulationToOpen\"", at + 1))
    ++simWorkplaces;
  CHECK(config.empty() || named == simWorkplaces);

  // Agrees with World art's kit (Data/World/kit.json assembly.sim_kind_to_recipe): the same
  // recipe where we have its rooms, none where we don't.
  const std::string kit = readText(std::string(IHI_DATA_DIR) + "/../World/kit.json");
  const size_t map = kit.find("\"sim_kind_to_recipe\"");
  CHECK(kit.empty() || map != std::string::npos);
  for (const ihi::RecipeRow& r : d.recipes) {
    if (kit.empty() || map == std::string::npos || r.kind != "Workplace" || r.workplace == "*") continue;
    const size_t key = kit.find("\"" + r.workplace + "\":", map);
    if (key == std::string::npos) {
      // The kit names no body for it (it falls back to the storefront): nothing to dress, or a
      // recipe of ours the kit doesn't have yet (INT-09's farmhouse, asked of World art).
      CHECK(r.recipe == "-" || (ihi::hasRecipe(d, r.recipe) && kit.find("\"" + r.recipe + "\": {") == std::string::npos));
      continue;
    }
    const size_t q0 = kit.find('"', kit.find(':', key) + 1);
    const size_t q1 = kit.find('"', q0 + 1);
    const std::string kitRecipe = kit.substr(q0 + 1, q1 - q0 - 1);
    const std::string want = ihi::hasRecipe(d, kitRecipe) ? kitRecipe : std::string();
    CHECK(ihi::recipeFor(d, "Workplace", r.workplace) == want);
  }
}

// A workplace's tags: its job_ tag from the staff, else recipes.csv, else the name.
void testWorkplaceTags() {
  g_test = "workplace_tags";
  const ihi::Data& d = data();
  const std::vector<ihi::Occupant> nobody;
  const ihi::RecipeRow* clinic = ihi::recipeRow(d, "Workplace", "Clinic");
  CHECK((ihi::workplaceTags(clinic, "Workplace", "Clinic", nobody) == std::vector<std::string>{"workplace", "job_clinic"}));
  std::vector<ihi::Occupant> staff(2);
  staff[1].job = "Clinic";
  CHECK((ihi::workplaceTags(clinic, "Workplace", "Clinic", staff) == std::vector<std::string>{"workplace", "job_clinic"}));
  const ihi::RecipeRow* other = ihi::recipeRow(d, "Workplace", "Hat Shop");
  CHECK((ihi::workplaceTags(other, "Workplace", "Hat Shop", nobody) == std::vector<std::string>{"workplace", "job_hat_shop"}));
  CHECK((ihi::workplaceTags(nullptr, "Workplace", "!!", nobody) == std::vector<std::string>{"workplace"}));
  CHECK((ihi::workplaceTags(ihi::recipeRow(d, "School", "Schoolhouse"), "School", "Schoolhouse", nobody) ==
         std::vector<std::string>{"workplace"}));
  CHECK(ihi::workplaceTags(ihi::recipeRow(d, "House", ""), "House", "", nobody).empty());

  // Shut, with nobody on the books, the clinic still dresses as the clinic.
  ihi::House shut;
  shut.recipe = ihi::recipeFor(d, "Workplace", "Clinic");
  shut.buildingId = 42;
  shut.wear = 30;
  shut.extraTags = ihi::workplaceTags(clinic, "Workplace", "Clinic", shut.occupants);
  const ihi::Result r = ihi::dress(d, shut);
  CHECK(countOf(r, "exam_couch") + r.taken > 0 && countOf(r, "shop_gondola") == 0);
  CHECK(ihi::paramValue(r, "Lights", -1) == 0); // closed by the sim: dark
}

// Opening hours (the diner is dark at night) and which floors they cover.
void testOpeningHours() {
  g_test = "opening_hours";
  const ihi::Data& d = data();
  const ihi::RecipeRow* diner = ihi::recipeRow(d, "Workplace", "Diner");
  CHECK(diner != nullptr && diner->hasHours);
  if (!diner) return;
  CHECK(!ihi::openAt(*diner, 2.0) && !ihi::openAt(*diner, 5.99));
  CHECK(ihi::openAt(*diner, 6.0) && ihi::openAt(*diner, 12.5) && ihi::openAt(*diner, 21.99));
  CHECK(!ihi::openAt(*diner, 22.0) && !ihi::openAt(*diner, 23.5));
  CHECK(!ihi::openAt(*diner, std::nan(""))); // midnight
  CHECK(ihi::workFloor(*diner, 0));
  ihi::RecipeRow late;
  late.hasHours = true;
  late.opens = 18;
  late.closes = 2;
  CHECK(ihi::openAt(late, 23) && ihi::openAt(late, 1) && !ihi::openAt(late, 12));
  ihi::RecipeRow always;
  CHECK(ihi::openAt(always, 3));
  always.hasHours = true;
  always.opens = always.closes = 9;
  CHECK(ihi::openAt(always, 3));
  const ihi::RecipeRow* store = ihi::recipeRow(d, "Workplace", "Corner Store");
  CHECK(store != nullptr && ihi::workFloor(*store, 0) && !ihi::workFloor(*store, 1)); // the flat keeps its lamps
  const ihi::RecipeRow* farm = ihi::recipeRow(d, "Workplace", "Hollow Creek Farms"); // INT-09
  CHECK(farm != nullptr && farm->hasHours && ihi::workFloor(*farm, 0) && !ihi::workFloor(*farm, 1)); // the hands sleep upstairs
  const ihi::RecipeRow* hall = ihi::recipeRow(d, "TownHall", "Town Hall");
  CHECK(hall != nullptr && ihi::openAt(*hall, 10) && !ihi::openAt(*hall, 20) && ihi::workFloor(*hall, 1));
  const ihi::RecipeRow* house = ihi::recipeRow(d, "House", "");
  CHECK(house != nullptr && !house->hasHours && !ihi::workFloor(*house, 0) && ihi::openAt(*house, 3));
  ihi::RecipeRow list;
  list.workFloors = "0|2";
  CHECK(ihi::workFloor(list, 0) && !ihi::workFloor(list, 1) && ihi::workFloor(list, 2) && !ihi::workFloor(list, -1));
}

// Every recipes.csv recipe has rooms, and every recipe with rooms has storeys (floorZ per recipe).
void testRecipeStoreys() {
  g_test = "recipe_storeys";
  const ihi::Data& d = data();
  for (const ihi::RecipeRow& r : d.recipes) {
    if (r.recipe == "-") continue;
    CHECK(ihi::hasRecipe(d, r.recipe));
    CHECK(d.floorZ(r.recipe, 0) == 40);
  }
  CHECK(d.floorZ("storefront", 1) == 460 && d.ceilingHeight("storefront", 0) == 400);
  CHECK(d.floorZ("house_a", 1) == 360 && d.ceilingHeight("house_a", 1) == 280);
}

void testRecipesCsvRefusesBadRows() {
  g_test = "recipes_csv";
  const char* header = "building_kind,workplace,recipe,job_tag,opens,closes,work_floors,note\n";
  const char* bad[] = {
      "Shop,*,storefront,-,-,-,-,x\n",            // not a sim kind
      "Workplace,Diner,diner,diner,-,-,-,x\n",     // job tag without job_
      "Workplace,Diner,diner,-,6,-,-,x\n",         // one hour only
      "Workplace,Diner,diner,-,6,25,*,x\n",        // past 24
      "Workplace,Diner,diner,-,-,-,0|x,x\n",       // bad floor list
      "Workplace,Diner,diner,-,-,-,-,x\nWorkplace,Diner,diner,-,-,-,-,y\n", // duplicate
  };
  for (const char* rows : bad) {
    ihi::Data d;
    std::string err;
    CHECK(!ihi::parseFile("recipes.csv", std::string(header) + rows, d, err) && !err.empty());
  }
  ihi::Data ok;
  std::string err;
  CHECK(ihi::parseFile("recipes.csv", std::string(header) + "Workplace,Diner,diner,job_diner,6,22,0|1,x\n", ok, err));
  CHECK(ok.recipes.size() == 1 && ok.recipes[0].hasHours && ok.recipes[0].closes == 22);
}

} // namespace

int main(int argc, char** argv) {
  const char* filter = argc > 1 ? argv[1] : nullptr;
  struct T {
    const char* name;
    void (*fn)();
  } tests[] = {
      {"recipe", testRecipe}, {"lamp_key", testLampKeyMatchesBlockoutScript}, {"proof_lamps", testProofLamps},
      {"param", testParam},   {"mesh_pose", testMeshPose},
      {"building_recipes", testBuildingRecipes}, {"workplace_tags", testWorkplaceTags},
      {"opening_hours", testOpeningHours},       {"recipe_storeys", testRecipeStoreys},
      {"recipes_csv", testRecipesCsvRefusesBadRows},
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
