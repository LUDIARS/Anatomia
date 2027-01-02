// @spec feature: PR 差分の一時レビュー（ephemeral PR diff review）
#include "review/pr_diff_json.hpp"

#include "branch/json.hpp"
#include "common/json_records.hpp"
#include "review/json.hpp"

#include <utility>

namespace anatomia::review {
namespace {
Json gate_json(const DualLayerGateResult& gate) {
    return {{"mode", gate.mode == DualLayerGateMode::Enforced ? "enforced" : "advisory"},
            {"pass", gate.pass},
            {"wouldBlock", gate.would_block},
            {"blocking", gate.blocking}};
}

Json clauses_json(const std::vector<BusinessDomainGate::Clause>& clauses) {
    auto rows = Json::array();
    for (const auto& clause : clauses)
        rows.push_back(
            {{"id", clause.id}, {"sourceFile", clause.source_file}, {"heading", clause.heading}});
    return rows;
}

Json metrics_json(const supply::NodeMetrics& metrics) {
    return {{"anchor", metrics.anchor.value},
            {"domainOverlap", metrics.domain_overlap},
            {"sharedStateFanIn", metrics.shared_state_fan_in},
            {"crossDomainDepth", metrics.cross_domain_depth},
            {"cyclomatic", metrics.cyclomatic},
            {"fanIn", metrics.fan_in},
            {"fanOut", metrics.fan_out},
            {"coupling", metrics.coupling}};
}

Json domain_json(const PrDiffReview::Domain& domain) {
    auto targets = Json::array();
    for (const auto& target : domain.target_domains)
        targets.push_back(
            {{"name", target.name}, {"changedAnchors", records::encode(target.changed_anchors)}});
    return {{"hasTargetDomain", domain.has_target_domain},
            {"targetDomains", std::move(targets)},
            {"unassignedAnchors", records::encode(domain.unassigned_anchors)},
            {"dualLayer", to_json(domain.dual_layer)}};
}

Json quality_json(const PrDiffReview::Quality& quality) {
    Json result = Json::object();
    if (quality.assessment) result["assessment"] = to_json(*quality.assessment);
    result["complexity"] = to_json(quality.complexity);
    if (quality.function_complexity)
        result["functionComplexity"] = to_json(*quality.function_complexity);
    if (quality.reference_evidence)
        result["referenceEvidence"] = json_array(*quality.reference_evidence);
    auto functions = Json::array();
    for (const auto& metrics : quality.changed_functions)
        functions.push_back(metrics_json(metrics));
    result["changedFunctions"] = std::move(functions);
    result["changedOrphans"] = to_json(quality.changed_orphans);
    return result;
}

Json architecture_json(const PrDiffReview::Architecture& architecture) {
    auto cycles = Json::array();
    for (const auto& cycle : architecture.changed_cycles) cycles.push_back(to_json(cycle));
    return {
        {"verify", architecture.verify ? records::encode(*architecture.verify) : Json(nullptr)},
        {"changedViolations", json_array(architecture.changed_violations)},
        {"changedCycles", std::move(cycles)},
        {"changedStructuralDuplication", json_array(architecture.changed_structural_duplication)},
        {"crossDomainCoupling", json_array(architecture.cross_domain_coupling)},
        {"changedDomainOverlap", json_array(architecture.changed_domain_overlap)},
        {"changedBoundaryDrift", json_array(architecture.changed_boundary_drift)},
        {"isolatedChangedAnchors", records::encode(architecture.isolated_changed_anchors)}};
}
} // namespace

Json to_json(const FunctionComplexitySnapshot& snapshot) {
    auto rows = Json::array();
    for (const auto& row : snapshot.functions)
        rows.push_back(
            {{"key", row.key},
             {"structuralHash", row.structural_hash ? Json(*row.structural_hash) : Json(nullptr)},
             {"value", row.value}});
    return {{"version", FunctionComplexitySnapshot::kVersion},
            {"metric", FunctionComplexitySnapshot::kMetric},
            {"functions", std::move(rows)}};
}

Json to_json(const PrComplexitySummary& summary) {
    return {{"functions", summary.functions},
            {"averageCyclomatic", summary.average_cyclomatic},
            {"maximumCyclomatic", summary.maximum_cyclomatic},
            {"score", summary.score}};
}

Json to_json(const ProgramDomainGate& gate) {
    auto result = gate_json(gate);
    result["unclassifiedAnchors"] = gate.unclassified_anchors;
    result["businessUnownedAnchors"] = gate.business_unowned_anchors;
    return result;
}

Json to_json(const BusinessDomainGate& gate) {
    auto result = gate_json(gate);
    result["skippedForDependencyOnlyChange"] = gate.skipped_for_dependency_only_change;
    result["unownedClauses"] = clauses_json(gate.unowned_clauses);
    result["programUnrefinedClauses"] = clauses_json(gate.program_unrefined_clauses);
    return result;
}

Json to_json(const PrDiffReview& review) {
    return {{"temporary", PrDiffReview::kTemporary},
            {"generatedAt", review.generated_at},
            {"diff", branch::to_json(review.diff)},
            {"domain", domain_json(review.domain)},
            {"quality", quality_json(review.quality)},
            {"architecture", architecture_json(review.architecture)},
            {"spec",
             {{"changedFilesWithoutSpec", review.spec.changed_files_without_spec},
              {"dualLayer", to_json(review.spec.dual_layer)}}}};
}
} // namespace anatomia::review
