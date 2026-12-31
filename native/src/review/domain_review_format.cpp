// @spec feature: 決定的ドメイン taxonomy レビュー
// @spec 層ごとのレビュー（`--by-layer`、A-9）
#include "review/domain_review_format.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <vector>

namespace anatomia::review {
namespace {
using Lines = std::vector<std::string>;

std::string count(std::size_t value) { return std::to_string(value); }
std::string percent(double ratio) { return lapilli::js_math::js_to_fixed(ratio * 100, 1) + "%"; }
std::string cohesion(const std::optional<double>& ratio) { return ratio ? percent(*ratio) : "n/a"; }
std::string place(const ReviewLocation& location) {
    return location.name + " (" + location.file + ":" + count(location.line) + ")";
}
// Mark a list that was cut for display.
std::string capped(std::size_t listed, std::size_t total) {
    return listed < total ? " — first " + count(listed) + "/" + count(total) : "";
}

void domain_section(Lines& out, const DomainReviewReport& report) {
    if (report.domains.empty()) return;
    out.emplace_back("\n# Domains (cohesion = internal / (internal + boundary) calls edges)");
    for (const auto& entry : report.domains) {
        out.push_back("  " + entry.domain + "  implementors=" + count(entry.implementors) +
                      " internal=" + count(entry.internal_edges) + " boundary=" +
                      count(entry.boundary_edges) + " cohesion=" + cohesion(entry.cohesion) +
                      (entry.conforms ? "" : "  [violations]") +
                      (entry.ux_critical ? "  [UX 直結 — レビュー/テストを強化]" : ""));
        if (entry.isolated_count == 0) continue;
        const auto listed = entry.isolated.size();
        out.push_back("      isolated members" +
                      (listed < entry.isolated_count
                           ? " (first " + count(listed) + "/" + count(entry.isolated_count) + ")"
                           : "") +
                      ":");
        for (const auto& location : entry.isolated) out.push_back("        - " + place(location));
    }
}

void finding_sections(Lines& out, const DomainReviewReport& report) {
    const auto& summary = report.summary;
    if (!report.unassigned.empty())
        out.push_back("\n# Unassigned functions (no domain claims them)" +
                      capped(report.unassigned.size(), summary.unassigned));
    for (const auto& location : report.unassigned) out.push_back("  " + place(location));
    if (!report.overlap.empty())
        out.push_back("\n# Domain overlap (claimed by multiple domains)" +
                      capped(report.overlap.size(), summary.overlap));
    for (const auto& overlap : report.overlap)
        out.push_back("  " + place(overlap) +
                      "  domains: " + lapilli::text::js_join(overlap.domains, ", "));
    if (!report.boundary_drift.empty())
        out.push_back("\n# Boundary drift (assignment vs calls-neighbourhood majority)" +
                      capped(report.boundary_drift.size(), summary.boundary_drift));
    for (const auto& drift : report.boundary_drift) {
        std::vector<std::string> votes;
        for (const auto& vote : drift.votes) votes.push_back(vote.domain + ":" + count(vote.count));
        out.push_back("  " + place(drift) + "  assigned=" + drift.domain + " suggested=" +
                      drift.suggested + "  votes: " + lapilli::text::js_join(votes, " "));
    }
    if (!report.spec_integrity.empty())
        out.emplace_back(
            "\n# Spec integrity — specRefs declared but no implementor linked to any clause");
    for (const auto& warning : report.spec_integrity)
        out.push_back(
            "  " + warning.domain + "  (" + count(warning.implementors) +
            " implementors)  specRefs: " + lapilli::text::js_join(warning.spec_refs, ", "));
}
} // namespace

std::string format_domain_review(const DomainReviewReport& report) {
    Lines out;
    const auto& summary = report.summary;
    out.push_back("Domain review of " + report.project);
    out.push_back(
        "  domains=" + count(summary.domains) + " functions=" + count(summary.functions) +
        " assigned=" + count(summary.assigned) + " coverage=" + percent(summary.coverage) +
        " unassigned=" + count(summary.unassigned) + " overlap=" + count(summary.overlap) +
        " isolated=" + count(summary.isolated) + " specIntegrity=" + count(summary.spec_integrity) +
        " boundaryDrift=" + count(summary.boundary_drift) +
        " uxCritical=" + count(summary.ux_critical));
    domain_section(out, report);
    finding_sections(out, report);
    return lapilli::text::js_join(out, "\n");
}

std::string format_domain_review_by_layer(const DomainReviewByLayerReport& report) {
    Lines out;
    out.push_back("\n# Layers (policy: " + to_string(report.policy_source) + ")");
    if (report.layers.empty()) out.emplace_back("  (層に分類できるコードがありません)");
    for (const auto& layer : report.layers) {
        out.push_back(
            "  " + layer.layer + "  domains=" + count(layer.domains.size()) +
            " functions=" + count(layer.functions) + " coverage=" + percent(layer.coverage) +
            " unassigned=" + count(layer.unassigned) + " cohesion=" + cohesion(layer.cohesion) +
            " violations=" + count(layer.violating_dependencies));
        if (!layer.domains.empty())
            out.push_back("      domains: " + lapilli::text::js_join(layer.domains, ", "));
        for (const auto& finding : layer.findings) out.push_back("      所見: " + finding);
    }
    return lapilli::text::js_join(out, "\n");
}
} // namespace anatomia::review
