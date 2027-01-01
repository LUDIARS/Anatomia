#include "common/js/object.hpp"
#include "core/analyze.hpp"
#include "domains/retune/load_taxonomy.hpp"
#include "domains/view/domain_view_payload.hpp"
#include "integral/scene.hpp"
#include "modules/evaluate.hpp"
#include "review/build.hpp"
#include "view_inputs.hpp"
#include "web/export/vis_data.hpp"
#include "web_cache/business_domain_view.hpp"
#include "web_cache/domain_correspondence.hpp"
#include "web_cache/entrypoint_view.hpp"
#include "web_cache/json.hpp"
#include "web_cache/program_domain_view.hpp"
#include "web_cache/scene_modules.hpp"
#include "web_cache/scene_view.hpp"
#include "web_cache/search.hpp"
#include "web_cache/search_corpus.hpp"

namespace anatomia::tests::web_cache {
namespace {
using Correspondence = knowledge::DomainCorrespondenceQuery;

// Compare the bytes that the panel receives, key order included.
void same(const Json& actual, const Json& expected) {
    LAPILLI_CHECK_EQ(lapilli::json::stringify(actual, 1), lapilli::json::stringify(expected, 1));
}

// The nodes and edges of the display graph as the aggregation reads them.
struct UnitGraph {
    std::vector<domains::UnitGraphNode> nodes;
    std::vector<domains::UnitGraphEdge> edges;
};
UnitGraph unit_graph(const web::VisData& graph) {
    UnitGraph result;
    for (const auto& node : graph.nodes)
        result.nodes.push_back({node.id, node.group, node.color.background, node.meta.name});
    for (const auto& edge : graph.edges) result.edges.push_back({edge.from, edge.to});
    return result;
}

integral::SceneModel scene_model(const Json& rows) {
    std::vector<integral::SceneRef> scenes;
    for (const auto& row : rows)
        scenes.push_back({str(row, "id"),
                          row.contains("label") ? std::optional{str(row, "label")} : std::nullopt,
                          strings(row, "domains")});
    return integral::create_scene_model(std::move(scenes));
}

// Returns to the previous directory, so that the next test finds its golden.
class Directory {
public:
    explicit Directory(const std::filesystem::path& path)
        : before_(std::filesystem::current_path()) {
        std::filesystem::current_path(path);
    }
    Directory(const Directory&) = delete;
    Directory& operator=(const Directory&) = delete;
    Directory(Directory&&) = delete;
    Directory& operator=(Directory&&) = delete;
    ~Directory() {
        std::error_code error;
        std::filesystem::current_path(before_, error);
    }

private:
    std::filesystem::path before_;
};

// The analyzed repository of a sample and what every view reads from it.
struct Sample {
    explicit Sample(const Json& row) {
        const auto root = scratch.file(str(row, "name"));
        std::filesystem::create_directories(lapilli::fs::from_utf8(root));
        for (const auto& [path, bytes] : row.at("tree").items())
            lapilli::fs::write_file(lapilli::fs::from_utf8(root + "/" + path),
                                    bytes.get<std::string>());
        directory.emplace(lapilli::fs::from_utf8(root));
        core::AnalyzeOptions options;
        options.quiet = true;
        auto analyzed = core::analyze(".", options);
        LAPILLI_CHECK(analyzed.has_value());
        context = std::move(*analyzed);
        auto evaluated = modules::evaluate_modules_from_graph(context.graph, context.functions);
        LAPILLI_CHECK(evaluated.has_value());
        partition = std::move(*evaluated);
        web::VisBuildOptions build;
        if (auto resolver = domains::retune::load_taxonomy_resolver("."))
            build.module_resolver = *resolver;
        auto vis = web::build_vis_data(context, std::nullopt, build);
        LAPILLI_CHECK(vis.has_value());
        graph = std::move(*vis);
    }

