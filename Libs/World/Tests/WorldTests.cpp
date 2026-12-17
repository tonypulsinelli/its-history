// Libs/World tests (World art). A game by Apoth/TP.
#include "ItsHistoryWorld/Dressing.h"

#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

namespace {
int g_fail = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        if (!(c)) {                                                           \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c);          \
            ++g_fail;                                                         \
        }                                                                     \
    } while (0)

std::string readFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

const char* kSample =
    "# ITH dressing 1\tA game by Apoth/TP\tGENERATED\n"
    "# scope\ttown\tplacements\t3\tpreview_upkeep\t0.7\tpreview_lot_wear\t15\n"
    "mesh\t0\tSM_Bench\tfurniture\n"
    "mesh\t1\tSM_Car_Wagon80s\tlot\n"
    "mesh\t2\tSM_StreetTree_Maple\ttrees\n"
    "lot\t0\t2 Church Lane\n"
    "p\t0\t-8400\t450.5\t0\t0\t270\t0\t1\t1\t1\t0.052\t0.482\t0\t0.35\t-\t-\t-\t-\n"
    "p\t1\t1\t2\t2400\t0\t227.75\t0\t1\t1\t1\t0.227\t0.647\t0\t-\t-\t0\t75\t0\n"
    "p\t2\t5\t6\t0\t0\t90\t0\t0.85\t0.85\t0.85\t-0.1\t0.5\t0\t-\t-\t-\t-\t-\r\n";

void testParseSample() {
    ihw::Dressing d;
    std::string err;
    CHECK(ihw::parse(kSample, d, err));
    CHECK(err.empty());
    CHECK(d.scope == "town");
    CHECK(d.meshes.size() == 3 && d.lots.size() == 1 && d.placements.size() == 3);
    CHECK(d.meshes[2].layer == ihw::kTrees);
    const ihw::Placement& b = d.placements[0];
    CHECK(b.location[0] == -8400.f && b.location[1] == 450.5f && b.rotation[1] == 270.f);
    CHECK(b.upkeep.hasLo && !b.upkeep.hasHi && b.upkeep.lo == 0.35f && b.lot == -1);
    CHECK(d.placements[1].lot == 0 && d.placements[1].lotWear.hasHi && d.placements[1].lotWear.hi == 75.f);
    CHECK(d.placements[2].scale[0] == 0.85f && d.placements[2].wearBias == -0.1f);
}

void testBandsAreHalfOpen() {
    ihw::Dressing d;
    std::string err;
    CHECK(ihw::parse(kSample, d, err));
    const ihw::Placement& sign = d.placements[0];   // upkeep [0.35, open)
    CHECK(!ihw::visible(sign, 0.3499f, 0.f));
    CHECK(ihw::visible(sign, 0.35f, 0.f));          // lo is inclusive
    CHECK(ihw::visible(sign, 1.f, 100.f));          // street prop: lot wear ignored
    const ihw::Placement& car = d.placements[1];    // lot wear [0, 75)
    CHECK(ihw::visible(car, 0.5f, 74.9f));
    CHECK(!ihw::visible(car, 0.5f, 75.f));          // hi is exclusive
    // select: lot wear per lot, a missing/negative entry falls back to the preview (15)
    auto all = ihw::select(d, 0.2f, {80.f});
    CHECK(all[0].empty() && all[1].empty() && all[2].size() == 1);
    auto prev = ihw::select(d, 0.7f, {});
    CHECK(prev[0].size() == 1 && prev[1].size() == 1);
    auto noLot = ihw::select(d, 0.7f, {-1.f}, ihw::kAllLayers & ~ihw::kLot);
    CHECK(noLot[1].empty() && noLot[0].size() == 1);
}

void testInstanceWear() {
    ihw::Dressing d;
    std::string err;
    CHECK(ihw::parse(kSample, d, err));
    CHECK(ihw::instanceWear(d, d.placements[0], 1.f) == 0.052f);              // kept town: bias only
    const float w = ihw::instanceWear(d, d.placements[0], 0.f);                 // run-down town
    CHECK(w > 0.9f && w <= 1.f);
    CHECK(ihw::instanceWear(d, d.placements[2], 0.f) == -0.1f);                // trees: master adds town
    CHECK(ihw::instanceWear(d, d.placements[0], 0.5f) > ihw::instanceWear(d, d.placements[0], 0.9f));
}

void testRejectsBadInput() {
    ihw::Dressing d;
    std::string err;
    CHECK(!ihw::parse("", d, err));
    CHECK(!ihw::parse("mesh\t0\tSM_X\tlot\n", d, err));                                   // no header
    CHECK(!ihw::parse("# ITH dressing 2\n", d, err));
    CHECK(!ihw::parse("# ITH dressing 1\nmesh\t1\tSM_X\tlot\n", d, err));                 // index gap
    CHECK(!ihw::parse("# ITH dressing 1\nmesh\t0\tSM_X\tnope\n", d, err));                // layer
    CHECK(!ihw::parse("# ITH dressing 1\nmesh\t0\tSM_X\tlot\np\t0\t1e3\t0\t0\t0\t0\t0\t1\t1\t1\t0\t0\t0\t-\t-\t-\t-\t-\n", d, err));
    CHECK(err.find("line 3") != std::string::npos);
    CHECK(!ihw::parse("# ITH dressing 1\nmesh\t0\tSM_X\tlot\np\t0\t1\t0\t0\t0\t0\t0\t1\t1\t1\t0\t0\t0\t-\t-\t-\t-\t0\n", d, err));  // no lot 0
}

void testShippedFile() {
    const std::string text = readFile(std::string(IHW_DATA_DIR) + "/dressing_town.txt");
    CHECK(!text.empty());
    ihw::Dressing d;
    std::string err;
    const bool ok = ihw::parse(text, d, err);
    if (!ok) std::printf("  %s\n", err.c_str());
    CHECK(ok);
    CHECK(d.scope == "town");
    CHECK(d.placements.size() > 10000);
    CHECK(d.meshes.size() >= 30);
    std::set<std::string> names;
    for (const ihw::Mesh& m : d.meshes) names.insert(m.name);
    CHECK(names.count("SM_StreetLight_Cobra") == 1 && names.count("SM_Hydrant") == 1);
    // the kept town shows most of it; a run-down town shows a different set
    const auto kept = ihw::select(d, 1.f, {});
    const auto run = ihw::select(d, 0.1f, {});
    size_t nk = 0, nr = 0;
    for (const auto& v : kept) nk += v.size();
    for (const auto& v : run) nr += v.size();
    CHECK(nk > d.placements.size() / 2 && nr > d.placements.size() / 2);
    CHECK(nk != nr);
    // deterministic: same input, same answer
    CHECK(ihw::select(d, 0.42f, {30.f, 90.f}) == ihw::select(d, 0.42f, {30.f, 90.f}));
}
} // namespace

int main() {
    testParseSample();
    testBandsAreHalfOpen();
    testInstanceWear();
    testRejectsBadInput();
    testShippedFile();
    if (g_fail) {
        std::printf("%d check(s) failed\n", g_fail);
        return 1;
    }
    std::printf("world tests: all passed\n");
    return 0;
}
