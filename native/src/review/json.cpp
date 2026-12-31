// @spec feature: 決定的コード構造レビュー
// @spec feature: 決定的ドメイン taxonomy レビュー
#include "review/json.hpp"

#include "common/json_records.hpp"
#include "core/analyze.hpp"

#include <string_view>

namespace anatomia::review {
namespace {
template <class T>
Json nullable(const std::optional<T>& value) {
    return value ? Json(*value) : Json(nullptr);
}

Json votes_json(const std::vector<DriftVote>& votes) {
    auto result = Json::array();
    for (const auto& vote : votes)
        result.push_back({{"domain", vote.domain}, {"count", vote.count}});
    return result;
}

Json scope_json(const core::AnalysisScope* scope) {
    if (!scope) return nullptr;
    auto result = Json::object();
    if (scope->paths) result["paths"] = *scope->paths;
    if (scope->domains) result["domains"] = *scope->domains;
    if (scope->spec) result["spec"] = *scope->spec;
    return result;
}

Json score_json(const QualityScore& score) {
    return {{"value", nullable(score.value)},
            {"numerator", score.numerator},
            {"denominator", score.denominator},
            {"formula", score.formula},
            {"unavailableReason", nullable(score.unavailable_reason)}};
}

Json opportunity_json(const RefactoringOpportunity& item) {
    auto locations = Json::array();
    for (const auto& location : item.locations) {
        auto row = to_json(static_cast<const ReviewLocation&>(location));
        if (location.drift) {
            row["domain"] = location.drift->domain;
            row["suggested"] = location.drift->suggested;
            row["votes"] = votes_json(location.drift->votes);
        }
        if (location.domains) row["domains"] = *location.domains;
        locations.push_back(std::move(row));
    }
    return {{"kind", to_string(item.kind)}, {"domain", nullable(item.domain)},
            {"count", item.count},          {"evidence", item.evidence},
            {"action", item.action},        {"locations", std::move(locations)}};
}

Json hotspot_json(const ReviewHotspot& hotspot) {
    auto row = to_json(static_cast<const ReviewLocation&>(hotspot));
    row["fanIn"] = hotspot.fan_in;
    row["fanOut"] = hotspot.fan_out;
    row["coupling"] = hotspot.coupling;
    row["cyclomatic"] = hotspot.cyclomatic;
    return row;
}

std::string_view reference_name(ReferenceKind kind) {
    switch (kind) {
        case ReferenceKind::Call: return "call";
        case ReferenceKind::Constructor: return "constructor";
        case ReferenceKind::CallbackReference: return "callback-reference";
    }
    return {};
}

Json dispatch_json(const ReviewReport::DispatchReachable& item) {
    using Via = ReviewReport::DispatchReachable::DispatchVia;
    std::string_view via = "unresolved-call";
    if (item.via == Via::BaseCall) via = "base-call";
    if (item.via == Via::AbstractCall) via = "abstract-call";
    Json row{{"target", to_json(item.target)},
             {"base", item.base ? to_json(*item.base) : Json(nullptr)},
             {"via", via}};
    if (item.receiver_type) row["receiverType"] = *item.receiver_type;
    return row;
}

Json entry_json(const DomainReviewEntry& entry) {
    return {{"domain", entry.domain},
            {"uxCritical", entry.ux_critical},
            {"implementors", entry.implementors},
            {"conforms", entry.conforms},
            {"internalEdges", entry.internal_edges},
            {"boundaryEdges", entry.boundary_edges},
            {"cohesion", nullable(entry.cohesion)},
            {"isolatedCount", entry.isolated_count},
            {"isolated", to_json(entry.isolated)}};
}

Json layer_json(const LayerReviewEntry& entry) {
    auto violations = Json::array();
    for (const auto& item : entry.violations)
        violations.push_back({{"to", item.to}, {"edges", item.edges}});
    return {{"layer", entry.layer},
            {"domains", entry.domains},
            {"functions", entry.functions},
            {"assigned", entry.assigned},
            {"coverage", entry.coverage},
            {"unassigned", entry.unassigned},
            {"cohesion", nullable(entry.cohesion)},
            {"violatingDependencies", entry.violating_dependencies},
            {"violations", std::move(violations)},
            {"findings", entry.findings}};
}
} // namespace

Json to_json(const ReviewLocation& location) {
    return {{"anchor", location.anchor.value},
            {"name", location.name},
            {"file", location.file},
            {"line", location.line}};
}

Json to_json(std::span<const ReviewLocation> locations) {
    auto result = Json::array();
    for (const auto& location : locations) result.push_back(to_json(location));
    return result;
}

Json to_json(const ReviewViolation& violation) {
    return {{"rule", violation.rule},
            {"severity", records::name(violation.severity)},
            {"evidence", violation.evidence},
            {"locations", to_json(violation.locations)}};
}

Json to_json(const ReviewDup& dup) {
    return {{"anchor", dup.anchor.value}, {"name", dup.name}, {"copies", to_json(dup.copies)}};
}

Json to_json(const ReviewDomainCoupling& coupling) {
    return {{"from", coupling.from}, {"to", coupling.to}, {"edges", coupling.edges}};
}

Json to_json(const DomainOverlap& overlap) {
    auto row = to_json(static_cast<const ReviewLocation&>(overlap));
    row["domains"] = overlap.domains;
    return row;
}

Json to_json(const BoundaryDriftFinding& finding) {
    auto row = to_json(static_cast<const ReviewLocation&>(finding));
    row["domain"] = finding.domain;
    row["suggested"] = finding.suggested;
    row["votes"] = votes_json(finding.votes);
    return row;
}

Json to_json(const ReviewReport::Quality& quality) {
    auto items = Json::array();
    for (const auto& item : quality.opportunities.items) items.push_back(opportunity_json(item));
    return {
        {"version", ReviewReport::Quality::kVersion},
        {"scope", scope_json(quality.scope.get())},
        {"population",
         {{"kind", ReviewReport::Quality::Population::kKind},
          {"functions", quality.population.functions},
          {"unresolvedCalls", quality.population.unresolved_calls}}},
        {"scores",
         {{"dependencySimplicity", score_json(quality.scores.dependency_simplicity)},
          {"domainCoverage", score_json(quality.scores.domain_coverage)},
          {"domainSeparation", score_json(quality.scores.domain_separation)},
          {"domainCohesion", score_json(quality.scores.domain_cohesion)}}},
        {"opportunities", {{"total", quality.opportunities.total}, {"items", std::move(items)}}},
        {"limitations", quality.limitations}};
}

Json to_json(const ReviewReport::ReferenceEvidence& evidence) {
    return {{"target", to_json(evidence.target)},
            {"kind", reference_name(evidence.kind)},
            {"source",
             {{"file", evidence.source.file},
              {"line", evidence.source.line},
              {"column", evidence.source.column}}},
            {"owner", evidence.owner ? Json(evidence.owner->value) : Json(nullptr)}};
}

Json to_json(const ReviewReport& report) {
    const auto& summary = report.summary;
    Json result{{"project", report.project}};
    if (report.quality) result["quality"] = to_json(*report.quality);
    result["summary"] = {{"violations", summary.violations},
                         {"hotspots", summary.hotspots},
                         {"cycles", summary.cycles},
                         {"structuralDup", summary.structural_dup},
                         {"domainCoupling", summary.domain_coupling},
                         {"orphans", summary.orphans},
                         {"specGaps", summary.spec_gaps}};
    result["violations"] = json_array(report.violations);
    auto hotspots = Json::array();
    for (const auto& hotspot : report.hotspots) hotspots.push_back(hotspot_json(hotspot));
    result["hotspots"] = std::move(hotspots);
    auto cycles = Json::array();
    for (const auto& cycle : report.cycles) cycles.push_back(to_json(cycle));
    result["cycles"] = std::move(cycles);
    result["structuralDup"] = json_array(report.structural_dup);
    result["domainCoupling"] = json_array(report.domain_coupling);
    result["orphans"] = to_json(report.orphans);
    if (report.reference_evidence)
        result["referenceEvidence"] = json_array(*report.reference_evidence);
    if (report.dispatch_reachable) {
        auto reachable = Json::array();
        for (const auto& item : *report.dispatch_reachable)
            reachable.push_back(dispatch_json(item));
        result["dispatchReachable"] = std::move(reachable);
    }
    if (report.declared_entrypoints)
        result["declaredEntrypoints"] = to_json(*report.declared_entrypoints);
    result["specGaps"] = report.spec_gaps;
    return result;
}

Json to_json(const DomainReviewReport& report) {
    const auto& summary = report.summary;
    auto domains = Json::array();
    for (const auto& entry : report.domains) domains.push_back(entry_json(entry));
    auto integrity = Json::array();
    for (const auto& warning : report.spec_integrity)
        integrity.push_back({{"domain", warning.domain},
                             {"specRefs", warning.spec_refs},
                             {"implementors", warning.implementors}});
    return {{"project", report.project},
            {"summary",
             {{"domains", summary.domains},
              {"functions", summary.functions},
              {"assigned", summary.assigned},
              {"coverage", summary.coverage},
              {"unassigned", summary.unassigned},
              {"overlap", summary.overlap},
              {"isolated", summary.isolated},
              {"specIntegrity", summary.spec_integrity},
              {"boundaryDrift", summary.boundary_drift},
              {"uxCritical", summary.ux_critical}}},
            {"domains", std::move(domains)},
            {"unassigned", to_json(report.unassigned)},
            {"overlap", json_array(report.overlap)},
            {"specIntegrity", std::move(integrity)},
            {"boundaryDrift", json_array(report.boundary_drift)}};
}

Json to_json(const DomainReviewByLayerReport& report) {
    auto layers = Json::array();
    for (const auto& entry : report.layers) layers.push_back(layer_json(entry));
    return {{"policySource", to_string(report.policy_source)},
            {"layerOrder", report.layer_order},
            {"layers", std::move(layers)}};
}
} // namespace anatomia::review
