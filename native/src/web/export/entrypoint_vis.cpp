#include "web/export/entrypoint_vis.hpp"

#include "project/profile.hpp"
#include "web/export/document.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <limits>
#include <map>
#include <set>

namespace anatomia::web {
namespace {
using Class = entrypoints::EntryClass;
using Summary = entrypoints::EntryPointSummary;
using Entries = std::map<std::string, const Summary*>;
constexpr auto kUnrooted = "unrooted";
constexpr auto kGrey = "#484f58";
constexpr auto kFrontier = "#f85149";

std::string class_name(Class value) {
    switch (value) {
        case Class::Process: return "process";
        case Class::HttpRoute: return "http-route";
        case Class::CliCommand: return "cli-command";
        case Class::EventHandler: return "event-handler";
        case Class::Scheduled: return "scheduled";
        case Class::FrameworkLifecycle: return "framework-lifecycle";
        case Class::Screen: return "screen";
        case Class::Explicit: return "explicit";
    }
    return {};
}

VisNodeMeta meta(const std::string& name, const std::string& file, const std::string& domain,
                 std::vector<std::string> anchors) {
    VisNodeMeta result;
    result.name = name;
    result.kind = "function";
    result.file = file;
    result.domain = domain;
    result.member_count = anchors.size();
    result.member_anchors = std::move(anchors);
    return result;
}
VisNode node(const std::string& id, const std::string& title, const std::string& group,
             const std::string& color, double size, VisNodeMeta info) {
    return {id,   info.name,       title,          group, {color, color, {color, "#e1e4e8"}},
            size, {"#e1e4e8", 12}, std::move(info)};
}

std::string group_for_entry(const Entries& entries, const entrypoints::EntryPointNode& item) {
    const auto it = entries.find(item.anchor);
    if (it != entries.end() && !it->second->classes.empty())
        return class_name(it->second->classes.front());
    for (const auto& id : item.reached_from) {
        const auto owner = entries.find(id);
        if (owner == entries.end()) continue;
        if (!owner->second->classes.empty()) return class_name(owner->second->classes.front());
        break;
    }
    return kUnrooted;
}

void append_node(VisData& out, const Entries& entries, const entrypoints::EntryPointNode& item) {
    const auto group = group_for_entry(entries, item);
    const auto color = out.group_colors.get_copy(group).value_or(kGrey);
    const auto count = item.reached_from.size();
    const auto it = entries.find(item.anchor);
    std::vector<std::string> text;
    if (!item.path.empty()) text.push_back(item.path);
    double size = 26;
    if (it != entries.end()) {
        std::vector<std::string> names;
        for (auto value : it->second->classes) names.push_back(class_name(value));
        text.push_back("entry [" + lapilli::text::js_join(names, ",") + "]");
    } else {
        auto nearest = std::numeric_limits<std::size_t>::max();
        for (const auto& [key, distance] : item.distance) nearest = std::min(nearest, distance);
        if (item.distance.empty()) nearest = 0;
        size = std::max(10.0, 20 - 2 * static_cast<double>(nearest));
        text.push_back("+" + std::to_string(nearest) + " from " + std::to_string(count) +
                       (count == 1 ? " entry" : " entries"));
    }
    if (item.owner && !item.owner->empty()) text.push_back("owner " + *item.owner);
    if (item.program_domain && !item.program_domain->empty())
        text.push_back("program " + *item.program_domain);
    if (!item.frontier.empty()) text.push_back("frontier " + std::to_string(item.frontier.size()));
    const auto owner = item.owner.value_or(item.program_domain.value_or(group));
    out.nodes.push_back(node(item.anchor, lapilli::text::js_join(text, " / "), group, color, size,
                             meta(item.name, item.path, owner, {item.anchor})));
    for (std::size_t index = 0; index < item.frontier.size(); ++index) {
        const auto& drop = item.frontier.at(index);
        const auto id = item.anchor + "#frontier-" + std::to_string(index);
        const auto reason = detail::reason_name(drop.reason);
        auto label = "unresolved call (" + reason + ")";
        if (drop.receiver_type && !drop.receiver_type->empty())
            label += " on " + *drop.receiver_type;
        out.nodes.push_back(
            node(id, label, group, kFrontier, 8, meta(drop.callee_name, item.path, group, {})));
        out.edges.push_back(
            {item.anchor, id, reason, "to", {9, kFrontier, 0}, {kFrontier, 0.5}, 1, true, {}});
    }
}
} // namespace

VisData build_entry_point_vis_data(const entrypoints::EntryPointGraph& graph,
                                   std::string_view title) {
    VisData out{};
    Entries entries;
    std::set<std::string, lapilli::text::JsLess> groups;
    for (const auto& entry : graph.entries) {
        entries[entry.id] = &entry;
        for (const auto kind : entry.classes) groups.insert(class_name(kind));
    }
    if (!graph.unrooted.empty()) groups.insert(kUnrooted);
    out.groups.assign(groups.begin(), groups.end());
    out.group_colors = build_group_color_map(out.groups);
    if (!graph.unrooted.empty()) out.group_colors.set(kUnrooted, kGrey);
    for (const auto& group : groups)
        out.legend.push_back({group, out.group_colors.get_copy(group).value_or(kGrey)});
    std::set<std::string> files;
    std::size_t unresolved = 0;
    for (const auto& record : graph.nodes) {
        append_node(out, entries, record);
        files.insert(record.path);
        unresolved += record.frontier.size();
    }
    for (const auto& record : graph.unrooted) {
        out.nodes.push_back(node(record.anchor, record.path + " / unrooted (no entry reaches this)",
                                 kUnrooted, kGrey, 8,
                                 meta(record.name, record.path, kUnrooted, {record.anchor})));
    }
    for (const auto& edge : graph.edges) {
        auto color = edge_colors.get_copy(detail::edge_name(edge.kind)).value_or("#58a6ff");
        out.edges.push_back({edge.from,
                             edge.to,
                             "",
                             "to",
                             {9, "#8b949e", 0},
                             {color, 0.7},
                             std::min(4.0, static_cast<double>(edge.on_tree_of.size())),
                             {},
                             {}});
    }
    out.summary = {std::string(title),
                   files.size(),
                   graph.nodes.size() + graph.unrooted.size(),
                   out.nodes.size(),
                   out.edges.size(),
                   out.groups.size(),
                   unresolved,
                   {}};
    out.default_view = project::GraphViewMode::Function;
    out.views.class_view = out;
    return out;
}
} // namespace anatomia::web
