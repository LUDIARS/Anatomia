#pragma once

#include "common/types.hpp"
#include "web/source_view_target.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::web {

// One implementor of a domain, offered to the user as a place to open.
struct SourceViewCandidate {
    AnchorId anchor;
    std::string name;
    std::optional<std::string> enclosing_type;
    std::string file;
    // One-based start of the function.
    std::size_t line = 0;
};

// List each analyzed implementor once, by file, line and name.
[[nodiscard]] SourceViewResult<std::vector<SourceViewCandidate>> source_view_candidates(
    const core::AnalysisContext& ctx, std::string_view domain);
// The hash recorded for a repository-relative file, if the analysis kept one.
[[nodiscard]] std::optional<std::string> analyzed_content_hash(const core::AnalysisContext& ctx,
                                                               std::string_view file);

} // namespace anatomia::web
