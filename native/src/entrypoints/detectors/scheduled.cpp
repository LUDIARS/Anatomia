#include "entrypoints/detectors/scheduled.hpp"

#include "entrypoints/detectors/evidence.hpp"

namespace anatomia::entrypoints {
DetectorResult detect_scheduled(const DetectorInput& input) {
    std::vector<EntryPointSeed> out;
    scan::Matcher matcher;
    for (const auto& [path, text] : convention_sources(input)) {
        if (!is_js_family(path)) continue;
        for (const auto& item : matcher.all(
                 text, R"re(\b(setInterval|setTimeout)\s*\(\s*([A-Za-z_$][\w$]*)\s*[,)])re")) {
            auto name = scan::group(item, 2);
            detail::append(out, input, path, name, EntryClass::Scheduled,
                           EntryDetectorName::Scheduled,
                           scan::group(item, 1) + "(" + name + ") in " + path);
        }
        for (
            const auto& item : matcher.all(
                text,
                R"re(\b(?:cron\s*\.\s*schedule|scheduleJob|schedule)\s*\(\s*[`'"][^`'"]+[`'"]\s*,\s*([A-Za-z_$][\w$]*)\s*[,)])re")) {
            auto name = scan::group(item, 1);
            detail::append(out, input, path, name, EntryClass::Scheduled,
                           EntryDetectorName::Scheduled,
                           "cron schedule → " + name + "() in " + path);
        }
    }
    return detail::finish(matcher, std::move(out));
}
} // namespace anatomia::entrypoints
