// Tests for Libs/Interiors Runtime.h (a game by Apoth/TP). Owner: Interiors (INT).
// The helpers the Unreal module (INT-03) uses to turn a dress() result into meshes and lamps.
#include "ItsHistoryInteriors/Interiors.h"
#include "ItsHistoryInteriors/Runtime.h"
#include "Proof.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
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

} // namespace

int main(int argc, char** argv) {
  const char* filter = argc > 1 ? argv[1] : nullptr;
  struct T {
    const char* name;
    void (*fn)();
  } tests[] = {
      {"recipe", testRecipe}, {"lamp_key", testLampKeyMatchesBlockoutScript}, {"proof_lamps", testProofLamps},
      {"param", testParam},   {"mesh_pose", testMeshPose},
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
