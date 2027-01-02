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

// A caller or callee the user can walk to.
struct SourcePartner {
    AnchorId anchor;
    std::string name;
    std::string file;
    std::size_t line = 0;
};

// The innermost analyzed function around the requested line.
struct EnclosingSource {
    AnchorId anchor;
    std::string name;
    std::optional<std::string> enclosing_type;
    std::size_t start_line = 0;
    std::size_t end_line = 0;
    std::vector<SourcePartner> callers;
    std::vector<SourcePartner> callees;
    // At least one direction had more partners than are listed.
    bool truncated = false;
};

// A bounded window of source text around a validated target.
struct SourceViewContent {
    // One-based number of the first entry in lines.
    std::size_t start = 1;
    std::vector<std::string> lines;
    std::optional<EnclosingSource> enclosing;
};

// Split at the same breaks as count_source_lines, without a trailing empty line.
[[nodiscard]] std::vector<std::string> split_source_lines(std::string_view text);
// Read the target again and pair its window with the analyzed call graph.
[[nodiscard]] SourceViewResult<SourceViewContent> build_source_view_content(
    const core::AnalysisContext& ctx, const SourceTarget& target);

} // namespace anatomia::web
