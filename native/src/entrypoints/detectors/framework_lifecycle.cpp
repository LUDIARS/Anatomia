#include "entrypoints/detectors/framework_lifecycle.hpp"

#include "entrypoints/config.hpp"
#include "frameworks/scan_text.hpp"
#include "frameworks/unity/lifecycle.hpp"

#include <array>

namespace anatomia::entrypoints {
DetectorResult detect_framework_lifecycle(const DetectorInput& input) {
    constexpr std::array<std::string_view, 8> kPhases{"initialization", "editor",  "focus",
                                                      "physics",        "update",  "animation",
                                                      "rendering",      "teardown"};
    std::vector<FunctionNode> functions;
    for (const auto& file : input.files)
        functions.insert(functions.end(), file.functions.begin(), file.functions.end());
    const auto matches = frameworks::unity::resolve_unity_lifecycle_functions(
        {input.files, functions, input.project_profile});
    std::vector<EntryPointSeed> seeds;
    for (const auto& [anchor, record] : matches) {
        const auto* symbol = input.symbols.get(anchor.value);
        if (!symbol || (!input.config.include_tests && is_test_path(symbol->path))) continue;
        seeds.push_back({anchor, EntryClass::FrameworkLifecycle,
                         EntryDetectorName::FrameworkLifecycle,
                         "Unity " + record.event + " on " + record.owner_type,
                         std::string(kPhases.at(static_cast<std::size_t>(record.phase)))});
    }
    std::stable_sort(seeds.begin(), seeds.end(), [](const auto& a, const auto& b) {
        return frameworks::scan::compare(a.anchor.value, b.anchor.value) < 0;
    });
    return seeds;
}
} // namespace anatomia::entrypoints
