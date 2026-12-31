// @spec verify — 5 ゲート検証パイプライン
#include "supply/verify_inputs.hpp"

#include "core/analyze.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <iterator>
#include <string>
#include <unordered_set>
#include <utility>

namespace anatomia::supply {
namespace {
// A smaller sample from the changed file widens the search to its directory.
constexpr std::size_t kMinFileSiblings = 2;

std::string slashes(std::string_view path) {
    std::string result{path};
    std::ranges::replace(result, '\\', '/');
    return result;
}

// Diff paths and analyzed paths compare in the same repository-relative form.
std::string normalize(std::string_view path, std::string_view root) {
    auto result = slashes(path);
    if (result.starts_with(root)) result.erase(0, root.size());
    if (result.starts_with("./")) result.erase(0, 2);
    return result;
}

std::string_view directory(std::string_view path) {
    const auto slash = path.rfind('/');
    return slash == path.npos ? std::string_view{} : path.substr(0, slash);
}
} // namespace

DomainMembership membership_of(const core::AnalysisContext& ctx) {
    DomainMembership membership;
    if (ctx.domains)
        for (const auto& domain : *ctx.domains) membership.set(domain.domain, domain.implementors);
    return membership;
}

// One linear pass over the graph. A caller that checks several files keeps the result.
SupplyResult<Thresholds> verify_thresholds(const core::AnalysisContext& ctx) {
    const auto metrics = compute_metrics(ctx.graph, membership_of(ctx));
    if (!metrics) return Unexpected{metrics.error()};
    return derive_thresholds(*metrics);
}

std::vector<FunctionNode> select_siblings(const core::AnalysisContext& ctx,
                                          std::optional<std::string_view> target_path,
                                          std::span<const FunctionNode> changed) {
    if (!target_path || target_path->empty()) return {};
    auto root = slashes(ctx.repo_path);
    while (root.ends_with('/')) root.pop_back();
    root += '/';
    const auto target = normalize(*target_path, root);
    // New code must not vote on the convention that it is checked against.
    std::unordered_set<std::string_view> excluded;
    for (const auto& function : changed) excluded.insert(function.name);

    std::vector<FunctionNode> same_file;
    std::vector<FunctionNode> same_directory;
    for (const auto& function : ctx.functions) {
        if (!function.id || excluded.contains(function.name)) continue;
        const auto path = normalize(function.source_range.file_path, root);
        if (path == target)
            same_file.push_back(function);
        else if (directory(path) == directory(target))
            same_directory.push_back(function);
    }
    if (same_file.size() < kMinFileSiblings)
        std::ranges::move(same_directory, std::back_inserter(same_file));
    std::ranges::stable_sort(same_file, lapilli::text::JsLess{}, &FunctionNode::name);
    return same_file;
}
} // namespace anatomia::supply
