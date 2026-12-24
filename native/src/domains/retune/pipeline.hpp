// Domain: domain-modeling
#pragma once

#include "domains/retune/error.hpp"
#include "domains/retune/llm.hpp"
#include "domains/retune/types.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::domains::retune {

// Override pass thresholds and optionally supply the timestamp for deterministic replay.
struct RetuneOptions {
    std::optional<double> large_percentile;
    std::optional<double> max_modules_per_domain;
    std::optional<double> min_nodes_per_module;
    std::optional<std::string> now;
};

// Derive, register and record one pass using an existing analysis.
[[nodiscard]] Expected<RetuneReport, RetuneDiagnostic> run_retune_on_context(
    const core::AnalysisContext& ctx, std::string_view project, const LLMClient& llm,
    const RetuneOptions& options = RetuneOptions{},
    const DomainReviewSummary* review_findings = nullptr);
// Summarize low cohesion and boundary drift for human review.
[[nodiscard]] std::vector<std::string> review_feedback_notes(const DomainReviewSummary& review);
// Analyze the repository quietly before running one pass.
[[nodiscard]] Expected<RetuneReport, RetuneDiagnostic> run_retune(
    std::string_view repo_path, std::string_view project, const LLMClient& llm,
    const RetuneOptions& options = RetuneOptions{});

} // namespace anatomia::domains::retune
