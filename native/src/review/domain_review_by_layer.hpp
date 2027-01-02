#pragma once

#include "review/domain_review.hpp"
#include "review/error.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::domains {
struct ProgramDomainConfig;
} // namespace anatomia::domains

namespace anatomia::review {

inline constexpr std::string_view kUnclassifiedLayer = "(unclassified)";

// Coverage, cohesion and outgoing dependency violations for one layer.
struct LayerReviewEntry {
    struct Violation {
        std::string to;
        std::size_t edges = 0;
    };
    std::string layer;
    std::vector<std::string> domains;
    std::size_t functions = 0;
    std::size_t assigned = 0;
    double coverage = 0;
    std::size_t unassigned = 0;
    std::optional<double> cohesion;
    std::size_t violating_dependencies = 0;
    std::vector<Violation> violations;
    std::vector<std::string> findings;
};

// Layer summaries in display order with the source of the dependency policy.
struct DomainReviewByLayerReport {
    enum class PolicySource { DeclaredAllow, DeclaredOrder, Builtin };
    PolicySource policy_source;
    std::vector<std::string> layer_order;
    std::vector<LayerReviewEntry> layers;
};

// The policy source as the report spells it.
[[nodiscard]] std::string to_string(DomainReviewByLayerReport::PolicySource source);
// Project domain ownership and graph dependencies onto configured layers.
[[nodiscard]] ReviewResult<DomainReviewByLayerReport> build_domain_review_by_layer(
    const core::AnalysisContext& ctx, const DomainReviewReport& review,
    const domains::ProgramDomainConfig& config);

} // namespace anatomia::review
