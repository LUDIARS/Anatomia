#include "graph/build.hpp"

#include "graph/detail.hpp"
#include "graph/reference_evidence.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <map>
#include <utility>

namespace anatomia::graph {
namespace {
using detail::ensure;
using Ids = std::vector<AnchorId>;
using NameIndex = lapilli::OrderedMap<std::string, Ids>;
using Symbols = lapilli::OrderedMap<std::string, std::string>;
using Chain = std::optional<std::vector<std::string>>;
using Type = std::optional<std::string>;

// Resolve local variables before fields of the enclosing type, then follow each member.
Type chain_type(const Chain& chain, const Symbols& symbols, const Type& self,
                const TypeRegistry& reg) {
    if (!chain || chain->empty()) return std::nullopt;
    const auto& head = chain->front();
    Type type;
    if (head == "this")
        type = self;
    else if (const auto* local = symbols.get(head))
        type = *local;
    else if (self) {
        if (const auto field = reg.field_type(*self, head)) {
            type = field->type;
        }
    }
    for (std::size_t i = 1; i < chain->size() && detail::present(type); ++i) {
        const auto field = reg.field_type(*type, chain->at(i));
        type = field ? field->type : std::nullopt;
    }
    return detail::present(type) ? type : std::nullopt;
}

// An explicit loop type wins over a stored container element or a method return.
Type range_type(const RangeFor& range, const Symbols& symbols, const Symbols& elems,
                const Type& self, const TypeRegistry& reg) {
    if (detail::present(range.explicit_type)) return range.explicit_type;
    if (detail::present(range.container)) {
        if (const auto* type = elems.get(*range.container)) {
            return *type;
        }
        if (self) {
            if (auto field = reg.field_type(*self, *range.container))
                return detail::nonempty(field->element_type);
        }
    } else if (range.container_call) {
        const auto& call = *range.container_call;
        if (auto type = chain_type(call.receiver, symbols, self, reg)) {
            if (const auto result = reg.resolve_return(*type, call.method)) {
                return result->element_type;
            }
        }
    }
    return std::nullopt;
}

// Locals can reference earlier factory or method results from this pass.
bool infer_locals(const FunctionEdgeInfo& info, const TypeRegistry& reg, Symbols& symbols,
                  Symbols& elems) {
    bool changed = false;
    for (const auto& local : info.call_locals) {
        if (symbols.has(local.name) || elems.has(local.name)) continue;
        std::optional<ReturnType> result;
        if (!local.receiver)
            result = reg.resolve_free_return(local.method);
        else if (auto type = chain_type(local.receiver, symbols, info.self_type, reg))
            result = reg.resolve_return(*type, local.method);
        if (!result) continue;
        if (result->type) symbols.set(local.name, *result->type);
        if (result->element_type) elems.set(local.name, *result->element_type);
        changed = true;
    }
    return changed;
}

Symbols symbol_table(const FunctionEdgeInfo& info, const TypeRegistry& reg) {
    auto symbols = info.symbol_types;
    auto elems = info.container_elem;
    // The Node resolver makes at most six passes, even for longer inferred chains.
    for (int pass = 0; pass < 6; ++pass) {
        if (!infer_locals(info, reg, symbols, elems)) break;
    }
    for (const auto& range : info.range_fors) {
        if (auto type = range_type(range, symbols, elems, info.self_type, reg);
            detail::present(type))
            symbols.set(range.loop_var, *type);
    }
    return symbols;
}

std::string directory(const std::string& path) {
    const auto slash = path.rfind('/');
    return slash == std::string::npos ? std::string{} : path.substr(0, slash);
}

// Prefer the same file, then a sibling. Unknown receivers cannot cross directories.
Ids locality(const CodeGraph& graph, const std::string& caller, const Ids& candidates,
             bool drop_foreign = false) {
    if (!drop_foreign && candidates.size() <= 1) return candidates;
    const auto dir = directory(caller);
    Ids same_file;
    Ids same_dir;
    for (const auto& id : candidates) {
        const auto* node = graph.nodes.get(id);
        const auto path = node ? detail::slashes(node->source_range.file_path) : std::string{};
        if (path == caller)
            same_file.push_back(id);
        else if (directory(path) == dir)
            same_dir.push_back(id);
    }
    if (!same_file.empty()) return same_file;
    if (!same_dir.empty() || drop_foreign) return same_dir;
    return candidates;
}

void add_node(CodeGraph& graph, const FunctionNode& fn) {
    if (!fn.id || fn.id->value.empty()) return;
    graph.nodes.set(
        *fn.id, {*fn.id, fn.name, std::nullopt, NodeKind::Function, fn.source_range, std::nullopt});
    ensure(graph.adjacency, *fn.id);
    ensure(graph.reverse_adjacency, *fn.id);
}

void add_edge(CodeGraph& graph, const AnchorId& from, const AnchorId& to, EdgeKind kind) {
    auto& forward = ensure(graph.adjacency, from);
    for (const auto& edge : forward) {
        if (edge.to == to &&
            (edge.kind == kind || (kind == EdgeKind::Reads && edge.kind == EdgeKind::Writes)))
            return;
    }
    const Edge edge{from, to, kind};
    forward.push_back(edge);
    ensure(graph.reverse_adjacency, to).push_back(edge);
    graph.edges.push_back(edge);
}

// Resolve one function at a time. Getter calls precede writes, which mask duplicate reads.
struct Emitter {
    CodeGraph& graph;
    const TypeRegistry& registry;
    const NameIndex& index;
    const FunctionEdgeInfo& info;
    std::string path;
    Symbols symbols;

