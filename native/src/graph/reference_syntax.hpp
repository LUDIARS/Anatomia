#pragma once

#include "common/types.hpp"
#include "dag/parser.hpp"

#include <span>

namespace anatomia::graph {
// Capture lexical facts after anchoring, while the live tree still exposes missing nodes.
[[nodiscard]] SourceReferenceSyntax extract_reference_syntax(
    const dag::Tree& tree, std::span<const FunctionNode> functions);
} // namespace anatomia::graph
