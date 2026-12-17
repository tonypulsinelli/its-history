// The UI's player-facing text (UI-28, Localization P0, agreed with LOC-07).
//
// Every line the view models show comes from a string table, never from a
// C++ literal. The English source tables are UI-owned Unreal string-table CSVs
// (Key,SourceString,Comment,MaxChars) in Libs/UI/Strings/UI_<Area>.csv, keys
// "ui.<area>.<id>", table id ItsHistory.UI_<Area>. Localization copies them into
// Data/Localization/StringTables/ for gathering, pseudo and budgets; translators
// write Data/Localization/Translations/<culture>/UI_<Area>.csv. Patterns use the
// FText::Format subset of Libs/Localization ({name}, |plural, |ordinal,
// |gender with three forms). Names and numbers are always args.
//
// The tables are process-wide (the UI runs on one thread). Standalone builds
// that define IH_UI_STRINGS_DIR load the English from there on first use;
// Unreal reads the files itself and calls addUiTable. A key that no table holds
// renders as the key itself, so a missing row is visible, never blank.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ih {
namespace ui {

// Every UI table stem, e.g. "UI_DayPlan" (file Libs/UI/Strings/UI_DayPlan.csv).
const std::vector<std::string>& uiTextTables();

// Other studios' generated tables the UI shows text from (in
// Data/Localization/StringTables/): "Narrative_Achievements", "Narrative_UiStrings".
// Their keys are Narrative's (achievements.<id>.name, strings.<id>.text ...), never ui.*.
const std::vector<std::string>& uiSharedTextTables();
// Reads <dir>/<stem>.csv for every stem of uiSharedTextTables() (overlay as below).
int loadSharedTextDir(const std::string& dir, bool overlay, std::vector<std::string>& errors);

// Adds the rows of one CSV. overlay = a translation: its rows replace English
// rows with the same key (rows whose key English lacks are ignored). Returns
// false and sets error on a malformed CSV (valid rows are still added).
bool addUiTable(std::string_view csvText, bool overlay, std::string& error);

// Reads <dir>/<stem>.csv for every stem of uiTextTables(). overlay as above;
// a missing file is skipped (a translation may cover only some tables).
// Returns the number of files read; problems are appended to errors.
int loadUiTextDir(const std::string& dir, bool overlay, std::vector<std::string>& errors);

// Drops every table (tests, a culture switch before reloading).
void clearUiText();
// The culture plurals are picked for ("en", "de", "pt-BR"...). Default "en".
void setUiCulture(std::string_view culture);
const std::string& uiCulture();
// Rows currently loaded.
size_t uiTextRows();
// The raw pattern for a key, or nullptr.
const std::string* uiPattern(std::string_view key);

// A person's grammatical gender for {g}|gender(...) blocks. Neuter (they) when
// the sex is unknown or must not be revealed.
enum class TextGender : uint8_t { Masculine, Feminine, Neuter };

// One named argument for tr().
struct TextArg {
  enum class Kind : uint8_t { Int, Text, Gender };
  std::string name;
  Kind kind = Kind::Text;
  int64_t i = 0;
  std::string s;
  TextGender g = TextGender::Neuter;

  TextArg(const char* n, TextGender v);
  TextArg(const char* n, int v);
  TextArg(const char* n, int64_t v);
  TextArg(const char* n, std::string_view v);
  TextArg(const char* n, const std::string& v);
  TextArg(const char* n, const char* v);
};

// The text for a key, formatted with args in the active culture.
std::string tr(std::string_view key);
std::string tr(std::string_view key, const std::vector<TextArg>& args);

}  // namespace ui
}  // namespace ih
