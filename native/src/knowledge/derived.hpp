#pragma once
#include "knowledge/code_symbol.hpp"
#include "knowledge/types.hpp"

namespace anatomia::knowledge::detail {
// Compare IDs with Node's fixed en-US collation and propagate ICU failures.
[[nodiscard]] bool precedes_id(std::string_view first, std::string_view second);
// Retain the optional source location and symbol evidence on a derived code node.
[[nodiscard]] KnowledgeNode derived_symbol(std::string_view owner,
                                           const AnalyzedCodeSymbolEvidence& symbol);
// Preserve the stable wire ID and ownership needed for replacement in a later transaction.
[[nodiscard]] KnowledgeEdge derived_edge(std::string_view owner, KnowledgeEdgeKind kind,
                                         const std::string& from, const std::string& to,
                                         Json evidence = Json::object());
} // namespace anatomia::knowledge::detail