    Scratch scratch;
    std::optional<Directory> directory;
    core::AnalysisContext context;
    modules::GraphModuleEvaluation partition;
    web::VisData graph;
};

void check_sample(const Json& row, const Json& inputs, const Correspondence& correspondence) {
    const Sample sample{row};
    const auto& ctx = sample.context;
    const auto& evaluation = sample.partition.evaluation;
    const auto units = unit_graph(sample.graph);
    for (const auto* prepared :
         {static_cast<const modules::ModuleEvaluation*>(nullptr), &evaluation}) {
        const auto view =
            domains::build_domain_view_payload(ctx, prepared, units.nodes, units.edges);
        LAPILLI_CHECK(view.has_value());
        same(*view, row.at("domainView"));
    }
    same(web_cache::build_scene_modules(ctx, evaluation, sample.partition.index,
                                        scene_model(inputs.at("sceneList"))),
         row.at("sceneModules"));
    same(web_cache::build_search_corpus(ctx, evaluation, sample.partition.index), row.at("corpus"));

    const Correspondence none;
    same(web_cache::encode(
             take(web_cache::build_program_domain_view(ctx, {evaluation, sample.graph, none}))),
         row.at("program").at("bare"));
    auto linked = correspondence;
    for (std::size_t i = 0; i < linked.program_domains.size(); ++i)
        linked.program_domains[i].program_domain_id =
            str(row.at("linked").at("programDomains").at(i), "programDomainId");
    const auto review = review::build_review(ctx);
    LAPILLI_CHECK(review.has_value());
    const auto tasks = knowledge_graph(inputs.at("nodes"), inputs.at("edges"), row.at("tasks"));
    same(web_cache::encode(take(web_cache::build_program_domain_view(
             ctx, {evaluation, sample.graph, linked, &*review, &tasks}))),
         row.at("program").at("full"));

    same(take(web_cache::build_entrypoint_view(ctx)), row.at("entrypoints").at(0));
    auto scenes = inspection(inputs.at("scenes"));
    for (auto& scene : scenes.scenes) {
        if (scene.reached_code_symbol_ids.empty()) continue;
        scene.reached_code_symbol_ids = strings(row, "reached");
        if (scene.id == "cart" && scene.reached_code_symbol_ids.size() > 1)
            scene.reached_code_symbol_ids.resize(1);
    }
    const auto state = knowledge_graph(inputs.at("nodes"), inputs.at("edges"));
    const auto screens = screen_graph(inputs.at("screens"));
    same(take(web_cache::build_entrypoint_view(ctx, {.project_id = "shop",
                                                     .screens = &screens,
                                                     .knowledge_state = &state,
                                                     .scene_inspection = &scenes})),
         row.at("entrypoints").at(1));
}

Correspondence check_correspondence(const Json& inputs) {
    const Scratch scratch;
    const auto& expected = inputs.at("correspondence");
    const auto graph = knowledge_graph(inputs.at("nodes"), inputs.at("edges"));
    auto query = take(web_cache::prepare_domain_correspondence(scratch.file("cache"), graph));
    same(web_cache::encode(query), expected.at("value"));
    LAPILLI_CHECK_EQ(
        lapilli::fs::read_file_or_throw(
            lapilli::fs::from_utf8(scratch.file("cache/web/domain-correspondence.json")),
            lapilli::unlimited),
        str(expected, "file"));
    return query;
}

void check_knowledge_views(const Json& inputs, const Correspondence& correspondence) {
    const auto graph = knowledge_graph(inputs.at("nodes"), inputs.at("edges"));
    const auto scenes = inspection(inputs.at("scenes"));
    const auto screens = screen_graph(inputs.at("screens"));
    std::vector<std::string> files;
    for (const auto& screen : screens.screens) files.push_back(screen.file);
    const auto& business = inputs.at("business");
    same(web_cache::encode(web_cache::build_business_domain_view(
             graph, correspondence, scenes, spec_clauses(inputs.at("clauses")), files)),
         business.at(0));
    same(web_cache::encode(
             web_cache::build_business_domain_view(graph, correspondence, scenes, {}, {})),
         business.at(1));
    same(web_cache::build_scene_view(scenes, screens, correspondence), inputs.at("scene"));
}

void check_units(const Json& input) {
    std::vector<AnchorId> implementors;
    for (const auto& id : strings(input, "implementors")) implementors.push_back({id});
    std::vector<domains::UnitGraphNode> nodes;
    for (const auto& row : input.at("nodes")) {
        const auto text = [&](std::string_view key) {
            return std::string_view{row.at(key).get_ref<const std::string&>()};
        };
        nodes.push_back({text("id"), text("group"),
                         row.at("color").is_null() ? std::nullopt : std::optional{text("color")},
                         text("name")});
    }
    std::vector<domains::UnitGraphEdge> edges;
    for (const auto& row : input.at("edges"))
        edges.push_back({row.at("from").get_ref<const std::string&>(),
                         row.at("to").get_ref<const std::string&>()});
    for (const auto& row : input.at("limits")) {
        auto result = domains::aggregate_domain_units(implementors, nodes, edges,
                                                      row.at("maxUnits").get<std::size_t>());
        js::order_keys(result);
        same(result, row.at("result"));
    }
}

void check_search(const Json& search) {
    const auto& corpus = search.at("corpus");
    for (const auto& row : search.at("searches")) {
        auto prompts = Json::array();
        const domains::LLMClient llm =
            [&](std::string_view prompt) -> Expected<std::string, domains::DomainDiagnostic> {
            const auto& reply = row.at("replies").at(prompts.size());
            prompts.push_back(prompt);
            if (reply.is_null())
                return Unexpected{
                    domains::DomainDiagnostic{domains::DomainError::CompletionFailed, "offline"}};
            return reply.get<std::string>();
        };
        same(web_cache::search_corpus(corpus, str(row, "query"), llm), row.at("result"));
        same(prompts, row.at("prompts"));
    }
    for (const auto& row : search.at("filters")) {
        const auto& limit = row.at("limit");
        auto refs = Json::array();
        for (const auto* entry : web_cache::prefilter(
                 corpus.at("entries"), strings(row, "keywords"), strings(row, "kinds"),
                 limit.is_null() ? web_cache::kPrefilterLimit : limit.get<std::size_t>()))
            refs.push_back(entry->at("ref"));
        same(refs, row.at("refs"));
    }
}

constexpr auto kViews = "The views of a prepared cache match Node byte for byte";
LAPILLI_TEST(kViews) {
    const auto inputs = golden("views.json");
    const auto correspondence = check_correspondence(inputs);
    check_knowledge_views(inputs, correspondence);
    for (const auto& row : inputs.at("samples")) check_sample(row, inputs, correspondence);
}
constexpr auto kUnits = "Domains with too many units keep the largest ones as in Node";
LAPILLI_TEST(kUnits) { check_units(golden("views.json").at("units")); }
constexpr auto kSearch = "A corpus search sends the prompts of Node and ranks as it does";
LAPILLI_TEST(kSearch) { check_search(golden("views.json").at("search")); }
} // namespace
} // namespace anatomia::tests::web_cache
