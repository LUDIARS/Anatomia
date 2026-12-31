#include "web_cache/build.hpp"

#include "core/analyze.hpp"
#include "domains/core/spec_links.hpp"
#include "domains/retune/load_taxonomy.hpp"
#include "domains/view/domain_view_payload.hpp"
#include "integral/scene.hpp"
#include "knowledge/scene/types.hpp"
#include "map/project_codes.hpp"
#include "map/sources.hpp"
#include "modules/evaluate.hpp"
#include "patterns/detect.hpp"
#include "patterns/json.hpp"
#include "review/build.hpp"
#include "screens/types.hpp"
#include "supply/hotspots.hpp"
#include "web/export/vis_data.hpp"
#include "web_cache/business_domain_view.hpp"
#include "web_cache/entrypoint_view.hpp"
#include "web_cache/json.hpp"
#include "web_cache/program_domain_view.hpp"
#include "web_cache/scene_modules.hpp"
#include "web_cache/scene_view.hpp"
#include "web_cache/search_corpus.hpp"

#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace anatomia::web_cache {
namespace {
// Leaves the build with the message that the Node version raises.
[[noreturn]] void fail(std::string message) { throw std::runtime_error(std::move(message)); }

template <class T>
T take(CacheResult<T> result) {
    if (!result) fail(std::move(result.error().message));
    return std::move(*result);
}

Json domain_view(const core::AnalysisContext& ctx, const modules::ModuleEvaluation* evaluation,
                 const web::VisData& graph) {
    std::vector<domains::UnitGraphNode> nodes;
    nodes.reserve(graph.nodes.size());
    for (const auto& node : graph.nodes)
        nodes.push_back({node.id, node.group, node.color.background, node.meta.name});
    std::vector<domains::UnitGraphEdge> edges;
    edges.reserve(graph.edges.size());
    for (const auto& edge : graph.edges) edges.push_back({edge.from, edge.to});
    auto view = domains::build_domain_view_payload(ctx, evaluation, nodes, edges);
    if (!view) fail(std::string{modules::to_string(view.error())});
    return std::move(*view);
}

Json hotspots(const core::AnalysisContext& ctx) {
    const auto rows = supply::build_hotspots(ctx);
    if (!rows) fail(rows.error().message);
    auto list = Json::array();
    for (const auto& row : *rows)
        list.push_back({{"anchor", row.anchor.value},
                        {"name", row.name},
                        {"file", row.file},
                        {"line", row.line},
                        {"coupling", row.coupling},
                        {"cyclomatic", row.cyclomatic},
                        {"fanIn", row.fan_in},
                        {"fanOut", row.fan_out},
                        {"domainOverlap", row.domain_overlap},
                        {"crossDomainDepth", row.cross_domain_depth}});
    return list;
}

Json spec_links(const core::AnalysisContext& ctx) {
    const auto rows = domains::build_spec_links(ctx);
    if (!rows) fail(rows.error().message);
    auto list = Json::array();
    for (const auto& row : *rows) list.push_back(domains::to_json(row));
    return list;
}

Json access_patterns(const core::AnalysisContext& ctx) {
    const auto patterns = patterns::detect_access_patterns(ctx);
    if (!patterns) fail(std::string{patterns::to_string(patterns.error())});
    return patterns::patterns_json(*patterns);
}

Json domain_summaries(const core::AnalysisContext& ctx) {
    auto list = Json::array();
    if (!ctx.domains) return list;
    for (const auto& domain : *ctx.domains)
        list.push_back({{"domain", domain.domain},
                        {"implementorCount", domain.implementors.size()},
                        {"conforms", domain.conforms},
                        {"violationCount", domain.violations.size()}});
    return list;
}

// The map comes from committed declarations and not from the graph. It is prepared with the other
// views, so that the search across projects starts from the file instead of every repository.
Json domain_map(const core::AnalysisContext& ctx, const BuildOptions& options) {
    const auto required = [](auto result) {
        if (!result) fail(std::move(result.error().message));
        return std::move(*result);
    };
    map::BuildProjectMapOptions build;
    build.roster = required(map::fetch_project_codes());
    return required(map::encode_project_map(required(map::build_project_domain_map(
        {options.project_id.value_or("repo"), ctx.repo_path, std::nullopt}, build))));
}

web::VisData vis_data(const core::AnalysisContext& ctx) {
    web::VisBuildOptions options;
    if (auto resolver = domains::retune::load_taxonomy_resolver(ctx.repo_path))
        options.module_resolver = std::move(*resolver);
    auto graph = web::build_vis_data(ctx, std::nullopt, options);
    if (!graph) fail(std::string{web::to_string(graph.error())});
    return std::move(*graph);
}

BusinessDomainView business_view(const core::AnalysisContext& ctx, const BuildOptions& options) {
    if (options.scene_inspection == nullptr || options.correspondence == nullptr ||
        options.knowledge_state == nullptr)
        return {};
    std::vector<std::string> screen_files;
    if (options.screen_graph != nullptr)
        for (const auto& screen : options.screen_graph->screens)
            screen_files.push_back(screen.file);
    return build_business_domain_view(
        *options.knowledge_state, *options.correspondence, *options.scene_inspection,
        ctx.spec_clauses ? std::span<const SpecClause>{*ctx.spec_clauses}
                         : std::span<const SpecClause>{},
        screen_files);
}

Json scene_view(const BuildOptions& options) {
    if (options.scene_inspection == nullptr || options.screen_graph == nullptr ||
        options.correspondence == nullptr)
        return {{"scenes", Json::array()}};
    return build_scene_view(*options.scene_inspection, *options.screen_graph,
                            *options.correspondence);
}

// The full display graph of a real repository is hundreds of megabytes, so the stored graph view
// is the overview of the groups, and the panel fetches one slice per group.
void fill(WebCacheBuild& build, const core::AnalysisContext& ctx, const BuildOptions& options) {
    const auto partition = modules::evaluate_modules_from_graph(ctx.graph, ctx.functions);
    if (!partition) fail(std::string{modules::to_string(partition.error())});
    const auto& evaluation = partition->evaluation;
    const auto& graph = *build.graph;
    const auto review = review::build_review(ctx);
    if (!review) fail(review.error().message);
    const knowledge::DomainCorrespondenceQuery none;
    build.business = business_view(ctx, options);
    build.program = take(build_program_domain_view(
        ctx, {.evaluation = evaluation,
              .graph = graph,
              .correspondence = options.correspondence != nullptr ? *options.correspondence : none,
              .review = &*review,
              .knowledge_state = options.knowledge_state}));
    const auto empty = integral::empty_scene_model();
    const auto& scenes = options.scene_model != nullptr ? *options.scene_model : empty;
    build.slices = build_graph_slices(graph);
    build.bundle = {
        {"graph", build_graph_overview(graph)},
        {"domain-view", domain_view(ctx, &evaluation, graph)},
        {"business-domain-view", encode(build.business)},
        {"program-domain-view", encode(build.program)},
        {"scene-view", scene_view(options)},
        {"entrypoint-view",
         take(build_entrypoint_view(ctx, {.project_id = options.project_id,
                                          .screens = options.screen_graph,
                                          .knowledge_state = options.knowledge_state,
                                          .scene_inspection = options.scene_inspection}))},
        {"access-patterns", access_patterns(ctx)},
        {"hotspots", hotspots(ctx)},
        {"spec-links", spec_links(ctx)},
        {"domains", domain_summaries(ctx)},
        {"scene-modules", build_scene_modules(ctx, evaluation, partition->index, scenes)},
        {"search-corpus", build_search_corpus(ctx, evaluation, partition->index)},
        {"domain-map", domain_map(ctx, options)}};
}
} // namespace

CacheResult<WebCacheBuild> build_web_cache(const core::AnalysisContext& ctx,
                                           const BuildOptions& options) {
    try {
        WebCacheBuild build;
        build.graph = std::make_unique<const web::VisData>(vis_data(ctx));
        fill(build, ctx, options);
        return build;
    } catch (const std::exception& error) {
        return Unexpected{CacheError{error.what()}};
    }
}

CacheResult<Json> build_domain_view(const core::AnalysisContext& ctx) {
    try {
        return domain_view(ctx, nullptr, vis_data(ctx));
    } catch (const std::exception& error) {
        return Unexpected{CacheError{error.what()}};
    }
}

} // namespace anatomia::web_cache
