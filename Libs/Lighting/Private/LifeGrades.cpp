#include "ItsHistoryLighting/LifeGrades.h"

#include "Json.h"

namespace ihl {
namespace {

int lgHexDigit(char ch) {
  if (ch >= '0' && ch <= '9') return ch - '0';
  if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
  if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
  return -1;
}

bool lgParseHex(const std::string& s, Rgb& out) {
  if (s.size() != 7 || s[0] != '#') return false;
  int v[6];
  for (int i = 0; i < 6; ++i) {
    v[i] = lgHexDigit(s[size_t(i) + 1]);
    if (v[i] < 0) return false;
  }
  out = Rgb{(v[0] * 16 + v[1]) / 255.0, (v[2] * 16 + v[3]) / 255.0, (v[4] * 16 + v[5]) / 255.0};
  return true;
}

void lgNum(const json::Value* o, const char* k, double& v) {
  if (!o) return;
  const json::Value* x = o->get(k);
  if (x && x->type == json::Value::Type::Number) v = x->n;
}

void lgStr(const json::Value* o, const char* k, std::string& v) {
  if (!o) return;
  const json::Value* x = o->get(k);
  if (x && x->type == json::Value::Type::String) v = x->s;
}

int lgClampInt(double d) {
  if (!(d == d)) return 0;
  if (d > 1e6) return 1000000;
  if (d < -1e6) return -1000000;
  return int(d);
}

} // namespace

bool loadLifeGrades(const std::string& text, LifeGrades& out, std::string& error) {
  json::Value root;
  if (!json::parse(text, root, error)) return false;
  if (root.type != json::Value::Type::Object) {
    error = "grades.json: top level must be an object";
    return false;
  }
  LifeGrades g;
  const json::Value* grades = root.get("grades");
  if (!grades || grades->type != json::Value::Type::Array || grades->items.empty()) {
    error = "grades.json: 'grades' must be a non-empty array";
    return false;
  }
  for (const json::Value& v : grades->items) {
    if (v.type != json::Value::Type::Object) {
      error = "grades.json: each grade must be an object";
      return false;
    }
    LifeGradeBand b;
    lgStr(&v, "id", b.id);
    lgStr(&v, "label", b.label);
    lgNum(&v, "grain", b.grain);
    lgNum(&v, "vignette", b.vignette);
    const json::Value* gap = v.get("gap_years");
    if (b.id.empty() || !gap || gap->type != json::Value::Type::Array || gap->items.size() != 2 ||
        gap->items[0].type != json::Value::Type::Number || gap->items[1].type != json::Value::Type::Number) {
      error = "grades.json: grade '" + b.id + "' needs an id and gap_years [min, max]";
      return false;
    }
    b.minGapYears = lgClampInt(gap->items[0].n);
    b.maxGapYears = lgClampInt(gap->items[1].n);
    if (b.maxGapYears < b.minGapYears) {
      error = "grades.json: grade '" + b.id + "' has gap_years max < min";
      return false;
    }
    g.bands.push_back(b);
  }
  const json::Value* sel = root.get("selection");
  lgStr(sel, "first_life", g.firstLife);
  lgNum(sel, "upkeep_desaturation", g.upkeepDesaturation);
  if (g.firstLife.empty()) g.firstLife = g.bands[0].id;
  bool found = false;
  for (const LifeGradeBand& b : g.bands) found = found || b.id == g.firstLife;
  if (!found) {
    error = "grades.json: selection.first_life '" + g.firstLife + "' is not a grade id";
    return false;
  }
  if (const json::Value* m = root.get("memory_grade")) {
    lgNum(m, "saturation", g.echo.saturation);
    lgNum(m, "contrast", g.echo.contrast);
    lgNum(m, "vignette", g.echo.vignette);
    lgNum(m, "highlight_tint_strength", g.echo.highlightTintStrength);
    std::string hex;
    lgStr(m, "highlight_tint", hex);
    if (!hex.empty() && !lgParseHex(hex, g.echo.highlightTint)) {
      error = "grades.json: memory_grade.highlight_tint must be #RRGGBB";
      return false;
    }
  }
  out = g;
  return true;
}

int lifeGradeIndex(const LifeGrades& g, int lifeNumber, int gapYears) {
  if (g.bands.empty()) return -1;
  if (lifeNumber <= 1) {
    for (size_t i = 0; i < g.bands.size(); ++i) {
      if (g.bands[i].id == g.firstLife) return int(i);
    }
    return 0;
  }
  for (size_t i = 0; i < g.bands.size(); ++i) {
    if (gapYears >= g.bands[i].minGapYears && gapYears <= g.bands[i].maxGapYears) return int(i);
  }
  int best = 0;
  long long bestDist = -1;
  for (size_t i = 0; i < g.bands.size(); ++i) {
    const LifeGradeBand& b = g.bands[i];
    const long long d = gapYears < b.minGapYears ? (long long)b.minGapYears - gapYears : (long long)gapYears - b.maxGapYears;
    if (bestDist < 0 || d < bestDist) {
      bestDist = d;
      best = int(i);
    }
  }
  return best;
}

} // namespace ihl
