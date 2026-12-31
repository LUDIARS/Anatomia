// @spec Code quality from analysis
#include "review/refactoring_opportunities.hpp"

#include "review/locator.hpp"

#include <algorithm>
#include <span>
#include <string_view>
#include <utility>

namespace anatomia::review {
namespace {
constexpr double kLowCohesion = 0.5;
constexpr std::size_t kMaxExamples = 5;
using Kind = RefactoringOpportunity::Kind;

template <class T, class Convert>
std::vector<OpportunityLocation> examples(const std::vector<T>& findings, Convert convert) {
    std::vector<OpportunityLocation> result;
    for (const auto& finding : std::span{findings}.first(std::min(findings.size(), kMaxExamples)))
        result.push_back(convert(finding));
    return result;
}

OpportunityLocation plain(const ReviewLocation& location) {
    OpportunityLocation result;
    static_cast<ReviewLocation&>(result) = location;
    return result;
}

void domain_findings(std::vector<RefactoringOpportunity>& items, const DomainReviewEntry& entry) {
    if (entry.cohesion && *entry.cohesion < kLowCohesion)
        items.push_back(
            {.kind = Kind::LowCohesion,
             .domain = entry.domain,
             .count = entry.boundary_edges,
             .evidence = "internal=" + std::to_string(entry.internal_edges) +
                         ", boundary=" + std::to_string(entry.boundary_edges) + "; cohesion < 0.5",
             .action = "Review boundary responsibilities and dependency direction; shared "
                       "infrastructure may legitimately cross boundaries.",
             .locations = {}});
    if (entry.isolated_count > 0)
        items.push_back(
            {.kind = Kind::IsolatedMembers,
             .domain = entry.domain,
             .count = entry.isolated_count,
             .evidence = "Members have no observed calls to another member of this domain.",
             .action = "Check membership and indirect/event-driven calls before moving code.",
             .locations = examples(entry.isolated, plain)});
}

RefactoringOpportunity drift(const DomainReviewReport& report) {
    std::string evidence;
    auto locations = examples(report.boundary_drift, [&](const BoundaryDriftFinding& finding) {
        if (!evidence.empty()) evidence += "; ";
        evidence += finding.name + ": " + finding.domain + " -> " + finding.suggested;
        auto result = plain(finding);
        result.drift = {finding.domain, finding.suggested, finding.votes};
        return result;
    });
    return {.kind = Kind::BoundaryDrift,
            .domain = {},
            .count = report.summary.boundary_drift,
            .evidence = std::move(evidence),
            .action =
                "Compare call-neighbourhood suggestions with approved business ownership; "
                "do not reassign automatically.",
            .locations = std::move(locations)};
}

RefactoringOpportunity overlap(const DomainReviewReport& report) {
    return {
        .kind = Kind::OverlappingOwnership,
        .domain = {},
        .count = report.summary.overlap,
        .evidence = "Code members are claimed by multiple domains.",
        .action = "Clarify the owning responsibility or document intentional shared membership.",
        .locations = examples(report.overlap, [](const DomainOverlap& finding) {
            auto result = plain(finding);
            result.domains = finding.domains;
            return result;
        })};
}

// The kinds are compared by their serialized names.
std::string_view kind_name(Kind kind) {
    switch (kind) {
        case Kind::LowCohesion: return "low-cohesion";
        case Kind::IsolatedMembers: return "isolated-members";
        case Kind::BoundaryDrift: return "boundary-drift";
        case Kind::OverlappingOwnership: return "overlapping-ownership";
        case Kind::MissingOwnership: return "missing-ownership";
    }
    return {};
}
} // namespace

RefactoringOpportunities find_refactoring_opportunities(const DomainReviewReport& report,
                                                        std::size_t limit) {
    std::vector<RefactoringOpportunity> items;
    for (const auto& entry : report.domains) domain_findings(items, entry);
    // Grouped counts use uncapped summaries. The examples can be incomplete.
    if (report.summary.boundary_drift > 0) items.push_back(drift(report));
    if (report.summary.overlap > 0) items.push_back(overlap(report));
    if (report.summary.unassigned > 0)
        items.push_back(
            {.kind = Kind::MissingOwnership,
             .domain = {},
             .count = report.summary.unassigned,
             .evidence = "Functions have no detected domain membership.",
             .action = "Review declarations and source coverage before proposing new ownership.",
             .locations = examples(report.unassigned, plain)});
    std::ranges::stable_sort(items, [](const auto& a, const auto& b) {
        if (a.count != b.count) return a.count > b.count;
        if (const auto order = detail::compare(kind_name(a.kind), kind_name(b.kind)))
            return order < 0;
        return detail::compare(a.domain.value_or(""), b.domain.value_or("")) < 0;
    });
    const auto total = items.size();
    items.erase(items.begin() + static_cast<std::ptrdiff_t>(std::min(total, limit)), items.end());
    return {.total = total, .items = std::move(items)};
}

std::string to_string(RefactoringOpportunity::Kind kind) { return std::string{kind_name(kind)}; }
} // namespace anatomia::review
