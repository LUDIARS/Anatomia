#include "entrypoints/detectors/screen.hpp"

#include "entrypoints/config.hpp"
#include "frameworks/scan_text.hpp"

#include <array>

namespace anatomia::entrypoints {
DetectorResult detect_screen(const DetectorInput& input) {
    constexpr std::array<std::string_view, 7> kKinds{"page", "view", "panel", "dialog",
                                                     "menu", "hud",  "scene"};
    constexpr std::array<std::string_view, 3> kStacks{"web", "unity", "native"};
    std::vector<EntryPointSeed> seeds;
    auto screens = input.screens.screens;
    std::stable_sort(screens.begin(), screens.end(), [](const auto& a, const auto& b) {
        return frameworks::scan::compare(a.name, b.name) < 0;
    });
    for (const auto& screen : screens) {
        if (screen.file.empty() || (!input.config.include_tests && is_test_path(screen.file)))
            continue;
        const auto symbols = input.symbols.in_file(screen.file);
        const auto named = std::ranges::any_of(
            symbols, [&](const auto* item) { return item->name == screen.name; });
        const std::string kind(kKinds.at(static_cast<std::size_t>(screen.kind)));
        const std::string stack(kStacks.at(static_cast<std::size_t>(screen.stack)));
        for (const auto* symbol : symbols) {
            if (named && symbol->name != screen.name) continue;
            seeds.push_back(
                {symbol->anchor,
                 EntryClass::Screen,
                 EntryDetectorName::Screen,
                 "screen " + screen.name + " (" + kind + "/" + stack + ") in " + screen.file,
                 {}});
        }
    }
    return seeds;
}
} // namespace anatomia::entrypoints
