#pragma once

#include "graph/query.hpp"

#include <span>
#include <string_view>

namespace anatomia::graph {
// A detached index can outlive the input functions and their ASTs.
struct Symbol {
    std::string name;
    std::string signature;
    SourceRange source_range;
    std::optional<AnchorId> id;
};
using SymbolIndex = lapilli::OrderedMap<std::string, std::vector<Symbol>>;
// Source location and direct call counts for one matching symbol.
struct SymbolHit {
    std::string name;
    std::string signature;
    std::string file_path;
    std::size_t start_line = 0;
    std::size_t end_line = 0;
    std::optional<AnchorId> anchor;
    std::size_t fan_in = 0;
    std::size_t fan_out = 0;
};

inline constexpr std::ptrdiff_t kDefaultLimit = 20;
// Apply a JS slice end to a sorted sequence of matching definitions.
struct SymbolLookupOptions {
    enum class Mode { Exact, Prefix, Substring };
    Mode mode = Mode::Exact;
    std::ptrdiff_t limit = kDefaultLimit;
};

// Index each function including those without an anchor.
[[nodiscard]] SymbolIndex build_symbol_index(std::span<const FunctionNode> functions);
// A missing exact match falls back to a case-insensitive substring search.
[[nodiscard]] std::vector<SymbolHit> find_symbol(
    const SymbolIndex& index, const CodeGraphQuery& graph, std::string_view name,
    SymbolLookupOptions options = SymbolLookupOptions{});
// Pass AnalysisContext::functions. Merge direct call neighbors by anchor before limiting.
[[nodiscard]] std::vector<SymbolHit> callers_of(std::span<const FunctionNode> functions,
                                                const CodeGraphQuery& graph,
                                                std::string_view name_or_anchor,
                                                std::ptrdiff_t limit = kDefaultLimit);
// Find direct callees across all matched definitions, once per anchor.
[[nodiscard]] std::vector<SymbolHit> callees_of(std::span<const FunctionNode> functions,
                                                const CodeGraphQuery& graph,
                                                std::string_view name_or_anchor,
                                                std::ptrdiff_t limit = kDefaultLimit);
} // namespace anatomia::graph
