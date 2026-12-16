// UE FText::Format compatible subset. It's History, a game by Apoth/TP.
//
//   {name}                                  named argument
//   `{ `} `| `` `"                          escapes (backtick + char = that char)
//   {n}|plural(zero=..,one=..,two=..,few=..,many=..,other=..)   other required
//   {n}|ordinal(one=st,two=nd,few=rd,other=th)                  other required
//   {g}|gender(masculine,feminine[,neuter])                     neuter required by validate()
//
// Form text may be quoted "..." (needed when it holds ',' or ')') and may hold
// nested {args}. Forms are picked by the culture's CLDR category, exactly like
// UE: "zero=" is only used in cultures whose category for 0 is Zero (ar), not
// in English. A missing form falls back to "other"; a missing gender neuter
// form falls back to the masculine one (UE behaviour).
//
// Nothing here throws or crashes on a malformed pattern: problems are reported.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace ih {
namespace loc {

enum class Gender : uint8_t { Masculine, Feminine, Neuter };
const char* genderName(Gender g); // "masculine", "feminine", "neuter"
bool parseGender(std::string_view name, Gender& out);

struct Arg {
  enum class Kind : uint8_t { Int, Text, Gender };
  Kind kind = Kind::Text;
  int64_t i = 0;
  std::string s;  // UTF-8
  loc::Gender g = loc::Gender::Neuter;

  static Arg integer(int64_t v);
  static Arg text(std::string_view v);
  static Arg gender(loc::Gender v);
};

class Args {
public:
  Args& setInt(std::string name, int64_t v);
  Args& setText(std::string name, std::string_view v);
  Args& setGender(std::string name, Gender v);
  Args& set(std::string name, Arg v);
  const Arg* find(std::string_view name) const;
  size_t size() const { return values_.size(); }

private:
  std::map<std::string, Arg, std::less<>> values_;
};

struct Issue {
  size_t offset = 0;    // byte offset into the pattern
  bool error = true;    // false: warning
  std::string message;
};

struct FormatResult {
  std::string text;                  // always filled, best effort
  bool ok = true;                    // false on any error or missing argument
  std::string error;                 // all problems, "; "-joined
  std::vector<std::string> missing;  // argument names not in Args (sorted, unique)
};

FormatResult format(std::string_view pattern, const Args& args, std::string_view culture = "en");

// Everything wrong with a pattern, including our data rules (gender needs a
// neuter form, unescaped '|' is a warning). Empty means clean.
std::vector<Issue> validate(std::string_view pattern);
bool hasErrors(const std::vector<Issue>& issues);

// Sorted, unique argument names used anywhere, including inside forms.
std::vector<std::string> argNames(std::string_view pattern);

} // namespace loc
} // namespace ih
