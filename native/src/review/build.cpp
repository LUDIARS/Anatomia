// @spec feature: 決定的コード構造レビュー
#include "review/build.hpp"

#include "core/analyze.hpp"
#include "domains/core/engine.hpp"
#include "frameworks/unity/lifecycle.hpp"
#include "graph/override_dispatch.hpp"
#include "project/paths.hpp"
#include "review/declared_entrypoints.hpp"
#include "review/locator.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <unordered_set>
#include <utility>

namespace anatomia::review {
namespace {
constexpr double kDefaultHotspots = 20;
constexpr double kDefaultMaxList = 50;
constexpr double kMaxOpportunities = 50;
using Metrics = std::vector<supply::NodeMetrics>;
using Locations = std::vector<ReviewLocation>;
using DispatchReachable = ReviewReport::DispatchReachable;

void sort_locations(Locations& locations) {
    std::ranges::stable_sort(locations, detail::location_before);
}

Locations sorted_locations(const std::vector<AnchorId>& anchors, const detail::Locator& locator) {
    Locations result;
    result.reserve(anchors.size());
    for (const auto& anchor : anchors) result.push_back(locator.at(anchor));
    sort_locations(result);
    return result;
}

// Ownership and policy results both carry rule findings. Report each rule and evidence pair once.
std::vector<ReviewViolation> rule_violations(const core::AnalysisContext& ctx,
                                             const detail::Locator& locator) {
    std::vector<ReviewViolation> result;
    for (const auto* detections : {&ctx.domains, &ctx.policy_results}) {
        if (!*detections) continue;
        for (const auto& detection : **detections)
            for (const auto& violation : detection.violations)
                result.push_back({.rule = violation.rule_id,
                                  .severity = violation.severity,
                                  .evidence = violation.evidence,
                                  .locations = sorted_locations(violation.anchors, locator)});
    }
    std::ranges::stable_sort(result, [](const auto& a, const auto& b) {
        if (const auto order = detail::compare(a.rule, b.rule)) return order < 0;
        return detail::compare(a.evidence, b.evidence) < 0;
    });
    std::set<std::pair<std::string, std::string>> seen;
    std::erase_if(result, [&](const auto& violation) {
        return !seen.emplace(violation.rule, violation.evidence).second;
    });
    return result;
}

std::vector<ReviewHotspot> hotspots(Metrics metrics, double limit, const detail::Locator& locator) {
    std::erase_if(metrics, [](const auto& metric) { return metric.coupling == 0; });
    std::ranges::stable_sort(metrics, [](const auto& a, const auto& b) {
        if (a.coupling != b.coupling) return a.coupling > b.coupling;
        if (a.cyclomatic != b.cyclomatic) return a.cyclomatic > b.cyclomatic;
        return detail::compare(a.anchor.value, b.anchor.value) < 0;
    });
    std::vector<ReviewHotspot> result;
    for (const auto& metric : detail::take(std::move(metrics), limit)) {
        ReviewHotspot hotspot;
        static_cast<ReviewLocation&>(hotspot) = locator.at(metric.anchor);
        hotspot.fan_in = metric.fan_in;
        hotspot.fan_out = metric.fan_out;
        hotspot.coupling = metric.coupling;
        hotspot.cyclomatic = metric.cyclomatic;
        result.push_back(std::move(hotspot));
    }
    return result;
}

std::vector<ReviewReport::ReferenceEvidence> reference_evidence(const core::AnalysisContext& ctx,
                                                                const detail::Locator& locator) {
    std::vector<ReviewReport::ReferenceEvidence> result;
    const auto& recorded = ctx.graph.raw().reference_evidence;
    if (!recorded) return result;
    for (const auto& evidence : *recorded)
        result.push_back({.target = locator.at(evidence.target),
                          .kind = evidence.kind,
                          .source = {.file = locator.file(evidence.file),
                                     .line = evidence.line + 1,
                                     .column = evidence.column + 1},
                          .owner = evidence.owner});
    return result;
}

struct Uncalled {
    Locations orphans;
    std::vector<DispatchReachable> dispatch;
    Locations declared;
};

DispatchReachable reachable(const AnchorId& anchor, const graph::DispatchEvidence& evidence,
                            const detail::Locator& locator) {
    using Via = DispatchReachable::DispatchVia;
    DispatchReachable result;
    result.target = locator.at(anchor);
    if (evidence.base && !evidence.base->value.empty()) result.base = locator.at(*evidence.base);
    switch (evidence.via) {
        case graph::DispatchVia::BaseCall: result.via = Via::BaseCall; break;
        case graph::DispatchVia::AbstractCall: result.via = Via::AbstractCall; break;
        case graph::DispatchVia::UnresolvedCall: result.via = Via::UnresolvedCall; break;
    }
    if (evidence.receiver_type && !evidence.receiver_type->empty())
        result.receiver_type = evidence.receiver_type;
    return result;
}

// A function without a static caller may still be reached by the engine, by a reference, by
// dynamic dispatch or as a declared public entry. Only the rest are orphans.
ReviewResult<Uncalled> uncalled_functions(const core::AnalysisContext& ctx, const Metrics& metrics,
                                          const ReviewReport& report,
                                          const detail::Locator& locator) {
    const auto lifecycle = frameworks::unity::resolve_unity_lifecycle_functions(
        {.files = ctx.files,
         .functions = ctx.functions,
         .project_profile = ctx.project_profile ? &*ctx.project_profile : nullptr});
    std::set<AnchorId> referenced;
    for (const auto& evidence : *report.reference_evidence)
        referenced.insert(evidence.target.anchor);
    const auto evidence = graph::resolve_override_dispatch(ctx.graph.raw());
    std::map<AnchorId, const graph::DispatchEvidence*> dispatch;
    for (const auto& item : evidence) dispatch.insert_or_assign(item.target, &item);
    const auto declared = load_declared_entrypoints(ctx.repo_path, ctx.functions);
    if (!declared) return Unexpected{declared.error()};

    Uncalled result;
    for (const auto& metric : metrics) {
        const auto& anchor = metric.anchor;
        if (metric.fan_in != 0 || lifecycle.has(anchor) || referenced.contains(anchor)) continue;
        if (const auto found = dispatch.find(anchor); found != dispatch.end())
            result.dispatch.push_back(reachable(anchor, *found->second, locator));
        else if (declared->has(anchor))
            result.declared.push_back(locator.at(anchor));
        else if (auto location = locator.at(anchor); location.name != "main")
            result.orphans.push_back(std::move(location));
    }
    sort_locations(result.orphans);
    sort_locations(result.declared);
    std::ranges::stable_sort(result.dispatch, detail::location_before, &DispatchReachable::target);
    return result;
}

ReviewResult<std::vector<Locations>> dependency_cycles(const core::AnalysisContext& ctx,
                                                       const detail::Locator& locator) {
    domains::EvaluateOptions options;
    options.rule_id = "review/cycle";
    options.severity = ViolationSeverity::Warning;
    const auto found =
        domains::evaluate_predicate(Predicate{Predicate::NoCycle{}}, ctx.graph, options);
    if (!found) return Unexpected{ReviewFailure{ReviewError::Graph, found.error().message}};
    std::vector<Locations> cycles;
    for (const auto& violation : *found)
        cycles.push_back(sorted_locations(violation.anchors, locator));
    std::ranges::stable_sort(cycles, [](const auto& a, const auto& b) {
        return !a.empty() && !b.empty() && detail::location_before(a.front(), b.front());
    });
    return cycles;
}

// Group by the hash of signature and body, which excludes the path. Equal functions in different
// files have different anchors but one structure.
std::vector<ReviewDup> structural_duplicates(const core::AnalysisContext& ctx,
                                             const detail::Locator& locator) {
    lapilli::OrderedMap<std::string, Locations> groups;
    for (const auto& fn : ctx.functions) {
        if (!fn.id || fn.id->value.empty() || !fn.structural_hash || fn.structural_hash->empty())
            continue;
        if (!groups.has(*fn.structural_hash)) groups.set(*fn.structural_hash, {});
        groups.get(*fn.structural_hash)
            ->push_back({.anchor = *fn.id,
                         .name = fn.name,
                         .file = locator.file(fn.source_range.file_path),
                         .line = fn.source_range.start.line + 1});
    }
    std::vector<ReviewDup> result;
    for (auto& [hash, copies] : groups) {
        // Small lambdas repeat without meaning anything.
        std::erase_if(copies, [](const auto& copy) { return copy.name == "<anonymous>"; });
        if (copies.empty()) continue;
        auto name = copies.front().name;
        std::set<std::pair<std::string, std::size_t>> places;
        std::erase_if(
            copies, [&](const auto& copy) { return !places.emplace(copy.file, copy.line).second; });
        if (copies.size() < 2) continue;
        sort_locations(copies);
        result.push_back({.anchor = {hash}, .name = std::move(name), .copies = std::move(copies)});
    }
    std::ranges::stable_sort(result, [](const auto& a, const auto& b) {
        if (a.copies.size() != b.copies.size()) return a.copies.size() > b.copies.size();
        return detail::compare(a.name, b.name) < 0;
    });
    return result;
}

// The primary domain of an anchor is the first one in name order that claims it.
std::vector<ReviewDomainCoupling> domain_coupling(const core::AnalysisContext& ctx) {
    std::vector<const domains::DetectionResult*> detections;
    if (ctx.domains)
        for (const auto& detection : *ctx.domains) detections.push_back(&detection);
    std::ranges::stable_sort(detections, [](const auto* a, const auto* b) {
        return detail::compare(a->domain, b->domain) < 0;
    });
    std::map<AnchorId, std::string_view> owner;
    for (const auto* detection : detections)
        for (const auto& anchor : detection->implementors)
            owner.try_emplace(anchor, detection->domain);
    lapilli::OrderedMap<std::pair<std::string, std::string>, std::size_t> counts;
    for (const auto& [key, node] : ctx.graph.raw().nodes) {
        const auto from = owner.find(node.id);
        if (from == owner.end() || from->second.empty()) continue;
        for (const auto& edge : ctx.graph.edges_from(node.id)) {
            const auto to = owner.find(edge.to);
            if (to == owner.end() || to->second.empty() || to->second == from->second) continue;
            const std::pair pair{std::string{from->second}, std::string{to->second}};
            const auto* count = counts.get(pair);
            counts.set(pair, (count ? *count : 0) + 1);
        }
    }
    std::vector<ReviewDomainCoupling> result;
    for (const auto& [pair, edges] : counts) result.push_back({pair.first, pair.second, edges});
    std::ranges::stable_sort(result, [](const auto& a, const auto& b) {
        if (a.edges != b.edges) return a.edges > b.edges;
        if (const auto order = detail::compare(a.from, b.from)) return order < 0;
        return detail::compare(a.to, b.to) < 0;
    });
    return result;
}

// A file is linked when its path or the anchor of one of its functions starts a link. Without any
// specification there is nothing to miss.
std::vector<std::string> spec_gaps(const core::AnalysisContext& ctx,
                                   const detail::Locator& locator) {
    std::vector<std::string> result;
    if (!ctx.spec_clauses || ctx.spec_clauses->empty()) return result;
    std::unordered_set<std::string> linked;
    if (ctx.links)
        for (const auto& link : *ctx.links) linked.insert(project::slashes(link.from.value));
    for (const auto& file : ctx.files) {
        if (linked.contains(project::slashes(file.path))) continue;
        if (std::ranges::any_of(file.functions, [&](const auto& fn) {
                return fn.id && !fn.id->value.empty() && linked.contains(fn.id->value);
            }))
            continue;
        result.push_back(locator.file(file.path));
    }
    detail::sort_text(result);
    return result;
}

ReviewReport::Quality quality(const core::AnalysisContext& ctx, const Metrics& metrics,
                              const DomainReviewReport& domains, const detail::Locator& locator,
                              double max_list) {
    auto functions = metrics;
    std::erase_if(functions, [&](const auto& metric) {
        const auto* node = locator.node(metric.anchor);
        return !node || (node->kind != NodeKind::Function && node->kind != NodeKind::Method);
    });
    const auto& unresolved = ctx.graph.raw().unresolved;
    const auto limit = std::min(max_list, kMaxOpportunities);
    ReviewReport::Quality result{
        .scope = ctx.partial ? std::make_shared<const core::AnalysisScope>(*ctx.partial) : nullptr,
        .population = {.functions = functions.size(),
                       .unresolved_calls = unresolved ? unresolved->size() : 0},
        .scores = build_quality_scores(functions, domains),
        .opportunities = find_refactoring_opportunities(
            domains, limit > 0 ? static_cast<std::size_t>(limit) : 0),
        .limitations = {
            "Call-out-degree is a graph proxy, not AST cyclomatic or cognitive complexity.",
            "Scores are descriptive heuristics, not measured AI difficulty or a standard "
            "maintainability index.",
            "Indirect/unresolved calls, runtime ordering and shared-state semantics may be "
            "missing; findings require review.",
            "Opportunity counts are uncapped; source examples are bounded and ordering is by "
            "count, not measured risk."}};
    return result;
}

supply::DomainMembership membership(const core::AnalysisContext& ctx) {
    supply::DomainMembership result;
    if (ctx.domains)
        for (const auto& detection : *ctx.domains)
            result.set(detection.domain, detection.implementors);
    return result;
}
} // namespace

ReviewResult<ReviewReport> build_review(const core::AnalysisContext& ctx, const ReviewOptions& opts,
                                        const PreparedReview& prepared) {
    const auto max_list = opts.max_list.value_or(kDefaultMaxList);
    const detail::Locator locator{ctx};
    Metrics computed;
    if (!prepared.metrics) {
        auto metrics = supply::compute_metrics(ctx.graph, membership(ctx));
        if (!metrics) return Unexpected{ReviewFailure{ReviewError::Graph, metrics.error().message}};
        computed = std::move(*metrics);
    }
    const auto& metrics = prepared.metrics ? *prepared.metrics : computed;

    ReviewReport report;
    report.project = ctx.repo_path;
    report.violations = rule_violations(ctx, locator);
    report.hotspots = hotspots(metrics, opts.top_hotspots.value_or(kDefaultHotspots), locator);
    report.reference_evidence = reference_evidence(ctx, locator);
    auto uncalled = uncalled_functions(ctx, metrics, report, locator);
    if (!uncalled) return Unexpected{uncalled.error()};
    auto cycles = dependency_cycles(ctx, locator);
    if (!cycles) return Unexpected{cycles.error()};
    report.cycles = std::move(*cycles);
    report.structural_dup = structural_duplicates(ctx, locator);
    report.domain_coupling = domain_coupling(ctx);
    auto gaps = spec_gaps(ctx, locator);

    DomainReviewReport own;
    if (!prepared.domains) {
        auto domains = build_domain_review(ctx, {.max_list = max_list,
                                                 .domain_defs = {},
                                                 .drift_rounds = {},
                                                 .ux_critical_domains = {}});
        if (!domains) return Unexpected{domains.error()};
        own = std::move(*domains);
    }
    report.quality =
        quality(ctx, metrics, prepared.domains ? *prepared.domains : own, locator, max_list);
    report.summary = {.violations = report.violations.size(),
                      .hotspots = report.hotspots.size(),
                      .cycles = report.cycles.size(),
                      .structural_dup = report.structural_dup.size(),
                      .domain_coupling = report.domain_coupling.size(),
                      .orphans = uncalled->orphans.size(),
                      .spec_gaps = gaps.size()};
    report.orphans = detail::take(std::move(uncalled->orphans), max_list);
    report.dispatch_reachable = detail::take(std::move(uncalled->dispatch), max_list);
    report.declared_entrypoints = detail::take(std::move(uncalled->declared), max_list);
    report.spec_gaps = detail::take(std::move(gaps), max_list);
    return report;
}
} // namespace anatomia::review
