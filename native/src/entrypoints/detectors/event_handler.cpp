#include "entrypoints/detectors/event_handler.hpp"

#include "entrypoints/detectors/evidence.hpp"

namespace anatomia::entrypoints {
DetectorResult detect_event_handler(const DetectorInput& input) {
    std::vector<EntryPointSeed> out;
    scan::Matcher matcher;
    for (const auto& [path, text] : convention_sources(input)) {
        if (is_js_family(path)) {
            for (
                const auto& item : matcher.all(
                    text,
                    R"re(\.\s*(on|once|addEventListener|addListener)\s*\(\s*[`'"]([\w:.-]+)[`'"]\s*,\s*([A-Za-z_$][\w$]*)\s*[,)])re")) {
                const auto name = scan::group(item, 3);
                detail::append(out, input, path, name, EntryClass::EventHandler,
                               EntryDetectorName::EventHandler,
                               scan::group(item, 1) + "(\"" + scan::group(item, 2) + "\") → " +
                                   name + "() in " + path);
            }
            for (
                const auto& item : matcher.all(
                    text,
                    R"re(\.\s*tool\s*\(\s*[`'"]([\w:.-]+)[`'"][\s\S]{0,200}?,\s*([A-Za-z_$][\w$]*)\s*\))re")) {
                const auto name = scan::group(item, 2);
                detail::append(
                    out, input, path, name, EntryClass::EventHandler,
                    EntryDetectorName::EventHandler,
                    "tool(\"" + scan::group(item, 1) + "\") → " + name + "() in " + path);
            }
        } else if (path.ends_with(".cs")) {
            for (
                const auto& item : matcher.all(
                    text,
                    R"re(\b([A-Za-z_][\w.]*)\s*\+=\s*(?:new\s+\w+\s*\(\s*)?([A-Za-z_]\w*)\s*\)?\s*;)re")) {
                const auto name = scan::group(item, 2);
                detail::append(out, input, path, name, EntryClass::EventHandler,
                               EntryDetectorName::EventHandler,
                               scan::group(item, 1) + " += " + name + " in " + path);
            }
        }
    }
    return detail::finish(matcher, std::move(out));
}
} // namespace anatomia::entrypoints
