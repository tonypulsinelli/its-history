// its_history_loc_cli: format, pseudo-localize and validate strings.
// It's History, a game by Apoth/TP.
//
//   format <pattern> name=value... [--culture xx]   (value: integer, masculine/feminine/neuter, or text)
//   pseudo <pattern>
//   validate <csv>...                               (exit 1 on any error)
//   check-translations <StringTablesDir> <TranslationsDir> [--glossary <file>]
//                                                   (<TranslationsDir>/<culture>/<Table>.csv paired by
//                                                   key with <StringTablesDir>/<Table>.csv; exit 1 on any error.
//                                                   Glossary default: <TranslationsDir>/../glossary.json when
//                                                   present; a --glossary file that cannot be read is an error)
#include "ItsHistoryLocalization/Format.h"
#include "ItsHistoryLocalization/Glossary.h"
#include "ItsHistoryLocalization/Plural.h"
#include "ItsHistoryLocalization/Measure.h"
#include "ItsHistoryLocalization/Pseudo.h"
#include "ItsHistoryLocalization/StringTable.h"
#include "ItsHistoryLocalization/Translation.h"

#include <algorithm>
#include <filesystem>
#include <map>
#include <system_error>
#include <vector>

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

using namespace ih::loc;

static int usage() {
  std::fprintf(stderr,
               "usage: its_history_loc_cli format <pattern> name=value... [--culture xx]\n"
               "       its_history_loc_cli pseudo <pattern>\n"
               "       its_history_loc_cli validate <csv>...\n"
               "       its_history_loc_cli check-translations <StringTablesDir> <TranslationsDir> [--glossary <file>]\n");
  return 2;
}

static bool parseInt(std::string_view s, int64_t& out) {
  size_t k = 0;
  const bool neg = !s.empty() && s[0] == '-';
  if (neg) k = 1;
  if (k >= s.size() || s.size() - k > 18) return false;
  int64_t v = 0;
  for (; k < s.size(); ++k) {
    if (s[k] < '0' || s[k] > '9') return false;
    v = v * 10 + (s[k] - '0');
  }
  out = neg ? -v : v;
  return true;
}

static int cmdFormat(int argc, char** argv) {
  if (argc < 3) return usage();
  Args args;
  std::string culture = "en";
  for (int k = 3; k < argc; ++k) {
    const std::string_view a = argv[k];
    if (a == "--culture" && k + 1 < argc) {
      culture = argv[++k];
      continue;
    }
    const size_t eq = a.find('=');
    if (eq == std::string_view::npos || eq == 0) return usage();
    const std::string name(a.substr(0, eq));
    const std::string_view value = a.substr(eq + 1);
    int64_t i;
    Gender g;
    if (parseInt(value, i)) args.setInt(name, i);
    else if (parseGender(value, g)) args.setGender(name, g);
    else args.setText(name, value);
  }
  const FormatResult r = format(argv[2], args, culture);
  std::printf("%s\n", r.text.c_str());
  if (!r.ok) std::fprintf(stderr, "error: %s\n", r.error.c_str());
  return r.ok ? 0 : 1;
}

static bool readText(const std::string& path, std::string& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

namespace fs = std::filesystem;

// Sorted entries of dir: directories (wantDirs) or *.csv files.
static std::vector<fs::path> listDir(const fs::path& dir, bool wantDirs) {
  std::vector<fs::path> out;
  std::error_code ec;
  for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
    if (wantDirs ? it->is_directory(ec) : (it->is_regular_file(ec) && it->path().extension() == ".csv"))
      out.push_back(it->path());
  }
  std::sort(out.begin(), out.end());
  return out;
}

