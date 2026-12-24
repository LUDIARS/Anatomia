// Domain: dynamic-analysis
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "dynamic/types.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::dynamic {

// Runtime zone to inject at a function's source location.
struct DomainEntryPoint {
    std::string file_path;
    std::size_t line = 0;
    AnchorId anchor_id;
    std::string name;
};

// A source insertion for trace plan. Keep the emitted code byte-for-byte.
struct InjectionPatch {
    std::string file_path;
    std::size_t line = 0;
    std::string code;
};

// Candidate frame boundary and the precision of its source location.
struct MainLoopCandidate {
    enum class Precision { LoopBody, Function };
    std::string file_path;
    std::size_t frame_begin_line = 0; // Zero-based insertion lines.
    std::size_t frame_end_line = 0;
    std::string name;
    AnchorId anchor_id;
    Precision precision;
};

// Enabled output must be the exact bytes of runtime/cpp/anatomia_trace.hpp.
[[nodiscard]] Expected<std::string, TraceError> generate_cpp_header(bool enabled);
// Produce C++ zone insertions in the runtime patch format.
[[nodiscard]] std::vector<InjectionPatch> generate_cpp_patches(
    std::span<const DomainEntryPoint> entry_points);
// Select frame boundaries from known functions and an optional user hint.
[[nodiscard]] std::vector<MainLoopCandidate> detect_main_loop_candidates(
    std::span<const FunctionNode> functions,
    std::optional<std::string_view> main_loop_hint = std::nullopt);
// Pair begin and end markers at the selected boundaries.
[[nodiscard]] std::vector<InjectionPatch> generate_frame_marker_patches(
    std::span<const MainLoopCandidate> candidates);

} // namespace anatomia::dynamic
