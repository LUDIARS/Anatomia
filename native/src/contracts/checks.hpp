#pragma once
#include "common/types.hpp"
#include "runtime.hpp"

#include <span>

namespace anatomia::contracts {
// A local launch must have a recognized loopback Host header.
[[nodiscard]] Verdict launch_host(bool local, std::string_view host);
// Only analyzed source can be served successfully.
[[nodiscard]] Verdict source_target(bool ok, std::string_view reason, std::string_view repo,
                                    std::span<const std::string> analyzed_files,
                                    std::string_view file);
// Require an existing graph anchor for each analyzed .hpp function.
[[nodiscard]] Verdict cpp_header_analysis(std::span<const FileNode> files,
                                          const std::function<bool(const AnchorId&)>& has_node);
} // namespace anatomia::contracts
