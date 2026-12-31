#include "dynamic/inject_csharp.hpp"

#include "dynamic/runtime_bytes.hpp"

namespace anatomia::dynamic {
Expected<std::string, TraceError> generate_c_sharp_stub(bool) {
    return std::string{detail::kCsRuntime};
}
std::vector<InjectionPatch> generate_c_sharp_patches(
    std::span<const DomainEntryPoint> entry_points) {
    std::vector<InjectionPatch> out;
    for (const auto& entry : entry_points) {
        out.push_back({entry.file_path, entry.line,
                       "using var _anatomiaZone = new Anatomia.Zone(\"" + entry.name + "\", \"" +
                           entry.anchor_id.value + "\");"});
    }
    return out;
}
} // namespace anatomia::dynamic
