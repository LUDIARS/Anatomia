#include "spec/cache.hpp"

#include "cache/store.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <exception>
namespace anatomia::spec {
namespace {
std::string posix_path(std::string path) {
    std::ranges::replace(path, '\\', '/');
    return path;
}
std::string join_stamps(std::vector<std::string> values) {
    std::ranges::sort(values, [](const auto& lhs, const auto& rhs) {
        return lapilli::text::js_compare(lhs, rhs) < 0;
    });
    return lapilli::text::js_join(values, "\n");
}
} // namespace
Expected<std::string, SpecError> spec_link_content_key(
    std::span<const SpecFileContent> spec_files, std::span<const FileNode> source_files,
    std::optional<std::string_view> embedder_id, std::optional<std::string_view> parser_scope) {
    try {
        std::vector<std::string> specs;
        std::vector<std::string> sources;
        for (const auto& file : spec_files)
            specs.push_back(posix_path(file.path) + '\0' +
                            lapilli::crypto::sha256_hex(file.content));
        for (const auto& file : source_files)
            sources.push_back(posix_path(file.path) + '\0' +
                              file.content_hash.value_or(file.hash.value_or("")));
        const std::string delimiter("\n\0\n", 3);
        return lapilli::crypto::sha256_hex(
            join_stamps(std::move(specs)) + delimiter + join_stamps(std::move(sources)) +
            delimiter + std::string(embedder_id.value_or("no-semantic")) + delimiter +
            posix_path(std::string(parser_scope.value_or("no-knowledge-root"))));
    } catch (const std::exception&) {
        return Unexpected(SpecError::DigestFailed);
    }
}
Expected<std::string, SpecError> spec_link_cache_key(std::span<const SpecFileContent> spec_files,
                                                     std::span<const FileNode> source_files,
                                                     std::optional<std::string_view> embedder_id,
                                                     std::optional<std::string_view> parser_scope) {
    const auto content = spec_link_content_key(spec_files, source_files, embedder_id, parser_scope);
    if (!content) return content;
    try {
        return cache::versioned_key(*content, "spec-link", kSpecLinkCacheVersion);
    } catch (const std::exception&) {
        return Unexpected(SpecError::DigestFailed);
    }
}
} // namespace anatomia::spec
