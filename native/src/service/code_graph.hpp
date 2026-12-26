// Domain: delivery-surface
// @spec code.graph.select
#pragma once

#include "core/analyze.hpp"
#include "project/analysis_desk.hpp"
#include "service/entrance.hpp"

#include <portus/json.hpp>

#include <cstddef>
#include <string>
#include <vector>

namespace anatomia::service {

// Which part of the code a caller wants to see.
struct GraphSelection {
    std::vector<std::string> domains;
    std::vector<std::string> symbols;
    std::vector<std::string> terms;
    std::size_t depth = 0;
    std::size_t limit = 300;
};

// The result of the unit `select`. The same content gives the same bytes.
[[nodiscard]] portus::Json select_code_graph(const core::AnalysisContext& context,
                                             const GraphSelection& selection);
// The operation `code.graph.select`. The desk must outlive its jobs.
[[nodiscard]] Offer offer_code_graph(project::AnalysisDesk& desk);

} // namespace anatomia::service
