#include "dynamic/inject_cpp.hpp"

#include "dynamic/runtime_bytes.hpp"

namespace anatomia::dynamic {
Expected<std::string, TraceError> generate_cpp_header(bool enabled) {
    if (enabled) return std::string{detail::kCppRuntime};
    return std::string{
        "#pragma once\n"
        "// Anatomia measurement instrumentation header (disabled).\n"
        "// Compile with ANATOMIA_MEASUREMENT_BUILD to enable zone + frame markers.\n\n"
        "#define ANATOMIA_ZONE(name, anchorId) /* no-op */\n"
        "#define ANATOMIA_FRAME_BEGIN(id) /* no-op */\n"
        "#define ANATOMIA_FRAME_END(id) /* no-op */\n"};
}
std::vector<InjectionPatch> generate_cpp_patches(std::span<const DomainEntryPoint> entry_points) {
    std::vector<InjectionPatch> out;
    for (const auto& entry : entry_points) {
        out.push_back(
            {entry.file_path, entry.line,
             "ANATOMIA_ZONE(\"" + entry.name + "\", \"" + entry.anchor_id.value + "\");"});
    }
    return out;
}

std::vector<InjectionPatch> generate_frame_marker_patches(
    std::span<const MainLoopCandidate> candidates) {
    std::vector<InjectionPatch> out;
    for (const auto& candidate : candidates) {
        const std::string precision = candidate.precision == MainLoopCandidate::Precision::LoopBody
                                          ? "loop-body"
                                          : "function";
        const auto suffix = "(/*frameId*/0); /* auto:" + precision + " */";
        out.push_back(
            {candidate.file_path, candidate.frame_begin_line, "ANATOMIA_FRAME_BEGIN" + suffix});
        out.push_back(
            {candidate.file_path, candidate.frame_end_line, "ANATOMIA_FRAME_END" + suffix});
    }
    return out;
}
} // namespace anatomia::dynamic
