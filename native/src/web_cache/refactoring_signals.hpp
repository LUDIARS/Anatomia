#pragma once

#include "modules/types.hpp"
#include "web_cache/types.hpp"

#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core
namespace anatomia::review {
struct ReviewReport;
} // namespace anatomia::review

namespace anatomia::web_cache {

// Anchor to the id of the module that holds it.
using ModuleOfAnchor = std::unordered_map<std::string, std::string>;

// A dependency against the layer policy with the functions at both ends of its calls.
struct LayerViolation {
    std::string from;
    std::string to;
    std::size_t weight = 0;
    std::vector<std::string> anchors;
};

// The path of a file below the repository, with forward slashes.
[[nodiscard]] std::string repo_path_of(const core::AnalysisContext& ctx, std::string_view file);

// The findings that become refactoring proposals: misfits, modules with low cohesion, layer
// violations and, with a review, its cycles and copies.
[[nodiscard]] std::vector<review::RefactoringSignal> refactoring_signals(
    const core::AnalysisContext& ctx, const modules::ModuleEvaluation& evaluation,
    std::span<const LayerViolation> violations, const ModuleOfAnchor& modules,
    const review::ReviewReport* review);

} // namespace anatomia::web_cache
