// @spec エントリーポイント起点の製品トレース
#include "cli/common_args.hpp"
#include "core/analyze.hpp"
#include "entrypoints/coloring.hpp"
#include "entrypoints/derive.hpp"
#include "entrypoints/detect.hpp"
#include "entrypoints/entrypoints_cli.hpp"
#include "entrypoints/json.hpp"
#include "entrypoints/names.hpp"
#include "frameworks/scan_text.hpp"
#include "knowledge/application/manager_port.hpp"
#include "knowledge/application/service.hpp"
#include "knowledge/canonical_json.hpp"
#include "knowledge/manifest.hpp"
#include "project/manager.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <utility>

namespace anatomia::cli {
namespace {
using entrypoints::EntryPointGraph;
using entrypoints::EntryPointNode;
using entrypoints::EntryPointSummary;
using Lines = std::vector<std::string>;

// The graph with its freshness. A live derivation is never stale.
struct EntryPointView {
    EntryPointGraph graph;
    bool stale = false;
    std::vector<std::string> stale_reasons;
    // Node prints the saved manifest with the canonical key order of its file.
    std::optional<Json> saved;
};

// Either a view or the hint that no graph has been derived yet.
struct Loaded {
    std::optional<EntryPointView> view;
    std::string hint;
};

Json saved_json(const Json& manifest) {
    return {{"schemaVersion", EntryPointGraph::kSchemaVersion},
            {"projectId", manifest.at("projectId")},
            {"sourceRevision", manifest.at("sourceRevision")},
            {"definitionFingerprint", manifest.at("definitionFingerprint")},
            {"entries", manifest.at("entries")},
            {"nodes", manifest.at("graphNodes")},
            {"edges", manifest.at("graphEdges")},
            {"unrooted", manifest.at("unrooted")},
            {"diagnostics", manifest.at("diagnostics")}};
}

Expected<Loaded, Error> load_saved(const std::string& requested) {
    auto loaded = project::ProjectManager::load();
    if (!loaded) return Unexpected{Error{loaded.error().message}};
    const auto manager = std::make_shared<project::ProjectManager>(std::move(*loaded));
    const auto id = manager->resolve_id(requested);
    if (!id) return Unexpected{Error{id.error().message}};
    auto port = knowledge::knowledge_port_from_manager(manager, *id);
    if (!port) return Unexpected{Error{port.error().message}};
    auto service = knowledge::KnowledgeApplicationService::create(std::move(*port));
    if (!service) return Unexpected{Error{service.error().message}};
    const auto inspection = service->entrypoints().query();
    if (!inspection) return Unexpected{Error{inspection.error().message}};
    if (!inspection->manifest)
        return Loaded{{},
                      "entry-point graph not derived for \"" + *id +
                          "\" — run: anatomia project analyze " + *id};
    const auto text =
        knowledge::canonical_json(knowledge::detail::entry_manifest_json(*inspection->manifest));
    if (!text) return Unexpected{Error{text.error().message}};
    return Loaded{
        EntryPointView{*inspection->manifest->graph, inspection->stale, inspection->stale_reasons,
                       saved_json(knowledge::detail::manifest_json(*text))},
        {}};
}

Expected<Loaded, Error> derive_live(const std::string& repo) {
    const auto context = core::analyze(repo);
    if (!context) return Unexpected{Error{context.error().message}};
    const auto manifest = entrypoints::detect_entry_points(*context);
    if (!manifest) return Unexpected{Error{manifest.error().message}};
    const auto coloring = entrypoints::build_coloring(*context);
    auto graph =
        entrypoints::derive_entry_point_graph({"local", "local", *context, *manifest, &coloring});
    if (!graph) return Unexpected{Error{graph.error().message}};
    return Loaded{EntryPointView{std::move(*graph), false, {}, {}}, {}};
}

std::string classes_text(const EntryPointSummary& entry) {
    std::vector<std::string> names;
    for (const auto kind : entry.classes) names.emplace_back(entrypoints::detail::class_name(kind));
    return "[" + lapilli::text::js_join(names, ",") + "]";
}

std::string symbol_text(const EntryPointSummary& entry) {
    return classes_text(entry) + " " + entry.symbol.name + " (" + entry.symbol.path + ":" +
           std::to_string(entry.symbol.line) + ")";
}

std::string reach_text(const EntryPointSummary& entry) {
    return "reached " + std::to_string(entry.reached) + " / depth " +
           std::to_string(entry.max_distance) + " / frontier " +
           std::to_string(entry.frontier_count);
}

std::string tree_row(const EntryPointNode& node, const std::string& entry) {
    constexpr std::size_t kMaxDots = 8;
    const auto distance = node.distance.get_copy(entry).value_or(0);
    std::string row = "  ";
    for (std::size_t i = 0; i < std::min(distance, kMaxDots); ++i) row += "·";
    row += "+" + std::to_string(distance) + " " + node.name + " (" + node.path + ")";
    if (const auto* via = node.via.get(entry); via && !via->empty()) row += "  via " + *via;
    std::string colors = node.owner.value_or("");
    const auto program = node.program_domain.value_or("");
    if (!colors.empty() && !program.empty()) colors += " / ";
    colors += program;
    if (!colors.empty()) row += "  [" + colors + "]";
    if (!node.frontier.empty()) row += "  frontier " + std::to_string(node.frontier.size());
    return row;
}

// The reach tree of one entry, resolved by anchor or by symbol name.
Lines format_entry_tree(const EntryPointGraph& graph, const std::string& ref) {
    const auto entry = std::ranges::find_if(graph.entries, [&](const auto& candidate) {
        return candidate.id == ref || candidate.symbol.name == ref;
    });
    if (entry == graph.entries.end()) return {"no entry matches \"" + ref + "\""};
    std::vector<const EntryPointNode*> rows;
    for (const auto& node : graph.nodes)
        if (std::ranges::contains(node.reached_from, entry->id)) rows.push_back(&node);
    std::ranges::stable_sort(rows, [&](const auto* left, const auto* right) {
        const auto near = left->distance.get_copy(entry->id).value_or(0);
        const auto far = right->distance.get_copy(entry->id).value_or(0);
        if (near != far) return near < far;
        const auto path = frameworks::scan::compare(left->path, right->path);
        if (path != 0) return path < 0;
        return frameworks::scan::compare(left->name, right->name) < 0;
    });
    Lines lines{"入口 " + symbol_text(*entry), "  " + reach_text(*entry)};
    for (const auto* node : rows) lines.push_back(tree_row(*node, entry->id));
    return lines;
}

Lines format_unrooted(const EntryPointGraph& graph) {
    if (graph.unrooted.empty()) return {"未到達シンボル: なし"};
    Lines lines{"未到達シンボル: " + std::to_string(graph.unrooted.size())};
    for (const auto& symbol : graph.unrooted)
        lines.push_back("  " + symbol.name + " (" + symbol.path + ")");
    return lines;
}

Lines format_frontier(const EntryPointGraph& graph) {
    Lines rows;
    for (const auto& node : graph.nodes) {
        for (const auto& drop : node.frontier) {
            auto row = "  " + node.name + " (" + node.path + ") → " + drop.callee_name;
            if (drop.receiver_type && !drop.receiver_type->empty())
                row += " on " + *drop.receiver_type;
            row.append("  [").append(entrypoints::detail::reason_name(drop.reason)).append("]");
            rows.push_back(std::move(row));
        }
    }
    if (rows.empty()) return {"追跡断絶点: なし"};
    rows.insert(rows.begin(), "追跡断絶点: " + std::to_string(rows.size()));
    return rows;
}

Result render(const EntryPointView& view, const CommonArgs& options) {
    const auto& graph = view.graph;
    if (options.json) {
        auto body = view.saved ? *view.saved : entrypoints::graph_json(graph);
        body["stale"] = view.stale;
        body["staleReasons"] = view.stale_reasons;
        return json_output(body);
    }
    Lines lines;
    if (view.stale) lines.push_back("STALE: " + lapilli::text::js_join(view.stale_reasons, ", "));
    Lines body;
    if (options.entry_ref && !options.entry_ref->empty())
        body = format_entry_tree(graph, *options.entry_ref);
    else if (options.unrooted)
        body = format_unrooted(graph);
    else if (options.frontier)
        body = format_frontier(graph);
    else
        body = format_entry_point_graph(graph);
    std::ranges::move(body, std::back_inserter(lines));
    return Output{lapilli::text::js_join(lines, "\n")};
}
} // namespace

std::vector<std::string> format_entry_point_graph(const EntryPointGraph& graph) {
    Lines lines{"入口: " + std::to_string(graph.entries.size()) + " entries — " +
                std::to_string(graph.nodes.size()) + " reached, " +
                std::to_string(graph.unrooted.size()) + " unrooted"};
    for (const auto& entry : graph.entries) {
        auto row = "  " + symbol_text(entry) + "  " + reach_text(entry);
        const auto& business = entry.activates_domains.business;
        if (!business.empty()) row += "  domains: " + lapilli::text::js_join(business, ", ");
        lines.push_back(std::move(row));
    }
    for (const auto& item : graph.diagnostics) {
        const auto kind = entrypoints::detail::kDiagnostics.at(static_cast<std::size_t>(item.kind));
        lines.push_back("  ! " + std::string{kind} + ": " + item.message);
    }
    return lines;
}

Result run_entry_points(Arguments args) {
    const auto options = parse_common("entrypoints", args);
    if (!options) return Unexpected{options.error()};
    return observed("entrypoints", {}, options->repo, options->project, [&]() -> Result {
        // This is a lens and not a gate: every failure is reported with exit status 0.
        const auto loaded = options->project && !options->project->empty()
                                ? load_saved(*options->project)
                                : derive_live(options->repo);
        if (!loaded) return Output{"entrypoints unavailable: " + loaded.error().message};
        if (!loaded->view) return Output{loaded->hint};
        return render(*loaded->view, *options);
    });
}

Result cmd_entrypoints(Arguments args) { return run_entry_points(args); }

} // namespace anatomia::cli