    void drop(const CallSite& site, UnresolvedReason reason,
              const Type& type = std::nullopt) const {
        graph.unresolved->push_back({info.anchor_id, site.name, type, reason});
    }

    void connect(const Ids& ids, EdgeKind kind) const {
        for (const auto& id : ids) add_edge(graph, info.anchor_id, id, kind);
    }

    void call(const CallSite& site) const {
        const auto* candidates = index.get(site.name);
        if (!candidates) return drop(site, UnresolvedReason::NoLocalCandidate);
        if (!site.receiver) return connect(locality(graph, path, *candidates), EdgeKind::Calls);
        const auto type = chain_type(site.receiver, symbols, info.self_type, registry);
        if (!type) {
            const auto local = locality(graph, path, *candidates, true);
            if (local.empty()) return drop(site, UnresolvedReason::UnresolvedReceiver);
            return connect(local, EdgeKind::Calls);
        }
        if (!registry.is_known_type(*type)) return drop(site, UnresolvedReason::ExternalType, type);
        const auto methods = registry.resolve_method(*type, site.name);
        if (methods.empty()) return drop(site, UnresolvedReason::AbstractNoImpl, type);
        connect(locality(graph, path, methods), EdgeKind::Calls);
    }

    void fields(const std::vector<std::string>& names, EdgeKind kind) const {
        for (const auto& name : names) {
            if (const auto* ids = index.get(name)) {
                connect(locality(graph, path, *ids), kind);
            }
        }
    }

    void emit() const {
        for (const auto& site : info.calls) call(site);
        if (info.property_reads) {
            for (const auto& read : *info.property_reads) {
                if (auto type = chain_type(read.receiver, symbols, info.self_type, registry))
                    connect(locality(graph, path, registry.resolve_getter(*type, read.name)),
                            EdgeKind::Calls);
            }
        }
        fields(info.write_field_names, EdgeKind::Writes);
        fields(info.read_field_names, EdgeKind::Reads);
    }
};

void emit_edges(CodeGraph& graph, const EdgeInfoMap& infos, const NameIndex& index) {
    const auto& registry = *graph.type_registry;
    for (const auto& [key, info] : infos) {
        const auto* node = graph.nodes.get(info.anchor_id);
        if (!node) continue;
        Emitter{graph,
                registry,
                index,
                info,
                detail::slashes(node->source_range.file_path),
                symbol_table(info, registry)}
            .emit();
    }
    // Reason enum order is the alphabetical order of the four wire labels.
    std::map<std::u16string, UnresolvedCall> sorted;
    for (auto& drop : *graph.unresolved) {
        auto key = lapilli::text::to_utf16(drop.from.value + '\0' + drop.callee_name + '\0' +
                                           drop.receiver_type.value_or("") + '\0');
        key.push_back(static_cast<char16_t>(drop.reason));
        sorted.try_emplace(std::move(key), std::move(drop));
    }
    graph.unresolved->clear();
    for (auto& [key, drop] : sorted) graph.unresolved->push_back(std::move(drop));
}
} // namespace

// Register all nodes before emitting calls so forward and cross-file references work.
Expected<CodeGraph, GraphError> build_graph(std::span<const FileNode> files,
                                            const EdgeInfoMap* edge_info) {
    CodeGraph graph;
    graph.type_registry = TypeRegistry::build(files);
    auto evidence = resolve_reference_evidence(files);
    if (!evidence) return Unexpected{evidence.error()};
    graph.reference_evidence = std::move(*evidence);
    graph.unresolved.emplace();
    NameIndex index;
    for (const auto& file : files) {
        for (const auto& fn : file.functions) {
            add_node(graph, fn);
            if (fn.id && !fn.id->value.empty()) ensure(index, fn.name).push_back(*fn.id);
        }
    }
    if (edge_info)
        emit_edges(graph, *edge_info, index);
    else
        emit_edges(graph, extract_edge_info(files), index);
    return graph;
}

// A diff adds evidence and edges to its own snapshot and keeps the original order.
Expected<CodeGraph, GraphError> augment_graph(const CodeGraph& base,
                                              std::span<const FileNode> diff_files,
                                              const EdgeInfoMap& diff_edge_info) {
    auto graph = base;
    if (!graph.type_registry) graph.type_registry.emplace();
    graph.type_registry->add_files(diff_files);
    if (!graph.reference_evidence) graph.reference_evidence.emplace();
    auto evidence = resolve_reference_evidence(diff_files);
    if (!evidence) return Unexpected{evidence.error()};
    for (auto& item : *evidence) graph.reference_evidence->push_back(std::move(item));
    if (!graph.unresolved) graph.unresolved.emplace();
    for (const auto& file : diff_files)
        for (const auto& fn : file.functions) add_node(graph, fn);
    NameIndex index;
    for (const auto& [key, node] : graph.nodes) ensure(index, node.name).push_back(node.id);
    emit_edges(graph, diff_edge_info, index);
    return graph;
}
} // namespace anatomia::graph
