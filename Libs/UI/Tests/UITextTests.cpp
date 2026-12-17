// Tests for the UI's string tables (Libs/UI UIText.cpp, Libs/UI/Strings, UI-28).
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "ItsHistoryLocalization/Format.h"
#include "ItsHistoryLocalization/StringTable.h"
#include "ItsHistoryUI/UIText.h"
#include "TestFramework.h"

using namespace ih::ui;
namespace fs = std::filesystem;

namespace {

std::string uiDir() { return std::string(IH_REPO_DIR) + "/Libs/UI"; }

std::string readAll(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

std::vector<fs::path> filesIn(const fs::path& dir, const std::string& ext) {
  std::vector<fs::path> out;
  std::error_code ec;
  for (fs::recursive_directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
    if (it->is_regular_file() && it->path().extension() == ext) out.push_back(it->path());
  std::sort(out.begin(), out.end());
  return out;
}

// Puts the English tables back (tests below change the catalog).
void reloadEnglish() {
  clearUiText();
  setUiCulture("en");
  std::vector<std::string> errors;
  loadUiTextDir(uiDir() + "/Strings", false, errors);
  loadSharedTextDir(std::string(IH_REPO_DIR) + "/Data/Localization/StringTables", false, errors);
}

}  // namespace

// Every table is canonical (LOC copies it byte for byte), valid, and listed.
TEST_CASE(ui_text_tables_valid) {
  std::set<std::string> listed(uiTextTables().begin(), uiTextTables().end());
  std::set<std::string> found;
  std::set<std::string> keys;
  for (const fs::path& p : filesIn(uiDir() + "/Strings", ".csv")) {
    const std::string stem = p.stem().string();
    found.insert(stem);
    CHECK_MSG(stem.rfind("UI_", 0) == 0, stem);
    const std::string text = readAll(p);
    ih::loc::ReadResult r = ih::loc::readStringTableCsv(text);
    CHECK_MSG(r.ok(), stem);
    CHECK_MSG(ih::loc::writeStringTableCsv(r.table) == text, stem + " is not in canonical form (sorted, LF, minimal quotes)");
    for (const ih::loc::StringRow& row : r.table.rows()) {
      CHECK_MSG(row.key.rfind("ui.", 0) == 0, row.key);
      CHECK_MSG(keys.insert(row.key).second, row.key + " is in two tables");
      CHECK_MSG(!ih::loc::hasErrors(ih::loc::validate(row.source)), row.key);
      CHECK_MSG(!row.source.empty(), row.key);
      CHECK_MSG(!row.comment.empty(), row.key + " needs a translator comment");
      CHECK_MSG(row.source.find("Apoth/TP") == std::string::npos, row.key + ": pass the credit as {credit}");
    }
  }
  CHECK(listed == found);
}

// Every key the code asks for exists, and every row is used by the code.
TEST_CASE(ui_text_keys_match_code) {
  reloadEnglish();
  std::set<std::string> used;
  const std::regex keyRx("\"(ui\\.[a-z0-9_.]+)\"");
  for (const char* sub : {"/Private", "/Public"}) {
    for (const std::string ext : {".cpp", ".h"}) {
      for (const fs::path& p : filesIn(uiDir() + sub, ext)) {
        const std::string src = readAll(p);
        for (std::sregex_iterator it(src.begin(), src.end(), keyRx), end; it != end; ++it) used.insert((*it)[1].str());
      }
    }
  }
  CHECK(!used.empty());
  for (const std::string& k : used) CHECK_MSG(uiPattern(k) != nullptr, k + " is used but in no table");
  for (const fs::path& p : filesIn(uiDir() + "/Strings", ".csv")) {
    ih::loc::ReadResult r = ih::loc::readStringTableCsv(readAll(p));
    for (const ih::loc::StringRow& row : r.table.rows())
      CHECK_MSG(used.count(row.key) == 1, row.key + " is in a table but no code uses it");
  }
}

TEST_CASE(ui_text_render_plural_overlay_and_missing) {
  reloadEnglish();
  CHECK(uiTextRows() > 0);
  CHECK(tr("ui.day.dare_cooldown", {{"seasons", 1}}) == "Not again until next season.");
  CHECK(tr("ui.day.dare_cooldown", {{"seasons", 3}}) == "Not again for 3 seasons.");
  CHECK(tr("ui.house_kit.permit_file_button", {{"cost", "$120"}}) == "File the permit ($120)");
  // A missing key shows itself, never blank.
  CHECK(tr("ui.no_such_key") == "ui.no_such_key");

  // A translation replaces rows English has, and only those; an empty cell stays English.
  std::string err;
  CHECK(addUiTable("Key,SourceString,Comment,MaxChars\n"
                   "ui.day.dare_cooldown,\"{seasons}|plural(one=Nicht vor der nächsten Saison.,other=Erst in {seasons} Saisons wieder.)\",,\n"
                   "ui.day.title,,,\n"
                   "ui.not_in_english,Neu,,\n",
                   true, err));
  setUiCulture("de");
  CHECK(tr("ui.day.dare_cooldown", {{"seasons", 2}}) == "Erst in 2 Saisons wieder.");
  CHECK(tr("ui.day.title") == "Your day");
  CHECK(uiPattern("ui.not_in_english") == nullptr);

  // A malformed table reports itself.
  CHECK(!addUiTable("Key,SourceString,Comment,MaxChars\nbad key,x,,\n", true, err));
  CHECK(!err.empty());
  reloadEnglish();
  CHECK(tr("ui.day.title") == "Your day");
}
