#include "entrypoints/detectors/http_route.hpp"

#include "entrypoints/detectors/evidence.hpp"

#include <array>

namespace anatomia::entrypoints {
DetectorResult detect_http_route(const DetectorInput& input) {
    std::vector<EntryPointSeed> out;
    scan::Matcher matcher;
    for (const auto& [path, text] : convention_sources(input)) {
        if (!is_js_family(path)) continue;
        for (
            const auto& item : matcher.all(
                text,
                R"re(\b(?:app|router|server|api)\s*\.\s*(get|post|put|patch|delete|options|head|all)\s*\(\s*[`'"]([^`'"]*)[`'"]\s*,\s*([A-Za-z_$][\w$]*)\s*[,)])re")) {
            const auto handler = scan::group(item, 3);
            auto verb = scan::group(item, 1);
            std::ranges::transform(verb, verb.begin(),
                                   [](char c) { return static_cast<char>(c - 'a' + 'A'); });
            detail::append(out, input, path, handler, EntryClass::HttpRoute,
                           EntryDetectorName::HttpRoute,
                           verb + " " + scan::group(item, 2) + " → " + handler + "() in " + path);
        }
        if (matcher.test(path, R"re((?:^|\/)app\/.*\/route\.[jt]sx?$)re")) {
            constexpr std::array<std::string_view, 7> kVerbs{"GET",    "POST",    "PUT", "PATCH",
                                                             "DELETE", "OPTIONS", "HEAD"};
            for (const auto* symbol : input.symbols.in_file(path)) {
                if (std::ranges::find(kVerbs, symbol->name) != kVerbs.end())
                    out.push_back({symbol->anchor,
                                   EntryClass::HttpRoute,
                                   EntryDetectorName::HttpRoute,
                                   "Next route file " + path + " exports " + symbol->name,
                                   {}});
            }
        }
        if (matcher.test(path, R"re((?:^|\/)pages\/api\/.+\.[jt]sx?$)re")) {
            const auto item = matcher.first(
                text, R"(\bexport\s+default\s+(?:async\s+)?function\s+([A-Za-z_$][\w$]*))");
            if (!item) continue;
            const auto name = scan::group(*item, 1);
            detail::append(out, input, path, name, EntryClass::HttpRoute,
                           EntryDetectorName::HttpRoute,
                           "Next API route " + path + " default export " + name);
        }
    }
    return detail::finish(matcher, std::move(out));
}
} // namespace anatomia::entrypoints
