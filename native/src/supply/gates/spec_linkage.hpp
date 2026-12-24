// Domain: supply-verify
#pragma once

#include "supply/gates/types.hpp"

#include <optional>

namespace anatomia::supply {

// Optional confidence cutoff for links to specification clauses.
struct SpecLinkageOptions {
    std::optional<double> min_confidence;
};

// Build a linkage check with configurable enforcement and link confidence.
[[nodiscard]] Gate spec_linkage_gate(bool strict = false,
                                     const SpecLinkageOptions& options = SpecLinkageOptions{});

} // namespace anatomia::supply
