#pragma once

#include "dag/hash.hpp"
#include "graph/error.hpp"
#include "graph/in_memory.hpp"

#include <span>
#include <string_view>

namespace anatomia::graph {
inline constexpr std::string_view kGraphCacheVersion = "6";

// Hash sorted path and content stamps, optionally relative to the checkout.
[[nodiscard]] Expected<std::string, dag::HashError> files_content_key(
    std::span<const FileNode> files, std::string_view repo_root = std::string_view{});
// Include the graph namespace and the script receiver/getter schema version.
[[nodiscard]] Expected<std::string, dag::HashError> graph_cache_key(
    std::span<const FileNode> files, std::string_view repo_root = std::string_view{});
// Reuse the exact snapshot unless source locations or reference evidence changed.
[[nodiscard]] Expected<InMemoryCodeGraph, GraphError> localize_cached_graph(
    const InMemoryCodeGraph& graph, std::span<const FileNode> files);

// Thread-safety: thread-compatible. The owning analysis queue serializes get/set.
// A graph cache stores immutable, shared snapshots with their ordered indexes.
class GraphCache {
public:
    // A hit retains its snapshot even if the cache entry is later replaced.
    [[nodiscard]] std::optional<InMemoryCodeGraph> get(std::string_view key) const;
    // Retain a handle without copying nodes, indexes or type information.
    void set(std::string_view key, const InMemoryCodeGraph& graph);

private:
    lapilli::OrderedMap<std::string, InMemoryCodeGraph> values_;
};

// Use the same cold and warm paths from analysis and from graph-only consumers.
[[nodiscard]] Expected<InMemoryCodeGraph, GraphError> cached_graph(std::span<const FileNode> files,
                                                                   std::string_view repo_root,
                                                                   GraphCache* cache = nullptr);
} // namespace anatomia::graph
