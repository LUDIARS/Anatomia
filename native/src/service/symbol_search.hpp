// Domain: delivery-surface
// @spec code.symbol.search
#pragma once

#include "project/analysis_desk.hpp"
#include "service/entrance.hpp"

namespace anatomia::service {

// The operation `code.symbol.search`. The desk must outlive its jobs.
[[nodiscard]] Offer offer_symbol_search(project::AnalysisDesk& desk);

} // namespace anatomia::service
