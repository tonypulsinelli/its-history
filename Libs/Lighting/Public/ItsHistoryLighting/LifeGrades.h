// LGT-16: per-life colour grades, read from World art's Data/World/grades.json.
//
// Each life's grade is picked at rebirth by how many years passed since the last
// life (gap_years bands: Clear Day 2-14, Sunprint 15-40, Tape Glow 41-60,
// Goldleaf 61-80); the first life uses selection.first_life. The colour itself
// is baked into World art's LUT (T_LUT_ITH_<id>); the engine takes grain and
// vignette from here and leaves saturation/contrast/white balance neutral.
// The time-skip blends through the "echo" memory grade. Engine-free, no
// exceptions, deterministic. A game by Apoth/TP.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ItsHistoryLighting/Lighting.h"

namespace ihl {

struct LifeGradeBand {
  std::string id;          // "clearday", "sunprint", ...
  std::string label;       // "Clear Day"
  int minGapYears = 0;     // inclusive
  int maxGapYears = 0;     // inclusive
  double grain = 0.0;      // film grain 0..1
  double vignette = 0.25;  // vignette 0..1
};

struct EchoGrade {
  double saturation = 0.35;
  double contrast = 0.92;
  double vignette = 0.55;
  Rgb highlightTint{0.91, 0.64, 0.24}; // #E8A33D
  double highlightTintStrength = 0.12;
};

struct LifeGrades {
  std::vector<LifeGradeBand> bands; // in file order
  std::string firstLife;            // band id for life 1
  double upkeepDesaturation = 0.25; // run-down town pulls saturation down by up to this
  EchoGrade echo;
};

// Reads grades.json; false (with a message) when it is malformed or has no bands.
bool loadLifeGrades(const std::string& jsonText, LifeGrades& out, std::string& error);

// The band for a life: life 1 = firstLife; later lives the band whose gap range holds
// gapYears, else the nearest band (a causal loop's zero-year gap). -1 when there are no bands.
int lifeGradeIndex(const LifeGrades& g, int lifeNumber, int gapYears);

} // namespace ihl
