// its_history_loc_cli: format, pseudo-localize and validate strings.
// It's History, a game by Apoth/TP.
//
//   format <pattern> name=value... [--culture xx]   (value: integer, masculine/feminine/neuter, or text)
//   pseudo <pattern>
//   validate <csv>...                               (exit 1 on any error)
#include "ItsHistoryLocalization/Format.h"
#include "ItsHistoryLocalization/Measure.h"
#include "ItsHistoryLocalization/Pseudo.h"
#include "ItsHistoryLocalization/StringTable.h"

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
               "       its_history_loc_cli validate <csv>...\n");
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
  return usage();
}
