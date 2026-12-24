// Domain: code-checks
#pragma once

#include "common/types.hpp"

#include <lapilli/ordered.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::code_checks {

enum class CheckCategory { Memory, Obfuscation, Placement, Declaration, Complexity, Comment };

// Values are the SEVERITY_RANK used by the CLI threshold comparison.
enum class Severity : std::uint8_t { Info = 1, Warning = 2, Error = 3 };

enum class CodeCheckError : std::uint8_t { ReadFailed, InvalidConfig, ParseFailed, InvalidInput };

// Return a stable category label for an operational failure.
[[nodiscard]] std::string_view to_string(CodeCheckError error) noexcept;

// Carry the exact configuration or file diagnostic to the adapter.
struct CodeCheckDiagnostic {
    CodeCheckError code{};
    std::string message;
};

// Rule evidence uses one-based lines and UTF-16 columns.
struct FindingEvidence {
    std::string rule;
    CheckCategory category = CheckCategory::Memory;
    std::size_t line = 0;
    std::size_t column = 0;
    std::string message;
    std::optional<std::string> symbol;
    std::optional<double> value;
    std::optional<double> threshold;
};

// A family can override the default severity for an individual observation.
struct RawFinding : FindingEvidence {
    std::optional<Severity> severity;
};

// The runner adds the path and the effective severity after applying project settings.
struct CodeFinding : FindingEvidence {
    Severity severity = Severity::Warning;
    std::string file;
};

// Thresholds are non-negative integers in the JS number domain.
struct CodeCheckThresholds {
    double short_identifier_max_length = 1;
    std::vector<std::string> short_identifier_allow{"i", "j", "k", "n", "x", "y", "z", "w",
                                                    "u", "v", "t", "r", "g", "b", "a", "_"};
    double function_macros_per_file = 3;
    double max_line_length = 120;
    double statements_per_line = 1;
    double declaration_distance = 15;
    double cognitive_complexity = 15;
    double cyclomatic_complexity = 15;
    double function_length = 80;
    double parameter_count = 6;
    double comment_required_complexity = 8;
};

using RuleSeverities = lapilli::OrderedMap<std::string, Severity>;

// Defaults apply only to absent settings.
struct CodeCheckConfig {
    CodeCheckThresholds thresholds{};
    std::vector<std::string> disabled_rules{};
    RuleSeverities severity{};
};

// The runner owns the input, line views and syntax tree until every family returns.
struct CheckedSourceView {
    std::string_view file;
    std::string_view text;
    std::span<const std::string_view> lines;
    const AstNode& root;
    bool is_header = false;
};

using CheckedSource = CheckedSourceView;

// Family declarations bind rule ids and default levels to their synchronous AST check.
struct CheckFamily {
    using Check = std::vector<RawFinding> (*)(const CheckedSource&, const CodeCheckThresholds&);

    CheckCategory category{};
    RuleSeverities rules;
    Check check{};
};

// Syntax recovery permits findings even for files listed in parse_errors.
struct CodeCheckReport {
    struct Totals {
        std::size_t error = 0;
        std::size_t warning = 0;
        std::size_t info = 0;
    };

    static constexpr int kVersion = 1;
    std::size_t files = 0;
    std::vector<CodeFinding> findings;
    Totals totals;
    std::vector<std::string> parse_errors;
};

} // namespace anatomia::code_checks
