// Domain: domain-modeling
#pragma once

#include "common/types.hpp"
#include "domains/core/detect.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::domains {

enum class DomainWarningCode { DomainCountZero, DomainCountLowVsTaxonomy };

// Shared analysis counts for the summary and each individual warning.
struct DomainHealthCounts {
    std::size_t detected_domains = 0;
    std::size_t detected_curated_domains = 0;
    std::size_t active_domains = 0;
    std::size_t builtin_domains = 0;
    std::optional<std::size_t> expected_curated_domains;
    std::size_t function_count = 0;
};

// Include the evidence and threshold used to raise a warning.
struct DomainWarning {
    enum class Source { Taxonomy, Analysis };
    struct Details : DomainHealthCounts {
        std::size_t threshold = 0;
        Source source = Source::Analysis;
    };

    DomainWarningCode code = DomainWarningCode::DomainCountZero;
    static constexpr std::string_view kSeverity = "warning";
    std::string message;
    Details details;
};

// The summary retains counts even when no warning is warranted.
struct DomainHealthSummary : DomainHealthCounts {
    std::vector<DomainWarning> warnings;
};

// All views borrow the caller's analysis for the duration of assess_domain_health.
struct DomainHealthInputView {
    std::string_view repo_path;
    std::span<const FunctionNode> functions;
    std::span<const DetectionResult> domains{};
};

using DomainHealthInput = DomainHealthInputView;

// Compare semantic ownership with the available taxonomy or the analysis-only fallback.
[[nodiscard]] DomainHealthSummary assess_domain_health(const DomainHealthInput& input);

// The TS reader treats absent, unreadable and malformed taxonomies as an unknown count.
[[nodiscard]] std::optional<std::size_t> load_expected_taxonomy_domain_count(
    std::string_view repo_path) noexcept;

} // namespace anatomia::domains
