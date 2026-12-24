// Domain: static-anatomy
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"

#include <lapilli/ordered.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core
namespace anatomia::domains {
struct DetectionResult;
} // namespace anatomia::domains

namespace anatomia::patterns {

enum class PatternError : std::uint8_t { Source, Pattern, Graph };
// Return a stable diagnostic label for pattern detection failures.
[[nodiscard]] std::string_view to_string(PatternError error) noexcept;

enum class AccessPatternKind { Singleton, ServiceLocator, Facade, Network };
// Domain and access expression observed at a pattern's call site.
struct PatternAccessor {
    std::string domain;
    std::string access;
};

// Detected access mechanism with evidence, location and consumers.
struct AccessPattern {
    std::string name;
    std::string file;
    std::size_t line = 0;
    AccessPatternKind kind;
    std::string reason;
    std::optional<std::string> target;
    std::vector<PatternAccessor> accessors;
};

// Snapshot of one file used by the in-memory pattern scan.
struct ScanFile {
    std::string path;
    std::string text;
};

// Class-level graph evidence used to recognize cross-domain facades.
struct ClassFanOut {
    std::size_t distinct_callees = 0;
    std::size_t callee_domains = 0;
    std::vector<std::string> caller_domains;
    std::string file;
    std::size_t line = 0;
};

// Optional precomputed class-level fan-out for graph-assisted detection.
struct ScanOptions {
    std::optional<lapilli::OrderedMap<std::string, ClassFanOut>> class_fan_out;
};

// Analyze supplied sources and graph evidence without reading the project.
[[nodiscard]] Expected<std::vector<AccessPattern>, PatternError> scan_for_patterns(
    std::span<const ScanFile> files, std::span<const FunctionNode> functions,
    std::span<const domains::DetectionResult> domains, std::string_view repo_path,
    const ScanOptions& opts = ScanOptions{});
// Gather pattern detection inputs from the current analysis snapshot.
[[nodiscard]] Expected<std::vector<AccessPattern>, PatternError> detect_access_patterns(
    const core::AnalysisContext& ctx);

} // namespace anatomia::patterns
