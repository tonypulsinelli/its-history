#include "Text.h"

namespace ihb {

namespace {
std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
  return s.substr(a, b - a);
}
} // namespace

void splitCsv(const std::string& text, std::vector<std::vector<std::string>>& rows,
              std::vector<int>& lineNumbers) {
  rows.clear();
  lineNumbers.clear();
  size_t pos = 0;
  int line = 0;
  while (pos <= text.size()) {
    size_t end = text.find('\n', pos);
    if (end == std::string::npos) end = text.size();
    ++line;
    const std::string raw = trim(text.substr(pos, end - pos));
    pos = end + 1;
    if (raw.empty() || raw[0] == '#') {
      if (end == text.size()) break;
      continue;
    }
    std::vector<std::string> fields;
    std::string cur;
    bool quoted = false;
    for (size_t i = 0; i < raw.size(); ++i) {
      const char c = raw[i];
      if (quoted) {
        if (c == '"' && i + 1 < raw.size() && raw[i + 1] == '"') { cur += '"'; ++i; }
        else if (c == '"') quoted = false;
        else cur += c;
      } else if (c == '"') {
        quoted = true;
      } else if (c == ',') {
        fields.push_back(trim(cur));
        cur.clear();
      } else {
        cur += c;
      }
    }
    fields.push_back(trim(cur));
    rows.push_back(fields);
    lineNumbers.push_back(line);
    if (end == text.size()) break;
  }
}

bool parseInt64(const std::string& s, long long& out) {
  if (s.empty()) return false;
  size_t i = 0;
  bool neg = false;
  if (s[0] == '-' || s[0] == '+') { neg = s[0] == '-'; i = 1; }
  if (i >= s.size() || s.size() - i > 18) return false;
  long long v = 0;
  for (; i < s.size(); ++i) {
    if (s[i] < '0' || s[i] > '9') return false;
    v = v * 10 + (s[i] - '0');
  }
  out = neg ? -v : v;
  return true;
}

bool parseInt(const std::string& s, int& out) {
  long long v = 0;
  if (!parseInt64(s, v) || v > 2000000000LL || v < -2000000000LL) return false;
  out = int(v);
  return true;
}

bool parseBool(const std::string& s, bool& out) {
  if (s == "0") { out = false; return true; }
  if (s == "1") { out = true; return true; }
  return false;
}

std::vector<std::string> splitWords(const std::string& line) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : line) {
    if (c == ' ') { out.push_back(cur); cur.clear(); }
    else if (c != '\r') cur += c;
  }
  out.push_back(cur);
  return out;
}

std::string escapeToken(const std::string& s) {
  static const char* hex = "0123456789ABCDEF";
  if (s.empty()) return "-";
  std::string out;
  for (unsigned char c : s) {
    if (c == ' ' || c == '%' || c == '\n' || c == '\r' || c == '\t' || (c == '-' && s.size() == 1)) {
      out += '%';
      out += hex[c >> 4];
      out += hex[c & 15];
    } else {
      out += char(c);
    }
  }
  return out;
}

std::string unescapeToken(const std::string& s) {
  if (s == "-") return std::string();
  std::string out;
  auto val = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  };
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '%' && i + 2 < s.size() + 0 && val(s[i + 1]) >= 0 && val(s[i + 2]) >= 0) {
      out += char(val(s[i + 1]) * 16 + val(s[i + 2]));
      i += 2;
    } else {
      out += s[i];
    }
  }
  return out;
}

} // namespace ihb
