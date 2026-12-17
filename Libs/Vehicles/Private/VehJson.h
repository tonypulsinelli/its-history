// Minimal JSON reader/writer for vehicle and town data. No exceptions; numbers are
// parsed by hand (std::strtod is locale-dependent) so every platform reads
// the same doubles.
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace ihveh {
namespace json {

struct Value {
  enum class Type { Null, Bool, Number, String, Array, Object };
  Type type = Type::Null;
  bool b = false;
  double n = 0.0;
  std::string s;
  std::vector<Value> items;                           // Array
  std::vector<std::pair<std::string, Value>> fields;  // Object, in file order
  const Value* get(const std::string& key) const;
};

bool parse(const std::string& text, Value& out, std::string& error);
// Shortest decimal that reads back as the same double (round trip).
std::string formatNumber(double d);
std::string quote(const std::string& s);

} // namespace json
} // namespace ihveh
