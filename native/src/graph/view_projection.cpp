#include "graph/view_projection.hpp"

#include "graph/detail.hpp"
#include "graph/order.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <filesystem>
#include <map>
#include <set>
#include <tuple>
#include <utility>

namespace anatomia::graph {
namespace {
using Declarations = std::map<std::string, std::vector<const TypeDecl*>>;
using Partial = std::map<std::string, std::set<std::string>>;

std::string relative_name(std::string_view root, const std::string& file) {
    std::error_code error;
    const auto cwd = std::filesystem::current_path(error);
    if (error) return detail::slashes(file);
    const auto base = (cwd / lapilli::fs::from_utf8(root)).lexically_normal();
    const auto path = (cwd / lapilli::fs::from_utf8(file)).lexically_normal();
    auto relative = path.lexically_relative(base);
    if (relative.empty()) relative = path;
    auto result = detail::slashes(lapilli::fs::to_posix(relative));
    if (result == ".") return {};
    if (result.ends_with('/')) result.pop_back();
    return result;
}
bool csharp(const TypeDecl& type) {
    const auto extension = lapilli::fs::from_utf8(type.file_path).extension();
    return lapilli::text::ascii_lower(lapilli::fs::to_utf8(extension)) == ".cs";
}
const TypeDecl* owner_of(const std::vector<const TypeDecl*>& candidates, const std::string& file) {
    if (candidates.size() == 1) return candidates.front();
    for (const auto* candidate : candidates)
        if (candidate->file_path == file) return candidate;
    return nullptr;
}
[[nodiscard]] Expected<bool, GraphError> earlier(const ClassViewEdge& a, const ClassViewEdge& b) {
    const auto from = detail::compare(a.from, b.from);
    if (!from) return Unexpected{from.error()};
    if (*from != 0) return *from < 0;
    const auto to = detail::compare(a.to, b.to);
    if (!to) return Unexpected{to.error()};
    if (*to != 0) return *to < 0;
    const auto kind = detail::compare(detail::kind_name(a.kind), detail::kind_name(b.kind));
    if (!kind) return Unexpected{kind.error()};
    return *kind < 0;
}
[[nodiscard]] Expected<bool, GraphError> earlier_node(const ClassViewNode& a,
                                                      const ClassViewNode& b) {
    const auto order = detail::compare(a.id, b.id);
    if (!order) return Unexpected{order.error()};
    return *order < 0;
}
// Sort after folding by owner, so equal locale keys retain first-seen order.
[[nodiscard]] Expected<ClassViewProjection, GraphError> project(
    lapilli::OrderedMap<std::string, ClassViewNode>& nodes,
    const std::map<AnchorId, std::string>& owners, std::span<const Edge> edges) {
    ClassViewProjection result;
    for (auto& [key, node] : nodes) {
        auto& ids = node.member_anchors;
        std::ranges::sort(ids, lapilli::text::JsLess{}, &AnchorId::value);
        ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
        result.nodes.push_back(std::move(node));
    }
    std::map<std::tuple<std::string, std::string, EdgeKind>, std::size_t> positions;
    for (const auto& edge : edges) {
        if (!owners.contains(edge.from) || !owners.contains(edge.to)) continue;
        const auto& from = owners.at(edge.from);
        const auto& to = owners.at(edge.to);
        if (from == to) continue;
        const auto [it, inserted] =
            positions.try_emplace(std::tuple{from, to, edge.kind}, result.edges.size());
        if (inserted)
            result.edges.push_back({from, to, edge.kind, 1});
        else
            ++result.edges[it->second].member_edge_count;
    }
    auto ordered_nodes = detail::stable_order(std::move(result.nodes), earlier_node);
    if (!ordered_nodes) return Unexpected{ordered_nodes.error()};
    auto ordered_edges = detail::stable_order(std::move(result.edges), earlier);
    if (!ordered_edges) return Unexpected{ordered_edges.error()};
    return ClassViewProjection{std::move(*ordered_nodes), std::move(*ordered_edges)};
}
} // namespace

// Prefer a declaration in the same file before considering a unique cross-file owner.
Expected<ClassViewProjection, GraphError> project_class_view(
    std::string_view repo_path, std::span<const FileNode> files,
    std::span<const FunctionNode> functions, std::span<const Edge> edges) {
    Declarations by_name;
    Partial partial;
    std::vector<const TypeDecl*> declarations;
    for (const auto& file : files) {
        if (!file.types) continue;
        for (const auto& decl : *file.types) {
            declarations.push_back(&decl);
            by_name[decl.name].push_back(&decl);
            if (csharp(decl)) partial[decl.name].insert(decl.file_path);
        }
    }
    const auto class_id = [&](const TypeDecl& type) {
        if (csharp(type) && partial[type.name].size() > 1) return "class:csharp:" + type.name;
        return "class:" + relative_name(repo_path, type.file_path) + ":" + type.name;
    };
    lapilli::OrderedMap<std::string, ClassViewNode> nodes;
    std::map<AnchorId, std::string> owners;
    for (const auto* decl : declarations) {
        const auto id = class_id(*decl);
        if (nodes.has(id)) continue;
        auto range = decl->source_range.value_or(SourceRange{{}, {}, decl->file_path});
        nodes.set(id, {id, decl->name, NodeKind::Class, std::move(range), {}});
    }
    for (const auto& fn : functions) {
        if (!fn.id || fn.id->value.empty()) continue;
        if (!detail::present(fn.enclosing_type)) {
            nodes.set(fn.id->value,
                      {fn.id->value, fn.name, NodeKind::Function, fn.source_range, {*fn.id}});
            owners[*fn.id] = fn.id->value;
            continue;
        }
        const auto& name = *fn.enclosing_type;
        const auto& file = fn.source_range.file_path;
        const auto* decl = owner_of(by_name[name], file);
        const auto id =
            decl ? class_id(*decl) : "class:" + relative_name(repo_path, file) + ":" + name;
        if (!nodes.has(id)) nodes.set(id, {id, name, NodeKind::Class, fn.source_range, {}});
        nodes.get(id)->member_anchors.push_back(*fn.id);
        owners[*fn.id] = id;
    }
    return project(nodes, owners, edges);
}
} // namespace anatomia::graph
