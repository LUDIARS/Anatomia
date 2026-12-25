#include "graph/symbol_lookup.hpp"

#include "graph/detail.hpp"
#include "graph/order.hpp"

#include <map>
#include <set>
#include <utility>

namespace anatomia::graph {
namespace {
using Mode = SymbolLookupOptions::Mode;

template <class T>
[[nodiscard]] Expected<bool, GraphError> earlier(const T& a, const T& b) {
    const auto& left = a.source_range;
    const auto& right = b.source_range;
    const auto order = detail::compare(left.file_path, right.file_path);
    if (!order) return Unexpected{order.error()};
    if (*order != 0) return *order < 0;
    if (left.start.line != right.start.line) return right.start.line > left.start.line;
    const auto names = detail::compare(a.name, b.name);
    if (!names) return Unexpected{names.error()};
    return *names < 0;
}

template <class T>
void limit_to(std::vector<T>& items, std::ptrdiff_t limit) {
    const auto end = limit < 0 ? std::max<std::ptrdiff_t>(0, std::ssize(items) + limit) : limit;
    if (end < std::ssize(items)) items.resize(static_cast<std::size_t>(end));
}

// A successful exact lookup retains case. Only a miss can widen to a substring.
[[nodiscard]] Expected<std::vector<const Symbol*>, GraphError> matches(const SymbolIndex& index,
                                                                       std::string_view name,
                                                                       Mode mode) {
    std::vector<const Symbol*> result;
    const auto append = [&](const std::vector<Symbol>& symbols) {
        for (const auto& symbol : symbols) result.push_back(&symbol);
    };
    if (mode == Mode::Exact) {
        if (const auto* exact = index.get(std::string{name}); exact && !exact->empty()) {
            append(*exact);
            return result;
        }
    }
    const auto needle = detail::lower(name);
    if (!needle) return Unexpected{needle.error()};
    for (const auto& [key, symbols] : index) {
        const auto text = detail::lower(key);
        if (!text) return Unexpected{text.error()};
        if (mode == Mode::Prefix ? text->starts_with(*needle) : text->contains(*needle))
            append(symbols);
    }
    return detail::stable_order(std::move(result),
                                [](const Symbol* a, const Symbol* b) { return earlier(*a, *b); });
}

SymbolHit hit(const CodeGraphQuery& graph, const std::string& name, const std::string& signature,
              const SourceRange& range, const std::optional<AnchorId>& id) {
    const auto counts = id ? graph.fan_counts(*id, EdgeKind::Calls) : FanCounts{};
    return {name,           signature, range.file_path, range.start.line,
            range.end.line, id,        counts.fan_in,   counts.fan_out};
}

// An anchor-shaped name never falls back to a function with that name.
[[nodiscard]] Expected<std::vector<AnchorId>, GraphError> resolve_anchors(
    std::span<const FunctionNode> functions, const CodeGraphQuery& graph, std::string_view input) {
    std::vector<AnchorId> ids;
    if (input.size() == 16 && input.find_first_not_of("0123456789abcdefABCDEF") == input.npos) {
        const AnchorId id{std::string{input}};
        if (graph.get_node(id)) ids.push_back(id);
    } else {
        const auto index = build_symbol_index(functions);
        if (!index) return Unexpected{index.error()};
        const auto found = matches(*index, input, Mode::Exact);
        if (!found) return Unexpected{found.error()};
        for (const auto* symbol : *found)
            if (symbol->id && !symbol->id->value.empty()) ids.push_back(*symbol->id);
    }
    return ids;
}

// Deduplicate across roots before sorting by node location and attaching signatures.
[[nodiscard]] Expected<std::vector<SymbolHit>, GraphError> neighbor_hits(
    std::span<const FunctionNode> functions, const CodeGraphQuery& graph, std::string_view input,
    std::ptrdiff_t limit, bool incoming) {
    std::map<AnchorId, const FunctionNode*> by_id;
    for (const auto& fn : functions)
        if (fn.id) by_id[*fn.id] = &fn;
    std::set<AnchorId> seen;
    std::vector<CodeNode> nodes;
    const auto ids = resolve_anchors(functions, graph, input);
    if (!ids) return Unexpected{ids.error()};
    for (const auto& id : *ids) {
        auto neighbors = incoming ? graph.predecessors(id, EdgeKind::Calls)
                                  : graph.neighbors(id, EdgeKind::Calls);
        for (auto& node : neighbors)
            if (seen.insert(node.id).second) nodes.push_back(std::move(node));
    }
    auto sorted = detail::stable_order(std::move(nodes), earlier<CodeNode>);
    if (!sorted) return Unexpected{sorted.error()};
    limit_to(*sorted, limit);
    std::vector<SymbolHit> result;
    for (const auto& node : *sorted) {
        const auto found = by_id.find(node.id);
        if (found == by_id.end())
            result.push_back(hit(graph, node.name, "", node.source_range, node.id));
        else {
            const auto& fn = *found->second;
            result.push_back(hit(graph, fn.name, fn.signature, fn.source_range, node.id));
        }
    }
    return result;
}
} // namespace

Expected<SymbolIndex, GraphError> build_symbol_index(std::span<const FunctionNode> functions) {
    SymbolIndex index;
    for (const auto& fn : functions)
        detail::ensure(index, fn.name).push_back({fn.name, fn.signature, fn.source_range, fn.id});
    for (auto& [name, symbols] : index) {
        auto sorted = detail::stable_order(std::move(symbols), earlier<Symbol>);
        if (!sorted) return Unexpected{sorted.error()};
        symbols = std::move(*sorted);
    }
    return index;
}
Expected<std::vector<SymbolHit>, GraphError> find_symbol(const SymbolIndex& index,
                                                         const CodeGraphQuery& graph,
                                                         std::string_view name,
                                                         SymbolLookupOptions options) {
    auto found = matches(index, name, options.mode);
    if (!found) return Unexpected{found.error()};
    limit_to(*found, options.limit);
    std::vector<SymbolHit> result;
    for (const auto* symbol : *found) {
        const auto id = symbol->id && !symbol->id->value.empty() ? symbol->id : std::nullopt;
        result.push_back(hit(graph, symbol->name, symbol->signature, symbol->source_range, id));
    }
    return result;
}
Expected<std::vector<SymbolHit>, GraphError> callers_of(std::span<const FunctionNode> functions,
                                                        const CodeGraphQuery& graph,
                                                        std::string_view name_or_anchor,
                                                        std::ptrdiff_t limit) {
    return neighbor_hits(functions, graph, name_or_anchor, limit, true);
}
Expected<std::vector<SymbolHit>, GraphError> callees_of(std::span<const FunctionNode> functions,
                                                        const CodeGraphQuery& graph,
                                                        std::string_view name_or_anchor,
                                                        std::ptrdiff_t limit) {
    return neighbor_hits(functions, graph, name_or_anchor, limit, false);
}
} // namespace anatomia::graph
