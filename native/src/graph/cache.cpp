#include "graph/cache.hpp"

#include "cache/store.hpp"
#include "fs/repo_path.hpp"
#include "graph/detail.hpp"
#include "graph/reference_evidence.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <map>
#include <utility>

namespace anatomia::graph {
namespace {
static_assert(ANATOMIA_GRAPH_COMMON_CACHE == 1);

// Without a checkout root the Node key changes separators only.
std::string identity(const std::string& path, std::string_view repo_root) {
    return repo_root.empty() ? detail::slashes(path) : fs::to_repo_relative(path, repo_root);
}

bool same_range(const SourceRange& a, const SourceRange& b) {
    return a.file_path == b.file_path && a.start.line == b.start.line &&
           a.start.column == b.start.column && a.end.line == b.end.line &&
           a.end.column == b.end.column;
}
bool same_evidence(const SourceReferenceEvidence& a, const SourceReferenceEvidence& b) {
    return a.target == b.target && a.kind == b.kind && a.file == b.file && a.line == b.line &&
           a.column == b.column && a.owner == b.owner;
}
} // namespace

Expected<std::string, dag::HashError> files_content_key(std::span<const FileNode> files,
                                                        std::string_view repo_root) {
    std::vector<std::string> stamps;
    stamps.reserve(files.size());
    for (const auto& file : files)
        stamps.push_back(identity(file.path, repo_root) + '\0' +
                         file.content_hash.value_or(file.hash.value_or("")));
    std::ranges::sort(stamps, lapilli::text::JsLess{});
    std::string input;
    for (const auto& stamp : stamps) {
        if (!input.empty()) input += '\n';
        input += stamp;
    }
    return dag::sha256_hex(input);
}
Expected<std::string, dag::HashError> graph_cache_key(std::span<const FileNode> files,
                                                      std::string_view repo_root) {
    auto key = files_content_key(files, repo_root);
    if (!key) return Unexpected(key.error());
    try {
        return cache::versioned_key(*key, "graph", kGraphCacheVersion);
    } catch (const lapilli::crypto::CryptoError&) {
        return Unexpected(dag::HashError::digest_failed);
    }
}

// Delay the copy until a range or a reference has changed, including reference-only moves.
InMemoryCodeGraph localize_cached_graph(const InMemoryCodeGraph& graph,
                                        std::span<const FileNode> files) {
    std::map<AnchorId, const SourceRange*> ranges;
    for (const auto& file : files)
        for (const auto& fn : file.functions)
            if (fn.id) ranges[*fn.id] = &fn.source_range;
    const auto& base = graph.raw();
    std::optional<CodeGraph> updated;
    for (const auto& [id, node] : base.nodes) {
        auto it = ranges.find(id);
        if (it == ranges.end() || same_range(node.source_range, *it->second)) continue;
        if (!updated) updated = base;
        updated->nodes.get(id)->source_range = *it->second;
    }
    auto evidence = resolve_reference_evidence(files);
    const bool unchanged = base.reference_evidence ? std::ranges::equal(*base.reference_evidence,
                                                                        evidence, same_evidence)
                                                   : evidence.empty();
    if (!unchanged) {
        if (!updated) updated = base;
        updated->reference_evidence = std::move(evidence);
    }
    return updated ? InMemoryCodeGraph{std::move(*updated)} : graph;
}
std::optional<InMemoryCodeGraph> GraphCache::get(std::string_view key) const {
    return values_.get_copy(std::string{key});
}
void GraphCache::set(std::string_view key, const InMemoryCodeGraph& graph) {
    values_.set(std::string{key}, graph);
}
Expected<InMemoryCodeGraph, dag::HashError> cached_graph(std::span<const FileNode> files,
                                                         std::string_view repo_root,
                                                         GraphCache* cache) {
    if (!cache) return InMemoryCodeGraph{build_graph(files)};
    auto key = graph_cache_key(files, repo_root);
    if (!key) return Unexpected(key.error());
    if (auto hit = cache->get(*key)) {
        return localize_cached_graph(*hit, files);
    }
    InMemoryCodeGraph graph{build_graph(files)};
    cache->set(*key, graph);
    return graph;
}
} // namespace anatomia::graph
