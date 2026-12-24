#include "graph/cache.hpp"

#include "graph/detail.hpp"
#include "graph/order.hpp"
#include "graph/reference_evidence.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <map>
#include <utility>

#if defined(ANATOMIA_GRAPH_COMMON_CACHE)
#include "cache/store.hpp"
#include "fs/repo_path.hpp"

#include <lapilli/crypto.hpp>
#endif

namespace anatomia::graph {
namespace {
#if !defined(ANATOMIA_GRAPH_COMMON_CACHE)
// G1 has no fs layer. Normalize the lexical identity, including Windows roots on POSIX.
bool drive(std::string_view path) {
    return path.size() >= 2 && path[1] == ':' && (path.size() == 2 || path[2] == '/') &&
           std::string_view{"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"}.contains(
               path.front());
}
// Dot segments cannot consume the drive or the two protected components of a UNC share.
std::string normalized(std::string path) {
    std::ranges::replace(path, '\\', '/');
    if (path.starts_with("./")) path.erase(0, 2);
    const bool device = drive(path);
    if (device && path.size() == 2) return path + ".";
    const bool absolute = device || path.starts_with('/');
    std::string prefix;
    if (device)
        prefix = path.substr(0, 2);
    else if (absolute)
        prefix = "/";
    std::vector<std::string_view> segments;
    std::size_t locked = 0;
    const bool unc = path.starts_with("//") && !path.starts_with("///");
    std::string_view rest = path;
    if (device) rest.remove_prefix(2);
    while (!rest.empty()) {
        const auto end = rest.find('/');
        const auto part = rest.substr(0, end);
        rest.remove_prefix(end == rest.npos ? rest.size() : end + 1);
        if (part.empty()) continue;
        if (unc && locked == 0 && !rest.empty() && rest.find_first_not_of('/') != rest.npos) {
            prefix = "//";
            locked = part == "?" || part == "." ? 1U : 2U;
        }
        if (segments.size() < locked)
            segments.push_back(part);
        else if (part == "..") {
            if (segments.size() > locked && segments.back() != "..")
                segments.pop_back();
            else if (!absolute)
                segments.push_back(part);
        } else if (part != ".")
            segments.push_back(part);
    }
    for (const auto part : segments) {
        if (!prefix.empty() && !prefix.ends_with('/')) prefix += '/';
        prefix += part;
    }
    return prefix;
}
#endif

// Without a checkout root the Node key changes separators only.
std::string identity(const std::string& path, std::string_view repo_root) {
    if (repo_root.empty()) return detail::slashes(path);
#if defined(ANATOMIA_GRAPH_COMMON_CACHE)
    return fs::to_repo_relative(path, repo_root);
#else
    const auto name = normalized(path);
    const auto root = normalized(std::string{repo_root});
    if (root.empty()) return name;
    const auto prefix = root == "/" ? root : root + "/";
    if (drive(root) || root.starts_with("//")) {
        if (!detail::lower(name).starts_with(detail::lower(prefix))) return name;
        return lapilli::text::js_slice(name,
                                       static_cast<long long>(lapilli::text::js_length(prefix)));
    }
    return name.starts_with(prefix) ? name.substr(prefix.size()) : name;
#endif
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
#if defined(ANATOMIA_GRAPH_COMMON_CACHE)
    try {
        return cache::versioned_key(*key, "graph", kGraphCacheVersion);
    } catch (const lapilli::crypto::CryptoError&) {
        return Unexpected(dag::HashError::digest_failed);
    }
#else
    key->push_back('\0');
    key->append("graph").push_back('\0');
    key->append(kGraphCacheVersion);
    return dag::sha256_hex(*key);
#endif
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
