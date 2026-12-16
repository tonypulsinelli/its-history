// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
#include "ItsHistoryTownsfolk/Json.h"

#include <cstdio>
#include <cstdlib>

namespace ihtf {

const JsonValue* JsonValue::get(const std::string& key) const {
  if (type != Type::Object) return nullptr;
  for (const auto& kv : object) {
    if (kv.first == key) return &kv.second;
  }
  return nullptr;
}

namespace {

struct Parser {
  const std::string& s;
  size_t i = 0;
  std::string err;

  explicit Parser(const std::string& text) : s(text) {}

  bool fail(const char* what) {
    if (err.empty()) {
      int line = 1;
      for (size_t k = 0; k < i && k < s.size(); ++k) line += s[k] == '\n' ? 1 : 0;
      err = std::string(what) + " at line " + std::to_string(line);
    }
    return false;
  }
  void ws() {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) ++i;
  }
  bool lit(const char* w) {
    size_t k = 0;
    while (w[k]) {
      if (i + k >= s.size() || s[i + k] != w[k]) return false;
      ++k;
    }
    i += k;
    return true;
  }
  bool str(std::string& out) {
    if (i >= s.size() || s[i] != '"') return fail("expected a string");
    ++i;
    out.clear();
    while (i < s.size() && s[i] != '"') {
      char c = s[i++];
      if (c == '\\') {
        if (i >= s.size()) return fail("bad escape");
        char e = s[i++];
        switch (e) {
          case '"': out += '"'; break;
          case '\\': out += '\\'; break;
          case '/': out += '/'; break;
          case 'n': out += '\n'; break;
          case 't': out += '\t'; break;
          case 'r': out += '\r'; break;
          case 'b': out += '\b'; break;
          case 'f': out += '\f'; break;
          case 'u': {
            if (i + 4 > s.size()) return fail("bad \\u escape");
            unsigned cp = 0;
            for (int h = 0; h < 4; ++h) {
              char x = s[i + size_t(h)];
              unsigned d = (x >= '0' && x <= '9') ? unsigned(x - '0') : (x >= 'a' && x <= 'f') ? unsigned(x - 'a' + 10)
                           : (x >= 'A' && x <= 'F') ? unsigned(x - 'A' + 10) : 99u;
              if (d > 15) return fail("bad \\u escape");
              cp = cp * 16 + d;
            }
            i += 4;
            // UTF-8 encode (basic plane only; the tuning file is ASCII).
            if (cp < 0x80) out += char(cp);
            else if (cp < 0x800) { out += char(0xC0 | (cp >> 6)); out += char(0x80 | (cp & 0x3F)); }
            else { out += char(0xE0 | (cp >> 12)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
            break;
          }
          default: return fail("bad escape");
        }
      } else if ((unsigned char)c < 0x20) {
        return fail("control character in a string");
      } else {
        out += c;
      }
    }
    if (i >= s.size()) return fail("unterminated string");
    ++i;
    return true;
  }
  bool value(JsonValue& v, int depth) {
    if (depth > 64) return fail("nested too deep");
    ws();
    if (i >= s.size()) return fail("unexpected end");
    char c = s[i];
    if (c == '{') {
      ++i;
      v.type = JsonValue::Type::Object;
      ws();
      if (i < s.size() && s[i] == '}') { ++i; return true; }
      for (;;) {
        ws();
        std::string key;
        if (!str(key)) return false;
        ws();
        if (i >= s.size() || s[i] != ':') return fail("expected ':'");
        ++i;
        v.object.emplace_back(key, JsonValue());
        if (!value(v.object.back().second, depth + 1)) return false;
        ws();
        if (i < s.size() && s[i] == ',') { ++i; continue; }
        if (i < s.size() && s[i] == '}') { ++i; return true; }
        return fail("expected ',' or '}'");
      }
    }
    if (c == '[') {
      ++i;
      v.type = JsonValue::Type::Array;
      ws();
      if (i < s.size() && s[i] == ']') { ++i; return true; }
      for (;;) {
        v.array.emplace_back();
        if (!value(v.array.back(), depth + 1)) return false;
        ws();
        if (i < s.size() && s[i] == ',') { ++i; continue; }
        if (i < s.size() && s[i] == ']') { ++i; return true; }
        return fail("expected ',' or ']'");
      }
    }
    if (c == '"') { v.type = JsonValue::Type::String; return str(v.string); }
    if (lit("true")) { v.type = JsonValue::Type::Bool; v.boolean = true; return true; }
    if (lit("false")) { v.type = JsonValue::Type::Bool; v.boolean = false; return true; }
    if (lit("null")) { v.type = JsonValue::Type::Null; return true; }
    if (c == '-' || (c >= '0' && c <= '9')) {
      size_t b = i;
      ++i;
      while (i < s.size() && ((s[i] >= '0' && s[i] <= '9') || s[i] == '.' || s[i] == 'e' || s[i] == 'E' || s[i] == '+' || s[i] == '-')) ++i;
      v.type = JsonValue::Type::Number;
      // strtod is correctly rounded on every C runtime we ship with.
      const std::string num = s.substr(b, i - b);
      char* endp = nullptr;
      v.number = std::strtod(num.c_str(), &endp);
      if (num == "-" || endp != num.c_str() + num.size()) return fail("bad number");
      return true;
    }
    return fail("unexpected character");
  }
};

} // namespace

bool parseJson(const std::string& text, JsonValue& out, std::string& error) {
  Parser p(text);
  out = JsonValue();
  if (!p.value(out, 0)) { error = p.err; return false; }
  p.ws();
  if (p.i != text.size()) { p.fail("trailing characters"); error = p.err; return false; }
  return true;
}

std::string formatNumber(double v) {
  char buf[48];
  if (v > -1e15 && v < 1e15 && v == double(static_cast<long long>(v))) {
    std::snprintf(buf, sizeof buf, "%lld", (long long)v);
  } else {
    // Short when it round-trips (the defaults), exact when it doesn't (hand-tuned values).
    for (int digits = 10; digits <= 17; ++digits) {
      std::snprintf(buf, sizeof buf, "%.*g", digits, v);
      if (std::strtod(buf, nullptr) == v) break;
    }
  }
  return buf;
}

std::string quoteJson(const std::string& s) {
  std::string o = "\"";
  for (char c : s) {
    switch (c) {
      case '"': o += "\\\""; break;
      case '\\': o += "\\\\"; break;
      case '\n': o += "\\n"; break;
      case '\t': o += "\\t"; break;
      default: o += c;
    }
  }
  return o + "\"";
}

} // namespace ihtf
