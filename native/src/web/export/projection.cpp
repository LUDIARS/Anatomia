#include "web/export/projection.hpp"

#include "core/analyze.hpp"
#include "domains/core/assignment.hpp"
#include "frameworks/scan_text.hpp"
#include "frameworks/unity/lifecycle.hpp"
#include "graph/view_projection.hpp"
#include "project/detect_profile.hpp"
#include "web/export/document.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <tuple>
#include <utility>

namespace anatomia::web::detail {
namespace {
namespace unity = frameworks::unity;
using Metrics = std::map<AnchorId, const supply::NodeMetrics*>;
using Lifecycle = lapilli::OrderedMap<AnchorId, unity::UnityLifecycleMatch>;
constexpr auto kGrey = "#8b949e";

// Facts by anchor which both projections read.
struct Facts {
    const core::AnalysisContext& ctx;
    const VisBuildOptions& options;
    Metrics metrics;
    std::map<AnchorId, std::string> domains;
    std::set<AnchorId> methods;
    Lifecycle lifecycle;
};

struct Grouping {
    std::vector<std::string> by_node;
    std::vector<std::string> groups;
    ColorMap colors;
};

// The fields of a node which depend on the projection. The rest is shared styling.
struct NodeText {
    std::string id;
    std::vector<std::string> details;
    std::string group;
    bool lifecycle = false;
};

std::string kind_name(NodeKind kind) {
    constexpr std::array<std::string_view, 5> kNames{"function", "method", "class", "module",
                                                     "file"};
    return std::string{kNames.at(static_cast<std::size_t>(kind))};
}

std::string count(std::string_view label, std::size_t value) {
    return std::string{label} + ": " + std::to_string(value);
}

std::string border_for(double coupling) {
    constexpr double kHigh = 10;
    constexpr double kMedium = 4;
    if (coupling >= kHigh) return "#da3633";
    return coupling >= kMedium ? "#d29922" : "#238636";
}

Facts gather(const core::AnalysisContext& ctx, std::span<const supply::NodeMetrics> metrics,
             const VisBuildOptions& options) {
    Facts facts{ctx, options, {}, {}, {}, {}};
    for (const auto& metric : metrics) facts.metrics[metric.anchor] = &metric;
    if (ctx.domains) {
        for (const auto& domain : *ctx.domains)
            for (const auto& anchor : domain.implementors)
                facts.domains.emplace(anchor, domain.domain);
    }
    // The last function wins when anchors collide, as in a JS Map.
    for (const auto& fn : ctx.functions) {
        if (!fn.id || fn.id->value.empty()) continue;
        if (fn.enclosing_type && !fn.enclosing_type->empty())
            facts.methods.insert(*fn.id);
        else
            facts.methods.erase(*fn.id);
    }
    facts.lifecycle = unity::resolve_unity_lifecycle_functions(
        {ctx.files, ctx.functions, ctx.project_profile ? &*ctx.project_profile : nullptr});
    return facts;
}

template <class Nodes>
Grouping group_nodes(const Facts& facts, const Nodes& nodes) {
    Grouping out;
    std::set<std::string, lapilli::text::JsLess> names;
    const auto& repo = facts.ctx.repo_path;
    for (const auto& node : nodes) {
        const auto& file = node.source_range.file_path;
        std::optional<std::string> group;
        if (facts.options.module_resolver)
            group =
                facts.options.module_resolver(frameworks::scan::relative(repo, file), node.name);
        out.by_node.push_back(group ? std::move(*group) : group_for(file, repo));
        names.insert(out.by_node.back());
    }
    out.groups.assign(names.begin(), names.end());
    out.colors = build_group_color_map(out.groups);
    return out;
}

VisNode style_node(NodeText text, const ColorMap& colors, VisNodeMeta meta) {
    // Node drops empty lines with filter(Boolean).
    std::erase_if(text.details, [](const auto& line) { return line.empty(); });
    const auto fill = colors.get_copy(text.group).value_or(kGrey);
    const auto border = text.lifecycle ? "#d2a8ff" : border_for(meta.coupling);
    const auto size = size_for_cyclomatic(meta.cyclomatic);
    auto label = meta.name;
    return {std::move(text.id),
            std::move(label),
            lapilli::text::js_join(text.details, "\n"),
            std::move(text.group),
            {fill, border, {"#ffffff", "#58a6ff"}},
            size,
            {"#e1e4e8", 10},
            std::move(meta)};
}

VisEdge style_edge(std::string from, std::string to, EdgeKind kind, std::size_t members) {
    constexpr double kMaxWidth = 5;
    const auto name = edge_name(kind);
    const bool several = members > 1;
    VisEdge out;
    out.from = std::move(from);
    out.to = std::move(to);
    out.label = several ? name + " ×" + std::to_string(members) : name;
    out.arrows = "to";
    out.font = {8, "#6e7681", 0};
    out.color = {edge_colors.get_copy(name).value_or(kGrey), 0.55};
    out.width = std::min(kMaxWidth, 1 + std::log2(static_cast<double>(members)));
    if (several) out.member_edge_count = members;
    return out;
}

VisNode function_node(const Facts& facts, const CodeNode& node, const std::string& group,
                      const ColorMap& colors) {
    const auto metric = facts.metrics.find(node.id);
    const supply::NodeMetrics none{.anchor = node.id, .cyclomatic = 1};
    const auto& values = metric == facts.metrics.end() ? none : *metric->second;
    const auto* event = facts.lifecycle.get(node.id);
    const auto domain = facts.domains.find(node.id);
    VisNodeMeta meta;
    meta.name = node.name;
    meta.kind = facts.methods.contains(node.id) ? "method" : kind_name(node.kind);
    meta.file = frameworks::scan::relative(facts.ctx.repo_path, node.source_range.file_path);
    meta.line = node.source_range.start.line;
    meta.domain =
        domain == facts.domains.end() ? std::string{domains::kUnassignedDomain} : domain->second;
    meta.coupling = static_cast<double>(values.coupling);
    meta.cyclomatic = static_cast<double>(values.cyclomatic);
    meta.fan_in = values.fan_in;
    meta.fan_out = values.fan_out;
    meta.domain_overlap = values.domain_overlap;
    meta.cross_domain_depth = values.cross_domain_depth;
    meta.member_anchors = {node.id.value};
    meta.member_count = 1;
    std::string phase;
    if (event) {
        phase = unity::phase_name(event->phase);
        meta.lifecycle = event->event;
        meta.lifecycle_phase = phase;
        meta.lifecycle_events = {event->event};
    }
    NodeText text{node.id.value,
                  {node.name, meta.file + ":" + std::to_string(meta.line), "kind: " + meta.kind,
                   event ? "lifecycle: Unity/" + phase : "", count("coupling", values.coupling),
                   count("cyclomatic", values.cyclomatic), count("fan-in", values.fan_in),
                   count("fan-out", values.fan_out), "domain: " + meta.domain},
                  group,
                  event != nullptr};
    return style_node(std::move(text), colors, std::move(meta));
}

// Edge counts between owners, including every member edge that a class edge stands for.
struct Fans {
    std::map<std::string, std::size_t> in;
    std::map<std::string, std::size_t> out;
};

VisNode class_node(const Facts& facts, const graph::ClassViewNode& node, const std::string& group,
                   const ColorMap& colors, Fans& fans) {
    VisNodeMeta meta;
    std::size_t cyclomatic = 0;
    lapilli::OrderedSet<std::string> owners;
    for (const auto& anchor : node.member_anchors) {
        meta.member_anchors.push_back(anchor.value);
        if (const auto metric = facts.metrics.find(anchor); metric != facts.metrics.end())
            cyclomatic += metric->second->cyclomatic;
        if (const auto domain = facts.domains.find(anchor);
            domain != facts.domains.end() && !domain->second.empty())
            owners.add(domain->second);
        if (const auto* event = facts.lifecycle.get(anchor))
            meta.lifecycle_events.push_back(event->event);
    }
    std::ranges::sort(meta.lifecycle_events, lapilli::text::JsLess{});
    const auto domains = owners.values();
    meta.name = node.name;
    meta.kind = kind_name(node.kind);
    meta.file = frameworks::scan::relative(facts.ctx.repo_path, node.source_range.file_path);
    meta.line = node.source_range.start.line;
    meta.domain = domains.empty() ? std::string{domains::kUnassignedDomain} : domains.front();
    meta.fan_in = fans.in[node.id];
    meta.fan_out = fans.out[node.id];
    const auto coupling = meta.fan_in + meta.fan_out;
    meta.coupling = static_cast<double>(coupling);
    meta.cyclomatic = static_cast<double>(std::max<std::size_t>(1, cyclomatic));
    meta.domain_overlap = domains.empty() ? 0 : domains.size() - 1;
    meta.member_count = meta.member_anchors.size();
    const bool lifecycle = !meta.lifecycle_events.empty();
    if (lifecycle) meta.lifecycle = "Unity lifecycle";
    NodeText text{
        node.id,
        {node.name, meta.file + ":" + std::to_string(meta.line), "kind: " + meta.kind,
         count("members", meta.member_count), count("coupling", coupling),
         count("fan-in", meta.fan_in), count("fan-out", meta.fan_out),
         lifecycle ? "Unity lifecycle: " + lapilli::text::js_join(meta.lifecycle_events, ", ") : "",
         "domain: " + (domains.empty() ? meta.domain : lapilli::text::js_join(domains, ", "))},
        group,
        lifecycle};
    return style_node(std::move(text), colors, std::move(meta));
}

void finish(VisGraphView& view, const Facts& facts, Grouping grouping, const std::string& title,
            project::GraphViewMode mode) {
    view.groups = std::move(grouping.groups);
    view.group_colors = std::move(grouping.colors);
    for (const auto& group : view.groups)
        view.legend.push_back({group, view.group_colors.get_copy(group).value_or(kGrey)});
    const auto& unresolved = facts.ctx.graph.raw().unresolved;
    view.summary = {title,
                    facts.ctx.files.size(),
                    facts.ctx.functions.size(),
                    view.nodes.size(),
                    view.edges.size(),
                    view.groups.size(),
                    unresolved ? unresolved->size() : 0,
                    mode};
}

// The outgoing edges of every node, once per source, target and kind.
std::vector<Edge> distinct_edges(const core::AnalysisContext& ctx,
                                 std::span<const CodeNode> nodes) {
    std::vector<Edge> out;
    std::set<std::tuple<std::string, std::string, EdgeKind>> seen;
    for (const auto& node : nodes) {
        for (const auto& edge : ctx.graph.edges_from(node.id))
            if (seen.emplace(edge.from.value, edge.to.value, edge.kind).second) out.push_back(edge);
    }
    return out;
}

void fill_functions(VisGraphView& view, const Facts& facts, std::span<const CodeNode> nodes,
                    std::span<const Edge> edges, const std::string& title) {
    auto grouping = group_nodes(facts, nodes);
    for (std::size_t i = 0; i < nodes.size(); ++i)
        view.nodes.push_back(
            function_node(facts, nodes[i], grouping.by_node.at(i), grouping.colors));
    for (const auto& edge : edges)
        view.edges.push_back(style_edge(edge.from.value, edge.to.value, edge.kind, 1));
    finish(view, facts, std::move(grouping), title, project::GraphViewMode::Function);
}

Expected<VisGraphView, ExportError> class_view(const Facts& facts, std::span<const Edge> edges,
                                               const std::string& title) {
    const auto& ctx = facts.ctx;
    const auto projection =
        graph::project_class_view(ctx.repo_path, ctx.files, ctx.functions, edges);
    if (!projection) return Unexpected{ExportError::Graph};
    auto grouping = group_nodes(facts, projection->nodes);
    Fans fans;
    VisGraphView view;
    for (const auto& edge : projection->edges) {
        fans.out[edge.from] += edge.member_edge_count;
        fans.in[edge.to] += edge.member_edge_count;
        view.edges.push_back(style_edge(edge.from, edge.to, edge.kind, edge.member_edge_count));
    }
    for (std::size_t i = 0; i < projection->nodes.size(); ++i)
        view.nodes.push_back(class_node(facts, projection->nodes.at(i), grouping.by_node.at(i),
                                        grouping.colors, fans));
    finish(view, facts, std::move(grouping), title, project::GraphViewMode::Class);
    return view;
}

project::GraphViewMode default_view(const core::AnalysisContext& ctx) {
    if (ctx.project_profile) return ctx.project_profile->default_graph_view;
    std::vector<std::string> paths;
    for (const auto& file : ctx.files) paths.push_back(file.path);
    return project::default_graph_view_for_paths(paths);
}
} // namespace

Expected<VisData, ExportError> project_views(const core::AnalysisContext& ctx,
                                             std::span<const supply::NodeMetrics> metrics,
                                             std::optional<std::string_view> title,
                                             const VisBuildOptions& options) {
    const auto facts = gather(ctx, metrics, options);
    const auto nodes = ctx.graph.all_nodes();
    const auto edges = distinct_edges(ctx, nodes);
    const auto heading =
        title ? std::string{*title} : frameworks::scan::path::basename(ctx.repo_path);
    VisData out{};
    fill_functions(out, facts, nodes, edges, heading);
    auto classes = class_view(facts, edges, heading);
    if (!classes) return Unexpected{classes.error()};
    out.views.class_view = std::move(*classes);
    if (const auto& unresolved = ctx.graph.raw().unresolved) out.unresolved = *unresolved;
    out.default_view = default_view(ctx);
    return out;
}
} // namespace anatomia::web::detail
