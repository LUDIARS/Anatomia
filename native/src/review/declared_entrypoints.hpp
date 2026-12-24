// Domain: supply-verify
#pragma once

#include "common/types.hpp"
#include "review/error.hpp"

#include <lapilli/ordered.hpp>

#include <span>
#include <string_view>

namespace anatomia::entrypoints {
struct EntryPointConfig;
} // namespace anatomia::entrypoints

namespace anatomia::review {

// Resolve explicit entrypoint declarations against the analyzed functions.
[[nodiscard]] ReviewResult<lapilli::OrderedSet<AnchorId>> declared_entrypoint_anchors(
    std::string_view repo_path, std::span<const FunctionNode> functions,
    const entrypoints::EntryPointConfig& config);
// Load the repository's entrypoint configuration and resolve its anchors.
[[nodiscard]] ReviewResult<lapilli::OrderedSet<AnchorId>> load_declared_entrypoints(
    std::string_view repo_path, std::span<const FunctionNode> functions);

} // namespace anatomia::review
