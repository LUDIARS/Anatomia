#pragma once

#include "web_cache/domain_locator.hpp"

#include <string>
#include <vector>

namespace anatomia::web_cache {

// Comments above the functions, and the files that could not be read.
struct LocatorComments {
    LocatorCommentMap comments;
    std::vector<std::string> unavailable;
};

// Read bounded source comments during an explicit preparation, never on a query.
[[nodiscard]] LocatorComments read_locator_comments(const core::AnalysisContext& ctx);

} // namespace anatomia::web_cache
