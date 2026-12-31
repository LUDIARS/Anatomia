#include "domains/program/layer_paths.hpp"

#include "common/js/regex.hpp"
#include "domains/program/deps.hpp"
#include "domains/program/support.hpp"

#include <algorithm>

namespace anatomia::domains {
ProgramDomainResult<bool> layer_glob_matches(std::string_view glob, std::string_view value) {
    constexpr std::string_view kSpecial = R"(.+^${}()|[]\)";
    std::string source = "^";
    for (std::size_t i = 0; i < glob.size(); ++i) {
        const auto ch = glob[i];
        if (glob.substr(i).starts_with("**")) {
            source += ".*";
            ++i;
        } else if (glob.substr(i).starts_with("§")) {
            source += ".*";
            i += std::string_view{"§"}.size() - 1;
        } else if (ch == '*')
            source += "[^/]*";
        else {
            if (kSpecial.contains(ch)) source += '\\';
            source += ch;
        }
    }
    source += '$';
    auto regex = js::Regex::compile(source);
    if (!regex) return program::failure(regex.error().message, ProgramDomainError::InvalidGlob);
    std::string normalized{value};
    std::ranges::replace(normalized, '\\', '/');
    const auto tested = regex->test(normalized);
    if (!tested) return program::failure(tested.error().message, ProgramDomainError::InvalidGlob);
    return *tested;
}
ProgramDomainResult<std::optional<std::string>> layer_of_path(const ProgramDomainConfig& config,
                                                              std::string_view path) {
    const auto text = program::normalized(path);
    for (const auto& rule : config.layers) {
        const auto match = layer_glob_matches(rule.glob, text);
        if (!match) return Unexpected{match.error()};
        if (*match) return std::optional<std::string>{rule.layer};
    }
    std::optional<std::string> layer;
    if (is_dependency_artifact_path(text)) layer = "infrastructure";
    return layer;
}
} // namespace anatomia::domains
