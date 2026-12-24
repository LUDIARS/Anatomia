// Domain: supply-verify
#pragma once

#include "common/types.hpp"
#include "review/domain_review.hpp"
#include "review/error.hpp"
#include "review/location.hpp"
#include "review/quality_scores.hpp"
#include "review/refactoring_opportunities.hpp"
#include "supply/metrics.hpp"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::core {
struct AnalysisScope;
} // namespace anatomia::core

namespace anatomia::review {

// Rule evidence and the source locations implicated by it.
struct ReviewViolation {
    std::string rule;
    ViolationSeverity severity;
    std::string evidence;
    std::vector<ReviewLocation> locations;
};

// Source location annotated with the metrics explaining its rank.
struct ReviewHotspot : ReviewLocation {
    std::size_t fan_in = 0;
    std::size_t fan_out = 0;
    std::size_t coupling = 0;
    std::size_t cyclomatic = 0;
};

// One structural identity and the locations of its copies.
struct ReviewDup {
    AnchorId anchor;
    std::string name;
    std::vector<ReviewLocation> copies;
};

// Directed dependency count between domains.
struct ReviewDomainCoupling {
    std::string from;
    std::string to;
    std::size_t edges = 0;
};

// Repository findings, uncapped totals and optional quality evidence.
struct ReviewReport {
    struct Quality {
        struct Population {
            static constexpr std::string_view kKind = "function/method graph nodes including tests";
            std::size_t functions = 0;
            std::size_t unresolved_calls = 0;
        };
        static constexpr int kVersion = 1;
        std::shared_ptr<const core::AnalysisScope> scope;
        Population population;
        QualityScores scores;
        RefactoringOpportunities opportunities;
        std::vector<std::string> limitations;
    };
    // Summary counts refer to the entire population before display caps.
    struct Summary {
        std::size_t violations = 0;
        std::size_t hotspots = 0;
        std::size_t cycles = 0;
        std::size_t structural_dup = 0;
        std::size_t domain_coupling = 0;
        std::size_t orphans = 0;
        std::size_t spec_gaps = 0;
    };
    struct ReferenceEvidence {
        struct Source {
            std::string file;
            std::size_t line = 0;
            std::size_t column = 0;
        };
        ReviewLocation target;
        ReferenceKind kind{};
        Source source;
        std::optional<AnchorId> owner;
    };
    struct DispatchReachable {
        enum class DispatchVia { BaseCall, AbstractCall, UnresolvedCall };
        ReviewLocation target;
        std::optional<ReviewLocation> base;
        DispatchVia via{};
        std::optional<std::string> receiver_type;
    };

    std::string project;
    std::optional<Quality> quality;
    Summary summary;
    std::vector<ReviewViolation> violations;
    std::vector<ReviewHotspot> hotspots;
    std::vector<std::vector<ReviewLocation>> cycles;
    std::vector<ReviewDup> structural_dup;
    std::vector<ReviewDomainCoupling> domain_coupling;
    std::vector<ReviewLocation> orphans;
    std::optional<std::vector<ReferenceEvidence>> reference_evidence;
    std::optional<std::vector<DispatchReachable>> dispatch_reachable;
    std::optional<std::vector<ReviewLocation>> declared_entrypoints;
    std::vector<std::string> spec_gaps;
};

// Independent display limits for hotspots and other finding lists.
struct ReviewOptions {
    std::optional<double> top_hotspots;
    std::optional<double> max_list;
};

// Optional precomputed inputs are borrowed from the caller for this call only.
struct PreparedReview {
    const std::vector<supply::NodeMetrics>* metrics = nullptr;
    const DomainReviewReport* domains = nullptr;
};

// Collect repository findings, reusing prepared metric and domain data when present.
[[nodiscard]] ReviewResult<ReviewReport> build_review(
    const core::AnalysisContext& ctx, const ReviewOptions& opts = ReviewOptions{},
    const PreparedReview& prepared = PreparedReview{});

} // namespace anatomia::review
