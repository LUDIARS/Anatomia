// Domain: static-anatomy
#pragma once

#include "core/analyze.hpp"

namespace anatomia::tests::context::detail {

// Read one source record with its nested functions and syntax facts.
[[nodiscard]] FileNode file_node(const Json& value);
// Read a detached function record without rebuilding its released AST.
[[nodiscard]] FunctionNode function_node(const Json& value);
// Decode the raw graph and its indexes independently.
[[nodiscard]] graph::CodeGraph code_graph(const Json& value);
// Decode a semantic or policy result without reclassifying ownership.
[[nodiscard]] core::DetectionResult detection(const Json& value);
// Read a compiled rule, including its recursive predicate.
[[nodiscard]] Rule rule(const Json& value);
// Read a Markdown unit with its revision and source provenance.
[[nodiscard]] SpecClause clause(const Json& value);
// Preserve the original direction, confidence and evidence of a link.
[[nodiscard]] Link link(const Json& value);

} // namespace anatomia::tests::context::detail
