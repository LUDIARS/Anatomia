#include "supply/plan/hints.hpp"

#include "map/bundle.hpp"
#include "map/format.hpp"
#include "map/search.hpp"
#include "supply/plan/detail.hpp"

namespace anatomia::supply {
namespace {
constexpr std::size_t kMaxProjects = 3;
constexpr std::size_t kMaxDomains = 5;
// An exact alias outranks token overlap by two orders of magnitude. Once the map has recognized
// a product by name, hits below this share of the best one are noise.
constexpr double kRelevanceFloor = 0.05;
} // namespace

PlanMapHints from_hits(std::string_view task, std::span<const map::DomainMapHit> hits,
                       std::vector<std::string> notes) {
    PlanMapHints out;
    out.hits = std::make_shared<const std::vector<map::DomainMapHit>>(hits.begin(), hits.end());
    out.notes = std::move(notes);
    if (hits.empty()) {
        out.questions.push_back("[domain-map] 「" + std::string{task} + "」 は" +
                                std::string{map::kNoHitMessage} +
                                " 対象プロダクトを指定してください。");
        return out;
    }
    const auto floor = hits.front().score * kRelevanceFloor;
    for (const auto& hit : hits)
        if (!(hit.score < floor) && out.projects.size() < kMaxProjects &&
            !std::ranges::contains(out.projects, hit.project))
            out.projects.push_back(hit.project);
    for (const auto& hit : hits) {
        if (hit.score < floor || !std::ranges::contains(out.projects, hit.project) ||
            hit.core_domain.value_or("").empty() ||
            std::ranges::any_of(out.targets, [&](const PlanMapTarget& target) {
                return target.project == hit.project && target.domain == *hit.core_domain;
            }))
            continue;
        if (out.targets.size() >= kMaxDomains) break;
        out.targets.push_back({hit.project, *hit.core_domain});
        if (!std::ranges::contains(out.domain_hints, *hit.core_domain))
            out.domain_hints.push_back(*hit.core_domain);
    }
    return out;
}

SupplyResult<PlanMapHints> collect_map_hints(std::string_view task,
                                             std::span<const map::MapProjectSource> sources,
                                             const CollectMapHintsOptions& options) {
    return plan_detail::checked(SupplyError::Plan, [&] {
        const map::LoadBundleOptions defaults;
        const auto bundle = plan_detail::require(
            map::load_domain_map_bundle(sources, options.bundle ? *options.bundle : defaults));
        map::SearchDomainMapOptions search{options.limit.value_or(map::kDefaultSearchLimit), {}};
        if (options.projects && !options.projects->empty()) search.projects = options.projects;
        const auto hits = plan_detail::require(map::search_domain_map(bundle.index, task, search));
        return from_hits(task, hits, bundle.notes);
    });
}
} // namespace anatomia::supply
