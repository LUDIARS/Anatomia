// Domain: domain-modeling
#pragma once

#include "domains/retune/error.hpp"
#include "domains/retune/types.hpp"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::screens {
struct ScreenGraph;
} // namespace anatomia::screens

namespace anatomia::domains::retune {

inline constexpr std::string_view kScreenDomainName = "screen-composition";

// Keep the detected graph even if there are no file-backed screens to register.
struct ScreenPlan {
    std::shared_ptr<const screens::ScreenGraph> graph;
    std::optional<DomainPlan> plan;
};

// Derive one module per stack and screen kind with file evidence.
[[nodiscard]] std::optional<DomainPlan> screens_to_domain_plan(const screens::ScreenGraph& graph);
// Format the first screens and their containment and navigation edges.
[[nodiscard]] std::vector<std::string> summarize_screens(const screens::ScreenGraph& graph,
                                                         std::size_t limit = 30);
// Write the complete graph and return the repository-relative artifact path.
[[nodiscard]] Expected<std::string, RetuneDiagnostic> persist_screen_graph(
    std::string_view repo_path, std::string_view project, const screens::ScreenGraph& graph);
// Detect screens once for both prompting and the compatibility projection.
[[nodiscard]] Expected<ScreenPlan, RetuneDiagnostic> detect_screen_plan(
    const core::AnalysisContext& ctx);

} // namespace anatomia::domains::retune
