// A tiny self-contained JSON DOM and parser (no exceptions, no dependencies),
// shared by the config loader and the narrative text banks. Accepts // line
// comments (config files use them). \\u escapes decode to UTF-8.
#pragma once

#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace ih {
namespace json {

struct JVal {
  enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
  bool b = false;
  double num = 0;
  std::string str;
  std::vector<JVal> arr;
  std::vector<std::pair<std::string, JVal>> obj;
  const JVal* get(const std::string& k) const {
    for (const auto& kv : obj)
      if (kv.first == k) return &kv.second;
    return nullptr;
  }
};

class Parser {
public:
  explicit Parser(const std::string& s) : s_(s) {}
  bool parse(JVal& out, std::string& err) {
    ws();
    if (!value(out)) {
      err = "JSON parse error at offset " + std::to_string(pos_) + ": " + err_;
      return false;
    }
    ws();
    if (pos_ != s_.size()) {
      err = "trailing characters at offset " + std::to_string(pos_);
      return false;
    }
    return true;
  }

private:
  void ws() {
    while (pos_ < s_.size()) {
      const char c = s_[pos_];
      if (c == ' ' || c == '\n' || c == '\r' || c == '\t') ++pos_;
      else if (c == '/' && pos_ + 1 < s_.size() && s_[pos_ + 1] == '/') { // allow // comments
        while (pos_ < s_.size() && s_[pos_] != '\n') ++pos_;
      } else break;
    }
  }
  bool fail(const char* m) { err_ = m; return false; }
  static constexpr int kMaxDepth = 128;
  int depth_ = 0;
  bool lit(const char* w) {
    size_t n = 0;
    while (w[n]) ++n;
    if (s_.compare(pos_, n, w) != 0) return false;
    pos_ += n;
    return true;
  }
  bool hex4(unsigned& cp) {
    if (pos_ + 4 > s_.size()) return false;
    cp = 0;
    for (int i = 0; i < 4; ++i) {
      const char h = s_[pos_++];
      cp <<= 4;
      if (h >= '0' && h <= '9') cp |= unsigned(h - '0');
      else if (h >= 'a' && h <= 'f') cp |= unsigned(h - 'a' + 10);
      else if (h >= 'A' && h <= 'F') cp |= unsigned(h - 'A' + 10);
      else return false;
    }
    return true;
  }
  static void utf8(unsigned cp, std::string& out) {
    if (cp < 0x80) out += char(cp);
    else if (cp < 0x800) { out += char(0xC0 | (cp >> 6)); out += char(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) {
      out += char(0xE0 | (cp >> 12)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F));
    } else {
      out += char(0xF0 | (cp >> 18)); out += char(0x80 | ((cp >> 12) & 0x3F));
      out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F));
    }
  }
  bool str(std::string& out) {
    if (pos_ >= s_.size() || s_[pos_] != '"') return fail("expected string");
    ++pos_;
    while (pos_ < s_.size() && s_[pos_] != '"') {
      char c = s_[pos_++];
      if (c == '\\' && pos_ < s_.size()) {
        const char e = s_[pos_++];
        switch (e) {
          case 'n': c = '\n'; break;
          case 't': c = '\t'; break;
          case 'r': c = '\r'; break;
          case 'b': c = '\b'; break;
          case 'f': c = '\f'; break;
          case 'u': {
            unsigned cp = 0;
            if (!hex4(cp)) return fail("bad \\u escape");
            if (cp >= 0xD800 && cp < 0xDC00 && pos_ + 1 < s_.size() && s_[pos_] == '\\' && s_[pos_ + 1] == 'u') {
              pos_ += 2;
              unsigned lo = 0;
              if (!hex4(lo)) return fail("bad \\u escape");
              cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            }
            utf8(cp, out);
            continue;
          }
          default: c = e;
        }
      }
      out += c;
    }
    if (pos_ >= s_.size()) return fail("unterminated string");
    ++pos_;
    return true;
  }
  bool value(JVal& v) {
    if (pos_ >= s_.size()) return fail("unexpected end");
    // Bounded nesting: a hostile or broken file must fail, not blow the stack.
    struct DepthGuard {
      int& d;
      ~DepthGuard() { --d; }
    };
    ++depth_;
    DepthGuard guard{depth_};
    if (depth_ > kMaxDepth) return fail("nested too deep");
    const char c = s_[pos_];
    if (c == '{') {
      v.type = JVal::Obj;
      ++pos_;
      ws();
      if (pos_ < s_.size() && s_[pos_] == '}') { ++pos_; return true; }
      for (;;) {
        ws();
        std::string k;
        if (!str(k)) return false;
        ws();
        if (pos_ >= s_.size() || s_[pos_] != ':') return fail("expected ':'");
        ++pos_;
        ws();
        JVal child;
        if (!value(child)) return false;
        v.obj.emplace_back(k, std::move(child));
        ws();
        if (pos_ < s_.size() && s_[pos_] == ',') { ++pos_; continue; }
        if (pos_ < s_.size() && s_[pos_] == '}') { ++pos_; return true; }
        return fail("expected ',' or '}'");
      }
    }
    if (c == '[') {
      v.type = JVal::Arr;
      ++pos_;
      ws();
      if (pos_ < s_.size() && s_[pos_] == ']') { ++pos_; return true; }
      for (;;) {
        ws();
        JVal child;
        if (!value(child)) return false;
        v.arr.push_back(std::move(child));
        ws();
        if (pos_ < s_.size() && s_[pos_] == ',') { ++pos_; continue; }
        if (pos_ < s_.size() && s_[pos_] == ']') { ++pos_; return true; }
        return fail("expected ',' or ']'");
      }
    }
    if (c == '"') { v.type = JVal::Str; return str(v.str); }
    if (lit("true")) { v.type = JVal::Bool; v.b = true; return true; }
    if (lit("false")) { v.type = JVal::Bool; v.b = false; return true; }
    if (lit("null")) { v.type = JVal::Null; return true; }
    char* end = nullptr;
    const double d = std::strtod(s_.c_str() + pos_, &end);
    if (end == s_.c_str() + pos_) return fail("unexpected character");
    pos_ = size_t(end - s_.c_str());
    v.type = JVal::Num;
    v.num = d;
    return true;
  }
  const std::string& s_;
  size_t pos_ = 0;
  std::string err_;
};

} // namespace json
} // namespace ih
