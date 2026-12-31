#include "supply/plan/conformance.hpp"

#include "map/content_sources.hpp"
#include "supply/plan/detail.hpp"

#include <lapilli/text.hpp>

namespace anatomia::supply {
namespace {
using Strings = std::vector<std::string>;

// Forward slashes without "./" or a leading slash: the form of the paths in a plan.
std::string normalized(std::string_view path) {
    std::string out{path};
    std::ranges::replace(out, '\\', '/');
    if (out.starts_with("./")) out.erase(0, 2);
    out.erase(0, std::min(out.find_first_not_of('/'), out.size()));
    return out;
}

// The domain that a canonical "spec/domains/<name>.domain.json" declares.
std::optional<std::string> declared_domain(std::string_view path) {
    constexpr std::string_view kPrefix = "spec/domains/";
    constexpr std::string_view kSuffix = ".domain.json";
    if (!path.starts_with(kPrefix)) return std::nullopt;
    path.remove_prefix(kPrefix.size());
    if (!path.ends_with(kSuffix) || path.size() == kSuffix.size() || path.contains('/'))
        return std::nullopt;
    path.remove_suffix(kSuffix.size());
    return std::string{path};
}

// A broken membership pattern matches nothing.
bool matches_membership(std::string_view source, std::string_view path) {
    auto pattern = js::Regex::compile(source);
    if (!pattern) return false;
    const auto matched = pattern->test(path);
    return matched && *matched;
}

bool covers(const PlanItem& item, const std::string& path) {
    return std::ranges::any_of(
               item.planned_paths,
               [&](const auto& planned) { return matches_planned_path(planned, path); }) ||
           std::ranges::any_of(item.owned_path_patterns, [&](const auto& pattern) {
               return matches_membership(pattern, path);
           });
}

Strings sorted_unique(Strings values) {
    std::ranges::sort(values, plan_detail::Utf16Less{});
    const auto repeated = std::ranges::unique(values);
    values.erase(repeated.begin(), repeated.end());
    return values;
}

PlanConformance evaluate(const Plan& plan, std::span<const std::string> changed_paths,
                         const std::string& repo) {
    if (repo.empty() && plan.repos.size() > 1)
        throw std::runtime_error("repo is required when checking a cross-repo plan");
    if (!repo.empty() && !std::ranges::contains(plan.repos, repo))
        throw std::runtime_error("repo \"" + repo + "\" is not present in the plan");
    std::vector<const PlanItem*> items;
    for (const auto& item : plan.items)
        if (repo.empty() || item.repo == repo) items.push_back(&item);
    Strings paths;
    for (const auto& path : changed_paths) paths.push_back(normalized(path));

    PlanConformance out;
    Strings declared;
    for (auto& path : sorted_unique(std::move(paths))) {
        const auto domain = declared_domain(path);
        if (domain) declared.push_back(*domain);
        const bool planned = std::ranges::any_of(items, [&](const PlanItem* item) {
            return covers(*item, path) || (domain && item->domain == *domain);
        });
        (planned ? out.on_plan : out.off_plan).push_back(std::move(path));
    }
    for (const auto* item : items)
        if (item->status == PlanStatus::New && !std::ranges::contains(declared, item->domain))
            out.undeclared_new_domains.push_back(item->domain);
    out.undeclared_new_domains = sorted_unique(std::move(out.undeclared_new_domains));
    out.pass = out.off_plan.empty() && out.undeclared_new_domains.empty();
    return out;
}
} // namespace

// A planned path may be a file, a directory or a glob, since a model writes it the way a person
// would. A directory covers everything below it.
bool matches_planned_path(std::string_view planned, std::string_view path) {
    auto expected = normalized(planned);
    while (expected.ends_with('/')) expected.pop_back();
    if (expected.empty()) return false;
    if (!expected.contains('*')) return path == expected || path.starts_with(expected + "/");
    auto pattern = map::glob_to_regexp(expected);
    if (!pattern) return false;
    const auto matched = pattern->test(path);
    return matched && *matched;
}

SupplyResult<PlanConformance> evaluate_plan_conformance(const Plan& plan,
                                                        std::span<const std::string> changed_paths,
                                                        const PlanConformanceOptions& options) {
    return plan_detail::checked(SupplyError::Input, [&] {
        return evaluate(plan, changed_paths, options.repo.value_or(""));
    });
}
} // namespace anatomia::supply
