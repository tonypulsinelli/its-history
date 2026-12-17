#include "Parse.h"

#include "ItsHistoryLocalization/Plural.h"

namespace ih {
namespace loc {
namespace detail {
namespace {

constexpr int kMaxDepth = 8;

bool isNameChar(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}
bool isAlpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

struct Parser {
  std::string_view s;
  size_t base = 0;  // offset of s in the top-level pattern (for issue offsets)
  int depth = 0;
  bool strict = false;
  std::vector<Issue>* issues = nullptr;

  void err(size_t at, std::string m) { issues->push_back(Issue{base + at, true, std::move(m)}); }
  void warn(size_t at, std::string m) {
    if (strict) issues->push_back(Issue{base + at, false, std::move(m)});
  }

  std::vector<Node> run() {
    std::vector<Node> out;
    std::string lit;
    size_t litBegin = 0, i = 0;
    const size_t n = s.size();
    auto flush = [&](size_t at) {
      if (at > litBegin) {
        Node node;
        node.kind = NodeKind::Literal;
        node.begin = litBegin;
        node.end = at;
        node.text = lit;
        out.push_back(std::move(node));
      }
      lit.clear();
      litBegin = at;
    };
    while (i < n) {
      const char c = s[i];
      if (c == '`') {
        if (i + 1 < n && isEscapable(s[i + 1])) {
          lit += s[i + 1];
          i += 2;
        } else {
          lit += '`';
          ++i;
        }
        continue;
      }
      if (c == '}') {
        err(i, "unbalanced '}' (write `} for a literal brace)");
        lit += '}';
        ++i;
        continue;
      }
      if (c == '|') {
        warn(i, "unescaped '|' (write `| for a literal pipe)");
        lit += '|';
        ++i;
        continue;
      }
      if (c != '{') {
        lit += c;
        ++i;
        continue;
      }
      size_t j = i + 1;
      while (j < n && isNameChar(s[j])) ++j;
      if (j >= n || s[j] != '}') {
        const size_t close = s.find('}', i + 1);
        const size_t open = s.find('{', i + 1);
        if (close == std::string_view::npos || (open != std::string_view::npos && open < close))
          err(i, "unbalanced '{' (no closing '}'; write `{ for a literal brace)");
        else
          err(i, "invalid argument name '" + std::string(s.substr(i + 1, close - i - 1)) +
                     "' (letters, digits and _ only)");
        lit += '{';
        ++i;
        continue;
      }
      if (j == i + 1) {
        err(i, "empty argument {}");
        lit += "{}";
        i = j + 1;
        continue;
      }
      flush(i);
      Node node;
      node.kind = NodeKind::Arg;
      node.begin = i;
      node.text = std::string(s.substr(i + 1, j - i - 1));
      size_t k = j + 1;
      if (k < n && s[k] == '|') {
        size_t m = k + 1;
        while (m < n && isAlpha(s[m])) ++m;
        if (m > k + 1 && m < n && s[m] == '(') k = parseModifier(node, s.substr(k + 1, m - k - 1), m + 1);
      }
      node.end = k;
      out.push_back(std::move(node));
      i = k;
      litBegin = k;
    }
    flush(n);
    return out;
  }

  void skipSpace(size_t& i) const {
    while (i < s.size() && isSpace(s[i])) ++i;
  }

