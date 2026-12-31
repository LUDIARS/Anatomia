// @spec verify — 5 ゲート検証パイプライン
#include "supply/gates/rule_conformance.hpp"

#include "domains/core/engine.hpp"
#include "supply/gates/findings.hpp"

#include <algorithm>
#include <string>
#include <unordered_set>
#include <utility>

namespace anatomia::supply {
namespace {
void append(std::vector<std::string>& lines, std::string_view title,
            std::vector<std::string> findings) {
    if (findings.empty()) return;
    lines.emplace_back(title);
    for (const auto& finding : detail::unique_strings(std::move(findings)))
        lines.push_back("  - " + finding);
}

SupplyResult<GateResult> run(const DiffInput& input) {
    std::unordered_set<std::string> changed;
    for (auto& anchor : changed_anchors(input)) changed.insert(std::move(anchor.value));
    std::vector<std::string> blocking;
    std::vector<std::string> advisory;
    std::vector<AnchorId> anchors;
    if (input.rules) {
        for (const auto& rule : *input.rules) {
            const auto block = rule.severity == RuleSeverity::Block;
            domains::EvaluateOptions options;
            options.rule_id = rule.id;
            options.severity = block ? ViolationSeverity::Error : ViolationSeverity::Warning;
            const auto violations =
                domains::evaluate_predicate(rule.predicate, input.graph, options);
            if (!violations)
                return Unexpected{SupplyFailure{SupplyError::Graph, violations.error().message}};
            for (const auto& violation : *violations) {
                // Only violations that touch the diff region count.
                if (std::ranges::none_of(violation.anchors, [&](const auto& anchor) {
                        return changed.contains(anchor.value);
                    }))
                    continue;
                (block ? blocking : advisory)
                    .push_back(violation.rule_id + ": " + violation.evidence);
                anchors.insert(anchors.end(), violation.anchors.begin(), violation.anchors.end());
            }
        }
    }
    const auto pass = blocking.empty();
    std::vector<std::string> lines;
    append(lines, "Fix rule violations in new code:", std::move(blocking));
    append(lines, "Advisory (architecture warnings):", std::move(advisory));
    GateResult result{.gate = GateResult::Gate::RuleConformance,
                      .pass = pass,
                      .anchors = detail::unique_anchors(std::move(anchors)),
                      .suggestion = std::nullopt};
    if (!lines.empty()) result.suggestion = detail::join(lines, "\n");
    return result;
}
} // namespace

Gate rule_conformance_gate() {
    return {.name = GateResult::Gate::RuleConformance, .severity = RuleSeverity::Block, .run = run};
}
} // namespace anatomia::supply
