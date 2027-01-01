// @spec verify — 5 ゲート検証パイプライン
#include "supply/verify.hpp"

#include "supply/gates/convention_drift.hpp"
#include "supply/gates/coupling_delta.hpp"
#include "supply/gates/duplication.hpp"
#include "supply/gates/findings.hpp"
#include "supply/gates/rule_conformance.hpp"
#include "supply/gates/spec_linkage.hpp"

#include <array>
#include <string>
#include <utility>

namespace anatomia::supply {
namespace {
std::string_view gate_name(GateResult::Gate gate) {
    using Gate = GateResult::Gate;
    switch (gate) {
        case Gate::RuleConformance: return "rule_conformance";
        case Gate::Duplication: return "duplication";
        case Gate::SpecLinkage: return "spec_linkage";
        case Gate::CouplingDelta: return "coupling_delta";
        case Gate::ConventionDrift: return "convention_drift";
        case Gate::PlanConformance: return "plan_conformance";
    }
    return {};
}
} // namespace

std::vector<Gate> build_default_gates(DuplicationDeps dup_deps, const VerifyOptions& options) {
    std::vector<Gate> gates;
    gates.push_back(rule_conformance_gate());
    gates.push_back(duplication_gate(std::move(dup_deps)));
    gates.push_back(spec_linkage_gate(options.strict_spec_linkage.value_or(false),
                                      {.min_confidence = options.spec_linkage_min_confidence}));
    gates.push_back(coupling_delta_gate());
    gates.push_back(convention_drift_gate());
    return gates;
}

SupplyResult<Verdict> verify(const DiffInput& input, std::span<const Gate> gates) {
    Verdict verdict{.pass = true, .gates = {}, .anchors = {}, .suggestion = std::nullopt};
    // The last gate of a name decides the severity of every result under that name.
    std::array<bool, 6> blocks{};
    for (const auto& gate : gates) {
        blocks.at(static_cast<std::size_t>(gate.name)) = gate.severity == RuleSeverity::Block;
        auto result = gate.run(input);
        if (!result) return Unexpected{result.error()};
        verdict.gates.push_back(std::move(*result));
    }
    std::vector<AnchorId> failed;
    std::vector<std::string> suggestions;
    for (const auto& result : verdict.gates) {
        if (result.pass) continue;
        const auto block = blocks.at(static_cast<std::size_t>(result.gate));
        if (block) verdict.pass = false;
        failed.insert(failed.end(), result.anchors.begin(), result.anchors.end());
        if (result.suggestion && !result.suggestion->empty()) {
            suggestions.push_back(std::string{block ? "[BLOCK " : "[warn "}
                                      .append(gate_name(result.gate))
                                      .append("] ")
                                      .append(*result.suggestion));
        }
    }
    verdict.anchors = detail::unique_anchors(std::move(failed));
    if (!suggestions.empty()) verdict.suggestion = detail::join(suggestions, "\n\n");
    return verdict;
}
} // namespace anatomia::supply