  // Parses "key=value, ..." (keyed) or "value, ..." after the '(' at start.
  // Returns the index just past the closing ')', or s.size() if unterminated.
  size_t parseModifier(Node& node, std::string_view mod, size_t start) {
    const std::string modName(mod);
    bool keyed = true;
    if (mod == "plural") {
      node.kind = NodeKind::Plural;
    } else if (mod == "ordinal") {
      node.kind = NodeKind::Ordinal;
    } else if (mod == "gender") {
      node.kind = NodeKind::Gender;
      keyed = false;
    } else {
      node.kind = NodeKind::UnknownModifier;
      keyed = false;
      err(node.begin, "unknown modifier '|" + modName + "' (use plural, ordinal or gender)");
    }
    const size_t n = s.size();
    size_t i = start;
    bool closed = false;
    while (true) {
      skipSpace(i);
      if (i >= n) break;
      if (s[i] == ')') {
        ++i;
        closed = true;
        break;
      }
      Form form;
      bool keyOk = true;
      if (keyed) {
        const size_t ks = i;
        while (i < n && isAlpha(s[i])) ++i;
        form.key = std::string(s.substr(ks, i - ks));
        skipSpace(i);
        if (i < n && s[i] == '=') {
          ++i;
        } else {
          err(ks, "expected key=value in |" + modName + "(...)");
          keyOk = false;
        }
        skipSpace(i);
      }
      if (i < n && s[i] == '"') {
        ++i;
        form.begin = i;
        while (i < n && s[i] != '"') i += (s[i] == '`' && i + 1 < n && isEscapable(s[i + 1])) ? 2 : 1;
        if (i >= n) {
          err(form.begin - 1, "unterminated quoted form in |" + modName + "(...)");
          break;
        }
        form.end = i++;
        skipSpace(i);
      } else {
        form.begin = i;
        while (i < n && s[i] != ',' && s[i] != ')')
          i += (s[i] == '`' && i + 1 < n && isEscapable(s[i + 1])) ? 2 : 1;
        size_t e = i;
        while (e > form.begin && isSpace(s[e - 1])) --e;
        form.end = e;
      }
      if (keyOk && node.kind != NodeKind::UnknownModifier) addForm(node, std::move(form), modName);
      if (i >= n) break;
      if (s[i] == ',') {
        ++i;
      } else if (s[i] == ')') {
        ++i;
        closed = true;
        break;
      } else {
        err(i, "expected ',' or ')' in |" + modName + "(...)");
        while (i < n && s[i] != ',' && s[i] != ')') ++i;
        if (i < n && s[i] == ',') ++i;
      }
    }
    if (!closed) {
      err(node.begin, "unterminated |" + modName + "(...) (missing ')')");
      i = n;
    }
    checkForms(node, modName);
    return i;
  }

  void addForm(Node& node, Form form, const std::string& modName) {
    if (node.kind != NodeKind::Gender) {
      PluralCategory cat;
      if (!parseCategory(form.key, cat)) {
        err(form.begin, "unknown |" + modName + " key '" + form.key +
                            "' (zero, one, two, few, many, other)");
        return;
      }
      for (const Form& f : node.forms)
        if (f.key == form.key) {
          err(form.begin, "duplicate |" + modName + " key '" + form.key + "'");
          return;
        }
    }
    const std::string_view sub = s.substr(form.begin, form.end - form.begin);
    if (depth + 1 > kMaxDepth) {
      err(form.begin, "forms nested too deeply");
      Node lit;
      lit.kind = NodeKind::Literal;
      lit.begin = 0;
      lit.end = sub.size();
      lit.text = std::string(sub);
      form.nodes.push_back(std::move(lit));
    } else {
      Parser child;
      child.s = sub;
      child.base = base + form.begin;
      child.depth = depth + 1;
      child.strict = strict;
      child.issues = issues;
      form.nodes = child.run();
    }
    node.forms.push_back(std::move(form));
  }

  void checkForms(const Node& node, const std::string& modName) {
    if (node.kind == NodeKind::Plural || node.kind == NodeKind::Ordinal) {
      bool other = false;
      for (const Form& f : node.forms) other = other || f.key == "other";
      if (!other) err(node.begin, "|" + modName + " on {" + node.text + "} has no 'other' form");
    } else if (node.kind == NodeKind::Gender) {
      const size_t c = node.forms.size();
      if (c < 2 || c > 3)
        err(node.begin, "|gender on {" + node.text + "} needs masculine,feminine,neuter forms (got " +
                            std::to_string(c) + ")");
      else if (c == 2 && strict)
        issues->push_back(Issue{base + node.begin, true,
                                "|gender on {" + node.text + "} has no neuter (they/them) form; it is required"});
    }
  }
};

} // namespace

bool isEscapable(char c) { return c == '{' || c == '}' || c == '|' || c == '`' || c == '"'; }

Parsed parse(std::string_view pattern, bool strict) {
  Parsed p;
  Parser parser;
  parser.s = pattern;
  parser.strict = strict;
  parser.issues = &p.issues;
  p.nodes = parser.run();
  return p;
}

} // namespace detail
} // namespace loc
} // namespace ih
