// LGT-16 tests: World art's grades.json reads, bands match the sim's gap buckets.
#include "ItsHistoryLighting/LifeGrades.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

using namespace ihl;

static int failures = 0, checks = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    ++checks;                                                           \
    if (!(cond)) {                                                      \
      ++failures;                                                       \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);       \
    }                                                                   \
  } while (0)

static std::string readFile(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

int main() {
  const std::string text = readFile(std::string(IHL_WORLD_DATA_DIR) + "/grades.json");
  CHECK(!text.empty());
  LifeGrades g;
  std::string err;
  CHECK(loadLifeGrades(text, g, err));
  if (!err.empty()) std::printf("error: %s\n", err.c_str());
  CHECK(g.bands.size() == 4);
  CHECK(g.firstLife == "clearday");
  CHECK(g.upkeepDesaturation > 0.0 && g.upkeepDesaturation < 1.0);
  // Bands cover the sim's afterlife gap 2..80 with no holes or overlaps.
  for (int gap = 2; gap <= 80; ++gap) {
    int hits = 0;
    for (const LifeGradeBand& b : g.bands) hits += gap >= b.minGapYears && gap <= b.maxGapYears;
    CHECK(hits == 1);
  }
  auto idAt = [&](int life, int gap) { const int i = lifeGradeIndex(g, life, gap); return i < 0 ? std::string() : g.bands[size_t(i)].id; };
  CHECK(idAt(1, 50) == "clearday");
  CHECK(idAt(2, 2) == "clearday" && idAt(2, 14) == "clearday");
  CHECK(idAt(2, 15) == "sunprint" && idAt(3, 40) == "sunprint");
  CHECK(idAt(2, 41) == "tapeglow" && idAt(2, 60) == "tapeglow");
  CHECK(idAt(2, 61) == "goldleaf" && idAt(2, 80) == "goldleaf");
  CHECK(idAt(2, 0) == "clearday");   // causal loop: no gap -> nearest band
  CHECK(idAt(2, 200) == "goldleaf");
  // Echo memory grade.
  CHECK(g.echo.saturation < 0.5 && g.echo.highlightTint.r > g.echo.highlightTint.b);
  // Bad input leaves the output untouched.
  LifeGrades keep = g;
  CHECK(!loadLifeGrades("{\"grades\": []}", keep, err) && keep.bands.size() == 4);
  CHECK(!loadLifeGrades("{\"grades\": [{\"id\": \"x\", \"gap_years\": [5, 1]}]}", keep, err));
  CHECK(!loadLifeGrades("{\"grades\": [{\"id\": \"x\", \"gap_years\": [1, 5]}], \"selection\": {\"first_life\": \"y\"}}", keep, err));
  CHECK(!loadLifeGrades("not json", keep, err));
  LifeGrades empty;
  CHECK(lifeGradeIndex(empty, 2, 10) == -1);
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
