#include "integral/resolve.hpp"

#include "domains/core/detect.hpp"
#include "graph/query.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <set>

namespace anatomia::integral {
namespace {
std::string forward(std::string path) {
    std::ranges::replace(path, '\\', '/');
    return path;
}
std::vector<AnchorId> sorted(std::vector<AnchorId> ids) {
    std::ranges::sort(ids, lapilli::text::JsLess{}, &AnchorId::value);
    ids.erase(std::ranges::unique(ids).begin(), ids.end());
    return ids;
}

std::vector<AnchorId> in_file(const graph::CodeGraph& graph, std::string_view path,
                              std::optional<double> line) {
    std::vector<AnchorId> out;
    for (const auto& [id, node] : graph.nodes) {
        const auto& range = node.source_range;
        if (!forward(range.file_path).ends_with(path)) continue;
        if (line && (*line < static_cast<double>(range.start.line) ||
                     *line > static_cast<double>(range.end.line)))
            continue;
        out.push_back(id);
    }
    return sorted(std::move(out));
}

bool extension(std::string_view name) {
    const auto dot = name.rfind('.');
    if (dot == std::string_view::npos || dot + 1 == name.size()) return false;
    return std::ranges::all_of(name.substr(dot + 1), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    });
}

std::vector<AnchorId> resolve_function(const std::string& ref, const graph::CodeGraph& graph) {
    const AnchorId exact{ref};
    if (graph.nodes.has(exact)) return {exact};
    const auto path = forward(ref);
    const auto colon = path.rfind(':');
    if (colon != std::string::npos && colon + 1 < path.size()) {
        const auto tail = path.substr(colon + 1);
        const auto file = path.substr(0, colon);
        if (tail.find_first_not_of("0123456789") == std::string::npos &&
            file.find_first_of("\r\n") == std::string::npos && !file.contains("\u2028") &&
            !file.contains("\u2029")) {
            auto hits = in_file(graph, file, lapilli::js_math::js_to_number(tail));
            if (!hits.empty()) return hits;
        }
    }
    if (path.contains('/') || extension(path)) {
        auto hits = in_file(graph, path, std::nullopt);
        if (!hits.empty()) return hits;
    }
    std::vector<AnchorId> hits;
    for (const auto& [id, node] : graph.nodes) {
        if (node.name == ref) hits.push_back(id);
    }
    return sorted(std::move(hits));
}
} // namespace

Expected<std::vector<AnchorId>, IntegralError> resolve_seeds(const IntegralQuery::Entry& entry,
                                                             const ResolveInputs& inputs) {
    if (entry.scope == IntegralScope::Function)
        return resolve_function(entry.ref, inputs.graph.raw());
    std::vector<std::string> names;
    if (entry.scope == IntegralScope::Domain)
        names.push_back(entry.ref);
    else if (const auto* scene = inputs.scenes.scene_by_id(entry.ref))
        names = scene->domains;
    std::vector<AnchorId> anchors;
    for (const auto& name : names) {
        const auto item = std::ranges::find_if(inputs.domains, [&](const auto& d) {
            return d.role != domains::DomainRole::Policy && d.domain == name;
        });
        if (item != inputs.domains.end())
            anchors.insert(anchors.end(), item->implementors.begin(), item->implementors.end());
    }
    return sorted(std::move(anchors));
}
} // namespace anatomia::integral
