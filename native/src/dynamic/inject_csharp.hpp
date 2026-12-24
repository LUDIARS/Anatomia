// Domain: dynamic-analysis
#pragma once

#include "common/expected.hpp"
#include "dynamic/inject_cpp.hpp"
#include "dynamic/types.hpp"

#include <span>
#include <string>
#include <vector>

namespace anatomia::dynamic {

// Both modes return runtime/csharp/AnatomiaTrace.cs verbatim. Its own build flag controls
// recording.
[[nodiscard]] Expected<std::string, TraceError> generate_c_sharp_stub(bool enabled);
// Produce C# zone insertions in the runtime patch format.
[[nodiscard]] std::vector<InjectionPatch> generate_c_sharp_patches(
    std::span<const DomainEntryPoint> entry_points);

} // namespace anatomia::dynamic
