// The UI's string tables (UI-28). See ItsHistoryUI/UIText.h.
#include "ItsHistoryUI/UIText.h"

#include <cstdio>
#include <map>

#include "ItsHistoryLocalization/Format.h"
#include "ItsHistoryLocalization/StringTable.h"

namespace ih {
namespace ui {

namespace {

struct Catalog {
  std::map<std::string, std::string, std::less<>> rows;
  std::string culture = "en";
  bool autoLoadTried = false;
};

Catalog& catalog() {
  static Catalog c;
  return c;
}

// Standalone builds (ctest, tools, QA) point IH_UI_STRINGS_DIR at Libs/UI/Strings.
void autoLoad() {
  Catalog& c = catalog();
  if (c.autoLoadTried) return;
  c.autoLoadTried = true;
#ifdef IH_UI_STRINGS_DIR
  if (c.rows.empty()) {
    std::vector<std::string> errors;
    loadUiTextDir(IH_UI_STRINGS_DIR, false, errors);
#ifdef IH_UI_SHARED_STRINGS_DIR
    loadSharedTextDir(IH_UI_SHARED_STRINGS_DIR, false, errors);
#endif
  }
#endif
}

bool readFile(const std::string& path, std::string& out) {
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  char buf[4096];
  size_t n = 0;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
  std::fclose(f);
  return true;
}

}  // namespace

const std::vector<std::string>& uiTextTables() {
  static const std::vector<std::string> stems = {
      "UI_Achievements", "UI_Build", "UI_Common", "UI_DayPlan", "UI_DeathRebirth", "UI_Echo", "UI_GameplayCards", "UI_HouseKit", "UI_Hud", "UI_LifeLength",
      "UI_Notebook", "UI_Omen", "UI_Safety", "UI_SettingsMenu", "UI_SkipOverlay", "UI_TimeSkip", "UI_Wheel",
  };
  return stems;
}

bool addUiTable(std::string_view csvText, bool overlay, std::string& error) {
  Catalog& c = catalog();
  // Unreal hands over what it read; a table added by hand counts as loaded.
  c.autoLoadTried = true;
  loc::ReadResult r = loc::readStringTableCsv(csvText);
  for (const loc::StringRow& row : r.table.rows()) {
    if (overlay) {
      auto it = c.rows.find(row.key);
      // A translation never adds keys English lacks, and an empty cell is untranslated.
      if (it != c.rows.end() && !row.source.empty()) it->second = row.source;
    } else {
      c.rows[row.key] = row.source;
    }
  }
  if (!r.ok()) {
    error.clear();
    for (const loc::CsvError& e : r.errors) {
      if (!error.empty()) error += "; ";
      error += "line=" + std::to_string(e.line) + ": " + e.message;
    }
    return false;
  }
  return true;
}

const std::vector<std::string>& uiSharedTextTables() {
  static const std::vector<std::string> stems = {"Narrative_Achievements", "Narrative_UiStrings"};
  return stems;
}

namespace {
int loadTables(const std::vector<std::string>& stems, const std::string& dir, bool overlay,
               std::vector<std::string>& errors) {
  int read = 0;
  for (const std::string& stem : stems) {
    std::string text;
    const std::string path = dir + "/" + stem + ".csv";
    if (!readFile(path, text)) continue;
    ++read;
    std::string error;
    if (!addUiTable(text, overlay, error)) errors.push_back(path + ": " + error);
  }
  return read;
}
}  // namespace

int loadUiTextDir(const std::string& dir, bool overlay, std::vector<std::string>& errors) {
  return loadTables(uiTextTables(), dir, overlay, errors);
}

int loadSharedTextDir(const std::string& dir, bool overlay, std::vector<std::string>& errors) {
  return loadTables(uiSharedTextTables(), dir, overlay, errors);
}

void clearUiText() {
  Catalog& c = catalog();
  c.rows.clear();
  c.autoLoadTried = false;
}

void setUiCulture(std::string_view culture) { catalog().culture = culture.empty() ? "en" : std::string(culture); }

const std::string& uiCulture() { return catalog().culture; }

size_t uiTextRows() {
  autoLoad();
  return catalog().rows.size();
}

const std::string* uiPattern(std::string_view key) {
  autoLoad();
  const Catalog& c = catalog();
  auto it = c.rows.find(key);
  return it == c.rows.end() ? nullptr : &it->second;
}

TextArg::TextArg(const char* n, TextGender v) : name(n), kind(Kind::Gender), g(v) {}
TextArg::TextArg(const char* n, int v) : name(n), kind(Kind::Int), i(v) {}
TextArg::TextArg(const char* n, int64_t v) : name(n), kind(Kind::Int), i(v) {}
TextArg::TextArg(const char* n, std::string_view v) : name(n), kind(Kind::Text), s(v) {}
TextArg::TextArg(const char* n, const std::string& v) : name(n), kind(Kind::Text), s(v) {}
TextArg::TextArg(const char* n, const char* v) : name(n), kind(Kind::Text), s(v ? v : "") {}

std::string tr(std::string_view key) { return tr(key, {}); }

std::string tr(std::string_view key, const std::vector<TextArg>& args) {
  const std::string* pattern = uiPattern(key);
  if (!pattern) return std::string(key);
  loc::Args a;
  for (const TextArg& t : args) {
    if (t.kind == TextArg::Kind::Int) {
      a.setInt(t.name, t.i);
    } else if (t.kind == TextArg::Kind::Gender) {
      a.setGender(t.name, t.g == TextGender::Masculine   ? loc::Gender::Masculine
                          : t.g == TextGender::Feminine ? loc::Gender::Feminine
                                                        : loc::Gender::Neuter);
    } else {
      a.setText(t.name, t.s);
    }
  }
  return loc::format(*pattern, a, catalog().culture).text;
}

}  // namespace ui
}  // namespace ih
