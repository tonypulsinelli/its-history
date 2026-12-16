#include "ItsHistoryBuild/Catalog.h"

#include "Text.h"

namespace ihb {

namespace {
const char* const kCategoryNames[] = {"Room", "UpperRoom", "Basement", "Wall", "Door", "Window",
                                      "Stairs", "Roof", "Porch", "Pool", "Paving", "Fence",
                                      "Garden", "Tree", "Furniture", "Surface"};
static_assert(sizeof(kCategoryNames) / sizeof(kCategoryNames[0]) == size_t(Category::Count),
              "category names");
} // namespace

const char* categoryName(Category c) {
  return size_t(c) < size_t(Category::Count) ? kCategoryNames[size_t(c)] : "?";
}

bool categoryFromName(const std::string& s, Category& out) {
  for (size_t i = 0; i < size_t(Category::Count); ++i)
    if (s == kCategoryNames[i]) { out = Category(i); return true; }
  return false;
}

Durability durabilityOf(Category c) {
  switch (c) {
    case Category::Room: case Category::UpperRoom: case Category::Basement:
    case Category::Wall: case Category::Door: case Category::Window: case Category::Stairs:
    case Category::Roof:
      return Durability::Structure;
    case Category::Porch: case Category::Pool: case Category::Paving: case Category::Fence:
    case Category::Garden: case Category::Tree:
      return Durability::Yard;
    default:
      return Durability::Decor;
  }
}

int Catalog::find(const std::string& id) const {
  for (size_t i = 0; i < pieces.size(); ++i)
    if (pieces[i].id == id) return int(i);
  return -1;
}

bool Catalog::parseCsv(const std::string& text, std::string& error) {
  pieces.clear();
  const char* const kCols[] = {"id", "category", "w", "d", "cost", "build_days", "permit",
                               "wear_pct", "keep_pct", "survivor", "signature", "outdoor",
                               "teen", "kit_module", "label"};
  const size_t nCols = sizeof(kCols) / sizeof(kCols[0]);
  std::vector<std::vector<std::string>> rows;
  std::vector<int> lines;
  splitCsv(text, rows, lines);
  if (rows.empty()) { error = "empty catalog"; return false; }
  if (rows[0].size() != nCols) { error = "line " + std::to_string(lines[0]) + ": header must have 15 columns"; return false; }
  for (size_t c = 0; c < nCols; ++c)
    if (rows[0][c] != kCols[c]) {
      error = "line " + std::to_string(lines[0]) + ": column " + std::to_string(c + 1) + " must be " + kCols[c];
      return false;
    }
  for (size_t r = 1; r < rows.size(); ++r) {
    const auto& v = rows[r];
    const std::string at = "line " + std::to_string(lines[r]) + ": ";
    if (v.size() != nCols) { error = at + "expected 15 columns"; return false; }
    PieceDef p;
    p.id = v[0];
    if (p.id.empty()) { error = at + "empty id"; return false; }
    if (find(p.id) >= 0) { error = at + "duplicate id " + p.id; return false; }
    if (!categoryFromName(v[1], p.category)) { error = at + "unknown category " + v[1]; return false; }
    int* ints[] = {&p.w, &p.d, &p.cost, &p.buildDays};
    for (int i = 0; i < 4; ++i)
      if (!parseInt(v[2 + i], *ints[i]) || *ints[i] < 0) { error = at + "bad number in " + kCols[2 + i]; return false; }
    if (p.w < 1 || p.d < 1) { error = at + "w and d must be at least 1"; return false; }
    if (!parseBool(v[6], p.permit)) { error = at + "permit must be 0 or 1"; return false; }
    if (!parseInt(v[7], p.wearPct) || p.wearPct < 0 || p.wearPct > 400) { error = at + "wear_pct must be 0..400"; return false; }
    if (!parseInt(v[8], p.keepPct) || p.keepPct < 0 || p.keepPct > 100) { error = at + "keep_pct must be 0..100"; return false; }
    bool* flags[] = {&p.survivor, &p.signature, &p.outdoor, &p.teen};
    for (int i = 0; i < 4; ++i)
      if (!parseBool(v[9 + i], *flags[i])) { error = at + kCols[9 + i] + " must be 0 or 1"; return false; }
    p.kitModule = v[13];
    p.label = v[14];
    pieces.push_back(p);
  }
  return true;
}

bool Rules::parseCsv(const std::string& text, std::string& error) {
  std::vector<std::vector<std::string>> rows;
  std::vector<int> lines;
  splitCsv(text, rows, lines);
  std::vector<std::string> seen;
  for (size_t r = 0; r < rows.size(); ++r) {
    const auto& v = rows[r];
    const std::string at = "line " + std::to_string(lines[r]) + ": ";
    if (r == 0 && v.size() == 2 && v[0] == "key") continue; // header
    if (v.size() != 2) { error = at + "expected key,value"; return false; }
    int value = 0;
    if (!parseInt(v[1], value)) { error = at + "bad number"; return false; }
    bool found = false;
    visit([&](const char* name, int& field) {
      if (v[0] == name) { field = value; found = true; }
    });
    if (!found) { error = at + "unknown rule " + v[0]; return false; }
    for (const std::string& s : seen)
      if (s == v[0]) { error = at + "rule " + v[0] + " given twice"; return false; }
    seen.push_back(v[0]);
  }
  return true;
}

std::string Rules::toCsv() const {
  std::string out = "key,value\n";
  Rules copy = *this;
  copy.visit([&](const char* name, int& field) { out += std::string(name) + "," + std::to_string(field) + "\n"; });
  return out;
}

} // namespace ihb
