// @spec feature: 決定的ドメイン taxonomy レビュー
#include "review/domain_review.hpp"

#include "core/analyze.hpp"
#include "project/paths.hpp"
#include "review/locator.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <utility>

namespace anatomia::review {
namespace {
constexpr double kDefaultMaxList = 50;

struct NameOrder {
    bool operator()(const std::string& left, const std::string& right) const {
        return detail::compare(left, right) < 0;
    }
};
using Names = std::set<std::string, NameOrder>;
using Detections = std::vector<domains::DetectionResult>;

// Which domains claim each anchor, in the order in which the anchors were first claimed.
struct Membership {
    lapilli::OrderedMap<AnchorId, Names> domains;
    [[nodiscard]] const Names& of(const AnchorId& anchor) const {
        static const Names kNone;
        const auto* found = domains.get(anchor);
        return found ? *found : kNone;
    }
};

struct EdgeCounts {
    std::size_t internal = 0;
    std::size_t boundary = 0;
    // Implementors with a call to or from another implementor of the domain.
    std::set<AnchorId> connected;
};
using Connectivity = std::map<std::string, EdgeCounts>;

bool is_function(const CodeNode& node) {
    return node.kind == NodeKind::Function || node.kind == NodeKind::Method;
}

Detections sorted_detections(const core::AnalysisContext& ctx) {
    auto result = ctx.domains.value_or(Detections{});
    std::ranges::stable_sort(result, [](const auto& a, const auto& b) {
        return detail::compare(a.domain, b.domain) < 0;
    });
    return result;
}

Membership memberships(const Detections& detections) {
    Membership result;
    for (const auto& detection : detections) {
        for (const auto& anchor : detection.implementors) {
            if (!result.domains.has(anchor)) result.domains.set(anchor, {});
            result.domains.get(anchor)->insert(detection.domain);
        }
    }
    return result;
}

// One pass over all call edges gives both the cohesion counts and the isolated members.
Connectivity connectivity(const core::AnalysisContext& ctx, const Membership& members) {
    Connectivity result;
    for (const auto& [key, node] : ctx.graph.raw().nodes) {
        const auto& from = members.of(node.id);
        for (const auto& edge : ctx.graph.edges_from(node.id, EdgeKind::Calls)) {
            const auto& to = members.of(edge.to);
            auto both = from;
            both.insert(to.begin(), to.end());
            for (const auto& domain : both) {
                auto& counts = result[domain];
                if (!from.contains(domain) || !to.contains(domain)) {
                    ++counts.boundary;
                    continue;
                }
                ++counts.internal;
                // A self-call is no connection to another implementor.
                if (edge.from == edge.to) continue;
                counts.connected.insert(edge.from);
                counts.connected.insert(edge.to);
            }
        }
    }
    return result;
}

std::vector<ReviewLocation> locations(const std::vector<AnchorId>& anchors,
                                      const detail::Locator& locator) {
    std::vector<ReviewLocation> result;
    result.reserve(anchors.size());
    for (const auto& anchor : anchors) result.push_back(locator.at(anchor));
    std::ranges::stable_sort(result, detail::location_before);
    return result;
}

DomainReviewEntry domain_entry(const domains::DetectionResult& detection, const EdgeCounts& counts,
                               const detail::Locator& locator, double max_list) {
    DomainReviewEntry entry;
    entry.domain = detection.domain;
    entry.implementors = detection.implementors.size();
    entry.conforms = detection.conforms;
    entry.internal_edges = counts.internal;
    entry.boundary_edges = counts.boundary;
    if (const auto total = counts.internal + counts.boundary; total > 0)
        entry.cohesion = static_cast<double>(counts.internal) / static_cast<double>(total);
    // A lone implementor has no peers to connect to.
    if (detection.implementors.size() >= 2) {
        const lapilli::OrderedSet<AnchorId> distinct(detection.implementors.begin(),
                                                     detection.implementors.end());
        std::vector<AnchorId> isolated;
        for (const auto& anchor : distinct)
            if (!counts.connected.contains(anchor)) isolated.push_back(anchor);
        entry.isolated = locations(isolated, locator);
    }
    entry.isolated_count = entry.isolated.size();
    entry.isolated = detail::take(std::move(entry.isolated), max_list);
    return entry;
}

std::vector<DomainOverlap> overlaps(const Membership& members, const detail::Locator& locator) {
    std::vector<DomainOverlap> result;
    for (const auto& [anchor, names] : members.domains) {
        if (names.size() < 2) continue;
        DomainOverlap overlap;
        static_cast<ReviewLocation&>(overlap) = locator.at(anchor);
        overlap.domains.assign(names.begin(), names.end());
        result.push_back(std::move(overlap));
    }
    std::ranges::stable_sort(result, detail::location_before);
    return result;
}

// Links usually start at a source path and occasionally at a function anchor. Either one ties an
// implementor to the specification.
std::vector<SpecIntegrityWarning> spec_integrity(const core::AnalysisContext& ctx,
                                                 std::vector<DomainDefWithSpecs> definitions,
                                                 const Detections& detections,
                                                 const detail::Locator& locator) {
    std::set<std::string> linked;
    if (ctx.links)
        for (const auto& link : *ctx.links) linked.insert(project::slashes(link.from.value));
    std::map<std::string, const domains::DetectionResult*> detected;
    for (const auto& detection : detections)
        detected.insert_or_assign(detection.domain, &detection);
    std::ranges::stable_sort(definitions, [](const auto& a, const auto& b) {
        return detail::compare(a.name, b.name) < 0;
    });
    std::vector<SpecIntegrityWarning> warnings;
    for (auto& definition : definitions) {
        if (!definition.spec_refs || definition.spec_refs->empty()) continue;
        const auto found = detected.find(definition.name);
        if (found == detected.end()) continue;
        const auto& implementors = found->second->implementors;
        const auto is_linked = [&](const AnchorId& anchor) {
            if (linked.contains(anchor.value)) return true;
            const auto* node = locator.node(anchor);
            return node && linked.contains(project::slashes(node->source_range.file_path));
        };
        if (std::ranges::any_of(implementors, is_linked)) continue;
        detail::sort_text(*definition.spec_refs);
        warnings.push_back({.domain = std::move(definition.name),
                            .spec_refs = std::move(*definition.spec_refs),
                            .implementors = implementors.size()});
    }
    return warnings;
}

ReviewResult<std::vector<BoundaryDriftFinding>> boundary_drift(const core::AnalysisContext& ctx,
                                                               const Detections& detections,
                                                               const DomainReviewOptions& opts,
                                                               const detail::Locator& locator) {
    auto drifts = detect_boundary_drift(ctx.graph, detections, {.rounds = opts.drift_rounds});
    if (!drifts) return Unexpected{drifts.error()};
    std::vector<BoundaryDriftFinding> result;
    for (auto& drift : *drifts) {
        BoundaryDriftFinding finding;
        static_cast<ReviewLocation&>(finding) = locator.at(drift.anchor);
        finding.domain = std::move(drift.domain);
        finding.suggested = std::move(drift.suggested);
        finding.votes = std::move(drift.votes);
        result.push_back(std::move(finding));
    }
    std::ranges::stable_sort(result, detail::location_before);
    return result;
}

// Coverage only concerns functions. Implementors of other kinds count towards the overlap.
void measure_coverage(const core::AnalysisContext& ctx, const Membership& members,
                      const detail::Locator& locator, DomainReviewReport& report) {
    std::vector<AnchorId> unassigned;
    for (const auto& [key, node] : ctx.graph.raw().nodes) {
        if (!is_function(node)) continue;
        ++report.summary.functions;
        if (members.domains.has(node.id))
            ++report.summary.assigned;
        else
            unassigned.push_back(node.id);
    }
    if (report.summary.functions > 0)
        report.summary.coverage = static_cast<double>(report.summary.assigned) /
                                  static_cast<double>(report.summary.functions);
    report.summary.unassigned = unassigned.size();
    report.unassigned = locations(unassigned, locator);
}
} // namespace

ReviewResult<DomainReviewReport> build_domain_review(const core::AnalysisContext& ctx,
                                                     const DomainReviewOptions& opts) {
    const auto max_list = opts.max_list.value_or(kDefaultMaxList);
    const detail::Locator locator{ctx};
    const auto detections = sorted_detections(ctx);
    const auto members = memberships(detections);
    auto counts = connectivity(ctx, members);
    std::set<std::string> critical;
    if (opts.ux_critical_domains)
        critical.insert(opts.ux_critical_domains->begin(), opts.ux_critical_domains->end());

    DomainReviewReport report;
    report.project = ctx.repo_path;
    measure_coverage(ctx, members, locator, report);
    for (const auto& detection : detections) {
        auto entry = domain_entry(detection, counts[detection.domain], locator, max_list);
        entry.ux_critical = critical.contains(detection.domain);
        report.summary.isolated += entry.isolated_count;
        report.summary.ux_critical += entry.ux_critical ? 1U : 0U;
        report.domains.push_back(std::move(entry));
    }
    report.overlap = overlaps(members, locator);
    if (opts.domain_defs)
        report.spec_integrity = spec_integrity(ctx, *opts.domain_defs, detections, locator);
    auto drift = boundary_drift(ctx, detections, opts, locator);
    if (!drift) return Unexpected{drift.error()};
    report.boundary_drift = std::move(*drift);

    report.summary.domains = report.domains.size();
    report.summary.overlap = report.overlap.size();
    report.summary.spec_integrity = report.spec_integrity.size();
    report.summary.boundary_drift = report.boundary_drift.size();
    report.unassigned = detail::take(std::move(report.unassigned), max_list);
    report.overlap = detail::take(std::move(report.overlap), max_list);
    report.boundary_drift = detail::take(std::move(report.boundary_drift), max_list);
    return report;
}
} // namespace anatomia::review
