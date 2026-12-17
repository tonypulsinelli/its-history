// Shared parser for the FText::Format subset: one tree used by format,
// validate, argNames, pseudo and measure. Internal header.
#pragma once

#include "ItsHistoryLocalization/Format.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace ih {
namespace loc {
namespace detail {

enum class NodeKind : uint8_t { Literal, Arg, Plural, Ordinal, Gender, UnknownModifier };

struct Node;

struct Form {
  std::string key;        // plural/ordinal key; empty for gender (positional)
  size_t begin = 0;       // raw span of the form text (inside quotes, if quoted),
  size_t end = 0;         //   relative to the pattern this node was parsed from
  std::vector<Node> nodes;
};

struct Node {
  NodeKind kind = NodeKind::Literal;
  size_t begin = 0, end = 0;  // raw span in the pattern (literal: escapes included)
  std::string text;           // literal: decoded text; otherwise: the argument name
  std::vector<Form> forms;    // plural / ordinal / gender
};

struct Parsed {
  std::vector<Node> nodes;  // covers the whole pattern, in order
  std::vector<Issue> issues;
};

// strict adds our data rules (gender neuter required, '|' must be escaped) on
// top of the errors that break formatting.
Parsed parse(std::string_view pattern, bool strict);

bool isEscapable(char c);  // { } | ` "

// Visible code points of a parsed tree (Measure.cpp).
size_t visibleNodes(const std::vector<Node>& nodes, size_t placeholderWidth);

} // namespace detail
} // namespace loc
} // namespace ih
