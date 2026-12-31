#include "domains/view/view_graph.hpp"

#include "common/js/object.hpp"

#include <lapilli/ordered.hpp>

#include <algorithm>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace anatomia::domains {
namespace {
constexpr std::size_t kMaxNames = 12;

struct Unit {
    std::size_t count = 0;
    std::optional<std::string_view> color;
    std::vector<std::string_view> names;
};

// Object.keys(): array indices first in numeric order, then the insertion order.
std::vector<std::string> object_keys(std::vector<std::string> keys) {
    const auto named = std::ranges::stable_partition(
        keys, [](const std::string& key) { return js::is_array_index(key); });
    std::ranges::sort(keys.begin(), named.begin(), [](const std::string& a, const std::string& b) {
        return a.size() != b.size() ? a.size() < b.size() : a < b;
    });
    return keys;
}
} // namespace

Json aggregate_domain_units(std::span<const AnchorId> implementors,
                            std::span<const UnitGraphNode> nodes,
                            std::span<const UnitGraphEdge> edges, std::size_t max_units) {
    std::unordered_set<std::string_view> wanted;
    for (const auto& anchor : implementors) wanted.insert(anchor.value);
    lapilli::OrderedMap<std::string, Unit> all;
    std::unordered_map<std::string_view, std::string> unit_of;
    for (const auto& node : nodes) {
        if (!wanted.contains(node.id)) continue;
        const std::string group{node.group.empty() ? "unknown" : node.group};
        unit_of.insert_or_assign(node.id, group);
        if (!all.has(group)) all.set(group, {0, node.color, {}});
        auto& unit = *all.get(group);
        ++unit.count;
        if (unit.names.size() < kMaxNames) unit.names.push_back(node.name);
    }
    auto units = object_keys(all.keys());
    if (units.size() > max_units) {
        std::ranges::stable_sort(units, std::ranges::greater{},
                                 [&](const std::string& name) { return all.get(name)->count; });
        units.resize(max_units);
    }
    auto details = Json::object();
    for (const auto& name : units) {
        const auto& unit = *all.get(name);
        details[name] = {{"count", unit.count},
                         {"color", unit.color ? Json(*unit.color) : Json(nullptr)},
                         {"fns", unit.names}};
    }
    using Row = lapilli::OrderedMap<std::string, std::size_t>;
    lapilli::OrderedMap<std::string, Row> weights;
    for (const auto& edge : edges) {
        const auto from = unit_of.find(edge.from);
        const auto to = unit_of.find(edge.to);
        if (from == unit_of.end() || to == unit_of.end() || from->second == to->second) continue;
        if (!details.contains(from->second) || !details.contains(to->second)) continue;
        if (!weights.has(from->second)) weights.set(from->second, {});
        auto& row = *weights.get(from->second);
        const auto* known = std::as_const(row).get(to->second);
        row.set(to->second, (known != nullptr ? *known : 0) + 1);
    }
    auto pairs = Json::array();
    for (const auto& [from, row] : weights)
        for (const auto& [to, weight] : row)
            pairs.push_back({{"from", from}, {"to", to}, {"w", weight}});
    return {{"units", units},
            {"unit", std::move(details)},
            {"pairs", std::move(pairs)},
            {"totalUnits", all.size()},
            {"totalFns", implementors.size()}};
}

} // namespace anatomia::domains
