#include "ItsHistoryLocalization/Format.h"

#include "ItsHistoryLocalization/Plural.h"
#include "Parse.h"

#include <algorithm>
#include <set>

namespace ih {
namespace loc {

using detail::Form;
using detail::Node;
using detail::NodeKind;

const char* genderName(Gender g) {
  switch (g) {
    case Gender::Masculine: return "masculine";
    case Gender::Feminine: return "feminine";
    case Gender::Neuter: return "neuter";
  }
  return "neuter";
}

bool parseGender(std::string_view name, Gender& out) {
  for (Gender g : {Gender::Masculine, Gender::Feminine, Gender::Neuter})
    if (name == genderName(g)) {
      out = g;
      return true;
    }
  return false;
}

Arg Arg::integer(int64_t v) {
  Arg a;
  a.kind = Kind::Int;
  a.i = v;
  return a;
}
Arg Arg::text(std::string_view v) {
  Arg a;
  a.kind = Kind::Text;
  a.s = std::string(v);
  return a;
}
Arg Arg::gender(loc::Gender v) {
  Arg a;
  a.kind = Kind::Gender;
  a.g = v;
  return a;
}

Args& Args::set(std::string name, Arg v) {
  values_[std::move(name)] = std::move(v);
  return *this;
}
Args& Args::setInt(std::string name, int64_t v) { return set(std::move(name), Arg::integer(v)); }
Args& Args::setText(std::string name, std::string_view v) { return set(std::move(name), Arg::text(v)); }
Args& Args::setGender(std::string name, Gender v) { return set(std::move(name), Arg::gender(v)); }

const Arg* Args::find(std::string_view name) const {
  auto it = values_.find(name);
  return it == values_.end() ? nullptr : &it->second;
}

namespace {

// Plain decimal, no digit grouping (see README: UE groups by culture).
std::string intToString(int64_t v) {
  const bool neg = v < 0;
  uint64_t u = neg ? uint64_t(0) - uint64_t(v) : uint64_t(v);
  char buf[24];
  size_t k = sizeof buf;
  do {
    buf[--k] = char('0' + u % 10);
    u /= 10;
  } while (u);
  if (neg) buf[--k] = '-';
  return std::string(buf + k, sizeof buf - k);
}

struct Evaluator {
  const Args& args;
  std::string_view culture;
  std::set<std::string> missing;
  std::vector<std::string> errors;

  const Form* pickForm(const Node& node, PluralCategory cat) const {
    const char* want = categoryName(cat);
    const Form* other = nullptr;
    for (const Form& f : node.forms) {
      if (f.key == want) return &f;
      if (f.key == "other") other = &f;
    }
    return other;
  }

  void eval(const std::vector<Node>& nodes, std::string& out) {
    for (const Node& node : nodes) {
      if (node.kind == NodeKind::Literal) {
        out += node.text;
        continue;
      }
      const Arg* a = args.find(node.text);
      if (!a) {
        missing.insert(node.text);
        out += '{';
        out += node.text;
        out += '}';
        continue;
      }
      switch (node.kind) {
        case NodeKind::Literal:
          break;
        case NodeKind::Arg:
        case NodeKind::UnknownModifier:
          if (a->kind == Arg::Kind::Int) out += intToString(a->i);
          else if (a->kind == Arg::Kind::Gender) out += genderName(a->g);
          else out += a->s;
          break;
        case NodeKind::Plural:
        case NodeKind::Ordinal: {
          PluralCategory cat = PluralCategory::Other;
          if (a->kind != Arg::Kind::Int)
            errors.push_back("argument '" + node.text + "' used with |" +
                             (node.kind == NodeKind::Plural ? "plural" : "ordinal") + " is not a number");
          else
            cat = node.kind == NodeKind::Plural ? pluralCategory(culture, a->i) : ordinalCategory(culture, a->i);
          if (const Form* f = pickForm(node, cat)) eval(f->nodes, out);
          break;
        }
        case NodeKind::Gender: {
          size_t index = 0;
          if (a->kind != Arg::Kind::Gender)
            errors.push_back("argument '" + node.text + "' used with |gender is not a gender");
          else
            index = size_t(a->g);
          if (index >= node.forms.size()) index = 0;  // no neuter form: masculine, like UE
          if (!node.forms.empty()) eval(node.forms[index].nodes, out);
          break;
        }
      }
    }
  }
};

void collectNames(const std::vector<Node>& nodes, std::set<std::string>& names) {
  for (const Node& n : nodes) {
    if (n.kind == NodeKind::Literal) continue;
    names.insert(n.text);
    for (const Form& f : n.forms) collectNames(f.nodes, names);
  }
}

} // namespace

FormatResult format(std::string_view pattern, const Args& args, std::string_view culture) {
  FormatResult r;
  detail::Parsed parsed = detail::parse(pattern, false);
  Evaluator ev{args, culture, {}, {}};
  ev.eval(parsed.nodes, r.text);
  std::vector<std::string> problems;
  for (const Issue& is : parsed.issues)
    if (is.error) problems.push_back(is.message + " (at byte " + std::to_string(is.offset) + ")");
  for (std::string& e : ev.errors) problems.push_back(std::move(e));
  for (const std::string& m : ev.missing) {
    r.missing.push_back(m);
    problems.push_back("missing argument '" + m + "'");
  }
  r.ok = problems.empty();
  for (size_t k = 0; k < problems.size(); ++k) {
    if (k) r.error += "; ";
    r.error += problems[k];
  }
  return r;
}

std::vector<Issue> validate(std::string_view pattern) {
  detail::Parsed parsed = detail::parse(pattern, true);
  std::stable_sort(parsed.issues.begin(), parsed.issues.end(),
                   [](const Issue& a, const Issue& b) { return a.offset < b.offset; });
  return parsed.issues;
}

bool hasErrors(const std::vector<Issue>& issues) {
  for (const Issue& i : issues)
    if (i.error) return true;
  return false;
}

std::vector<std::string> argNames(std::string_view pattern) {
  std::set<std::string> names;
  collectNames(detail::parse(pattern, false).nodes, names);
  return std::vector<std::string>(names.begin(), names.end());
}

} // namespace loc
} // namespace ih
