// Domain: supply-verify
#pragma once

#include "review/boundary.hpp"
#include "review/error.hpp"
#include "review/location.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::review {

// The review only consumes this projection of DomainDef and its optional authoring metadata.
struct DomainDefWithSpecs {
    std::string name;
    std::optional<std::vector<std::string>> spec_refs;
};

// Ownership counts, edge statistics and isolated functions for one domain.
struct DomainReviewEntry {
    std::string domain;
    bool ux_critical = false;
    std::size_t implementors = 0;
    bool conforms = false;
    std::size_t internal_edges = 0;
    std::size_t boundary_edges = 0;
    std::optional<double> cohesion;
    std::vector<ReviewLocation> isolated;
    std::size_t isolated_count = 0;
};

// A location covered by multiple domain definitions.
struct DomainOverlap : ReviewLocation {
    std::vector<std::string> domains;
};

// Location and supporting votes for an ownership change.
struct BoundaryDriftFinding : ReviewLocation {
    std::string domain;
    std::string suggested;
    std::vector<DriftVote> votes;
};

// Domain specification references and their implementation count.
struct SpecIntegrityWarning {
    std::string domain;
    std::vector<std::string> spec_refs;
    std::size_t implementors = 0;
};

// Coverage totals and supporting evidence across all analyzed domains.
struct DomainReviewReport {
    struct Summary {
        std::size_t domains = 0;
        std::size_t functions = 0;
        std::size_t assigned = 0;
        double coverage = 0;
        std::size_t unassigned = 0;
        std::size_t overlap = 0;
        std::size_t isolated = 0;
        std::size_t spec_integrity = 0;
        std::size_t boundary_drift = 0;
        std::size_t ux_critical = 0;
    };

    std::string project;
    Summary summary;
    std::vector<DomainReviewEntry> domains;
    std::vector<ReviewLocation> unassigned;
    std::vector<DomainOverlap> overlap;
    std::vector<SpecIntegrityWarning> spec_integrity;
    std::vector<BoundaryDriftFinding> boundary_drift;
};

// List limits, domain metadata, propagation rounds and UX-critical labels.
struct DomainReviewOptions {
    std::optional<double> max_list;
    std::optional<std::vector<DomainDefWithSpecs>> domain_defs;
    std::optional<double> drift_rounds;
    std::optional<std::vector<std::string>> ux_critical_domains;
};

// Measure coverage, cohesion, overlap and drift for the analyzed repository.
[[nodiscard]] ReviewResult<DomainReviewReport> build_domain_review(
    const core::AnalysisContext& ctx, const DomainReviewOptions& opts = DomainReviewOptions{});

} // namespace anatomia::review
