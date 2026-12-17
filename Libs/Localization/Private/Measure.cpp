#include "ItsHistoryLocalization/Measure.h"

#include "Parse.h"

#include <cstdint>

namespace ih {
namespace loc {

size_t codePoints(std::string_view utf8) {
  size_t count = 0;
  for (char c : utf8)
    if ((uint8_t(c) & 0xC0) != 0x80) ++count;
  return count;
}

namespace detail {

size_t visibleNodes(const std::vector<Node>& nodes, size_t placeholderWidth) {
  size_t total = 0;
  for (const Node& n : nodes) {
    switch (n.kind) {
      case NodeKind::Literal:
        total += codePoints(n.text);
        break;
      case NodeKind::Arg:
      case NodeKind::UnknownModifier:
        total += placeholderWidth;
        break;
      case NodeKind::Plural:
      case NodeKind::Ordinal:
      case NodeKind::Gender: {
        size_t longest = 0;
        for (const Form& f : n.forms) {
          const size_t len = visibleNodes(f.nodes, placeholderWidth);
          if (len > longest) longest = len;
        }
        total += longest;
        break;
      }
    }
  }
  return total;
}

} // namespace detail

size_t visibleLength(std::string_view pattern, size_t placeholderWidth) {
  return detail::visibleNodes(detail::parse(pattern, false).nodes, placeholderWidth);
}

Fit fits(std::string_view pattern, int maxChars, int expansionPercent, size_t placeholderWidth) {
  Fit f;
  f.visible = visibleLength(pattern, placeholderWidth);
  const uint64_t pct = expansionPercent > 0 ? uint64_t(expansionPercent) : 0;
  f.estimated = size_t((uint64_t(f.visible) * pct + 99) / 100);
  f.fits = maxChars <= 0 || f.estimated <= size_t(maxChars);
  return f;
}

} // namespace loc
} // namespace ih
