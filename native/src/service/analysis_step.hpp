// Domain: delivery-surface
// @spec 共通の単位 `analysis`
#pragma once

#include "project/analysis_desk.hpp"
#include "service/jobs.hpp"

#include <memory>
#include <string>

namespace anatomia::service {

using Analysis = std::shared_ptr<const project::DeskAnalysis>;

// The revision as other services see it. The approval records name the same one.
[[nodiscard]] std::string revision_of(const project::DeskAnalysis& analysis);
// The result of the common unit.
[[nodiscard]] portus::Json summarize(const project::DeskAnalysis& analysis, bool cache_hit);
// Run the common unit `analysis` to its end. Null when it failed or the chain stopped.
[[nodiscard]] Analysis analyze(Job& job, project::AnalysisDesk& desk, const std::string& project,
                               const std::string& unit);

} // namespace anatomia::service
