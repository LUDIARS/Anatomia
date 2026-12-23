#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "spec/error.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::cache {
template <class Value>
struct CacheStore;
} // namespace anatomia::cache

namespace anatomia::spec {

inline constexpr std::string_view kSpecLinkCacheVersion = "2";

// Absolute path and raw text of one spec input.
struct SpecFileContent {
    std::string path;
    std::string content;
};

// Cache the phase as a unit so links and clauses belong to the same analysis.
struct SpecLinkResult {
    std::vector<SpecClause> spec_clauses;
    std::vector<Link> links;
};

using SpecLinkCache = cache::CacheStore<SpecLinkResult>;

// Include raw source hashes, embedder identity and knowledge root in the content identity.
[[nodiscard]] Expected<std::string, SpecError> spec_link_content_key(
    std::span<const SpecFileContent> spec_files, std::span<const FileNode> source_files,
    std::optional<std::string_view> embedder_id = std::nullopt,
    std::optional<std::string_view> parser_scope = std::nullopt);

// Version the content identity before looking up a shared cache entry.
[[nodiscard]] Expected<std::string, SpecError> spec_link_cache_key(
    std::span<const SpecFileContent> spec_files, std::span<const FileNode> source_files,
    std::optional<std::string_view> embedder_id = std::nullopt,
    std::optional<std::string_view> parser_scope = std::nullopt);

} // namespace anatomia::spec
