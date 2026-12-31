// @spec feature: PR 差分の一時レビュー（ephemeral PR diff review）
#include "review/pr_diff.hpp"

#include "branch/git.hpp"
#include "core/analyze.hpp"
#include "core/verdict.hpp"
#include "frameworks/scan_text.hpp"
#include "review/business_domains.hpp"
#include "review/locator.hpp"
#include "supply/gates/types.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <iterator>
#include <utility>
#include <variant>

namespace anatomia::review {
namespace {
using Anchors = lapilli::OrderedSet<std::string>;

// The report must name every changed finding, so no list is cut.
constexpr double kUncapped = 9007199254740991;

template <class T>
Unexpected<ReviewFailure> failed(ReviewError code, const Expected<T, branch::BranchFailure>& from) {
    return Unexpected{ReviewFailure{code, from.error().message}};
}

template <class Values, class Matches>
Values only(const Values& values, const Matches& matches) {
    Values kept;
    std::ranges::copy_if(values, std::back_inserter(kept), matches);
    return kept;
}

supply::DomainMembership membership_of(const core::AnalysisContext& ctx) {
    supply::DomainMembership membership;
    if (!ctx.domains) return membership;
    for (const auto& domain : *ctx.domains) membership.set(domain.domain, domain.implementors);
    return membership;
}

std::vector<PrTargetDomain> target_domains(const core::AnalysisContext& ctx,
                                           const Anchors& changed) {
    std::vector<PrTargetDomain> targets;
    if (!ctx.domains) return targets;
    for (const auto& domain : *ctx.domains) {
        auto anchors = only(domain.implementors,
                            [&](const AnchorId& anchor) { return changed.has(anchor.value); });
        if (anchors.empty()) continue;
        detail::sort_anchors(anchors);
        targets.push_back({.name = domain.domain, .changed_anchors = std::move(anchors)});
    }
    std::ranges::stable_sort(targets, [](const auto& left, const auto& right) {
        return frameworks::scan::compare(left.name, right.name) < 0;
    });
    return targets;
}

ReviewResult<DualLayerReview> ownership(const core::AnalysisContext& ctx,
                                        const branch::BranchDiff& diff, const Anchors& changed,
                                        const Anchors& owned, DualLayerGateMode mode) {
    std::vector<std::string> paths;
    if (diff.available && diff.merge_base) {
        auto listed = branch::changed_files(ctx.repo_path, *diff.merge_base);
        if (!listed) return failed(ReviewError::Diff, listed);
        paths = std::move(*listed);
    }
    const auto definitions = load_business_domains(ctx.repo_path, operator_domains_dir());
    if (!definitions) return Unexpected{definitions.error()};
    static const std::vector<SpecClause> kNone;
    const auto* head = std::get_if<std::string>(&diff.head);
    return build_dual_layer_review({.repo_path = ctx.repo_path,
                                    .source_revision = head ? std::string_view{*head} : "worktree",
                                    .functions = ctx.functions,
                                    .changed_anchors = changed,
                                    .business_owned_anchors = owned,
                                    .changed_paths = paths,
                                    .spec_clauses = ctx.spec_clauses ? *ctx.spec_clauses : kNone,
                                    .business_domains = *definitions,
                                    .mode = mode});
}

ReviewResult<std::optional<Verdict>> verdict_of(const core::AnalysisContext& ctx,
                                                const branch::BranchDiff& diff) {
    if (!diff.available || !diff.merge_base || diff.files.empty()) return std::optional<Verdict>{};
    std::vector<std::string> paths;
    for (const auto& file : diff.files) paths.push_back(file.path);
    const auto patch = branch::branch_diff_text(ctx.repo_path, *diff.merge_base, paths);
    if (!patch) return failed(ReviewError::Diff, patch);
    if (!*patch || lapilli::text::js_trim(**patch).empty()) return std::optional<Verdict>{};
    auto verdict = core::build_verdict(ctx, **patch);
    if (!verdict)
        return Unexpected{ReviewFailure{ReviewError::Verification, verdict.error().message}};
    return std::optional{std::move(*verdict)};
}

PrDiffReview::Domain domain_section(std::vector<PrTargetDomain> targets, const Anchors& changed,
                                    const Anchors& owned, ProgramDomainGate gate) {
    std::vector<AnchorId> unassigned;
    for (const auto& anchor : changed)
        if (!owned.has(anchor)) unassigned.push_back({anchor});
    detail::sort_anchors(unassigned);
    const bool any = !targets.empty();
    return {.has_target_domain = any,
            .target_domains = std::move(targets),
            .unassigned_anchors = std::move(unassigned),
            .dual_layer = std::move(gate)};
}

PrDiffReview::Quality quality_section(const ReviewReport& review,
                                      FunctionComplexitySnapshot snapshot,
                                      const std::vector<supply::NodeMetrics>& metrics,
                                      const Anchors& changed) {
    std::vector<double> cyclomatic;
    for (const auto& row : snapshot.functions) cyclomatic.push_back(static_cast<double>(row.value));
    return {.assessment = review.quality,
            .complexity = summarize_complexity(cyclomatic),
            .function_complexity = std::move(snapshot),
            .reference_evidence = review.reference_evidence,
            .changed_functions =
                only(metrics, [&](const auto& metric) { return changed.has(metric.anchor.value); }),
            // The spec linkage and coupling gates draw the same line between code and tests.
            .changed_orphans = only(review.orphans, [&](const auto& orphan) {
                return changed.has(orphan.anchor.value) && orphan.name != "<anonymous>" &&
                       !supply::is_test_file_path(orphan.file);
            })};
}

PrDiffReview::Architecture architecture_section(const ReviewReport& review,
                                                const DomainReviewReport& domains,
                                                std::optional<Verdict> verdict,
                                                const Anchors& changed) {
    const auto touched = [&](const ReviewLocation& at) { return changed.has(at.anchor.value); };
    std::vector<AnchorId> isolated;
    for (const auto& domain : domains.domains)
        for (const auto& location : domain.isolated)
            if (touched(location)) isolated.push_back(location.anchor);
    detail::sort_anchors(isolated);
    const auto repeated = std::ranges::unique(isolated);
    isolated.erase(repeated.begin(), repeated.end());
    return {
        .verify = std::move(verdict),
        .changed_violations =
            only(review.violations,
                 [&](const auto& item) { return std::ranges::any_of(item.locations, touched); }),
        .changed_cycles = only(
            review.cycles, [&](const auto& item) { return std::ranges::any_of(item, touched); }),
        .changed_structural_duplication =
            only(review.structural_dup,
                 [&](const auto& item) { return std::ranges::any_of(item.copies, touched); }),
        .cross_domain_coupling = review.domain_coupling,
        .changed_domain_overlap = only(domains.overlap, touched),
        .changed_boundary_drift = only(domains.boundary_drift, touched),
        .isolated_changed_anchors = std::move(isolated)};
}
} // namespace

ReviewResult<PrDiffReview> build_pr_diff_review(const core::AnalysisContext& ctx,
                                                const PrDiffReviewOptions& options) {
    auto diff = branch::compute_branch_diff(ctx, {.base = options.base});
    if (!diff) return failed(ReviewError::Diff, diff);
    Anchors changed;
    for (const auto& anchor : diff->anchors.all) changed.add(anchor);
    const auto metrics = supply::compute_metrics(ctx.graph, membership_of(ctx));
    if (!metrics) return Unexpected{ReviewFailure{ReviewError::Graph, metrics.error().message}};
    DomainReviewOptions uncapped;
    uncapped.max_list = kUncapped;
    const auto domains = build_domain_review(ctx, uncapped);
    if (!domains) return Unexpected{domains.error()};
    const auto review = build_review(ctx, {.top_hotspots = std::nullopt, .max_list = kUncapped},
                                     {.metrics = &*metrics, .domains = &*domains});
    if (!review) return Unexpected{review.error()};

    auto targets = target_domains(ctx, changed);
    Anchors owned;
    for (const auto& target : targets)
        for (const auto& anchor : target.changed_anchors) owned.add(anchor.value);
    auto gates = ownership(ctx, *diff, changed, owned,
                           options.dual_layer_mode.value_or(DualLayerGateMode::Advisory));
    if (!gates) return Unexpected{gates.error()};
    auto verdict = verdict_of(ctx, *diff);
    if (!verdict) return Unexpected{verdict.error()};
    auto snapshot = build_complexity_snapshot(ctx.repo_path, ctx.functions, *metrics);
    if (!snapshot) return Unexpected{snapshot.error()};

    lapilli::OrderedSet<std::string> files;
    for (const auto& file : diff->files) files.add(file.path);
    return PrDiffReview{
        .generated_at = branch::iso_now(),
        .diff = std::move(*diff),
        .domain = domain_section(std::move(targets), changed, owned, std::move(gates->program)),
        .quality = quality_section(*review, std::move(*snapshot), *metrics, changed),
        .architecture = architecture_section(*review, *domains, std::move(*verdict), changed),
        .spec = {.changed_files_without_spec =
                     only(review->spec_gaps, [&](const auto& file) { return files.has(file); }),
                 .dual_layer = std::move(gates->business)}};
}

} // namespace anatomia::review