static int cmdCheckTranslations(int argc, char** argv) {
  if (argc != 4 && !(argc == 6 && std::string_view(argv[4]) == "--glossary")) return usage();
  const fs::path enDir = argv[2], trDir = argv[3];
  std::error_code ec;
  if (!fs::is_directory(enDir, ec) || !fs::is_directory(trDir, ec)) {
    std::fprintf(stderr, "check-translations: %s or %s is not a directory\n", argv[2], argv[3]);
    return 1;
  }
  // Glossary: --glossary <file> must load; otherwise <TranslationsDir>/../glossary.json if present.
  Glossary glossary;
  bool haveGlossary = false;
  {
    const bool given = argc == 6;
    const fs::path gpath = given ? fs::path(argv[5]) : trDir / ".." / "glossary.json";
    std::string gtext, gerr;
    if (given || fs::is_regular_file(gpath, ec)) {
      if (!readText(gpath.string(), gtext)) {
        std::printf("%s: error: cannot read glossary\n", gpath.string().c_str());
        return 1;
      }
      if (!readGlossaryJson(gtext, glossary, gerr)) {
        std::printf("%s: error: %s\n", gpath.string().c_str(), gerr.c_str());
        return 1;
      }
      haveGlossary = true;
      std::printf("glossary: %zu term(s) from %s\n", glossary.terms.size(), gpath.string().c_str());
    }
  }
  // English tables, read once. Untranslated rows of tables a culture has no
  // file for still count toward its total.
  size_t totalErrors = 0, totalWarnings = 0, englishRows = 0;
  std::map<std::string, ReadResult> english;
  for (const fs::path& file : listDir(enDir, false)) {
    std::string text;
    ReadResult r;
    if (!readText(file.string(), text)) {
      std::printf("%s: error: cannot read\n", file.string().c_str());
      ++totalErrors;
    } else {
      r = readStringTableCsv(text);
      for (const CsvError& e : r.errors) {
        std::printf("%s:%d: error: %s\n", file.string().c_str(), e.line, e.message.c_str());
        ++totalErrors;
      }
    }
    englishRows += r.table.size();
    english[file.filename().string()] = std::move(r);
  }
  const std::vector<fs::path> cultures = listDir(trDir, true);
  if (cultures.empty()) std::printf("no culture folders in %s\n", argv[3]);
  for (const fs::path& cdir : cultures) {
    const std::string culture = cdir.filename().string();
    size_t errors = 0, warnings = 0, tables = 0, translated = 0;
    if (!isSupportedCulture(culture) || culture != resolveCulture(culture)) {
      std::string list;
      for (const char* c : supportedCultures()) list += std::string(list.empty() ? "" : " ") + c;
      std::printf("%s: error: not a supported culture id (use one of: %s)\n", culture.c_str(), list.c_str());
      ++totalErrors;
      continue;
    }
    for (const fs::path& file : listDir(cdir, false)) {
      ++tables;
      const std::string where = culture + "/" + file.filename().string();
      std::string trText;
      if (!readText(file.string(), trText)) {
        std::printf("%s: error: cannot read\n", where.c_str());
        ++errors;
        continue;
      }
      const ReadResult tr = readStringTableCsv(trText);
      for (const CsvError& e : tr.errors) {
        std::printf("%s:%d: error: %s\n", where.c_str(), e.line, e.message.c_str());
        ++errors;
      }
      if (tr.ok() && writeStringTableCsv(tr.table) != trText) {
        std::printf("%s: warning: not in canonical form (rows sorted by key, LF, minimal quoting)\n", where.c_str());
        ++warnings;
      }
      const auto en = english.find(file.filename().string());
      if (en == english.end()) {
        std::printf("%s: warning: no English table of that name; all %zu row(s) are stale\n", where.c_str(),
                    tr.table.size());
        ++warnings;
        continue;
      }
      const TableCheck tc = checkTranslationTable(en->second.table, tr.table, culture, haveGlossary ? &glossary : nullptr);
      for (const RowIssue& ri : tc.issues)
        std::printf("%s: %s: %s: %s\n", where.c_str(), ri.key.c_str(), ri.issue.error ? "error" : "warning",
                    ri.issue.message.c_str());
      errors += tc.errors();
      warnings += tc.warnings();
      translated += tc.translated;
    }
    std::printf("%s: %zu/%zu table(s), %zu/%zu row(s) translated, %zu error(s), %zu warning(s)\n", culture.c_str(),
                tables, english.size(), translated, englishRows, errors, warnings);
    totalErrors += errors;
    totalWarnings += warnings;
  }
  std::printf("%zu culture(s), %zu error(s), %zu warning(s)\n", cultures.size(), totalErrors, totalWarnings);
  return totalErrors ? 1 : 0;
}

static int cmdValidate(int argc, char** argv) {
  if (argc < 3) return usage();
  int errors = 0, warnings = 0, rows = 0;
  for (int k = 2; k < argc; ++k) {
    std::ifstream f(argv[k], std::ios::binary);
    if (!f) {
      std::fprintf(stderr, "%s: cannot open\n", argv[k]);
      ++errors;
      continue;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string text = ss.str();
    const ReadResult r = readStringTableCsv(text);
    for (const CsvError& e : r.errors) {
      std::printf("%s:%d: error: %s\n", argv[k], e.line, e.message.c_str());
      ++errors;
    }
    for (const StringRow& row : r.table.rows()) {
      ++rows;
      for (const Issue& is : validate(row.source)) {
        std::printf("%s: %s: %s: %s\n", argv[k], row.key.c_str(), is.error ? "error" : "warning",
                    is.message.c_str());
        (is.error ? errors : warnings)++;
      }
      const Fit fit = fits(row.source, row.maxChars, 100);
      if (!fit.fits) {
        std::printf("%s: %s: error: source is %zu chars (args as 8), MaxChars %d\n", argv[k], row.key.c_str(),
                    fit.estimated, row.maxChars);
        ++errors;
      }
    }
    if (r.ok() && writeStringTableCsv(r.table) != text) {
      std::printf("%s: error: not in canonical form (rows sorted by key, LF, minimal quoting)\n", argv[k]);
      ++errors;
    }
  }
  std::printf("%d row(s), %d error(s), %d warning(s)\n", rows, errors, warnings);
  return errors ? 1 : 0;
}

int main(int argc, char** argv) {
  if (argc < 2) return usage();
  const std::string_view cmd = argv[1];
  if (cmd == "format") return cmdFormat(argc, argv);
  if (cmd == "pseudo" && argc == 3) {
    std::printf("%s\n", pseudoLocalize(argv[2]).c_str());
    return 0;
  }
  if (cmd == "validate") return cmdValidate(argc, argv);
  if (cmd == "check-translations") return cmdCheckTranslations(argc, argv);
  return usage();
}
