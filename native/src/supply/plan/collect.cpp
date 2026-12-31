#include "supply/plan/collect.hpp"

#include "core/analyze.hpp"
#include "domains/authoring/store.hpp"
#include "map/sources.hpp"
#include "project/paths.hpp"
#include "supply/plan/detail.hpp"

namespace anatomia::supply {
namespace {
std::vector<domains::EditableDomainDef> declared_domains(const PlanRepo& repo) {
    const auto dir =
        repo.ontology_dir ? repo.ontology_dir : map::committed_ontology_dir(repo.repo_path);
    if (!dir) return {};
    return plan_detail::require(domains::load_editable_domains(*dir, {.skip_invalid = true}));
}

std::vector<PlanDomainCandidate> collect(const PlanRepo& repo) {
    static const std::vector<domains::DetectionResult> kNone;
    const auto& detected = repo.ctx->domains ? *repo.ctx->domains : kNone;
    std::vector<PlanDomainCandidate> out;
    for (const auto& entry : declared_domains(repo)) {
        const auto& def = *entry.definition;
        if (def.role.value_or(domains::DomainRole::Semantic) != domains::DomainRole::Semantic)
            continue;
        PlanDomainCandidate candidate{repo.id, def.name, def.description, {}, 0};
        if (def.membership)
            for (const auto& filter : *def.membership)
                if (filter.path_pattern) candidate.path_patterns.push_back(*filter.path_pattern);
        for (const auto& result : detected)
            if (result.domain == def.name) candidate.implementors = result.implementors.size();
        out.push_back(std::move(candidate));
    }
    // Detected domains without readable declarations come from a plugin directory. Planning
    // against them is still right. Only their declared paths are unavailable.
    if (out.empty())
        for (const auto& result : detected)
            out.push_back({repo.id,
                           result.domain,
                           result.description.value_or(""),
                           {},
                           result.implementors.size()});
    std::ranges::stable_sort(
        out, [](const auto& a, const auto& b) { return plan_detail::compare(a.name, b.name) < 0; });
    return out;
}
} // namespace

std::string repo_relative(std::string_view repo_path, std::string_view file_path) {
    const auto relative = project::path::relative(repo_path, file_path);
    auto rel = project::slashes(relative ? *relative : std::string{});
    return rel.empty() || rel.starts_with("..") ? project::slashes(std::string{file_path}) : rel;
}

// A declared domain without an implementor is still a candidate: new work may land in it.
SupplyResult<std::vector<PlanDomainCandidate>> collect_candidates(const PlanRepo& repo) {
    return plan_detail::checked(SupplyError::Plan, [&] { return collect(repo); });
}

SupplyResult<std::vector<PlanDomainCandidate>> collect_all_candidates(
    std::span<const PlanRepo> repos) {
    return plan_detail::checked(SupplyError::Plan, [&] {
        std::vector<PlanDomainCandidate> out;
        for (const auto& repo : repos)
            for (auto& candidate : collect(repo)) out.push_back(std::move(candidate));
        return out;
    });
}
} // namespace anatomia::supply
