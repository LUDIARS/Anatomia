// Domain: supply-verify
#pragma once

#include "common/types.hpp"
#include "supply/error.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::supply {

inline constexpr std::size_t kHotspotsTopN = 20;

// Source identity and metric values for a ranked function.
struct HotspotRow {
    AnchorId anchor;
    std::string name;
    std::string file;
    std::size_t line = 0;
    std::size_t coupling = 0;
    std::size_t cyclomatic = 0;
    std::size_t fan_in = 0;
    std::size_t fan_out = 0;
    std::size_t domain_overlap = 0;
    std::size_t cross_domain_depth = 0;
};

// Return up to the requested number of hotspots from the analysis.
[[nodiscard]] SupplyResult<std::vector<HotspotRow>> build_hotspots(
    const core::AnalysisContext& ctx, std::size_t top_n = kHotspotsTopN);

} // namespace anatomia::supply
