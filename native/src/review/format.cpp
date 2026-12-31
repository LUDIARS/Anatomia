// @spec feature: 決定的コード構造レビュー
#include "review/format.hpp"

#include "common/json_records.hpp"
#include "review/json.hpp"

#include <lapilli/json.hpp>
#include <lapilli/text.hpp>

#include <string_view>
#include <vector>

namespace anatomia::review {
namespace {
using Lines = std::vector<std::string>;

std::string count(std::size_t value) { return std::to_string(value); }
std::string number(double value) { return lapilli::json::number_to_js_string(value); }

std::string place(const ReviewLocation& location) {
    return location.name + " (" + location.file + ":" + count(location.line) + ")";
}

void score_line(Lines& out, std::string_view name, const QualityScore& score) {
    auto line = "  " + std::string{name} + "=" + (score.value ? number(*score.value) : "n/a") +
                ": " + score.formula + " [" + number(score.numerator) + "/" +
                number(score.denominator) + "]";
    if (score.unavailable_reason && !score.unavailable_reason->empty())
        line += " (" + *score.unavailable_reason + ")";
    out.push_back(std::move(line));
}

void quality_section(Lines& out, const ReviewReport::Quality& quality) {
    out.emplace_back("\n# Code scores (0..100; descriptive graph heuristics)");
    if (quality.scope)
        out.push_back("  Partial analysis only: " +
                      lapilli::json::stringify(to_json(quality).at("scope")));
    out.push_back("  population=" + count(quality.population.functions) +
                  " function/method nodes including tests; unresolvedCalls=" +
                  count(quality.population.unresolved_calls));
    score_line(out, "dependencySimplicity", quality.scores.dependency_simplicity);
    score_line(out, "domainCoverage", quality.scores.domain_coverage);
    score_line(out, "domainSeparation", quality.scores.domain_separation);
    score_line(out, "domainCohesion", quality.scores.domain_cohesion);
    for (const auto& limitation : quality.limitations) out.push_back("  Note: " + limitation);
    const auto& opportunities = quality.opportunities;
    out.push_back("\n# Refactoring opportunities (" + count(opportunities.items.size()) + "/" +
                  count(opportunities.total) + "; advisory)");
    for (const auto& item : opportunities.items) {
        out.push_back("  " + to_string(item.kind) + " " + item.domain.value_or("project") + " (" +
                      count(item.count) + "): " + item.evidence);
        out.push_back("    " + item.action);
        for (const auto& location : item.locations) out.push_back("    @ " + place(location));
    }
}

void structure_sections(Lines& out, const ReviewReport& report) {
    if (!report.violations.empty()) out.emplace_back("\n# Rule violations");
    for (const auto& violation : report.violations) {
        out.push_back("  [" + std::string{records::name(violation.severity)} + "] " +
                      violation.rule + ": " + violation.evidence);
        for (const auto& location : violation.locations)
            out.push_back("      @ " + place(location));
    }
    if (!report.hotspots.empty()) out.emplace_back("\n# Coupling hotspots");
    for (const auto& hotspot : report.hotspots)
        out.push_back("  " + place(hotspot) + "  coupling=" + count(hotspot.coupling) +
                      " fanIn=" + count(hotspot.fan_in) + " fanOut=" + count(hotspot.fan_out) +
                      " cyclomatic=" + count(hotspot.cyclomatic));
    if (!report.cycles.empty()) out.emplace_back("\n# Dependency cycles");
    for (const auto& cycle : report.cycles) {
        std::vector<std::string> names;
        for (const auto& location : cycle) names.push_back(location.name);
        out.push_back("  " + lapilli::text::js_join(names, " -> "));
    }
    if (!report.structural_dup.empty())
        out.emplace_back("\n# Structural duplicates (identical Anchor ID)");
    for (const auto& dup : report.structural_dup) {
        out.push_back("  " + dup.name + " x" + count(dup.copies.size()));
        for (const auto& copy : dup.copies)
            out.push_back("      @ " + copy.file + ":" + count(copy.line));
    }
    if (!report.domain_coupling.empty()) out.emplace_back("\n# Cross-domain coupling");
    for (const auto& coupling : report.domain_coupling)
        out.push_back("  " + coupling.from + " -> " + coupling.to + "  (" + count(coupling.edges) +
                      " edges)");
}

void gap_sections(Lines& out, const ReviewReport& report) {
    const auto shown = [](std::size_t listed, std::size_t total) {
        return "first " + count(listed) + "/" + count(total);
    };
    const auto& summary = report.summary;
    if (const auto listed = report.orphans.size(); listed > 0)
        out.push_back("\n# Orphans (no static caller)" +
                      (listed < summary.orphans ? " — " + shown(listed, summary.orphans) : ""));
    for (const auto& orphan : report.orphans) out.push_back("  " + place(orphan));
    if (const auto listed = report.spec_gaps.size(); listed > 0)
        out.push_back(
            "\n# Spec gaps — files with no linked clause" +
            (listed < summary.spec_gaps ? " (" + shown(listed, summary.spec_gaps) + ")" : ""));
    for (const auto& gap : report.spec_gaps) out.push_back("  " + gap);
}
} // namespace

std::string format_review(const ReviewReport& report) {
    Lines out;
    const auto& summary = report.summary;
    out.push_back("Review of " + report.project);
    out.push_back("  violations=" + count(summary.violations) +
                  " hotspots=" + count(summary.hotspots) + " cycles=" + count(summary.cycles) +
                  " dup=" + count(summary.structural_dup) +
                  " domainCoupling=" + count(summary.domain_coupling) +
                  " orphans=" + count(summary.orphans) + " specGaps=" + count(summary.spec_gaps));
    if (report.quality) quality_section(out, *report.quality);
    structure_sections(out, report);
    gap_sections(out, report);
    return lapilli::text::js_join(out, "\n");
}
} // namespace anatomia::review
