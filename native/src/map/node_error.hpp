#pragma once

#include <array>
#include <cerrno>
#include <string>
#include <string_view>

namespace anatomia::map {
// Error.message of a failed Node file system call: "ENOENT: no such file or directory, open 'x'".
// `call` holds the system call and, where Node adds it, the quoted path.
[[nodiscard]] inline std::string node_error(int code, std::string_view call) {
    struct Known {
        int code;
        std::string_view text;
    };
    constexpr std::array kKnown{
        Known{EACCES, "EACCES: permission denied"},
        Known{EPERM, "EPERM: operation not permitted"},
        Known{ENOENT, "ENOENT: no such file or directory"},
        Known{ENOTDIR, "ENOTDIR: not a directory"},
        Known{EISDIR, "EISDIR: illegal operation on a directory"},
        Known{EEXIST, "EEXIST: file already exists"},
        Known{EROFS, "EROFS: read-only file system"},
        Known{ENOSPC, "ENOSPC: no space left on device"},
        Known{EMFILE, "EMFILE: too many open files"},
        Known{ENAMETOOLONG, "ENAMETOOLONG: name too long"},
        Known{EBUSY, "EBUSY: resource busy or locked"},
    };
    std::string out{"EIO: i/o error"};
    for (const auto& known : kKnown)
        if (known.code == code) out = known.text;
    return out.append(", ").append(call);
}
} // namespace anatomia::map
