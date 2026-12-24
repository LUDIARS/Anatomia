// Domain: supply-verify
#include "review/index.hpp"

#include <lapilli/test/check.hpp>

#include <concepts>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace anatomia::review {

static_assert(requires(const core::AnalysisContext& ctx,
                       const std::vector<supply::NodeMetrics>& metrics,
                       const std::vector<FunctionNode>& functions, const ReviewReport& report,
                       const DomainReviewReport& domains,
                       const domains::ProgramDomainConfig& layers,
                       const DomainReviewByLayerReport& by_layer, const DualLayerInputView& input,
                       const entrypoints::EntryPointConfig& config, const ReviewBaseline& baseline,
                       const RefactoringSignal& signal) {
    { build_review(ctx) } -> std::same_as<ReviewResult<ReviewReport>>;
    {
        build_review(ctx, {}, {.metrics = &metrics, .domains = &domains})
    } -> std::same_as<ReviewResult<ReviewReport>>;
    { build_domain_review(ctx) } -> std::same_as<ReviewResult<DomainReviewReport>>;
    {
        build_domain_review_by_layer(ctx, domains, layers)
    } -> std::same_as<ReviewResult<DomainReviewByLayerReport>>;
    { build_dual_layer_review(input) } -> std::same_as<ReviewResult<DualLayerReview>>;
    {
        build_complexity_snapshot(".", functions, metrics)
    } -> std::same_as<ReviewResult<FunctionComplexitySnapshot>>;
    { build_pr_diff_review(ctx) } -> std::same_as<ReviewResult<PrDiffReview>>;
    { summarize_complexity({}) } -> std::same_as<PrComplexitySummary>;
    { build_quality_scores(metrics, domains) } -> std::same_as<QualityScores>;
    { find_refactoring_opportunities(domains) } -> std::same_as<RefactoringOpportunities>;
    { refactoring_proposal_id(signal) } -> std::same_as<ReviewResult<std::string>>;
    {
        build_refactoring_proposals({})
    } -> std::same_as<ReviewResult<std::vector<RefactoringProposal>>>;
    {
        declared_entrypoint_anchors(".", functions, config)
    } -> std::same_as<ReviewResult<lapilli::OrderedSet<AnchorId>>>;
    {
        load_declared_entrypoints(".", functions)
    } -> std::same_as<ReviewResult<lapilli::OrderedSet<AnchorId>>>;
    { apply_baseline(report, baseline) } -> std::same_as<ReviewReport>;
    { format_review(report) } -> std::same_as<std::string>;
    { format_domain_review(domains) } -> std::same_as<std::string>;
    { format_domain_review_by_layer(by_layer) } -> std::same_as<std::string>;
});

static_assert(requires(const ReviewViolation& violation, const ReviewDup& dup,
                       const ReviewDomainCoupling& coupling, const ReviewReport& report,
                       const graph::CodeGraphQuery& graph,
                       std::span<const domains::DetectionResult> detections) {
    { fingerprint_violation(violation) } -> std::same_as<std::string>;
    { fingerprint_dup(dup) } -> std::same_as<std::string>;
    { fingerprint_cycle({}) } -> std::same_as<std::string>;
    { fingerprint_coupling(coupling) } -> std::same_as<std::string>;
    { load_baseline("path") } -> std::same_as<ReviewResult<ReviewBaseline>>;
    { save_baseline("path", report) } -> std::same_as<ReviewResult<std::monostate>>;
    {
        detect_boundary_drift(graph, detections)
    } -> std::same_as<ReviewResult<std::vector<BoundaryDrift>>>;
});

constexpr auto kPrEvidence =
    "ephemeral PR evidence retains duplicate identities and optional results";
LAPILLI_TEST(kPrEvidence) {
    PrDiffReview review;
    auto& rows = review.quality.function_complexity.emplace().functions;
    rows.push_back({.key = "duplicate", .structural_hash = std::nullopt, .value = 2});
    rows.push_back({.key = "duplicate", .structural_hash = "different", .value = 3});
    const auto copy = review;
    rows.clear();
    LAPILLI_CHECK(PrDiffReview::kTemporary);
    LAPILLI_CHECK(!copy.architecture.verify);
    LAPILLI_CHECK(!copy.quality.assessment);
    const auto& kept = copy.quality.function_complexity->functions;
    LAPILLI_CHECK_EQ(kept.size(), 2U);
    LAPILLI_CHECK_EQ(kept.at(0).key, kept.at(1).key);
    LAPILLI_CHECK(!kept.at(0).structural_hash);
    LAPILLI_CHECK_EQ(kept.at(1).value, 3U);
}

constexpr auto kBaselineIdentities =
    "baseline identities preserve embedded NUL and insertion order";
LAPILLI_TEST(kBaselineIdentities) {
    ReviewBaseline baseline;
    baseline.violations.add(std::string{"rule\0second", 11});
    baseline.violations.add(std::string{"rule\0first", 10});
    baseline.violations.add(std::string{"rule\0second", 11});
    const auto& values = baseline.violations.values();
    LAPILLI_CHECK_EQ(values.size(), 2U);
    LAPILLI_CHECK_EQ(values.at(0).substr(5), "second");
    LAPILLI_CHECK_EQ(values.at(1).substr(5), "first");
}

} // namespace anatomia::review
