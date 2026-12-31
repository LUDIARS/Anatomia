#include "entrypoints/detectors/cli_command.hpp"

#include "entrypoints/detectors/evidence.hpp"

#include <array>

namespace anatomia::entrypoints {
DetectorResult detect_cli_command(const DetectorInput& input) {
    std::vector<EntryPointSeed> out;
    scan::Matcher matcher;
    for (const auto& [path, text] : convention_sources(input)) {
        if (!is_js_family(path)) continue;
        const std::array<std::pair<std::string_view, std::string_view>, 3> shapes{
            {{R"re(\b(?:subcommand|command|cmd|action|verb)\s*===?\s*[`'"]([\w:-]+)[`'"][\s\S]{0,120}?\b(?:return|await)\s+(?:await\s+)?([A-Za-z_$][\w$]*)\s*\()re",
              "dispatch"},
             {R"re(\bcase\s+[`'"]([\w:-]+)[`'"]\s*:[\s\S]{0,200}?\b(?:return|await|const\s+\w+\s*=)\s+(?:await\s+)?([A-Za-z_$][\w$]*)\s*\()re",
              "case"},
             {R"re(\.command\s*\(\s*[`'"]([\w:<>[\] .-]+)[`'"][^)]{0,160}?,\s*([A-Za-z_$][\w$]*)\s*[,)])re",
              "command()"}}};
        for (const auto& [pattern, shape] : shapes) {
            for (const auto& item : matcher.all(text, pattern)) {
                const auto name = scan::group(item, 2);
                detail::append(out, input, path, name, EntryClass::CliCommand,
                               EntryDetectorName::CliCommand,
                               std::string(shape) + " \"" + scan::group(item, 1) + "\" → " + name +
                                   "() in " + path);
            }
        }
    }
    return detail::finish(matcher, std::move(out));
}
} // namespace anatomia::entrypoints
