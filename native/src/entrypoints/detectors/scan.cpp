#include "entrypoints/detectors/scan.hpp"

#include "entrypoints/config.hpp"
#include "frameworks/scan_text.hpp"

namespace anatomia::entrypoints {
namespace scan = frameworks::scan;
std::vector<std::pair<std::string, std::string>> convention_sources(const DetectorInput& input) {
    std::vector<std::pair<std::string, std::string>> entries;
    for (const auto& item : input.sources)
        if (input.config.include_tests || !is_test_path(item.first)) entries.push_back(item);
    std::stable_sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
        return scan::compare(a.first, b.first) < 0;
    });
    return entries;
}
bool is_js_family(std::string_view path) {
    return scan::Matcher{}.test(path, R"(\.[cm]?[jt]sx?$)");
}
std::optional<EntryPointSeed> seed_for_name(const DetectorInput& input, std::string_view path,
                                            std::string_view name, EntryClass entry_class,
                                            EntryDetectorName detector, std::string_view reason) {
    const auto* symbol = input.symbols.resolve(name, path);
    if (!symbol || (!input.config.include_tests && is_test_path(symbol->path))) return std::nullopt;
    return EntryPointSeed{symbol->anchor, entry_class, detector, std::string(reason), {}};
}
Expected<std::vector<js::RegexMatch>, EntryPointFailure> captures(std::string_view text,
                                                                  js::Regex& pattern) {
    auto matches = scan::collect(pattern, text);
    if (!matches)
        return Unexpected{EntryPointFailure{EntryPointError::Pattern, matches.error().message}};
    return std::move(*matches);
}
} // namespace anatomia::entrypoints
