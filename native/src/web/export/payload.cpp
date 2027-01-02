#include "project/profile.hpp"
#include "web/export/document.hpp"

namespace anatomia::web::detail {
namespace {
std::string_view mode(project::GraphViewMode view) {
    return view == project::GraphViewMode::Class ? "class" : "function";
}
Json nullable(const std::optional<std::string>& value) {
    if (value) return *value;
    return nullptr;
}
Json metadata(const VisNodeMeta& meta) {
    return {{"name", meta.name},
            {"kind", meta.kind},
            {"file", meta.file},
            {"line", meta.line},
            {"domain", meta.domain},
            {"coupling", meta.coupling},
            {"cyclomatic", meta.cyclomatic},
            {"fanIn", meta.fan_in},
            {"fanOut", meta.fan_out},
            {"domainOverlap", meta.domain_overlap},
            {"crossDomainDepth", meta.cross_domain_depth},
            {"memberAnchors", meta.member_anchors},
            {"memberCount", meta.member_count},
            {"lifecycle", nullable(meta.lifecycle)},
            {"lifecyclePhase", nullable(meta.lifecycle_phase)},
            {"lifecycleEvents", meta.lifecycle_events}};
}
} // namespace
Json node_json(const VisNode& node) {
    const auto& highlight = node.color.highlight;
    Json colors = {
        {"background", node.color.background},
        {"border", node.color.border},
        {"highlight", {{"background", highlight.background}, {"border", highlight.border}}}};
    return {{"id", node.id},
            {"label", node.label},
            {"title", node.title},
            {"group", node.group},
            {"color", colors},
            {"size", node.size},
            {"font", {{"color", node.font.color}, {"size", node.font.size}}},
            {"_meta", metadata(node.meta)}};
}
Json edge_json(const VisEdge& edge) {
    Json out = {{"from", edge.from},
                {"to", edge.to},
                {"label", edge.label},
                {"arrows", edge.arrows},
                {"font",
                 {{"size", edge.font.size},
                  {"color", edge.font.color},
                  {"strokeWidth", edge.font.stroke_width}}},
                {"color", {{"color", edge.color.color}, {"opacity", edge.color.opacity}}},
                {"width", edge.width}};
    if (edge.dashes) out["dashes"] = *edge.dashes;
    if (edge.member_edge_count) out["memberEdgeCount"] = *edge.member_edge_count;
    return out;
}
namespace {
Json view_json(const VisGraphView& view) {
    auto nodes = Json::array();
    auto edges = Json::array();
    auto colors = Json::object();
    auto legend = Json::array();
    for (const auto& node : view.nodes) nodes.push_back(node_json(node));
    for (const auto& edge : view.edges) edges.push_back(edge_json(edge));
    for (const auto& [group, color] : view.group_colors) colors[group] = color;
    for (const auto& entry : view.legend)
        legend.push_back({{"group", entry.group}, {"color", entry.color}});
    const auto& counts = view.summary;
    Json summary = {{"title", counts.title},
                    {"fileCount", counts.file_count},
                    {"funcCount", counts.func_count},
                    {"nodeCount", counts.node_count},
                    {"edgeCount", counts.edge_count},
                    {"groupCount", counts.group_count},
                    {"unresolvedCount", counts.unresolved_count}};
    if (counts.view_mode) summary["viewMode"] = mode(*counts.view_mode);
    return {{"nodes", nodes},        {"edges", edges},   {"groups", view.groups},
            {"groupColors", colors}, {"legend", legend}, {"summary", summary}};
}
} // namespace
std::string reason_name(UnresolvedReason reason) {
    switch (reason) {
        case UnresolvedReason::AbstractNoImpl: return "abstract-no-impl";
        case UnresolvedReason::ExternalType: return "external-type";
        case UnresolvedReason::UnresolvedReceiver: return "unresolved-receiver";
        case UnresolvedReason::NoLocalCandidate: return "no-local-candidate";
    }
    return {};
}
std::string edge_name(EdgeKind kind) {
    switch (kind) {
        case EdgeKind::Calls: return "calls";
        case EdgeKind::Depends: return "depends";
        case EdgeKind::Reads: return "reads";
        case EdgeKind::Writes: return "writes";
        case EdgeKind::Implements: return "implements";
        case EdgeKind::Overrides: return "overrides";
        case EdgeKind::Includes: return "includes";
    }
    return {};
}

Json graph_payload(const VisData& data) {
    auto out = view_json(data);
    auto unresolved = Json::array();
    for (const auto& call : data.unresolved) {
        Json record = {{"from", call.from.value}, {"calleeName", call.callee_name}};
        if (call.receiver_type) record["receiverType"] = *call.receiver_type;
        record["reason"] = reason_name(call.reason);
        unresolved.push_back(std::move(record));
    }
    out["unresolved"] = std::move(unresolved);
    out["defaultView"] = mode(data.default_view);
    out["views"] = {{"class", view_json(data.views.class_view)}};
    if (data.views.function) out["views"]["function"] = view_json(*data.views.function);
    return out;
}
} // namespace anatomia::web::detail
