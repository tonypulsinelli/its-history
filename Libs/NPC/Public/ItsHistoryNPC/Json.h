// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
// A small JSON reader and writer for the tuning file. No exceptions: parse
// errors come back as a message. Object keys keep their file order.
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace ihnpc {

struct JsonValue {
  enum class Type { Null, Bool, Number, String, Array, Object };
  Type type = Type::Null;
  bool boolean = false;
  double number = 0.0;
  std::string string;
  std::vector<JsonValue> array;
  std::vector<std::pair<std::string, JsonValue>> object;

  const JsonValue* get(const std::string& key) const; // nullptr if absent or not an object
};

// Returns false and fills `error` (with a line number) on malformed input.
bool parseJson(const std::string& text, JsonValue& out, std::string& error);

// Numbers print with up to 10 significant digits, so dumps are stable.
std::string formatNumber(double v);
std::string quoteJson(const std::string& s);

} // namespace ihnpc
