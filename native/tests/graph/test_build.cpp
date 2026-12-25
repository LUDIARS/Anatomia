#include "graph/reference_syntax.hpp"
#include "support.hpp"

#include <algorithm>
#include <span>

namespace anatomia::graph {
namespace {
template <class T, class Compare>
void each(const std::vector<T>& left, const std::vector<T>& right, Compare check) {
    LAPILLI_CHECK_EQ(left.size(), right.size());
    for (std::size_t i = 0; i < left.size(); ++i) check(left[i], right[i]);
}

// Check all lexical facts before resolution, including blocked and unused bindings.
void syntax(const SourceReferenceSyntax& left, const SourceReferenceSyntax& right) {
    each(left.scopes, right.scopes, [](const auto& a, const auto& b) {
        LAPILLI_CHECK(a.parent == b.parent && a.uncertain == b.uncertain);
    });
    each(left.bindings, right.bindings, [](const auto& a, const auto& b) {
        LAPILLI_CHECK(a.scope == b.scope && a.name == b.name && a.targets == b.targets);
        LAPILLI_CHECK_EQ(a.imported.has_value(), b.imported.has_value());
        if (a.imported)
            LAPILLI_CHECK(a.imported->source == b.imported->source &&
                          a.imported->name == b.imported->name);
    });
    each(left.exports, right.exports, [](const auto& a, const auto& b) {
        LAPILLI_CHECK(a.name == b.name && a.binding == b.binding);
    });
    each(left.references, right.references, [](const auto& a, const auto& b) {
        LAPILLI_CHECK(a.scope == b.scope && a.name == b.name && a.kind == b.kind);
        LAPILLI_CHECK(a.line == b.line && a.column == b.column && a.owner == b.owner);
    });
}

void facts(const FunctionEdgeInfo& left, const FunctionEdgeInfo& right) {
    LAPILLI_CHECK_EQ(left.anchor_id, right.anchor_id);
    auto compare = [](const CallSite& a, const CallSite& b) {
        LAPILLI_CHECK(a.name == b.name && a.receiver == b.receiver);
    };
    each(left.calls, right.calls, compare);
    LAPILLI_CHECK_EQ(left.property_reads.has_value(), right.property_reads.has_value());
    if (left.property_reads) each(*left.property_reads, *right.property_reads, compare);
    LAPILLI_CHECK_EQ(left.read_field_names, right.read_field_names);
    LAPILLI_CHECK_EQ(left.write_field_names, right.write_field_names);
    LAPILLI_CHECK_EQ(left.symbol_types, right.symbol_types);
    LAPILLI_CHECK_EQ(left.container_elem, right.container_elem);
    LAPILLI_CHECK_EQ(left.self_type, right.self_type);
    each(left.call_locals, right.call_locals, [](const auto& a, const auto& b) {
        LAPILLI_CHECK(a.name == b.name && a.receiver == b.receiver && a.method == b.method);
    });
    each(left.range_fors, right.range_fors, [](const auto& a, const auto& b) {
        LAPILLI_CHECK(a.loop_var == b.loop_var && a.explicit_type == b.explicit_type &&
                      a.container == b.container);
        LAPILLI_CHECK_EQ(a.container_call.has_value(), b.container_call.has_value());
        if (a.container_call)
            LAPILLI_CHECK(a.container_call->method == b.container_call->method &&
                          a.container_call->receiver == b.container_call->receiver);
    });
}

// Compare nested insertion order separately from the per-overload data.
void registry(const TypeRegistry& left, const TypeRegistry& right) {
    LAPILLI_CHECK_EQ(left.bases, right.bases);
    LAPILLI_CHECK_EQ(left.known, right.known);
    LAPILLI_CHECK_EQ(left.getters, right.getters);
    LAPILLI_CHECK_EQ(left.free_returns, right.free_returns);
    LAPILLI_CHECK_EQ(left.methods.keys(), right.methods.keys());
    for (const auto& [type, methods] : left.methods) {
        const auto& other = *right.methods.get(type);
        LAPILLI_CHECK_EQ(methods.keys(), other.keys());
        for (const auto& [name, infos] : methods) {
            each(infos, *other.get(name), [](const auto& a, const auto& b) {
                LAPILLI_CHECK(a.id == b.id && a.return_type == b.return_type &&
                              a.return_element_type == b.return_element_type);
            });
        }
    }
    LAPILLI_CHECK_EQ(left.fields.keys(), right.fields.keys());
    for (const auto& [type, fields] : left.fields) {
        const auto& other = *right.fields.get(type);
        LAPILLI_CHECK_EQ(fields.keys(), other.keys());
        for (const auto& [name, field] : fields) {
            const auto& expected = *other.get(name);
            LAPILLI_CHECK(field.type == expected.type &&
                          field.element_type == expected.element_type &&
                          field.init_call == expected.init_call);
        }
    }
}

// Check empty buckets and both indexes independently from the flattened edge stream.
void same_graph(const CodeGraph& left, const CodeGraph& right) {
    LAPILLI_CHECK_EQ(left.nodes.keys(), right.nodes.keys());
    for (const auto& [id, node] : left.nodes) {
        const auto& expected = *right.nodes.get(id);
        LAPILLI_CHECK(node.id == expected.id && node.name == expected.name &&
                      node.kind == expected.kind);
        LAPILLI_CHECK(node.tags == expected.tags &&
                      node.signature_shape == expected.signature_shape);
        cases::same_range(node.source_range, expected.source_range);
    }
    auto edge = [](const Edge& a, const Edge& b) {
        LAPILLI_CHECK(a.from == b.from && a.to == b.to && a.kind == b.kind);
    };
    each(left.edges, right.edges, edge);
    const auto index = [&](const CodeGraph::Adjacency& a, const CodeGraph::Adjacency& b) {
        LAPILLI_CHECK_EQ(a.keys(), b.keys());
        for (const auto& [key, edges] : a) each(edges, *b.get(key), edge);
    };
    index(left.adjacency, right.adjacency);
    index(left.reverse_adjacency, right.reverse_adjacency);
    registry(left.type_registry.value(), right.type_registry.value());
    each(left.reference_evidence.value(), right.reference_evidence.value(),
         [](const auto& a, const auto& b) {
             LAPILLI_CHECK(a.target == b.target && a.kind == b.kind && a.file == b.file);
             LAPILLI_CHECK(a.line == b.line && a.column == b.column && a.owner == b.owner);
         });
    each(left.unresolved.value(), right.unresolved.value(), [](const auto& a, const auto& b) {
        LAPILLI_CHECK(a.from == b.from && a.callee_name == b.callee_name &&
                      a.receiver_type == b.receiver_type && a.reason == b.reason);
    });
}

FileNode reparse(const std::string& path, const std::string& source, const FileNode& expected) {
    auto file = dag::cases::analyze(path, source, expected.path);
    const auto lang = dag::cases::language(path);
    if (lang == Lang::TypeScript || lang == Lang::Tsx) {
        auto tree = dag::parse(lapilli::text::to_utf16(source), lang);
        LAPILLI_CHECK(tree.has_value());
        file.reference_syntax = extract_reference_syntax(*tree, file.functions);
        syntax(*file.reference_syntax, expected.reference_syntax.value());
    }
    each(file.functions, expected.functions, [](const auto& fn, const auto& saved) {
        LAPILLI_CHECK_EQ(fn.id, saved.id);
        const auto info = extract_function_edge_info(fn);
        LAPILLI_CHECK(info.has_value());
        facts(*info, std::get<FunctionEdgeInfo>(saved.edge_info));
    });
    return file;
}

constexpr auto kOrder =
    "Rebuild ordered graphs from saved facts and live C++, C#, TS and TSX trees";
LAPILLI_TEST(kOrder) {
    const auto data = cases::oracle();
    for (const std::string name : {"market", "recovery", "sample"}) {
        const auto ctx = cases::context(data, name);
        same_graph(build_graph(ctx.files).value(), ctx.graph.raw());
        std::vector<FileNode> live;
        for (const auto& expected : ctx.files) {
            const auto path = expected.path.substr(ctx.repo_path.size() + 1);
            const auto source = name == "sample"
                                    ? data.at("sources").at(live.size()).at(2).get<std::string>()
                                    : dag::cases::read(lapilli::fs::from_utf8(
                                          "fixtures/" + name + "/" + path + ".fixture"));
            try {
                live.push_back(reparse(path, source, expected));
            } catch (const std::exception& error) {
                throw lapilli::test::Failure(path + " " + error.what());
            }
        }
        same_graph(build_graph(live).value(), ctx.graph.raw());
        const auto edge_info = extract_edge_info(live);
        for (auto& file : live)
            for (auto& fn : file.functions) fn.body_ast.reset();
        same_graph(build_graph(live, &edge_info).value(), ctx.graph.raw());
    }
}

constexpr auto kOverlay =
    "Diff resolves both sibling and prior definitions without mutating the base";
LAPILLI_TEST(kOverlay) {
    const auto data = cases::oracle();
    const auto ctx = cases::context(data, "sample", "overlay");
    const std::span<const FileNode> all = ctx.files;
    const auto diff = all.last(1);
    const auto base = build_graph(all.first(all.size() - 1)).value();
    const auto original = base;
    const auto result = augment_graph(base, diff, extract_edge_info(diff)).value();
    same_graph(result, ctx.graph.raw());
    same_graph(base, original);
}

constexpr auto kInheritance =
    "Cycle-safe hierarchy, overload suppression, clone and free-return ambiguity";
LAPILLI_TEST(kInheritance) {
    const auto data = cases::oracle();
    const auto ctx = cases::context(data, "sample");
    const auto& reg = ctx.graph.raw().type_registry.value();
    auto copy = reg.clone();
    copy.add_files(ctx.files);
    registry(copy, reg);
    copy.bases.set("Shape", {"Child"});
    LAPILLI_CHECK_EQ(copy.hierarchy("Child"), (std::vector<std::string>{"Child", "Item", "Shape"}));
    LAPILLI_CHECK(!reg.is_self_or_ancestor("Shape", "Child"));
    LAPILLI_CHECK_EQ(copy.resolve_method("Child", "size").size(), 2U);
    LAPILLI_CHECK(!copy.resolve_free_return("makeView"));
    LAPILLI_CHECK(copy.resolve_free_return("makePanel").has_value());
    copy.free_returns.get("makePanel")->add("Ambiguous");
    LAPILLI_CHECK(!copy.resolve_free_return("makePanel"));
    LAPILLI_CHECK(!extract_function_edge_info(FunctionNode{}));
}

constexpr auto kInvalidPath =
    "A malformed path fails both initial and incremental evidence resolution";
LAPILLI_TEST(kInvalidPath) {
    std::vector<FileNode> files(1);
    files.front().path = "bad-\xff.ts";
    const auto initial = build_graph(files);
    LAPILLI_CHECK(!initial && initial.error() == GraphError::InvalidEncoding);
    const auto augmented = augment_graph(CodeGraph{}, files, EdgeInfoMap{});
    LAPILLI_CHECK(!augmented && augmented.error() == GraphError::InvalidEncoding);
}
} // namespace
} // namespace anatomia::graph
