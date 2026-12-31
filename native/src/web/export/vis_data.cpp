#include "web/export/vis_data.hpp"

#include "common/js/node_path.hpp"

#include <algorithm>
#include <array>
namespace anatomia::web {
std::string group_for(std::string_view file_path, std::string_view repo_path) {
#ifdef _WIN32
    namespace path = node_path::win32;
#else
    namespace path = node_path::posix;
#endif
    auto relative = path::relative(repo_path, file_path);
    if (!relative) return path::dirname(file_path);
    std::ranges::replace(*relative, '\\', '/');
    const auto slash = relative->rfind('/');
    if (slash != std::string::npos) return relative->substr(0, slash);
    auto result = path::basename(file_path, ".ts");
    constexpr std::array<std::string_view, 4> kExtensions{".tsx", ".cpp", ".h", ".cs"};
    for (const auto suffix : kExtensions)
        if (result.ends_with(suffix)) result.resize(result.size() - suffix.size());
    return result;
}
} // namespace anatomia::web
