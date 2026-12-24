#include "entrypoints/detectors/explicit.hpp"

#include "entrypoints/config.hpp"
#include "entrypoints/detectors/evidence.hpp"
#include "entrypoints/names.hpp"

#include <map>

namespace anatomia::entrypoints {
DetectorResult detect_explicit_config(const DetectorInput& input) {
    std::vector<EntryPointSeed> out;
    for (const auto& rule : input.config.include) {
        for (const auto& symbol : input.symbols.all()) {
            const auto matches = rule_matches(rule, symbol);
            if (!matches) return Unexpected{matches.error()};
            if (!*matches) continue;
            const auto source =
                rule.symbol.value_or(rule.path_glob.value_or(rule.name_pattern.value_or("")));
            out.push_back({symbol.anchor,
                           rule.entry_class.value_or(EntryClass::Explicit),
                           EntryDetectorName::ExplicitConfig,
                           ".anatomia/entrypoints.json include " + source,
                           {}});
        }
    }
    return out;
}

DetectorResult detect_explicit_annotation(const DetectorInput& input) {
    std::map<std::string, std::vector<std::string>> files;
    std::vector<EntryPointSeed> out;
    scan::Matcher matcher;
    for (const auto& symbol : input.symbols.all()) {
        const auto* text = input.sources.get(symbol.path);
        if (!text) continue;
        if (!files.contains(symbol.path)) files[symbol.path] = lapilli::text::split(*text, '\n');
        const auto& lines = files.at(symbol.path);
        std::vector<std::string> preceding;
        for (auto i = symbol.line; i > 0 && symbol.line - i < 5; --i) {
            const auto line = i <= lines.size() ? lapilli::text::js_trim(lines.at(i - 1)) : "";
            if (!line.empty() && !line.starts_with("//") && !line.starts_with("/*") &&
                !line.starts_with("*"))
                break;
            preceding.insert(preceding.begin(), line);
        }
        const auto match = matcher.first(lapilli::text::js_join(preceding, "\n"),
                                         R"(@anatomia-entry(?:[ \t]+([a-z-]+))?)");
        if (!match) continue;
        const auto kind = detail::class_for(scan::group(*match, 1)).value_or(EntryClass::Explicit);
        out.push_back({symbol.anchor,
                       kind,
                       EntryDetectorName::ExplicitAnnotation,
                       "@anatomia-entry above " + symbol.path + ":" + std::to_string(symbol.line),
                       {}});
    }
    return detail::finish(matcher, std::move(out));
}
} // namespace anatomia::entrypoints
