#include "domains/view/domain_view_payload.hpp"

#include "common/js/object.hpp"
#include "core/analyze.hpp"
#include "domains/view/view.hpp"
#include "domains/view/view_modules.hpp"

#include <algorithm>
#include <optional>
#include <utility>

namespace anatomia::domains {
namespace {
template <class T>
std::span<const T> items(const std::optional<std::vector<T>>& values) {
    return values ? std::span<const T>{*values} : std::span<const T>{};
}

Json encode_misfit(const modules::MisfitFunction& misfit) {
    return {{"anchor", misfit.anchor.value},    {"name", misfit.name},
            {"homeModule", misfit.home_module}, {"attractedTo", misfit.attracted_to},
            {"homeTies", misfit.home_ties},     {"attractedTies", misfit.attracted_ties}};
}
} // namespace

Expected<Json, modules::ModuleError> build_domain_view_payload(
    const core::AnalysisContext& ctx, const modules::ModuleEvaluation* evaluation,
    std::span<const UnitGraphNode> nodes, std::span<const UnitGraphEdge> edges) {
    std::optional<modules::GraphModuleEvaluation> computed;
    if (evaluation == nullptr) {
        auto result = modules::evaluate_modules_from_graph(ctx.graph, ctx.functions);
        if (!result) return Unexpected{result.error()};
        evaluation = &computed.emplace(std::move(*result)).evaluation;
    }
    AnchorFiles files;
    for (const auto& fn : ctx.functions)
        if (fn.id && !fn.id->value.empty())
            files.insert_or_assign(fn.id->value, fn.source_range.file_path);
    const auto domains = items(ctx.domains);
    auto views = Json::array();
    auto graphs = Json::object();
    for (const auto& view :
         build_domain_view(domains, items(ctx.links), items(ctx.spec_clauses), files)) {
        views.push_back(encode(view));
        graphs[view.domain] =
            aggregate_domain_units(view.implementors, nodes, edges, kDomainViewMaxUnits);
    }
    auto by_domain = Json::object();
    for (const auto& [domain, refs] : build_domain_modules(domains, *evaluation)) {
        auto rows = Json::array();
        for (const auto& ref : refs) rows.push_back(encode(ref));
        by_domain[domain] = std::move(rows);
    }
    auto misfits = Json::array();
    for (const auto& misfit : std::span{evaluation->misfits}.first(
             std::min(evaluation->misfits.size(), kDomainViewMisfitCap)))
        misfits.push_back(encode_misfit(misfit));
    Json payload = {{"views", std::move(views)},
                    {"modulesByDomain", std::move(by_domain)},
                    {"modularity", evaluation->modularity},
                    {"granularity",
                     evaluation->granularity == modules::ModuleGranularity::Dir ? "dir" : "class"},
                    {"misfits", std::move(misfits)},
                    {"graphByDomain", std::move(graphs)}};
    js::order_keys(payload);
    return payload;
}

} // namespace anatomia::domains
