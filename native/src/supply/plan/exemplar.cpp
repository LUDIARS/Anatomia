#include "supply/plan/exemplar.hpp"

#include "core/analyze.hpp"
#include "supply/detectors.hpp"
#include "supply/gates/types.hpp"
#include "supply/plan/detail.hpp"
#include "supply/plan/public_api.hpp"
#include "supply/relevance.hpp"

#include <lapilli/text.hpp>

#include <map>
#include <set>

namespace anatomia::supply {
namespace {
using Siblings = std::vector<Sibling>;

// Apply a preference, unless nothing survives it.
template <class Keep>
Siblings narrow(Siblings siblings, const Keep& keep) {
    Siblings kept;
    std::ranges::copy_if(siblings, std::back_inserter(kept), keep);
    return kept.empty() ? siblings : kept;
}

// How many distinct task tokens the name of a sibling carries.
std::size_t task_overlap(const Sibling& sibling, const std::set<std::string>& task_tokens) {
    std::set<std::string> shared;
    for (auto& token : tokenize_relevance_text(sibling.name))
        if (task_tokens.contains(token)) shared.insert(std::move(token));
    return shared.size();
}

std::optional<PlanExemplar> find(const PlanRepo& repo, std::string_view domain,
                                 std::string_view task) {
    const auto layer = context_layer_rules(*repo.ctx).layer_for(domain);
    const auto siblings = plan_detail::require(context_sibling_lookup(*repo.ctx)(domain, layer));
    std::map<std::string, std::string> path_by_anchor;
    for (const auto& fn : repo.ctx->functions)
        if (fn.id)
            path_by_anchor.insert_or_assign(
                fn.id->value, repo_relative(repo.repo_path, fn.source_range.file_path));
    const auto path_of = [&](const Sibling& sibling) -> std::optional<std::string> {
        const auto found = path_by_anchor.find(sibling.anchor.value);
        return found == path_by_anchor.end() ? std::nullopt : std::optional{found->second};
    };
    const auto precedent = pick_exemplar_sibling(siblings, layer, task, path_of);
    if (!precedent) return std::nullopt;
    const auto fn = std::ranges::find_if(repo.ctx->functions, [&](const FunctionNode& node) {
        return node.id && node.id->value == precedent->anchor.value;
    });
    return PlanExemplar{precedent->anchor.value, precedent->name,
                        fn == repo.ctx->functions.end()
                            ? std::string{}
                            : repo_relative(repo.repo_path, fn->source_range.file_path),
                        precedent->layer, precedent->references.value_or(0)};
}
} // namespace

SupplyResult<std::optional<PlanExemplar>> find_exemplar(const PlanRepo& repo,
                                                        std::string_view domain,
                                                        const ExemplarOptions& options) {
    return plan_detail::checked(SupplyError::Plan, [&] {
        return find(repo, domain, options.task ? std::string_view{*options.task} : "");
    });
}

// Production code first, then anything but an accessor, then the names closest to the task, then
// the layer of the domain. The reference count alone would select an accessor or a test helper.
std::optional<Sibling> pick_exemplar_sibling(std::span<const Sibling> siblings,
                                             std::optional<std::string_view> domain_layer,
                                             std::string_view task, const SiblingPathOf& path_of) {
    if (siblings.empty()) return std::nullopt;
    auto candidates = narrow({siblings.begin(), siblings.end()}, [&](const Sibling& sibling) {
        if (sibling.layer == "test") return false;
        const auto path = path_of ? path_of(sibling) : std::nullopt;
        return !path || !is_test_file_path(*path);
    });
    candidates = narrow(std::move(candidates),
                        [](const Sibling& sibling) { return !is_accessor_name(sibling.name); });
    constexpr std::size_t kMinTokenLength = 3;
    std::set<std::string> tokens;
    for (auto& token : tokenize_relevance_text(task))
        if (lapilli::text::js_length(token) >= kMinTokenLength) tokens.insert(std::move(token));
    if (!tokens.empty()) {
        std::size_t best = 0;
        for (const auto& sibling : candidates) best = std::max(best, task_overlap(sibling, tokens));
        if (best > 0)
            std::erase_if(candidates, [&](const Sibling& sibling) {
                return task_overlap(sibling, tokens) != best;
            });
    }
    if (domain_layer)
        candidates = narrow(std::move(candidates),
                            [&](const Sibling& sibling) { return sibling.layer == *domain_layer; });
    return pick_precedent(candidates);
}

std::optional<std::string> domain_layer(const PlanRepo& repo, std::string_view domain) {
    return context_layer_rules(*repo.ctx).layer_for(domain);
}
} // namespace anatomia::supply
