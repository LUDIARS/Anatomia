#include "domains/core/predicate.hpp"

#include "common/js/regex.hpp"
#include "domains/core/paths.hpp"

#include <map>
namespace anatomia::domains {
namespace {
bool matches_pattern(const std::string& pattern, std::string_view input) {
    thread_local std::map<std::string, js::Regex> cache;
    auto found = cache.find(pattern);
    if (found == cache.end()) {
        auto expression = js::Regex::compile(pattern);
        if (!expression)
            throw DomainDiagnostic{DomainError::InvalidRegex, expression.error().message};
        if (cache.size() >= 512) cache.clear();
        found = cache.emplace(pattern, std::move(*expression)).first;
    }
    auto result = found->second.test(input);
    if (!result) throw DomainDiagnostic{DomainError::InvalidRegex, result.error().message};
    return *result;
}
bool path_matches(const std::string& pattern, const CodeNode& node, const FilterContext& context) {
    const auto path = paths::forward_slashes(node.source_range.file_path);
    if (matches_pattern(pattern, path)) return true;
    if (!context.repo_root || context.repo_root->empty()) return false;
    const auto relative = paths::relative_path(path, *context.repo_root);
    return relative != path && matches_pattern(pattern, relative);
}
bool matches_tags(const CodeNode& node, const NodeFilter& filter) {
    if (!filter.tags) return true;
    for (const auto& tag : *filter.tags)
        if (!node.tags || std::ranges::find(*node.tags, tag) == node.tags->end()) return false;
    return true;
}
} // namespace
Expected<bool, DomainDiagnostic> matches_filter(const CodeNode& node, const NodeFilter& filter,
                                                const FilterContext& context) {
    try {
        if (filter.kind && node.kind != *filter.kind) return false;
        if (filter.name_pattern && !matches_pattern(*filter.name_pattern, node.name)) return false;
        if (filter.signature_shape_pattern &&
            (!node.signature_shape ||
             !matches_pattern(*filter.signature_shape_pattern, *node.signature_shape)))
            return false;
        if (filter.path_pattern && !path_matches(*filter.path_pattern, node, context)) return false;
        return matches_tags(node, filter);
    } catch (const DomainDiagnostic& error) {
        return Unexpected(error);
    } catch (const std::exception& error) {
        return Unexpected(DomainDiagnostic{DomainError::GraphQuery, error.what()});
    }
}
Expected<std::vector<CodeNode>, DomainDiagnostic> select_nodes(std::span<const CodeNode> nodes,
                                                               const NodeFilter& filter,
                                                               const FilterContext& context) {
    std::vector<CodeNode> result;
    for (const auto& node : nodes) {
        const auto found = matches_filter(node, filter, context);
        if (!found) return Unexpected(found.error());
        if (*found) result.push_back(node);
    }
    return result;
}
} // namespace anatomia::domains
