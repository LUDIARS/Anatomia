// Every structure lens over the two recorded analyses and one written in memory.
#include "context/load_context.hpp"
#include "dynamic/inject_cpp.hpp"
#include "dynamic/json.hpp"
#include "entrypoints/coloring.hpp"
#include "entrypoints/config.hpp"
#include "entrypoints/context.hpp"
#include "entrypoints/derive.hpp"
#include "entrypoints/detect.hpp"
#include "entrypoints/json.hpp"
#include "frameworks/unity/lifecycle.hpp"
#include "fs/checkout.hpp"
#include "modules/evaluate.hpp"
#include "modules/json.hpp"
#include "patterns/detect.hpp"
#include "patterns/json.hpp"
#include "screens/detect.hpp"
#include "screens/json.hpp"
#include "supply/metrics.hpp"
#include "web/export/document.hpp"
#include "web/export/entrypoint_vis.hpp"
#include "web/export/export.hpp"

#include <algorithm>
#include <iostream>

namespace anatomia::web {
namespace {
using entrypoints::EntryPointColoring;
using entrypoints::EntryPointGraph;
using entrypoints::EntryPointManifest;
using fs::test::Checkout;

Json fixture(const std::string& name) {
    return lapilli::json::parse(lapilli::fs::read_file_or_throw(
        lapilli::fs::from_utf8("native/tests/golden/07/" + name + ".json"), 1U << 24));
}

core::AnalysisContext context(const std::string& name) {
    auto loaded = tests::context::load_context("native/tests/golden/context/" + name + ".json");
    LAPILLI_CHECK(loaded);
    return std::move(*loaded);
}

// The byte comparison includes the key order, which the JSON output of the commands repeats.
void compare(std::string_view item, const Json& actual, const Json& expected) {
    constexpr std::size_t kShown = 200;
    const auto native = lapilli::json::stringify(actual);
    const auto node = lapilli::json::stringify(expected);
    if (native == node) return;
    const auto at =
        static_cast<std::size_t>(std::ranges::mismatch(native, node).in1 - native.begin());
    const auto start = at - std::min<std::size_t>(at, 60);
    std::cerr << item << "\n  native " << native.substr(start, kShown) << "\n  node   "
              << node.substr(start, kShown) << '\n';
    throw lapilli::test::Failure(std::string{item} + " differs from Node");
}

template <class T, class E>
T must(Expected<T, E> result) {
    LAPILLI_CHECK(result);
    return std::move(*result);
}

Json map_json(const lapilli::OrderedMap<AnchorId, std::string>& names) {
    auto rows = Json::array();
    for (const auto& [anchor, name] : names) rows.push_back({anchor.value, name});
    return rows;
}

Json coloring_json(const EntryPointColoring& coloring) {
    return {{"owner", map_json(coloring.owner)},
            {"programDomain", map_json(coloring.program_domain)}};
}

Json metrics_json(const core::AnalysisContext& ctx) {
    supply::DomainMembership membership;
    if (ctx.domains)
        for (const auto& domain : *ctx.domains) membership.set(domain.domain, domain.implementors);
    auto rows = Json::array();
    for (const auto& row : must(supply::compute_metrics(ctx.graph, membership)))
        rows.push_back({{"anchor", row.anchor.value},
                        {"domainOverlap", row.domain_overlap},
                        {"sharedStateFanIn", row.shared_state_fan_in},
                        {"crossDomainDepth", row.cross_domain_depth},
                        {"cyclomatic", row.cyclomatic},
                        {"fanIn", row.fan_in},
                        {"fanOut", row.fan_out},
                        {"coupling", row.coupling}});
    return rows;
}

Json nearest_json(const core::AnalysisContext& ctx, const EntryPointGraph& graph) {
    auto rows = Json::array();
    for (const auto& node : graph.nodes) {
        for (const int limit : {3, 1, -1}) {
            auto found = Json::array();
            for (const auto& entry :
                 must(entrypoints::nearest_entries_for(ctx, AnchorId{node.anchor}, limit))) {
                found.push_back({{"entryId", entry.entry_id},
                                 {"classes", entry.classes},
                                 {"name", entry.name},
                                 {"path", entry.path},
                                 {"distance", entry.distance}});
            }
            rows.push_back(
                {{"anchor", node.anchor}, {"limit", limit}, {"result", std::move(found)}});
        }
    }
    return rows;
}

EntryPointGraph derive(const core::AnalysisContext& ctx, const EntryPointManifest& manifest,
                       const EntryPointColoring& coloring) {
    return must(
        entrypoints::derive_entry_point_graph({"local", "local", ctx, manifest, &coloring}));
}

constexpr auto kLenses = "screens, patterns, lifecycle, modules, metrics and entry-point graphs";
LAPILLI_TEST(kLenses) {
    for (const std::string name : {"market", "recovery"}) {
        const auto golden = fixture("structure-" + name);
        const auto partitions = fixture("modules-" + name);
        const auto ctx = context(name);
        const Checkout checkout;
        compare("screens", screens::graph_json(must(screens::detect_screens(ctx))),
                golden.at("screens"));
        compare("patterns", patterns::patterns_json(must(patterns::detect_access_patterns(ctx))),
                golden.at("patterns"));
        const auto lifecycle = frameworks::unity::resolve_unity_lifecycle_functions(
            {ctx.files, ctx.functions, ctx.project_profile ? &*ctx.project_profile : nullptr});
        LAPILLI_CHECK_EQ(lifecycle.size(), golden.at("lifecycle").size());
        for (const auto& [key, granularity] :
             {std::pair{"dir", modules::ModuleGranularity::Dir},
              std::pair{"class", modules::ModuleGranularity::Class}})
            compare(key,
                    modules::evaluation_json(must(modules::evaluate_modules_from_graph(
                                                      ctx.graph, ctx.functions, granularity))
                                                 .evaluation),
                    partitions.at(key));
        compare("metrics", metrics_json(ctx), golden.at("metrics"));

        const auto manifest = must(entrypoints::detect_entry_points(ctx));
        compare("manifest", entrypoints::manifest_json(manifest), golden.at("manifest"));
        const auto coloring = entrypoints::build_coloring(ctx);
        compare("coloring", coloring_json(coloring), golden.at("coloring"));
        compare("graph", entrypoints::graph_json(derive(ctx, manifest, coloring)),
                golden.at("graph"));

        const Json rule = {{"namePattern", ".+"}, {"class", "explicit"}};
        const Json raw = {{"include", Json::array({rule})}, {"traversal", {{"maxDepth", 1}}}};
        const auto roots = must(entrypoints::normalize_entry_point_config(raw));
        const auto all =
            must(entrypoints::detect_entry_points(ctx, {.screens = nullptr, .config = &roots}));
        compare("explicit", entrypoints::manifest_json(all), golden.at("explicit"));
        const auto rooted = derive(ctx, all, coloring);
        compare("rooted", entrypoints::graph_json(rooted), golden.at("rooted"));
        compare("rootedView", detail::graph_payload(build_entry_point_vis_data(rooted, name)),
                golden.at("rootedView"));
        checkout.tree.write("native/tests/fixtures/" + name + "/.anatomia/entrypoints.json",
                            raw.dump());
        compare("nearest", nearest_json(ctx, rooted), golden.at("nearest"));
    }
}

LAPILLI_TEST("exported documents hold both projections of the analysis graph") {
    using Mode = ExportOptions::Mode;
    for (const std::string name : {"market", "recovery"}) {
        const auto graph = fixture("export-graph-" + name);
        const auto entries = fixture("export-entrypoints-" + name);
        const auto ctx = context(name);
        const auto title = graph.at("title").get<std::string>();
        const Checkout checkout;
        const auto view = must(build_vis_data(ctx, title));
        compare("graph view", detail::graph_payload(view), graph.at("view"));
        LAPILLI_CHECK_EQ(must(export_graph_html(ctx, {.title = title, .mode = Mode::Graph})),
                         graph.at("html").get<std::string>());
        LAPILLI_CHECK_EQ(must(export_graph_html(ctx, {.title = title, .mode = Mode::Entrypoints})),
                         entries.at("html").get<std::string>());
    }
}

std::vector<FunctionNode> functions_of(const Json& rows) {
    std::vector<FunctionNode> out;
    for (const auto& row : rows) {
        const auto& range = row.at("sourceRange");
        FunctionNode fn;
        fn.name = row.at("name").get<std::string>();
        fn.id = AnchorId{row.at("id").get<std::string>()};
        fn.source_range.file_path = range.at("filePath").get<std::string>();
        fn.source_range.start.line = range.at("start").at("line").get<std::size_t>();
        fn.source_range.end.line = range.at("end").at("line").get<std::size_t>();
        out.push_back(std::move(fn));
    }
    return out;
}

std::vector<domains::DetectionResult> domains_of(const Json& rows) {
    std::vector<domains::DetectionResult> out;
    for (const auto& row : rows) {
        auto& domain = out.emplace_back();
        domain.domain = row.at("domain").get<std::string>();
        if (row.contains("role")) domain.role = domains::DomainRole::Policy;
        for (const auto& anchor : row.at("implementors"))
            domain.implementors.push_back({anchor.get<std::string>()});
    }
    return out;
}

template <class File>
std::vector<File> files_of(const Json& rows) {
    std::vector<File> out;
    for (const auto& row : rows)
        out.push_back({row.at("path").get<std::string>(), row.at("text").get<std::string>()});
    return out;
}

Json loop_json(const std::vector<dynamic::MainLoopCandidate>& candidates) {
    auto rows = Json::array();
    for (const auto& item : candidates)
        rows.push_back(
            {{"filePath", item.file_path},
             {"frameBeginLine", item.frame_begin_line},
             {"frameEndLine", item.frame_end_line},
             {"name", item.name},
             {"anchorId", item.anchor_id.value},
             {"precision", item.precision == dynamic::MainLoopCandidate::Precision::Function
                               ? "function"
                               : "loop-body"}});
    return {{"candidates", std::move(rows)},
            {"patches", dynamic::patches_json(dynamic::generate_frame_marker_patches(candidates))}};
}

LAPILLI_TEST("scans of sources in memory") {
    const auto golden = fixture("scan");
    const auto repo = golden.at("repoPath").get<std::string>();
    const auto functions = functions_of(golden.at("functions"));
    const auto domains = domains_of(golden.at("domains"));
    const auto screens = must(screens::scan_for_screens(
        files_of<screens::ScanFile>(golden.at("files")), functions, domains, repo));
    compare("screens", screens::graph_json(screens), golden.at("screens"));

    patterns::ScanOptions options;
    auto& fan_out = options.class_fan_out.emplace();
    for (const auto& row : golden.at("classFanOut")) {
        const auto& fan = row.at(1);
        fan_out.set(row.at(0).get<std::string>(),
                    {fan.at("distinctCallees").get<std::size_t>(),
                     fan.at("calleeDomains").get<std::size_t>(),
                     fan.at("callerDomains").get<std::vector<std::string>>(),
                     fan.at("file").get<std::string>(), fan.at("line").get<std::size_t>()});
    }
    compare(
        "patterns",
        patterns::patterns_json(must(patterns::scan_for_patterns(
            files_of<patterns::ScanFile>(golden.at("files")), functions, domains, repo, options))),
        golden.at("patterns"));

    const auto config = must(entrypoints::normalize_entry_point_config(
        {{"include", Json::array({{{"namePattern", "^handle$"}, {"pathGlob", "*.ts"}}})},
         {"exclude", Json::array({{{"symbol", "Game.cs#Go"}}})}}));
    const entrypoints::SymbolIndex symbols{repo, functions};
    lapilli::OrderedMap<std::string, std::string> sources;
    auto groups = Json::array();
    for (const auto& file : files_of<screens::ScanFile>(golden.at("files"))) {
        sources.set(file.path.substr(repo.size() + 1), file.text);
        groups.push_back(group_for(file.path, repo));
    }
    compare("groups", groups, golden.at("groups"));
    const std::vector<FileNode> none;
    compare("manifest",
            entrypoints::manifest_json(must(entrypoints::build_entry_point_manifest(
                {repo, config, symbols, sources, none, screens}))),
            golden.at("manifest"));
    compare("default loop", loop_json(dynamic::detect_main_loop_candidates(functions)),
            golden.at("loops").at(0));
    compare("hinted loop", loop_json(dynamic::detect_main_loop_candidates(functions, "run")),
            golden.at("loops").at(1));
}
} // namespace
} // namespace anatomia::web
