// Domain: supply-verify
#pragma once

#include "common/types.hpp"

#include <cstddef>
#include <string>

namespace anatomia::review {

// Shared by the structural report, domain review and refactoring findings.
struct ReviewLocation {
    AnchorId anchor;
    std::string name;
    std::string file;
    std::size_t line = 0;
};

} // namespace anatomia::review
