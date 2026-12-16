// IT'S HISTORY - a game by Apoth/TP. Cinematics: the small JSON reader and
// writer every Data/Cinematics/*.json tuning file uses. A file is one object:
// "_doc" (ignored on read), named numbers, and any special keys a caller
// handles itself (e.g. an array of points). Unknown keys are an error; missing
// keys keep their value; numbers must be finite and >= 0; whole-number fields
// are range-checked before the cast.
#pragma once

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace ihcine {
namespace tj {

struct Field {
  const char* name;
  double* d;     // a real number, or
  int* i;        // a whole number in [0, maxInt]
  int maxInt;
};

inline Field real(const char* name, double& v) { return Field{name, &v, nullptr, 0}; }
inline Field whole(const char* name, int& v, int maxInt) { return Field{name, nullptr, &v, maxInt}; }

inline std::string num(double v) {
  char buf[64];
  std::snprintf(buf, sizeof buf, "%.10g", v);
  return buf;
}

struct Reader {
  const std::string& s;
  size_t i;
  std::string err;
  explicit Reader(const std::string& text) : s(text), i(0) {}
  void ws() {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) ++i;
  }
  bool eat(char c) {
    ws();
    if (i < s.size() && s[i] == c) {
      ++i;
      return true;
    }
    return false;
  }
  bool expect(char c) {
    if (eat(c)) return true;
    if (err.empty()) err = std::string("expected '") + c + "' at byte " + std::to_string(i);
    return false;
  }
  bool str(std::string& out) {
    if (!expect('"')) return false;
    out.clear();
    while (i < s.size() && s[i] != '"') {
      if (s[i] == '\\' && i + 1 < s.size()) ++i;
      out += s[i++];
    }
    return expect('"');
  }
  // A finite number.
  bool number(double& out) {
    ws();
    const char* begin = s.c_str() + i;
    char* end = nullptr;
    out = std::strtod(begin, &end);
    if (end == begin) {
      err = "expected a number at byte " + std::to_string(i);
      return false;
    }
    i += size_t(end - begin);
    if (!std::isfinite(out)) {
      err = "numbers must be finite";
      return false;
    }
    return true;
  }
};

// {"_doc": doc, <raw lines>, <fields>}. Each raw entry is a full `"key": value` text.
inline std::string write(const std::string& doc, const std::vector<std::string>& raw, const std::vector<Field>& fields) {
  std::string o = "{\n";
  o += "  \"_doc\": \"" + doc + "\",\n";
  for (const std::string& r : raw) o += "  " + r + ",\n";
  for (size_t k = 0; k < fields.size(); ++k) {
    o += "  \"" + std::string(fields[k].name) + "\": " + (fields[k].d ? num(*fields[k].d) : std::to_string(*fields[k].i));
    o += k + 1 < fields.size() ? ",\n" : "\n";
  }
  o += "}\n";
  return o;
}

// Reads into `fields` (pointing at a scratch copy the caller commits on success).
// `special(key, reader)` returns 1 if it read the key's value, 0 if the key is
// not its own, -1 on error (with reader.err set).
template <class Special>
bool read(const std::string& text, std::vector<Field>& fields, std::string& error, Special special) {
  Reader r(text);
  if (!r.expect('{')) {
    error = r.err;
    return false;
  }
  if (!r.eat('}')) {
    for (;;) {
      std::string key;
      if (!r.str(key) || !r.expect(':')) break;
      if (key == "_doc") {
        std::string ignored;
        if (!r.str(ignored)) break;
      } else {
        const int s = special(key, r);
        if (s < 0) break;
        if (s == 0) {
          Field* f = nullptr;
          for (Field& c : fields)
            if (key == c.name) f = &c;
          if (!f) {
            r.err = "unknown key \"" + key + "\"";
            break;
          }
          double v = 0;
          if (!r.number(v)) break;
          if (v < 0) {
            r.err = key + " must be >= 0";
            break;
          }
          if (f->i && v > double(f->maxInt)) {
            r.err = key + " must be 0.." + std::to_string(f->maxInt);
            break;
          }
          if (f->d) *f->d = v;
          else *f->i = int(v);
        }
      }
      if (r.eat('}')) break;
      if (!r.expect(',')) break;
    }
  }
  if (r.err.empty()) {
    r.ws();
    if (r.i < r.s.size()) r.err = "unexpected text after the closing }";
  }
  if (!r.err.empty()) {
    error = r.err;
    return false;
  }
  return true;
}

inline int noSpecial(const std::string&, Reader&) { return 0; }

}  // namespace tj
}  // namespace ihcine
