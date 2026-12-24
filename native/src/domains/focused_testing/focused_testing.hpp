// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::domains::focused_testing {

enum class FocusPriority { Critical, High, Medium, Low };
enum class FocusRisk {
    Boundary,
    MemorySafety,
    Authorization,
    StateTransition,
    Concurrency,
    Contract
};

// Assign a priority to parameter and field names matching a text fragment.
struct VariableFocusPolicy {
    std::string pattern;
    FocusPriority priority;
};

// Choose the risks and variable patterns to examine in an analyzed domain.
struct DomainFocusPolicy {
    std::string domain;
    FocusPriority priority;
    std::vector<FocusRisk> risks;
    std::vector<VariableFocusPolicy> variables;
    std::optional<std::string> rationale;
};

// Keep the highest matching priority per variable kind and name.
struct FocusedVariableFact {
    enum class Kind { Parameter, Field };
    std::string name;
    Kind kind;
    FocusPriority priority;
    std::optional<std::string> type;
};

// Locate an implementor and its selected parameters and fields.
struct FocusedTargetFact {
    std::string symbol;
    std::string file;
    std::size_t line = 0; // Preserve source_range.start.line, zero-based.
    std::vector<FocusedVariableFact> variables;
};

// Preserve whether risks were supplied or inferred from the implementation.
struct FocusedDomainFact {
    std::string domain;
    FocusPriority priority;
    std::vector<FocusRisk> risks;
    std::optional<std::vector<FocusRisk>> inferred_risks;
    std::optional<std::string> rationale;
    std::vector<FocusedTargetFact> targets;
};

// Present domain evidence in the same order as the requested policies.
struct FocusedTestingFacts {
    static constexpr std::string_view kSource = "anatomia";
    std::vector<FocusedDomainFact> domains;
};

enum class FocusedTestingError : std::uint8_t { DomainNotFound, NoImplementors, NoVariableMatches };

// Preserve the affected domain name in the route's error message.
struct FocusedTestingDiagnostic {
    FocusedTestingError code;
    std::string message;
};

// Return the stable category label independent of the input-specific message.
[[nodiscard]] std::string_view to_string(FocusedTestingError code) noexcept;
// Resolve policies against analyzed implementors and report unmatched requests.
[[nodiscard]] Expected<FocusedTestingFacts, FocusedTestingDiagnostic> build_focused_testing_facts(
    const core::AnalysisContext& ctx, std::span<const DomainFocusPolicy> policies);

} // namespace anatomia::domains::focused_testing
