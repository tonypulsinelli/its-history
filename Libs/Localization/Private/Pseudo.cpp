#include "ItsHistoryLocalization/Pseudo.h"

#include "Parse.h"

namespace ih {
namespace loc {
namespace {

using detail::Node;
using detail::NodeKind;

// Same table as Data/Localization/pseudo_vectors.json "map" (a test checks it).
const char* const kLower[26] = {"á", "b", "ç", "ð", "é", "ƒ", "ĝ", "ĥ", "í", "ĵ", "ķ", "ļ", "m",
                                "ñ", "ö", "þ", "q", "ŕ", "š", "ŧ", "ü", "v", "ŵ", "x", "ý", "ž"};
const char* const kUpper[26] = {"Á", "B", "Ç", "Ð", "É", "F", "Ĝ", "Ĥ", "Í", "Ĵ", "Ķ", "Ļ", "M",
                                "Ñ", "Ö", "Þ", "Q", "Ŕ", "Š", "Ŧ", "Ü", "V", "Ŵ", "X", "Ý", "Ž"};

constexpr std::string_view kCredit = "Apoth/TP";

// Raw literal text: escapes and the credit verbatim, letters mapped.
void pseudoRaw(std::string_view raw, std::string& out) {
  size_t i = 0;
  while (i < raw.size()) {
    const char c = raw[i];
    if (c == '`' && i + 1 < raw.size() && detail::isEscapable(raw[i + 1])) {
      out.append(raw.substr(i, 2));
      i += 2;
    } else if (raw.substr(i, kCredit.size()) == kCredit) {
      out.append(kCredit);
      i += kCredit.size();
    } else if (const char* m = pseudoMap(c)) {
      out += m;
      ++i;
    } else {
      out += c;
      ++i;
    }
  }
}

void pseudoNodes(std::string_view raw, const std::vector<Node>& nodes, std::string& out) {
  for (const Node& n : nodes) {
    if (n.kind == NodeKind::Literal) {
      pseudoRaw(raw.substr(n.begin, n.end - n.begin), out);
      continue;
    }
    // Syntax verbatim, form texts pseudo-localized (spans are relative to raw).
    size_t cursor = n.begin;
    for (const detail::Form& f : n.forms) {
      out.append(raw.substr(cursor, f.begin - cursor));
      pseudoNodes(raw.substr(f.begin, f.end - f.begin), f.nodes, out);
      cursor = f.end;
    }
    out.append(raw.substr(cursor, n.end - cursor));
  }
}

} // namespace

const char* pseudoMap(char c) {
  if (c >= 'a' && c <= 'z') return kLower[c - 'a'];
  if (c >= 'A' && c <= 'Z') return kUpper[c - 'A'];
  return nullptr;
}

size_t pseudoPadding(size_t L) {
  // ceil(L * 0.4) if L <= 20, else ceil(L * 0.3), in integers.
  return L <= 20 ? (L * 4 + 9) / 10 : (L * 3 + 9) / 10;
}

std::string pseudoLocalize(std::string_view pattern) {
  const detail::Parsed parsed = detail::parse(pattern, false);
  const size_t L = detail::visibleNodes(parsed.nodes, 0);
  std::string out = "[";
  pseudoNodes(pattern, parsed.nodes, out);
  out.append(pseudoPadding(L), '~');
  out += ']';
  return out;
}

} // namespace loc
} // namespace ih
