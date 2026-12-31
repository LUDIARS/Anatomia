// @spec verify — 5 ゲート検証パイプライン
#include "supply/gates/coupling_delta.hpp"

#include "graph/query.hpp"
#include "supply/gates/findings.hpp"

#include <lapilli/json.hpp>

#include <array>
#include <string>
#include <utility>

namespace anatomia::supply {
namespace {
std::size_t measure(const graph::CodeGraphQuery& graph, const AnchorId& id, MetricKey metric) {
    if (metric == MetricKey::Coupling) {
        const auto counts = graph.fan_counts(id);
        return counts.fan_in + counts.fan_out;
    }
    return graph.fan_counts(id, EdgeKind::Reads).fan_in +
           graph.fan_counts(id, EdgeKind::Writes).fan_in;
}

SupplyResult<GateResult> run(const DiffInput& input) {
    GateResult result{.gate = GateResult::Gate::CouplingDelta,
                      .pass = true,
                      .anchors = {},
                      .suggestion = std::nullopt};
    if (!input.thresholds) return result;
    constexpr std::array<std::pair<MetricKey, std::string_view>, 2> kChecks{
        {{MetricKey::Coupling, "coupling"}, {MetricKey::SharedStateFanIn, "sharedStateFanIn"}}};
    std::vector<AnchorId> flagged;
    std::vector<std::string> lines;
    for (const auto& function : production_changed(input)) {
        if (!function.id) continue;
        for (const auto& [metric, name] : kChecks) {
            const auto value = measure(input.graph, *function.id, metric);
            if (!is_flagged(*input.thresholds, metric, static_cast<double>(value))) continue;
            // A hotspot that the diff did not worsen is not the diff's fault.
            if (input.base_graph && value <= measure(*input.base_graph, *function.id, metric))
                continue;
            flagged.push_back(*function.id);
            const auto upper = input.thresholds->at(static_cast<std::size_t>(metric)).upper;
            lines.push_back("  - " + function.id->value + ": " + std::string{name} + "=" +
                            std::to_string(value) +
                            " > p95=" + lapilli::json::number_to_js_string(upper));
        }
    }
    if (flagged.empty()) return result;
    result.pass = false;
    result.anchors = detail::unique_anchors(std::move(flagged));
    result.suggestion = "Coupling/shared-state fan-in exceeds this repo's upper percentile:\n" +
                        detail::sorted_lines(std::move(lines));
    return result;
}
} // namespace

Gate coupling_delta_gate() {
    return {.name = GateResult::Gate::CouplingDelta, .severity = RuleSeverity::Warn, .run = run};
}
} // namespace anatomia::supply
