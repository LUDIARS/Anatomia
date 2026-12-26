#pragma once
#include "common/js/node_path.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <string>
#include <string_view>

namespace anatomia::project {
#ifdef _WIN32
namespace path = node_path::win32;
#else
namespace path = node_path::posix;
#endif

inline std::string extension(std::string_view file) {
    return lapilli::text::ascii_lower(path::extname(file));
}

inline std::string slashes(std::string value) {
    std::ranges::replace(value, '\\', '/');
    return value;
}
} // namespace anatomia::project
