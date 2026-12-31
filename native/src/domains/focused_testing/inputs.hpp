#pragma once

#include "common/types.hpp"
#include "domains/core/detect.hpp"
#include "domains/focused_testing/focused_testing.hpp"

#include <span>
#include <string_view>

namespace anatomia::domains::focused_testing::detail {

// Borrow only the records needed during a single policy evaluation.
struct InputsView {
    std::string_view repo_path;
    std::span<const FileNode> files;
    std::span<const FunctionNode> functions;
    std::span<const DetectionResult> domains;
};

// Apply the policies without constructing or traversing a graph.
[[nodiscard]] Expected<FocusedTestingFacts, FocusedTestingDiagnostic> evaluate(
    const InputsView& inputs, std::span<const DomainFocusPolicy> policies);

} // namespace anatomia::domains::focused_testing::detail
