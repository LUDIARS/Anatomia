// Domain: supply-verify
#pragma once

#include "branch/diff.hpp"
#include "common/types.hpp"
#include "review/build.hpp"
#include "review/complexity_snapshot.hpp"
#include "review/domain_review.hpp"
#include "review/dual_layer_gate.hpp"
#include "review/error.hpp"
#include "supply/metrics.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::review {

// Changed anchors grouped by their target domain.
struct PrTargetDomain {
    std::string name;
    std::vector<AnchorId> changed_anchors;
};

// Count, mean, maximum and score over supplied complexity values.
struct PrComplexitySummary {
    std::size_t functions = 0;
    double average_cyclomatic = 0;
    double maximum_cyclomatic = 0;
    double score = 0;
};

// Temporary evidence for the domain, quality, architecture and spec sections.
struct PrDiffReview {
    static constexpr bool kTemporary = true;
    struct Domain {
        bool has_target_domain = false;
        std::vector<PrTargetDomain> target_domains;
        std::vector<AnchorId> unassigned_anchors;
        ProgramDomainGate dual_layer;
    };
    struct Quality {
        std::optional<ReviewReport::Quality> assessment;
        PrComplexitySummary complexity;
        std::optional<FunctionComplexitySnapshot> function_complexity;
        std::optional<std::vector<ReviewReport::ReferenceEvidence>> reference_evidence;
        std::vector<supply::NodeMetrics> changed_functions;
        std::vector<ReviewLocation> changed_orphans;
    };
    struct Architecture {
        std::optional<Verdict> verify;
        std::vector<ReviewViolation> changed_violations;
        std::vector<std::vector<ReviewLocation>> changed_cycles;
        std::vector<ReviewDup> changed_structural_duplication;
        std::vector<ReviewDomainCoupling> cross_domain_coupling;
        std::vector<DomainOverlap> changed_domain_overlap;
        std::vector<BoundaryDriftFinding> changed_boundary_drift;
        std::vector<AnchorId> isolated_changed_anchors;
    };
    struct Spec {
        std::vector<std::string> changed_files_without_spec;
        BusinessDomainGate dual_layer;
    };

    std::string generated_at;
    branch::BranchDiff diff;
    Domain domain;
    Quality quality;
    Architecture architecture;
    Spec spec;
};

// Base ref and ownership enforcement mode for one pull request.
struct PrDiffReviewOptions {
    std::optional<std::string> base;
    std::optional<DualLayerGateMode> dual_layer_mode;
};

// Read one cyclomatic value per snapshot row, preserving duplicate keys.
[[nodiscard]] PrComplexitySummary summarize_complexity(std::span<const double> cyclomatic);
// Scope review evidence to the branch changes used by Revisor.
[[nodiscard]] ReviewResult<PrDiffReview> build_pr_diff_review(
    const core::AnalysisContext& ctx, const PrDiffReviewOptions& options = PrDiffReviewOptions{});

} // namespace anatomia::review
