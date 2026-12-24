#pragma once

#include "common/types.hpp"

#include <span>
#include <string_view>

namespace anatomia::graph {
// Class owners and unowned functions in the projected graph.
struct ClassViewNode {
    std::string id;
    std::string name;
    NodeKind kind = NodeKind::Class;
    SourceRange source_range;
    std::vector<AnchorId> member_anchors;
};
// Count directed edges per pair of owners and kind.
struct ClassViewEdge {
    std::string from;
    std::string to;
    EdgeKind kind = EdgeKind::Calls;
    std::size_t member_edge_count = 0;
};
// Deterministic node and edge sequences for a class-centric view.
struct ClassViewProjection {
    std::vector<ClassViewNode> nodes;
    std::vector<ClassViewEdge> edges;
};
// Group by declaration, merging partial C# classes and counting inter-owner edges.
[[nodiscard]] ClassViewProjection project_class_view(std::string_view repo_path,
                                                     std::span<const FileNode> files,
                                                     std::span<const FunctionNode> functions,
                                                     std::span<const Edge> edges);
} // namespace anatomia::graph
