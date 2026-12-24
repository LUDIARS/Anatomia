// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "screens/types.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core
namespace anatomia::domains {
struct DetectionResult;
} // namespace anatomia::domains

namespace anatomia::screens {

enum class ScreenError : std::uint8_t { Source, Pattern };
// Return a stable diagnostic label for screen detection failures.
[[nodiscard]] std::string_view to_string(ScreenError error) noexcept;

// Source text and path used by the in-memory screen scan.
struct ScanFile {
    std::string path;
    std::string text;
};

// Detect composition and navigation from the supplied source snapshot.
[[nodiscard]] Expected<ScreenGraph, ScreenError> scan_for_screens(
    std::span<const ScanFile> files, std::span<const FunctionNode> functions,
    std::span<const domains::DetectionResult> domains, std::string_view repo_path);
// Build the screen graph for an existing analysis context.
[[nodiscard]] Expected<ScreenGraph, ScreenError> detect_screens(const core::AnalysisContext& ctx);

} // namespace anatomia::screens
