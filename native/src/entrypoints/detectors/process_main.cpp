#include "entrypoints/detectors/process_main.hpp"

#include "entrypoints/detectors/evidence.hpp"

#include <array>

namespace anatomia::entrypoints {
namespace {
std::string normalize(std::string path) {
    std::ranges::replace(path, '\\', '/');
    if (path.starts_with("./")) path.erase(0, 2);
    return path;
}
} // namespace

lapilli::OrderedSet<std::string> process_entry_files(const PackageManifest* manifest,
                                                     std::span<const std::string> paths) {
    lapilli::OrderedSet<std::string> declared;
    if (manifest && manifest->main && !manifest->main->empty())
        declared.add(normalize(*manifest->main));
    if (manifest && manifest->bin) {
        if (const auto* value = std::get_if<std::string>(&*manifest->bin))
            declared.add(normalize(*value));
        else
            for (const auto& [name, path] : std::get<PackageManifest::Fields>(*manifest->bin))
                declared.add(normalize(path));
    }
    scan::Matcher matcher;
    if (manifest && manifest->scripts) {
        for (const auto& [name, script] : *manifest->scripts) {
            for (const auto& item :
                 matcher.all(script, R"((?:^|\s)((?:\.\/)?[\w./-]+\.[cm]?[jt]s)(?:\s|$))")) {
                declared.add(normalize(scan::group(item, 1)));
            }
        }
    }
    for (const auto& path : paths)
        if (matcher.test(path, R"(^bin\/[^/]+\.[cm]?[jt]s$)")) declared.add(path);
    return declared;
}

DetectorResult detect_process_main(const DetectorInput& input) {
    std::vector<EntryPointSeed> out;
    for (const auto* symbol : input.symbols.convention_scope(input.config.include_tests)) {
        if (symbol->name == "main")
            out.push_back({symbol->anchor,
                           EntryClass::Process,
                           EntryDetectorName::ProcessMain,
                           "main() in " + symbol->path,
                           {}});
    }
    constexpr std::array<std::string_view, 9> kKeywords{
        "if", "for", "while", "switch", "catch", "return", "function", "with", "do"};
    const auto paths = process_entry_files(input.package_manifest, input.sources.keys());
    scan::Matcher matcher;
    for (const auto& [path, text] : convention_sources(input)) {
        if (!paths.has(path)) continue;
        for (const auto& match :
             matcher.all(text, R"re(^(?:await[ \t]+)?([A-Za-z_$][\w$]*)[ \t]*\()re", "gm")) {
            const auto name = scan::group(match, 1);
            if (std::ranges::find(kKeywords, name) != kKeywords.end()) continue;
            detail::append(out, input, path, name, EntryClass::Process,
                           EntryDetectorName::ProcessMain,
                           "top-level " + name + "() in process entry " + path);
        }
    }
    return detail::finish(matcher, std::move(out));
}
} // namespace anatomia::entrypoints
