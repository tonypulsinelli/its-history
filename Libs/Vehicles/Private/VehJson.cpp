#include "VehJson.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ihveh {
namespace json {

const Value* Value::get(const std::string& key) const {
  for (const auto& f : fields)
    if (f.first == key) return &f.second;
  return nullptr;
}

namespace {

struct Parser {
  const std::string& t;
  size_t i = 0;
  std::string err;

  explicit Parser(const std::string& text) : t(text) {}

  bool fail(const char* what) {
    if (err.empty()) {
      int line = 1;
      for (size_t k = 0; k < i && k < t.size(); ++k)
        if (t[k] == '\n') ++line;
      err = std::string(what) + " at line " + std::to_string(line);
    }
    return false;
  }
  void ws() {
    while (i < t.size() && (t[i] == ' ' || t[i] == '\t' || t[i] == '\n' || t[i] == '\r')) ++i;
  }
  bool lit(const char* w) {
    size_t n = std::strlen(w);
    if (t.compare(i, n, w) != 0) return false;
    i += n;
    return true;
  }
  bool str(std::string& out) {
    if (i >= t.size() || t[i] != '"') return fail("expected string");
    ++i;
    out.clear();
    while (i < t.size() && t[i] != '"') {
      char c = t[i++];
      if (c == '\\') {
        if (i >= t.size()) return fail("bad escape");
        char e = t[i++];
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
            if (i + 4 > t.size()) return fail("bad \\u escape");
            unsigned cp = 0;
            for (int k = 0; k < 4; ++k) {
              char h = t[i++];
              cp <<= 4;
              if (h >= '0' && h <= '9') cp |= unsigned(h - '0');
              else if (h >= 'a' && h <= 'f') cp |= unsigned(h - 'a' + 10);
              else if (h >= 'A' && h <= 'F') cp |= unsigned(h - 'A' + 10);
              else return fail("bad \\u escape");
            }
            // UTF-8 encode (BMP only; surrogate pairs are not used in our data).
            if (cp < 0x80) out += char(cp);
            else if (cp < 0x800) { out += char(0xC0 | (cp >> 6)); out += char(0x80 | (cp & 0x3F)); }
            else { out += char(0xE0 | (cp >> 12)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
            break;
          }
          default: return fail("bad escape");
        }
      } else {
        out += c;
      }
    }
    if (i >= t.size()) return fail("unterminated string");
    ++i;
    return true;
  }
  // Exact for the decimals we write: integer mantissa scaled by a power of ten
  // computed with integer-exact steps, then one correctly rounded division or
  // multiplication. Good to the last bit for <= 15 significant digits.
  bool number(double& out) {
    size_t start = i;
    bool neg = false;
    if (t[i] == '-') { neg = true; ++i; }
    unsigned long long mant = 0;
    int digits = 0, exp10 = 0;
    bool any = false;
    while (i < t.size() && t[i] >= '0' && t[i] <= '9') {
      any = true;
      if (digits < 18) { mant = mant * 10 + unsigned(t[i] - '0'); if (mant) ++digits; }
      else ++exp10;
      ++i;
    }
    if (i < t.size() && t[i] == '.') {
      ++i;
      while (i < t.size() && t[i] >= '0' && t[i] <= '9') {
        any = true;
        if (digits < 18) { mant = mant * 10 + unsigned(t[i] - '0'); if (mant) ++digits; --exp10; }
        ++i;
      }
    }
    if (!any) { i = start; return fail("bad number"); }
    if (i < t.size() && (t[i] == 'e' || t[i] == 'E')) {
      ++i;
      bool eneg = false;
      if (i < t.size() && (t[i] == '+' || t[i] == '-')) { eneg = t[i] == '-'; ++i; }
      int e = 0;
      bool edig = false;
      while (i < t.size() && t[i] >= '0' && t[i] <= '9') { edig = true; e = e * 10 + (t[i] - '0'); if (e > 400) e = 400; ++i; }
      if (!edig) return fail("bad exponent");
      exp10 += eneg ? -e : e;
    }
    double v = double(mant);
    if (exp10 != 0) {
      double p = 1.0;
      int a = exp10 < 0 ? -exp10 : exp10;
      for (int k = 0; k < a && k < 330; ++k) p *= 10.0; // exact up to 1e22
      v = exp10 < 0 ? v / p : v * p;
    }
    // inf or NaN (1e400, 0e400) would hang or poison the clock: refuse it.
    if (!(v - v == 0.0)) { i = start; return fail("number out of range"); }
    out = neg ? -v : v;
    return true;
  }
  bool value(Value& v, int depth) {
    if (depth > 64) return fail("too deep");
    ws();
    if (i >= t.size()) return fail("unexpected end");
    char c = t[i];
    if (c == '{') {
      v.type = Value::Type::Object;
      ++i;
      ws();
      if (i < t.size() && t[i] == '}') { ++i; return true; }
      for (;;) {
        ws();
        std::string key;
        if (!str(key)) return false;
        ws();
        if (i >= t.size() || t[i] != ':') return fail("expected ':'");
        ++i;
        Value child;
        if (!value(child, depth + 1)) return false;
        v.fields.emplace_back(std::move(key), std::move(child));
        ws();
        if (i < t.size() && t[i] == ',') { ++i; continue; }
        if (i < t.size() && t[i] == '}') { ++i; return true; }
        return fail("expected ',' or '}'");
      }
    }
    if (c == '[') {
      v.type = Value::Type::Array;
      ++i;
      ws();
      if (i < t.size() && t[i] == ']') { ++i; return true; }
      for (;;) {
        Value child;
        if (!value(child, depth + 1)) return false;
        v.items.push_back(std::move(child));
        ws();
        if (i < t.size() && t[i] == ',') { ++i; continue; }
        if (i < t.size() && t[i] == ']') { ++i; return true; }
        return fail("expected ',' or ']'");
      }
    }
    if (c == '"') { v.type = Value::Type::String; return str(v.s); }
    if (lit("true")) { v.type = Value::Type::Bool; v.b = true; return true; }
    if (lit("false")) { v.type = Value::Type::Bool; v.b = false; return true; }
    if (lit("null")) { v.type = Value::Type::Null; return true; }
    if (c == '-' || (c >= '0' && c <= '9')) { v.type = Value::Type::Number; return number(v.n); }
    return fail("unexpected character");
  }
};

} // namespace

bool parse(const std::string& text, Value& out, std::string& error) {
  Parser p(text);
  out = Value();
  if (!p.value(out, 0)) { error = p.err; return false; }
  p.ws();
  if (p.i != text.size()) { error = "trailing characters"; return false; }
  return true;
}

std::string formatNumber(double d) {
  if (d == 0.0) return "0";
  // Integers print without a decimal point.
  if (d < 1e15 && d > -1e15 && d == double(static_cast<long long>(d)))
    return std::to_string(static_cast<long long>(d));
  char buf[64];
  for (int prec = 1; prec <= 17; ++prec) {
    std::snprintf(buf, sizeof buf, "%.*g", prec, d);
    for (char* c = buf; *c; ++c)
      if (*c == ',') *c = '.'; // a host locale's decimal comma
    Value v;
    std::string e;
    if (parse(buf, v, e) && v.n == d) break;
  }
  return buf;
}

std::string quote(const std::string& s) {
  std::string o = "\"";
  for (char c : s) {
    switch (c) {
      case '"': o += "\\\""; break;
      case '\\': o += "\\\\"; break;
      case '\n': o += "\\n"; break;
      case '\t': o += "\\t"; break;
      case '\r': o += "\\r"; break;
      default:
        if (static_cast<unsigned char>(c) < 0x20) {
          char b[8];
          std::snprintf(b, sizeof b, "\\u%04x", c);
          o += b;
        } else {
          o += c;
        }
    }
  }
  return o + "\"";
}

} // namespace json
} // namespace ihveh
