// Unreal string-table CSV (Data/Localization/StringTables/*.csv). It's History,
// a game by Apoth/TP.
//
//   Key,SourceString,Comment,MaxChars
//
// UTF-8 without BOM, LF line ends, RFC 4180 quoting (fields holding ',', '"',
// CR or LF are quoted, '"' doubled). Keys are ASCII [A-Za-z0-9_.-] and unique.
// MaxChars is empty or a positive integer. The writer sorts rows by key
// (byte order) so the output is byte-identical on every run.
#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace ih {
namespace loc {

struct StringRow {
  std::string key;
  std::string source;
  std::string comment;
  int maxChars = 0;  // 0 = no limit (empty cell)
};

bool isValidKey(std::string_view key);
// "Narrative_LifeEvents" -> "ItsHistory.Narrative_LifeEvents".
std::string tableNamespace(std::string_view fileStem);

class StringTable {
public:
  // False (and error set) for an invalid or duplicate key or a negative MaxChars.
  bool add(StringRow row, std::string& error);
  const StringRow* find(std::string_view key) const;
  const std::vector<StringRow>& rows() const { return rows_; }  // insertion order
  size_t size() const { return rows_.size(); }

private:
  std::vector<StringRow> rows_;
  std::map<std::string, size_t, std::less<>> index_;
};

struct CsvError {
  int line = 0;  // 1-based line where the record starts
  std::string message;
};

struct ReadResult {
  StringTable table;  // every row that was valid
  std::vector<CsvError> errors;
  bool ok() const { return errors.empty(); }
};

ReadResult readStringTableCsv(std::string_view text);
std::string writeStringTableCsv(const StringTable& table);

} // namespace loc
} // namespace ih
