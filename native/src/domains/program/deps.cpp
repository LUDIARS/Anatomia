#include "domains/program/deps.hpp"

#include "domains/program/support.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
namespace anatomia::domains {
std::string program::normalized(std::string_view path) {
    std::string value{path};
    std::ranges::replace(value, '\\', '/');
    if (value.starts_with("./")) value.erase(0, 2);
    return value;
}
bool is_dependency_artifact_path(std::string_view path) {
    constexpr auto kNames =
        std::to_array<std::string_view>({"package.json", "package-lock.json", "npm-shrinkwrap.json",
                                         "yarn.lock", "pnpm-lock.yaml", ".gitmodules"});
    const auto text = program::normalized(path);
    const auto index = text.rfind('/');
    const auto base =
        lapilli::text::ascii_lower(index == std::string::npos ? text : text.substr(index + 1));
    return std::ranges::find(kNames, base) != kNames.end() || text.starts_with("vendor/") ||
           text.starts_with("lib/") || text.starts_with("node_modules/");
}
} // namespace anatomia::domains
